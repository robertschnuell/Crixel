#include "Crixel.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#if defined(ESP_PLATFORM)
#include "CrixelEsp32Rmt.h"
#endif

namespace {
// Output current per step of the current word, mA (datasheet V1.3, page 6)
const float STEP_MA[32] = {0.00f,  0.57f,  1.18f,  1.77f,  2.40f,  2.96f,  3.56f,  4.14f,  4.68f,  5.25f,  5.84f,
                           6.40f,  6.99f,  7.55f,  8.13f,  8.67f,  9.21f,  9.77f,  10.36f, 10.90f, 11.49f, 12.02f,
                           12.60f, 13.12f, 13.61f, 14.14f, 14.71f, 15.23f, 15.79f, 16.30f, 16.86f, 17.36f};

inline float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
inline uint16_t packWord(const uint8_t s[3]) {
    return (uint16_t)((s[0] & 0x1F) << 11 | (s[1] & 0x1F) << 6 | (s[2] & 0x1F) << 1 | 1u);
}
inline uint16_t toRaw(float v) { return (uint16_t)clampf(v + 0.5f, 0.0f, 65535.0f); }
}  // namespace

// ------------------------------------------------------------------ construction

#if defined(ESP_PLATFORM)
Crixel::Crixel(uint16_t numPixels, int pin, const CrixelLayout &layout)
    : Crixel(numPixels, *new CrixelEsp32Rmt(pin), layout) {
    _ownsOut = true;
}
#endif

Crixel::Crixel(uint16_t numPixels, CrixelOutput &output, const CrixelLayout &layout)
    : _out(&output), _ownsOut(false), _layout(layout), _n(0), _ch(layout.channels()) {
    if (_ch > 3) _ch = 3;
    for (uint8_t c = 0; c < 3; c++) _cct[c] = c < _ch ? layout.cct[c] : 0;
    for (uint8_t o = 0; o < 3; o++) _step[o] = layout.out[o] < 0 ? 0 : STEP_MAX;
    alloc(numPixels);
}

Crixel::~Crixel() {
    if (_begun) _out->waitReady();
    if (_ownsOut) delete _out;
    free(_val);
    free(_tx);
}

bool Crixel::alloc(uint16_t n) {
    if (n == _n && (_val || n == 0)) return true;
    size_t valBytes = (size_t)n * _ch * sizeof(uint16_t);
    uint16_t *v = (uint16_t *)calloc(valBytes ? valBytes : 1, 1);
    uint8_t *t = (uint8_t *)calloc(2 + 6 * (size_t)n, 1);
    if (!v || !t) {
        free(v);
        free(t);
        return false;
    }
    if (_val) memcpy(v, _val, (size_t)(n < _n ? n : _n) * _ch * sizeof(uint16_t));
    if (_tx) memcpy(t, _tx, 2 + 6 * (size_t)(n < _n ? n : _n));   // what the pixels show, see updateLength()
    free(_val);
    free(_tx);
    _val = v;
    _tx = t;
    _n = n;
    return true;
}

bool Crixel::begin() {
    if (!_val || !_tx) return false;
    if (!_out->begin()) return false;
    _begun = true;
    // Black frame right away: while the MCU booted, the data line may have floated and the first pixels
    // may have latched noise as data. (A 10 kOhm pull-down from DIN to GND also covers the boot time.)
    show();
    return true;
}

bool Crixel::updateLength(uint16_t numPixels) {
    if (_begun) {
        _out->waitReady();   // the frame buffer may still be on its way out
        if (numPixels < _n) {
            // the last frame once more with the dropped pixels black: the others keep what they show
            memset(_tx + 2 + 6 * (size_t)numPixels, 0, 6 * (size_t)(_n - numPixels));
            _out->write(_tx, frameLength());
            _out->waitReady();
        }
    }
    return alloc(numPixels);
}

// ------------------------------------------------------------------ output

uint16_t Crixel::currentWord() const {
    return packWord(_step);
}

