// Crixel - Arduino library for WS2913 based crixel pixels and other WS2913 chains.
//
// What the WS2913 offers over WS2812 / SK6812, and what this library exposes:
//   - 16 bit linear PWM per channel (65536 steps): setRaw(), or setPercent() with gamma
//   - a 5-bit hardware current word per channel for the whole chain (0.57 .. 17.36 mA): setCurrent()
//   - free choice of LEDs: 1, 2 or 3 logical channels per pixel, outputs can be tied together for
//     more current (crixel-filament / crixel-driver: all three outputs = about 52 mA): CrixelLayout
//   - white mixing by colour temperature over the channels: setWhite(i, kelvin, percent)
//   - supply current estimate and limiter: setMaxCurrent()
//
// Protocol (WS2913 datasheet V1.3, SET pin tied to VDD = 16-bit mode):
//   frame = 16-bit current word IR4..0 IG4..0 IB4..0 + check bit 1, then 48 bit per pixel
//   (OUTR, OUTG, OUTB, 16 bit each, MSB first), then >= 280 us low.
//
// The core is platform independent; the output stage is a CrixelOutput. On ESP32 (Arduino core 3.x)
// the constructor with a pin number uses the RMT peripheral (CrixelEsp32Rmt).
#pragma once

#include <stddef.h>
#include <stdint.h>

#include "CrixelOutput.h"
#include "CrixelEsp32Rmt.h"
#include "CrixelFx.h"

#define CRIXEL_VERSION "0.4.0"

// Logical channel names of the crixel star / stack boards (layout CRIXEL_3CH):
// channel 0 = OUTR = 6500 K, channel 1 = OUTG = 2700 K, channel 2 = OUTB = 4000 K.
enum : uint8_t { CRIXEL_COLD = 0, CRIXEL_WARM = 1, CRIXEL_NEUTRAL = 2 };

// How the three WS2913 outputs are used.
//   out[o]  logical channel driven by output o (0 = OUTR, 1 = OUTG, 2 = OUTB), -1 = output unused.
//           Several outputs on the same logical channel are switched together (tied outputs).
//   cct[c]  colour temperature of logical channel c in kelvin, 0 = unknown (used by setWhite()).
// Logical channels must be numbered from 0 without gaps.
struct CrixelLayout {
    int8_t out[3];
    uint16_t cct[3];

    constexpr uint8_t channels() const {
        return (uint8_t)(1 + (out[0] > out[1] ? (out[0] > out[2] ? out[0] : out[2]) : (out[1] > out[2] ? out[1] : out[2])));
    }
    constexpr uint8_t outputsOf(uint8_t ch) const {
        return (uint8_t)((out[0] == (int8_t)ch) + (out[1] == (int8_t)ch) + (out[2] == (int8_t)ch));
    }
};

// Three separate channels: crixel-star, crixel-stack, crixel matrix and sticks.
constexpr CrixelLayout CRIXEL_3CH = {{0, 1, 2}, {6500, 2700, 4000}};
// Two channels on OUTR and OUTG, OUTB unused (for example a warm / cold pair).
constexpr CrixelLayout CRIXEL_2CH = {{0, 1, -1}, {6500, 2700, 0}};
// One channel, all three outputs tied: crixel-filament, crixel-driver (about 52 mA).
constexpr CrixelLayout CRIXEL_1CH = {{0, 0, 0}, {0, 0, 0}};

constexpr CrixelLayout CRIXEL_STAR = CRIXEL_3CH;
constexpr CrixelLayout CRIXEL_STACK = CRIXEL_3CH;
constexpr CrixelLayout CRIXEL_FILAMENT = CRIXEL_1CH;
constexpr CrixelLayout CRIXEL_DRIVER = CRIXEL_1CH;

class Crixel {
public:
    static constexpr uint16_t RAW_MAX = 65535;
    static constexpr uint8_t STEP_MAX = 31;   // current word step, 31 = 17.36 mA per output
    static constexpr float QUIESCENT_MA = 0.8f;  // per WS2913, datasheet Io

#if defined(ESP_PLATFORM)
    // ESP32: output on GPIO `pin` via RMT.
    Crixel(uint16_t numPixels, int pin, const CrixelLayout &layout = CRIXEL_3CH);
#endif
    // Any platform: bring your own output stage.
    Crixel(uint16_t numPixels, CrixelOutput &output, const CrixelLayout &layout = CRIXEL_3CH);
    ~Crixel();

    Crixel(const Crixel &) = delete;
    Crixel &operator=(const Crixel &) = delete;

    bool begin();      // sets up the output and sends a black frame; false if memory or the output failed
    void show();       // sends the frame; returns while the data is still going out (non-blocking)
    bool canShow();    // previous frame sent and reset time over
    // Blocks until the previous frame is out and the reset time is over. On ESP32 call it before writing
    // to flash (Preferences / NVS, OTA, SPIFFS): flash access stalls the RMT refill interrupt, and a frame
    // that is still on its way out would arrive corrupted.
    void waitIdle();

    uint16_t numPixels() const { return _n; }
    uint8_t numChannels() const { return _ch; }
    const CrixelLayout &layout() const { return _layout; }
    // Keeps the values of the remaining pixels. When the chain gets shorter, the pixels that drop out are
    // switched off first (they would otherwise keep their last light, because no more data reaches them).
    bool updateLength(uint16_t numPixels);

    // ---- raw 16 bit, linear (0 .. 65535)
    void setRaw(uint16_t pixel, uint8_t ch, uint16_t value);
    void setPixelRaw(uint16_t pixel, uint16_t c0, uint16_t c1 = 0, uint16_t c2 = 0);
    uint16_t getRaw(uint16_t pixel, uint8_t ch) const;
    void fillRaw(uint8_t ch, uint16_t value, uint16_t first = 0, uint16_t count = 0);

