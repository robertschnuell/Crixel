// Crixel - Layouts
// How the three WS2913 outputs can be used. A layout tells the library which logical channel each
// output (OUTR, OUTG, OUTB) belongs to; -1 = output unused. Several outputs on one channel are
// switched together and their current adds up.
//
//   CRIXEL_3CH  {0, 1, 2}    three LEDs, three channels         (crixel-star, -stack, matrix, sticks)
//   CRIXEL_2CH  {0, 1, -1}   two LEDs, OUTB unused
//   CRIXEL_1CH  {0, 0, 0}    one load on all three outputs       (crixel-filament, -driver), ~52 mA
//   custom      {0, 0, 1}    channel 0 on two outputs (~35 mA), channel 1 on one (~17 mA)
//
// cct[] gives each logical channel a colour temperature for setWhite(); 0 = unknown.
// One layout per chain: the current word is shared by every pixel of the chain anyway.

#include <Crixel.h>

#define PIN_A 16
#define PIN_B 17
#define NUM_PIXELS 8

// Two-channel warm/cold strip on its own pin.
Crixel twoChannel(NUM_PIXELS, PIN_A, CRIXEL_2CH);

// Custom: a 2700 K load on OUTR+OUTG (tied on the board), a 6500 K LED on OUTB.
constexpr CrixelLayout WARM_BOOST = {{0, 0, 1}, {2700, 6500, 0}};
Crixel custom(NUM_PIXELS, PIN_B, WARM_BOOST);

void setup() {
    Serial.begin(115200);
    twoChannel.begin();
    custom.begin();

    // 2CH on a crixel board: channel 0 = OUTR = 6500 K, channel 1 = OUTG = 2700 K (from CRIXEL_2CH.cct)
    Serial.printf("2CH: %u channels, %u..%u K\n", twoChannel.numChannels(), twoChannel.minCCT(), twoChannel.maxCCT());

    // custom: channel 0 has two outputs, so it can carry twice the current
    custom.setCurrent(0, 30);   // 30 mA in total -> 15 mA per output
    custom.setCurrent(1, 10);
    Serial.printf("custom: ch0 %.2f mA, ch1 %.2f mA, current word 0x%04X\n", custom.channelCurrent(0),
                  custom.channelCurrent(1), custom.currentWord());
}

void loop() {
    static uint16_t k = 2700;
    static int dir = 25;

    twoChannel.fillWhite(k, 50);   // mixes the two channels
    custom.fillWhite(k, 50);
    twoChannel.show();             // show() returns while the frame is still being sent,
    custom.show();                 // so both chains are transmitted in parallel

    k += dir;
    if (k >= 6500 || k <= 2700) dir = -dir;
    delay(10);
}
