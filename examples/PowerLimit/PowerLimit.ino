// Crixel - PowerLimit
// The library knows the output current per step of the current word, so it can estimate the supply
// current of every frame and scale it down to a limit (like FastLED's power management).
//
// crixel matrix 8x8: 64 pixels x 3 x 17.36 mA = 3.3 A at full white. Here limited to 1.5 A.
// Two ways to reduce current:
//   setCurrent()     analog: lowers the chip's constant current (32 steps), keeps all 16 PWM bits
//   setMaxCurrent()  digital: scales the PWM values in show() when the frame would draw too much

#include <Crixel.h>

#define DATA_PIN 21
#define NUM_PIXELS 64

// More RMT memory = fewer refill interrupts, more robust with WiFi running.
CrixelEsp32Rmt output(DATA_PIN, 4);
Crixel matrix(NUM_PIXELS, output, CRIXEL_STAR);

void setup() {
    Serial.begin(115200);
    matrix.begin();
    matrix.setMaxCurrent(1500);   // mA for the whole chain, incl. 0.8 mA quiescent per chip
}

void loop() {
    // full white on all pixels: would be about 3.4 A
    for (uint8_t ch = 0; ch < 3; ch++) matrix.fillPercent(ch, 100);
    matrix.show();
    Serial.printf("full white, limited: %.0f mA\n", matrix.estimatedCurrent());
    delay(2000);

    // same picture with the hardware current halved: no scaling needed any more
    matrix.setCurrent(8.67f);
    matrix.show();
    Serial.printf("current word %.2f mA/channel: %.0f mA\n", matrix.channelCurrent(0), matrix.estimatedCurrent());
    delay(2000);
    matrix.setCurrent(17.36f);

    // a single moving pixel: far below the limit
    for (uint16_t i = 0; i < matrix.numPixels(); i++) {
        matrix.clear();
        matrix.setWhite(i, 4000, 100);
        matrix.show();
        delay(30);
    }
    Serial.printf("one pixel: %.0f mA\n", matrix.estimatedCurrent());
}