    // ---- linear light 0.0 .. 1.0 (float), rounded to 16 bit: for effects computed in floating point
    void setLinear(uint16_t pixel, uint8_t ch, float value);
    void setPixelLinear(uint16_t pixel, float c0, float c1 = 0, float c2 = 0);
    float getLinear(uint16_t pixel, uint8_t ch) const;

    // ---- percent (0 .. 100), perceptual: goes through the gamma curve (setGamma, default 2.2)
    void setPercent(uint16_t pixel, uint8_t ch, float percent);
    void setPixelPercent(uint16_t pixel, float c0, float c1 = 0, float c2 = 0);
    float getPercent(uint16_t pixel, uint8_t ch) const;
    void fillPercent(uint8_t ch, float percent, uint16_t first = 0, uint16_t count = 0);

    // ---- white by colour temperature: mixes the two channels whose CCT brackets `kelvin`,
    //      at constant total output. Layouts without CCT information set all channels.
    void setWhite(uint16_t pixel, float kelvin, float percent);
    void setWhiteLinear(uint16_t pixel, float kelvin, float linear);   // linear light 0..1, kelvin as float
    void fillWhite(float kelvin, float percent, uint16_t first = 0, uint16_t count = 0);
    // Soft sweep over all LEDs from the warmest (position 0) to the coldest (1) at constant total output. setWhite()
    // mixes two LEDs at a time, which shows as a kink at the middle LED in a slow sweep; here all of them overlap.
    // An effect, not a calibrated colour temperature. overlap 0..1, see crixelSweep().
    void setWhiteSweep(uint16_t pixel, float position, float percent, float overlap = 0.8f);
    void setChannelCCT(uint8_t ch, uint16_t kelvin);
    uint16_t channelCCT(uint8_t ch) const { return ch < _ch ? _cct[ch] : 0; }
    uint16_t minCCT() const;   // 0 if no channel has a CCT
    uint16_t maxCCT() const;

    void clear();   // all values 0 (call show() to send)

    // ---- conversion and global scaling (applied in show(), stored values stay untouched)
    void setGamma(float gamma);   // 1.0 = percent is linear
    float gamma() const { return _gamma; }
    uint16_t percentToRaw(float percent) const;
    float rawToPercent(uint16_t raw) const;

    void setBrightness(float percent);        // perceptual, 100 = full
    void setBrightnessRaw(uint16_t scale);    // linear, 65535 = full
    uint16_t brightnessRaw() const;
    void setChannelScale(uint8_t ch, float factor);   // 0..1, e.g. to match the flux of different LEDs
    float channelScale(uint8_t ch) const { return ch < _ch ? _scale[ch] : 0; }

    // ---- hardware current (WS2913 current word, same for every pixel in the chain)
    // mA = current of one logical channel at 100 %, summed over its tied outputs. Picks the
    // highest step that does not exceed it and returns the resulting current.
    float setCurrent(float mA);
    float setCurrent(uint8_t ch, float mA);
    void setCurrentStep(uint8_t step);               // 0..31 for every used output
    void setCurrentStep(uint8_t ch, uint8_t step);   // 0..31 for every output of channel ch
    uint8_t currentStep(uint8_t ch) const;
    float channelCurrent(uint8_t ch) const;          // mA at 100 % for logical channel ch
    static float stepCurrent(uint8_t step);          // mA per output for a step (datasheet table)
    uint16_t currentWord() const;                    // the 16-bit word for the steps set above
    // Experimental: show() lowers the current of every output to the smallest step that still reaches its
    // brightest pixel and raises the PWM values to match, so dim light runs at a higher PWM duty cycle.
    // The steps set above stay the upper limit. The steps have a tolerance, so a slow fade can show small jumps
    // when the step changes.
    void setAutoCurrent(bool on) { _auto = on; }
    bool autoCurrent() const { return _auto; }
    uint8_t activeCurrentStep(uint8_t ch) const;     // step sent with the last show()

    // ---- supply current
    void setMaxCurrent(float mA);         // limit for the whole chain incl. quiescent current, 0 = off
    float maxCurrent() const { return _limit; }
    float estimatedCurrent() const { return _estimate; }   // mA of the last show()
    float requestedCurrent() const { return _request; }    // mA the last frame would have needed without the limit

    // Frame as it was last built by show() (current word + 6 bytes per pixel). For tests / debugging.
    const uint8_t *frame() const { return _tx; }
    size_t frameLength() const { return 2 + 6 * (size_t)_n; }

private:
    bool alloc(uint16_t n);
    void white(uint16_t pixel, float kelvin, float level);   // level in raw units (0..65535)
    uint16_t &val(uint16_t pixel, uint8_t ch) { return _val[(size_t)pixel * _ch + ch]; }
    uint16_t val(uint16_t pixel, uint8_t ch) const { return _val[(size_t)pixel * _ch + ch]; }

    CrixelOutput *_out;
    bool _ownsOut;
    CrixelLayout _layout;
    uint16_t _n;
    uint8_t _ch;
    uint16_t *_val = nullptr;
    uint8_t *_tx = nullptr;
    float _gamma = 2.2f;
    uint32_t _bright = 65536;   // Q16
    float _scale[3] = {1, 1, 1};
    uint16_t _cct[3];
    uint8_t _step[3] = {STEP_MAX, STEP_MAX, STEP_MAX};   // per physical output
    uint8_t _sent[3] = {0, 0, 0};                        // steps of the last frame
    bool _auto = false;
    float _limit = 0;
    float _estimate = 0;
    float _request = 0;
    bool _begun = false;
};
