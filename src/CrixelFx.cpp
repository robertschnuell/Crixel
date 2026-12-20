#include "CrixelFx.h"

#include <math.h>

namespace {
inline float clamp01(float x) { return x < 0 ? 0 : (x > 1 ? 1 : x); }
inline uint16_t toRaw(float v) { return v <= 0 ? 0 : (v >= 65535.0f ? 65535 : (uint16_t)(v + 0.5f)); }
constexpr float TWO_PI_F = 6.28318531f;
}  // namespace

float crixelSmooth(float t) {
    t = clamp01(t);
    return t * t * (3 - 2 * t);
}

uint16_t crixelInterpolate(uint16_t from, uint16_t to, float t, CrixelCurve curve, float gamma) {
    t = clamp01(t);
    if (curve == CRIXEL_EASE) t = crixelSmooth(t);
    if (curve == CRIXEL_LINEAR) return toRaw(from + ((float)to - from) * t);
    if (gamma < 0.1f) gamma = 0.1f;
    float a = powf(from / 65535.0f, 1.0f / gamma), b = powf(to / 65535.0f, 1.0f / gamma);
    return toRaw(powf(a + (b - a) * t, gamma) * 65535.0f);
}

// ---------------------------------------------------------------- CrixelFade

void CrixelFade::startAt(uint32_t nowMs, uint16_t from, uint16_t to, uint32_t durationMs, CrixelCurve curve,
                         float gamma) {
    _from = from;
    _to = to;
    _start = nowMs;
    _dur = durationMs;
    _curve = curve;
    _gamma = gamma;
}

void CrixelFade::retargetAt(uint32_t nowMs, uint16_t to, uint32_t durationMs) {
    uint16_t v = valueAt(nowMs);
    startAt(nowMs, v, to, durationMs, _curve, _gamma);
}

float CrixelFade::progressAt(uint32_t nowMs) const {
    if (_dur == 0) return 1;
    uint32_t el = nowMs - _start;   // unsigned: correct across the millis() wrap
    return el >= _dur ? 1.0f : (float)el / _dur;
}

uint16_t CrixelFade::valueAt(uint32_t nowMs) const {
    return crixelInterpolate(_from, _to, progressAt(nowMs), _curve, _gamma);
}

bool CrixelFade::runningAt(uint32_t nowMs) const { return progressAt(nowMs) < 1.0f; }

// ---------------------------------------------------------------- CrixelGlide

float CrixelGlide::updateAt(uint32_t nowMs) {
    if (!_started) {
        _started = true;
        _last = nowMs;
        return _v;
    }
    float dt = (float)(uint32_t)(nowMs - _last);   // cast first: unsigned difference, wrap safe
    _last = nowMs;
    if (_tau <= 0) {
        _v = _target;
    } else {
        float k = 1.0f - expf(-dt / _tau);
        _v += (_target - _v) * k;
    }
    return _v;
}

bool CrixelGlide::settled(float epsilon) const { return fabsf(_target - _v) <= epsilon; }

// ---------------------------------------------------------------- crossfade

void crixelBlend(const float *a, const float *b, float *out, uint8_t channels, float w, float gamma) {
    w = clamp01(w);
    if (gamma < 0.1f) gamma = 0.1f;
    float ta = 0, tb = 0;
    for (uint8_t c = 0; c < channels; c++) {
        ta += a[c] > 0 ? a[c] : 0;
        tb += b[c] > 0 ? b[c] : 0;
    }
    // brightness: perceptual interpolation of the channel sums
    float inv = 1.0f / gamma;
    float tm = (1 - w) * (ta > 0 ? powf(ta, inv) : 0) + w * (tb > 0 ? powf(tb, inv) : 0);
    tm = tm > 0 ? powf(tm, gamma) : 0;
    for (uint8_t c = 0; c < channels; c++) {
        if (tm <= 0) {
            out[c] = 0;
            continue;
        }
        // colour: channel ratios interpolated linearly; an unlit side takes the colour of the other one
        float ca = ta > 0 ? a[c] / ta : (tb > 0 ? b[c] / tb : 0);
        float cb = tb > 0 ? b[c] / tb : ca;
        out[c] = ((1 - w) * ca + w * cb) * tm;
    }
}

// ---------------------------------------------------------------- CrixelRing

float CrixelRing::position(uint16_t pixel) const {
    if (!_n) return 0;
    int32_t p = _rev ? (int32_t)_first - pixel : (int32_t)pixel - _first;
    p %= _n;
    if (p < 0) p += _n;
    return (float)p;
}

float CrixelRing::pixelAt(float position) const {
    if (!_n) return 0;
    float p = _rev ? _first - position : _first + position;
    p -= _n * floorf(p / _n);
    return p;
}

float CrixelRing::delta(float a, float b) const {
    if (!_n) return 0;
    float d = b - a;
    d -= _n * floorf(d / _n + 0.5f);
    return d;
}

float CrixelRing::distance(float a, float b) const { return fabsf(delta(a, b)); }

void CrixelRing::xy(uint16_t pixel, float &x, float &y) const {
    float r = _n / TWO_PI_F;
    float ang = _n ? TWO_PI_F * position(pixel) / _n : 0;
    x = r * sinf(ang);
    y = -r * cosf(ang);
}
