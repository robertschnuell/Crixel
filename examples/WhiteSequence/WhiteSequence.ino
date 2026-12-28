// Crixel - WhiteSequence
// A slow light sequence for a single crixel-star pixel: the three LEDs come up out of the dark one after the
// other, the light goes over to the warm LED alone, sweeps softly to cold white and fades out again.
// Everything is computed from the time, so the sequence does not depend on the frame rate.
//
// Wiring: GPIO 21 -> 100-330 ohm -> DIN, common GND, pixel on 5 V; 10 kOhm from DIN to GND keeps the pixel
// dark while the ESP32 boots.

#include <Crixel.h>

#define DATA_PIN 21

Crixel pixel(1, DATA_PIN, CRIXEL_STAR);

// times in ms
const uint32_t FADE_IN = 5000, OFFSET = 3000, TO_WARM = 3000, SWEEP = 10000, FADE_OUT = 5000, BLACK = 2000;
const uint8_t ORDER[3] = {CRIXEL_WARM, CRIXEL_NEUTRAL, CRIXEL_COLD};

void setup() {
    Serial.begin(115200);
    if (!pixel.begin()) {
        Serial.println("Crixel: begin() failed");
        while (true) delay(1000);
    }
    // Experimental: dims with the output current of the chip first, which keeps the PWM duty cycle high.
    // pixel.setAutoCurrent(true);
}

void loop() {
    static uint32_t start = millis();
    uint32_t t = millis() - start;
    const uint32_t ledsEnd = 2 * OFFSET + FADE_IN;
    CrixelFade fade;

    if (t < ledsEnd) {
        // 1. the LEDs fade in one after the other
        for (uint8_t i = 0; i < 3; i++) {
            uint32_t begin = i * OFFSET;
            fade.startAt(begin, 0, 65535, FADE_IN, CRIXEL_EASE_SOFT);
            pixel.setRaw(0, ORDER[i], t < begin ? 0 : fade.valueAt(t));
        }
    } else if ((t -= ledsEnd) < TO_WARM) {
        // 2. over to the warm LED alone. All three together are about three times the light of one.
        fade.startAt(0, 65535, 0, TO_WARM, CRIXEL_EASE_SOFT);
        pixel.setRaw(0, CRIXEL_WARM, 65535);
        pixel.setRaw(0, CRIXEL_NEUTRAL, fade.valueAt(t));
        pixel.setRaw(0, CRIXEL_COLD, fade.valueAt(t));
    } else if ((t -= TO_WARM) < SWEEP) {
        // 3. warm to cold at constant output, all three LEDs overlapping
        pixel.setWhiteSweep(0, (float)t / SWEEP, 100);
    } else if ((t -= SWEEP) < FADE_OUT) {
        // 4. back into the dark
        fade.startAt(0, 65535, 0, FADE_OUT, CRIXEL_EASE_SOFT);
        pixel.setPixelRaw(0, 0, 0, 0);
        pixel.setRaw(0, CRIXEL_COLD, fade.valueAt(t));
    } else {
        pixel.clear();
        if (t - FADE_OUT >= BLACK) start = millis();
    }
    pixel.show();
    delay(5);
}
