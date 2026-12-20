// Crixel - Ring
// A ring of 60 crixel pixels (like the open crixel lamp ring): two comets run in opposite directions, one on
// the warm and one on the cold LEDs; every 12 seconds the ring crossfades to calm neutral white and back.
//
// Shows: CrixelRing (positions, distances, origin and direction), computing in linear light, crixelBlend
// (crossfade without a dip in brightness), CrixelFade for the blend factor, the supply current limit.
//
// Wiring: GPIO 21 -> 100-330 ohm -> DIN, 10 kOhm DIN -> GND, common GND, ring on its own 5 V supply.
// 60 pixels x 3 LEDs x 17.36 mA = 3.1 A at full white on all LEDs: the limit below keeps it at 2.5 A.

#include <Crixel.h>

#define DATA_PIN 21
#define NUM_PIXELS 60

Crixel ring(NUM_PIXELS, DATA_PIN, CRIXEL_STAR);   // channel 0 = 6500 K, 1 = 2700 K, 2 = 4000 K
CrixelRing geo(NUM_PIXELS, 0, false);            // position 0 at pixel 0; set `true` to run the other way

float comets[NUM_PIXELS][3];   // pattern A, linear light per channel
float calm[NUM_PIXELS][3];     // pattern B
CrixelFade blend;              // 0 = comets, 65535 = calm
bool towardsCalm = false;
uint32_t nextSwitch = 0;

// one comet: head at `head` (ring position), tail behind it in the running direction `dir` (+1 / -1)
float comet(float pos, float head, int dir, float tail) {
    float behind = geo.delta(pos, head) * dir;   // > 0: pixel is behind the head
    if (behind < -1) return 0;
    if (behind < 0) return 1 + behind;           // the pixel the head is about to reach (anti-aliased)
    return expf(-behind / tail);
}

void setup() {
    Serial.begin(115200);
    ring.begin();
    ring.setMaxCurrent(2500);
    blend.start(0, 0, 0);
    nextSwitch = millis() + 12000;
}

void loop() {
    if (!ring.canShow()) return;
    uint32_t now = millis();
    float t = now / 1000.0f;

    if ((int32_t)(now - nextSwitch) >= 0) {   // every 12 s: crossfade over 3 s
        towardsCalm = !towardsCalm;
        blend.retarget(towardsCalm ? 65535 : 0, 3000);
        nextSwitch = now + 12000;
    }

    // pattern A: warm comet clockwise (one turn in 5 s), cold comet the other way (one turn in 7 s)
    float warmHead = fmodf(t / 5.0f, 1.0f) * NUM_PIXELS;
    float coldHead = NUM_PIXELS - fmodf(t / 7.0f, 1.0f) * NUM_PIXELS;
    for (uint16_t i = 0; i < NUM_PIXELS; i++) {
        float p = geo.position(i);
        comets[i][CRIXEL_WARM] = powf(comet(p, warmHead, +1, 6.0f), 2.2f);
        comets[i][CRIXEL_COLD] = powf(comet(p, coldHead, -1, 4.0f), 2.2f);
        comets[i][CRIXEL_NEUTRAL] = 0;
        // pattern B: neutral white, breathing very slowly between 25 % and 35 % (perceived)
        float level = 0.30f + 0.05f * sinf(t * 0.8f);
        calm[i][CRIXEL_COLD] = calm[i][CRIXEL_WARM] = 0;
        calm[i][CRIXEL_NEUTRAL] = powf(level, 2.2f);
    }

    float w = blend.value() / 65535.0f;
    float out[3];
    for (uint16_t i = 0; i < NUM_PIXELS; i++) {
        crixelBlend(comets[i], calm[i], out, 3, crixelSmooth(w));
        ring.setPixelLinear(i, out[0], out[1], out[2]);
    }
    ring.show();
}
