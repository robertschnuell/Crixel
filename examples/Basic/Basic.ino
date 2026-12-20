// Crixel - Basic
// A chain of crixel-star (or -stack) pixels: every channel set in percent, then in raw 16-bit steps.
//
// Wiring: GPIO 21 -> 100-330 ohm -> DIN of the first pixel, common GND, pixels on 5 V.

#include <Crixel.h>

#define DATA_PIN 21
#define NUM_PIXELS 16

// Layout CRIXEL_3CH (= CRIXEL_STAR): channel 0 = 6500 K, 1 = 2700 K, 2 = 4000 K
Crixel strip(NUM_PIXELS, DATA_PIN, CRIXEL_STAR);

void setup() {
    Serial.begin(115200);
    if (!strip.begin()) {
        Serial.println("Crixel: begin() failed");
        while (true) delay(1000);
    }
    strip.setBrightness(50);   // global, perceptual percent; values stay untouched
}

void loop() {
    // 1. percent with gamma: 25 % looks like a quarter of the brightness
    for (uint8_t ch = 0; ch < strip.numChannels(); ch++) {
        strip.clear();
        strip.fillPercent(ch, 25);
        strip.show();
        delay(1000);
    }

    // 2. one pixel after the other, all three LEDs on
    for (uint16_t i = 0; i < strip.numPixels(); i++) {
        strip.clear();
        strip.setPixelPercent(i, 40, 40, 40);
        strip.show();
        delay(150);
    }

    // 3. raw 16 bit, linear: the lowest steps an 8-bit chip cannot show at all
    //    (one 8-bit step = 257 raw steps)
    strip.clear();
    for (uint16_t i = 0; i < strip.numPixels(); i++) strip.setRaw(i, CRIXEL_WARM, 1 + i * 16);
    strip.show();
    Serial.printf("raw ramp 1..%u on 2700 K, %.1f mA\n", 1 + (strip.numPixels() - 1) * 16, strip.estimatedCurrent());
    delay(3000);
}