void Crixel::show() {
    if (!_begun || !_tx) return;
    _out->waitReady();

    // linear factor per physical output: brightness x channel scale
    float f[3];
    for (uint8_t o = 0; o < 3; o++) {
        int8_t c = _layout.out[o];
        f[o] = (c < 0 || c >= _ch) ? 0.0f : (_bright / 65536.0f) * _scale[c];
    }

    // supply current of this frame
    float load = 0;
    for (uint8_t o = 0; o < 3; o++) {
        int8_t c = _layout.out[o];
        if (f[o] <= 0 || _step[o] == 0) continue;
        uint64_t sum = 0;
        for (uint16_t i = 0; i < _n; i++) sum += val(i, c);
        load += (float)((double)sum / 65535.0) * f[o] * STEP_MA[_step[o]];
    }
    float quiescent = QUIESCENT_MA * _n;
    _request = quiescent + load;
    if (_limit > 0 && quiescent + load > _limit) {
        float avail = _limit - quiescent;
        float k = avail > 0 && load > 0 ? avail / load : 0.0f;
        for (uint8_t o = 0; o < 3; o++) f[o] *= k;
        load *= k;
    }
    _estimate = quiescent + load;

    for (uint8_t o = 0; o < 3; o++) {
        _sent[o] = _step[o];
        int8_t c = _layout.out[o];
        if (!_auto || f[o] <= 0 || _step[o] == 0) continue;
        uint16_t peak = 0;
        for (uint16_t i = 0; i < _n; i++)
            if (val(i, c) > peak) peak = val(i, c);
        if (peak == 0) continue;
        float need = peak / 65535.0f * f[o] * STEP_MA[_step[o]];   // mA of the brightest pixel
        uint8_t s = 1;
        while (s < _step[o] && STEP_MA[s] < need) s++;
        f[o] *= STEP_MA[_step[o]] / STEP_MA[s];
        _sent[o] = s;
    }

    uint32_t q[3];   // Q16, above 1.0 only with a lowered current
    for (uint8_t o = 0; o < 3; o++) q[o] = (uint32_t)(f[o] * 65536.0f + 0.5f);

    uint16_t word = packWord(_sent);
    uint8_t *p = _tx;
    *p++ = word >> 8;
    *p++ = word & 0xFF;
    for (uint16_t i = 0; i < _n; i++) {
        for (uint8_t o = 0; o < 3; o++) {
            int8_t c = _layout.out[o];
            uint64_t v = (c < 0 || c >= _ch) ? 0 : ((uint64_t)val(i, c) * q[o] + 32768u) >> 16;
            if (v > 65535u) v = 65535u;
            *p++ = v >> 8;
            *p++ = v & 0xFF;
        }
    }
    _out->write(_tx, frameLength());
}

bool Crixel::canShow() { return _begun && _out->ready(); }

void Crixel::waitIdle() {
    if (_begun) _out->waitReady();
}

// ------------------------------------------------------------------ raw values

void Crixel::setRaw(uint16_t pixel, uint8_t ch, uint16_t value) {
    if (pixel < _n && ch < _ch) val(pixel, ch) = value;
}

void Crixel::setLinear(uint16_t pixel, uint8_t ch, float value) {
    if (pixel < _n && ch < _ch) val(pixel, ch) = toRaw(clampf(value, 0.0f, 1.0f) * 65535.0f);
}

void Crixel::setPixelLinear(uint16_t pixel, float c0, float c1, float c2) {
    setLinear(pixel, 0, c0);
    setLinear(pixel, 1, c1);
    setLinear(pixel, 2, c2);
}

float Crixel::getLinear(uint16_t pixel, uint8_t ch) const { return getRaw(pixel, ch) / 65535.0f; }

void Crixel::setPixelRaw(uint16_t pixel, uint16_t c0, uint16_t c1, uint16_t c2) {
    setRaw(pixel, 0, c0);
    setRaw(pixel, 1, c1);
    setRaw(pixel, 2, c2);
}

uint16_t Crixel::getRaw(uint16_t pixel, uint8_t ch) const { return (pixel < _n && ch < _ch) ? val(pixel, ch) : 0; }

void Crixel::fillRaw(uint8_t ch, uint16_t value, uint16_t first, uint16_t count) {
    if (ch >= _ch || first >= _n) return;
    uint32_t end = count == 0 ? _n : (uint32_t)first + count;
    if (end > _n) end = _n;
    for (uint32_t i = first; i < end; i++) val(i, ch) = value;
}

