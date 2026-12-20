// Crixel - Strip
// A crixel stick (16 pixels in a row): a soft spot of light runs back and forth over a colour temperature
// gradient, rendered time based so the speed does not depend on the frame rate.
//
// Wiring: GPIO 21 -> 100-330 ohm -> DIN of the first pixel, common GND, pixels on 5 V
// (16 pixels x 3 LEDs x 17.36 mA = 0.84 A at most).

#include <Crixel.h>

#define DATA_PIN 21
#define NUM_PIXELS 16

Crixel strip(NUM_PIXELS, DATA_PIN, CRIXEL_STAR);

const float PERIOD_S = 6.0f;      // one way along the strip
const float WIDTH = 2.5f;         // spot radius in pixels (gaussian sigma)
const float BACKGROUND = 0.04f;   // perceived level of the gradient under the spot (0..1)

void setup() {
    Serial.begin(115200);
    strip.begin();
    strip.setMaxCurrent(800);   // keep the supply safe
}

void loop() {
    if (!strip.canShow()) return;   // send as fast as the chain takes it, but never block

    float t = millis() / 1000.0f;
    float phase = fmodf(t / PERIOD_S, 2.0f);
    float pos = (phase < 1 ? phase : 2 - phase) * (NUM_PIXELS - 1);   // 0 .. n-1 .. 0, sub-pixel

    for (uint16_t i = 0; i < NUM_PIXELS; i++) {
        float d = i - pos;
        float spot = expf(-d * d / (2 * WIDTH * WIDTH));
        float level = BACKGROUND + (1 - BACKGROUND) * spot;                // perceived 0..1
        float kelvin = 2700 + (6500 - 2700) * (float)i / (NUM_PIXELS - 1);  // warm at the start, cold at the end
        strip.setWhiteLinear(i, kelvin, powf(level, strip.gamma()));       // to linear light, 16 bit
    }
    strip.show();
}
