// Crixel - WhiteTemperature
// Mixes white by colour temperature over the three LEDs of a crixel-star / -stack pixel
// (2700 K, 4000 K, 6500 K). Between two LEDs the library interpolates in mired at constant total
// output, so the brightness stays even while the colour temperature moves.
//
// Optional: setChannelScale() trims the brighter LEDs so all three give the same flux.
// Cree J 2835 typ. at 150 mA: 2700 K 55.5 lm, 4000 K / 6500 K 62.5 lm -> scale 0.89 for both.

#include <Crixel.h>

#define DATA_PIN 21
#define NUM_PIXELS 16

Crixel strip(NUM_PIXELS, DATA_PIN, CRIXEL_STAR);

void setup() {
    Serial.begin(115200);
    strip.begin();
    strip.setChannelScale(CRIXEL_COLD, 0.89f);
    strip.setChannelScale(CRIXEL_NEUTRAL, 0.89f);
    Serial.printf("CCT range %u..%u K\n", strip.minCCT(), strip.maxCCT());
}

void loop() {
    // 1. whole strip sweeps warm -> cold -> warm
    for (int k = 2700; k <= 6500; k += 20) {
        strip.fillWhite(k, 60);
        strip.show();
        delay(10);
    }
    for (int k = 6500; k >= 2700; k -= 20) {
        strip.fillWhite(k, 60);
        strip.show();
        delay(10);
    }

    // 2. gradient along the strip, dimming down and up
    for (int b = 100; b >= 0; b--) {
        for (uint16_t i = 0; i < strip.numPixels(); i++) {
            uint16_t k = 2700 + (6500 - 2700) * i / (strip.numPixels() - 1);
            strip.setWhite(i, k, b);
        }
        strip.show();
        delay(30);
    }
    delay(1000);
}