void Crixel::clear() {
    if (_val) memset(_val, 0, (size_t)_n * _ch * sizeof(uint16_t));
}

// ------------------------------------------------------------------ percent / gamma

void Crixel::setGamma(float gamma) { _gamma = gamma > 0.1f ? gamma : 0.1f; }

uint16_t Crixel::percentToRaw(float percent) const {
    if (!(percent > 0)) return 0;   // also catches NaN
    if (percent >= 100) return RAW_MAX;
    uint16_t r = toRaw(powf(percent / 100.0f, _gamma) * 65535.0f);
    return r ? r : 1;   // anything above 0 % stays on: the lowest 16-bit steps are the point of this chip
}

float Crixel::rawToPercent(uint16_t raw) const {
    if (raw == 0) return 0;
    return powf(raw / 65535.0f, 1.0f / _gamma) * 100.0f;
}

void Crixel::setPercent(uint16_t pixel, uint8_t ch, float percent) { setRaw(pixel, ch, percentToRaw(percent)); }

void Crixel::setPixelPercent(uint16_t pixel, float c0, float c1, float c2) {
    setPixelRaw(pixel, percentToRaw(c0), percentToRaw(c1), percentToRaw(c2));
}

float Crixel::getPercent(uint16_t pixel, uint8_t ch) const { return rawToPercent(getRaw(pixel, ch)); }

void Crixel::fillPercent(uint8_t ch, float percent, uint16_t first, uint16_t count) {
    fillRaw(ch, percentToRaw(percent), first, count);
}

void Crixel::setBrightness(float percent) {
    uint16_t r = percentToRaw(percent);
    _bright = r == RAW_MAX ? 65536u : r;
}

void Crixel::setBrightnessRaw(uint16_t scale) { _bright = scale == RAW_MAX ? 65536u : scale; }

uint16_t Crixel::brightnessRaw() const { return _bright >= 65536u ? RAW_MAX : (uint16_t)_bright; }

void Crixel::setChannelScale(uint8_t ch, float factor) {
    if (ch < _ch) _scale[ch] = clampf(factor, 0.0f, 1.0f);
}

// ------------------------------------------------------------------ white mixing

void Crixel::setChannelCCT(uint8_t ch, uint16_t kelvin) {
    if (ch < _ch) _cct[ch] = kelvin;
}

uint16_t Crixel::minCCT() const {
    uint16_t m = 0;
    for (uint8_t c = 0; c < _ch; c++)
        if (_cct[c] && (!m || _cct[c] < m)) m = _cct[c];
    return m;
}

uint16_t Crixel::maxCCT() const {
    uint16_t m = 0;
    for (uint8_t c = 0; c < _ch; c++)
        if (_cct[c] > m) m = _cct[c];
    return m;
}

void Crixel::setWhite(uint16_t pixel, float kelvin, float percent) { white(pixel, kelvin, percentToRaw(percent)); }

void Crixel::setWhiteLinear(uint16_t pixel, float kelvin, float linear) {
    white(pixel, kelvin, clampf(linear, 0.0f, 1.0f) * 65535.0f);
}

void Crixel::setWhiteSweep(uint16_t pixel, float position, float percent, float overlap) {
    if (pixel >= _n) return;
    float level = percentToRaw(percent);
    // channels with a colour temperature, warmest first
    uint8_t order[3], n = 0;
    for (uint8_t c = 0; c < _ch; c++) {
        if (!_cct[c]) continue;
        uint8_t j = n++;
        for (; j > 0 && _cct[order[j - 1]] > _cct[c]; j--) order[j] = order[j - 1];
        order[j] = c;
    }
    float share[3] = {1, 0, 0};
    if (n == 0) {   // no colour temperatures known: plain brightness, like setWhite()
        for (uint8_t c = 0; c < _ch; c++) val(pixel, c) = toRaw(level);
        return;
    } else if (n == 2) {
        share[1] = crixelSmoother(position);
        share[0] = 1 - share[1];
    } else if (n == 3) {
        crixelSweep(position, overlap, share[0], share[1], share[2]);
    }
    for (uint8_t c = 0; c < _ch; c++) val(pixel, c) = 0;
    for (uint8_t i = 0; i < n; i++) val(pixel, order[i]) = toRaw(level * share[i]);
}

