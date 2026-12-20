// Crixel - SinglePixel
// One crixel-star pixel (WS2913 + 6500 K / 2700 K / 4000 K CRI90 LEDs): each LED faded on its own, a sweep
// through the colour temperatures, and the deep dimming range that 16 bit per channel gives.
//
// Wiring: GPIO 21 -> 100-330 ohm -> DIN, common GND, pixel on 5 V; 10 kOhm from DIN to GND keeps the pixel
// dark while the ESP32 boots.

#include <Crixel.h>

#define DATA_PIN 21

Crixel pixel(1, DATA_PIN, CRIXEL_STAR);   // channel 0 = 6500 K, 1 = 2700 K, 2 = 4000 K
const char *const NAMES[3] = {"6500 K", "2700 K", "4000 K"};

// runs a fade to its end while sending frames
void play(CrixelFade &f, uint8_t ch) {
    do {
        pixel.setRaw(0, ch, f.value());
        pixel.show();
        delay(5);
    } while (f.running());
    pixel.setRaw(0, ch, f.value());
    pixel.show();
}

void setup() {
    Serial.begin(115200);
    if (!pixel.begin()) {   // also sends a black frame
        Serial.println("Crixel: begin() failed");
        while (true) delay(1000);
    }
    // the WS2913 current word: 0..31 steps per output, here about 10 mA per LED
    Serial.printf("LED current: %.2f mA\n", pixel.setCurrent(10.0f));
}

void loop() {
    // 1. every LED on its own: up and down, even to the eye (perceptual curve)
    CrixelFade f;
    for (uint8_t ch = 0; ch < 3; ch++) {
        Serial.printf("%s\n", NAMES[ch]);
        f.start(0, 65535, 2000, CRIXEL_EASE);
        play(f, ch);
        f.start(65535, 0, 2000, CRIXEL_EASE);
        play(f, ch);
    }

    // 2. white from 2700 K to 6500 K and back at constant brightness, mixed in mired
    Serial.println("white 2700 K -> 6500 K -> 2700 K");
    for (int i = 0; i <= 400; i++) {
        float t = i <= 200 ? i / 200.0f : (400 - i) / 200.0f;
        pixel.setWhite(0, (uint16_t)(1e6f / (1e6f / 2700 + (1e6f / 6500 - 1e6f / 2700) * t)), 60);
        pixel.show();
        delay(15);
    }

    // 3. the dark end: raw values 1, 2, 3 ... an 8-bit pixel jumps from 0 straight to 257
    Serial.println("deep dimming: raw 0 -> 400 on 2700 K, linear");
    pixel.clear();
    f.start(0, 400, 8000, CRIXEL_LINEAR);
    play(f, CRIXEL_WARM);
    f.start(400, 0, 3000, CRIXEL_LINEAR);
    play(f, CRIXEL_WARM);
    delay(1000);
}
