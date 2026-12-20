// Crixel - Filament
// crixel-filament / crixel-driver: all three WS2913 outputs are tied together on the board, so one
// logical channel drives one load with up to 3 x 17.36 mA = 52 mA (e.g. a 3 V LED filament).
//
// Slow, smooth breathing: with 16 bit even the very dark end of the curve has no visible steps.

#include <Crixel.h>

#define DATA_PIN 21
#define NUM_PIXELS 4

Crixel strip(NUM_PIXELS, DATA_PIN, CRIXEL_FILAMENT);   // = CRIXEL_1CH

void setup() {
    Serial.begin(115200);
    strip.begin();

    // Hardware current of the channel at 100 %, summed over the three tied outputs.
    // The chip has 32 steps; the nearest step not above the request is used.
    float mA = strip.setCurrent(45);
    Serial.printf("filament current: %.2f mA (step %u per output)\n", mA, strip.currentStep(0));
}

void loop() {
    const uint32_t period = 6000;   // ms for one breath
    float phase = (millis() % period) / (float)period;

    for (uint16_t i = 0; i < strip.numPixels(); i++) {
        // offset per filament so they breathe one after the other
        float p = fmodf(phase + i / (float)strip.numPixels(), 1.0f);
        float level = 0.5f - 0.5f * cosf(p * 2 * PI);   // 0..1..0
        strip.setPercent(i, 0, level * 100);
    }
    strip.show();
    delay(5);
}