void Crixel::white(uint16_t pixel, float kelvin, float level) {
    if (pixel >= _n) return;

    bool any = false;
    for (uint8_t c = 0; c < _ch; c++) any |= _cct[c] != 0;
    if (!any) {   // e.g. CRIXEL_1CH: plain brightness
        for (uint8_t c = 0; c < _ch; c++) val(pixel, c) = toRaw(level);
        return;
    }

    // interpolate in mired (1e6 / K), which is close to perceptually even
    float target = 1e6f / (kelvin > 1.0f ? kelvin : 1.0f);
    int8_t cool = -1, warm = -1;   // nearest channel on the cool / warm side of the target
    for (uint8_t c = 0; c < _ch; c++) {
        if (!_cct[c]) continue;
        float m = 1e6f / _cct[c];
        if (m <= target && (cool < 0 || m > 1e6f / _cct[cool])) cool = c;
        if (m >= target && (warm < 0 || m < 1e6f / _cct[warm])) warm = c;
    }
    for (uint8_t c = 0; c < _ch; c++) val(pixel, c) = 0;

    if (cool < 0) {   // warmer than every channel
        val(pixel, warm) = toRaw(level);
    } else if (warm < 0) {   // cooler than every channel
        val(pixel, cool) = toRaw(level);
    } else {
        float mc = 1e6f / _cct[cool], mw = 1e6f / _cct[warm];
        float t = mw > mc ? (target - mc) / (mw - mc) : 0.0f;
        if (cool == warm) {
            val(pixel, cool) = toRaw(level);
        } else {
            val(pixel, cool) = toRaw(level * (1.0f - t));
            val(pixel, warm) = toRaw(level * t);
        }
    }
}

void Crixel::fillWhite(float kelvin, float percent, uint16_t first, uint16_t count) {
    if (first >= _n) return;
    uint32_t end = count == 0 ? _n : (uint32_t)first + count;
    if (end > _n) end = _n;
    if (end <= first) return;
    setWhite(first, kelvin, percent);
    for (uint32_t i = first + 1; i < end; i++)
        for (uint8_t c = 0; c < _ch; c++) val(i, c) = val(first, c);
}

// ------------------------------------------------------------------ hardware current

float Crixel::stepCurrent(uint8_t step) { return STEP_MA[step > STEP_MAX ? STEP_MAX : step]; }

float Crixel::setCurrent(uint8_t ch, float mA) {
    uint8_t outs = _layout.outputsOf(ch);
    if (ch >= _ch || outs == 0) return 0;
    float per = mA / outs;
    uint8_t step = 0;
    for (uint8_t s = 0; s <= STEP_MAX; s++)
        if (STEP_MA[s] <= per + 0.001f) step = s;
    setCurrentStep(ch, step);
    return channelCurrent(ch);
}

float Crixel::setCurrent(float mA) {
    for (uint8_t c = 0; c < _ch; c++) setCurrent(c, mA);
    return channelCurrent(0);
}

void Crixel::setCurrentStep(uint8_t step) {
    if (step > STEP_MAX) step = STEP_MAX;
    for (uint8_t o = 0; o < 3; o++)
        if (_layout.out[o] >= 0) _step[o] = step;
}

void Crixel::setCurrentStep(uint8_t ch, uint8_t step) {
    if (step > STEP_MAX) step = STEP_MAX;
    for (uint8_t o = 0; o < 3; o++)
        if (_layout.out[o] == (int8_t)ch) _step[o] = step;
}

uint8_t Crixel::currentStep(uint8_t ch) const {
    for (uint8_t o = 0; o < 3; o++)
        if (_layout.out[o] == (int8_t)ch) return _step[o];
    return 0;
}

uint8_t Crixel::activeCurrentStep(uint8_t ch) const {
    for (uint8_t o = 0; o < 3; o++)
        if (_layout.out[o] == (int8_t)ch) return _sent[o];
    return 0;
}

float Crixel::channelCurrent(uint8_t ch) const {
    float sum = 0;
    for (uint8_t o = 0; o < 3; o++)
        if (_layout.out[o] == (int8_t)ch) sum += STEP_MA[_step[o]];
    return sum;
}

void Crixel::setMaxCurrent(float mA) { _limit = mA > 0 ? mA : 0; }
