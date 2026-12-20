// Crixel helpers for smooth light: fades, glides, crossfades and ring geometry.
//
// Platform independent (no Arduino dependency in the logic, so it can be unit tested on a PC). Times are
// passed in milliseconds; on Arduino the overloads without a time argument use millis().
//
// The point of 16 bit per channel is that slow and deep fades have no visible steps. That only works if the
// fade is computed in fine steps and in the right space: perceived brightness is roughly linear in
// (linear light)^(1/gamma), so these helpers interpolate there unless told otherwise.
#pragma once

#include <stddef.h>
#include <stdint.h>

#if defined(ARDUINO)
#include <Arduino.h>
#endif

// ---------------------------------------------------------------- curves

enum CrixelCurve : uint8_t {
    CRIXEL_LINEAR,       // linear in raw values (linear light): fast at the dark end to the eye
    CRIXEL_PERCEPTUAL,   // linear in perceived brightness (through gamma): even to the eye
    CRIXEL_EASE,         // perceptual, with a soft start and end (smoothstep in time)
};

// Value between `from` and `to` (raw 0..65535) at progress t (0..1) along a curve.
uint16_t crixelInterpolate(uint16_t from, uint16_t to, float t, CrixelCurve curve = CRIXEL_PERCEPTUAL,
                           float gamma = 2.2f);

// ---------------------------------------------------------------- CrixelFade
// A time based fade of one 16-bit value. Does not touch the strip: read value() and set it yourself.
//
//   CrixelFade f;
//   f.start(0, 65535, 3000);                  // 3 s, perceptual
//   strip.fillRaw(CRIXEL_WARM, f.value()); strip.show();
class CrixelFade {
public:
    void startAt(uint32_t nowMs, uint16_t from, uint16_t to, uint32_t durationMs,
                 CrixelCurve curve = CRIXEL_PERCEPTUAL, float gamma = 2.2f);
    // continue from the value at nowMs to a new target (no jump when a fade is interrupted)
    void retargetAt(uint32_t nowMs, uint16_t to, uint32_t durationMs);
    uint16_t valueAt(uint32_t nowMs) const;
    bool runningAt(uint32_t nowMs) const;
    float progressAt(uint32_t nowMs) const;   // 0..1

    uint16_t from() const { return _from; }
    uint16_t target() const { return _to; }

#if defined(ARDUINO)
    void start(uint16_t from, uint16_t to, uint32_t durationMs, CrixelCurve curve = CRIXEL_PERCEPTUAL,
               float gamma = 2.2f) {
        startAt(millis(), from, to, durationMs, curve, gamma);
    }
    void retarget(uint16_t to, uint32_t durationMs) { retargetAt(millis(), to, durationMs); }
    uint16_t value() const { return valueAt(millis()); }
    bool running() const { return runningAt(millis()); }
#endif

private:
    uint16_t _from = 0, _to = 0;
    uint32_t _start = 0, _dur = 0;
    CrixelCurve _curve = CRIXEL_PERCEPTUAL;
    float _gamma = 2.2f;
};

// ---------------------------------------------------------------- CrixelGlide
// Exponential smoothing towards a target: values that arrive in jumps (slider, network, sensor) become a
// smooth movement. tauMs = time constant (after tauMs 63 % of the way, after 3 x tauMs 95 %).
// Works on any float; for brightness glide in percent / perceptual units, not in raw linear values.
class CrixelGlide {
public:
    explicit CrixelGlide(float tauMs = 150.0f, float value = 0.0f) : _tau(tauMs), _v(value), _target(value) {}
    void setTau(float tauMs) { _tau = tauMs; }
    void set(float target) { _target = target; }
    void jump(float value) { _v = _target = value; }   // no glide
    float updateAt(uint32_t nowMs);                    // call once per frame, returns the new value
    float value() const { return _v; }
    float target() const { return _target; }
    bool settled(float epsilon = 0.001f) const;

#if defined(ARDUINO)
    float update() { return updateAt(millis()); }
#endif

private:
    float _tau, _v, _target;
    uint32_t _last = 0;
    bool _started = false;
};

// ---------------------------------------------------------------- crossfade
// Blends pixel a into pixel b at w (0 = a, 1 = b). a, b, out: linear light per channel (0..1, any number of
// channels, e.g. from getLinear()). The brightness (sum of the channels) is interpolated perceptually and the
// channel ratio (colour temperature) separately, so a crossfade between two whites neither dips in the
// middle nor jumps in colour; an unlit side takes the colour of the other one.
void crixelBlend(const float *a, const float *b, float *out, uint8_t channels, float w, float gamma = 2.2f);

// smoothstep: 0..1 -> 0..1 with zero slope at both ends
float crixelSmooth(float t);

// ---------------------------------------------------------------- ring geometry
// A ring (or any closed loop) of n pixels. `first` = pixel at position 0 (e.g. 12 o'clock), `reverse` = the
// positions run against the chain order (handy when a lens or the mounting mirrors the ring).
class CrixelRing {
public:
    CrixelRing(uint16_t numPixels, uint16_t first = 0, bool reverse = false)
        : _n(numPixels), _first(first), _rev(reverse) {}
    void setOrigin(uint16_t first, bool reverse) { _first = first; _rev = reverse; }

    uint16_t size() const { return _n; }
    // position 0..n of pixel i along the ring, counted from `first` in the running direction
    float position(uint16_t pixel) const;
    // pixel index (float, 0..n) at a position along the ring
    float pixelAt(float position) const;
    // position of a fraction of a full turn (0..1)
    float turn(float fraction) const { return fraction * _n; }
    // shortest distance between two positions on the ring, 0..n/2
    float distance(float a, float b) const;
    // signed distance from a to b, -n/2..n/2 (positive = in the running direction)
    float delta(float a, float b) const;
    // pixel position on a circle with pixel spacing 1 (radius n / 2 pi), position 0 at the top, clockwise
    void xy(uint16_t pixel, float &x, float &y) const;

private:
    uint16_t _n, _first;
    bool _rev;
};
