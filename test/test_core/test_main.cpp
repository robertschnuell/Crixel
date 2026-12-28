// Native unit tests for the platform-independent Crixel core.
// Run: pio test -e native
#include <Crixel.h>
#include <math.h>
#include <unity.h>

#include <vector>

struct MockOutput : CrixelOutput {
    std::vector<uint8_t> frame;
    int writes = 0, waits = 0;
    bool begin() override { return true; }
    bool write(const uint8_t *d, size_t n) override {
        frame.assign(d, d + n);
        writes++;
        return true;
    }
    void waitReady() override { waits++; }
    bool ready() override { return true; }

    // word 0 = current word, then pixel p output o
    uint16_t word(size_t idx) const { return (uint16_t)(frame[2 * idx] << 8 | frame[2 * idx + 1]); }
    uint16_t out(uint16_t p, uint8_t o) const { return word(1 + 3 * p + o); }
};

static uint16_t gainWord(uint8_t r, uint8_t g, uint8_t b) { return (uint16_t)(r << 11 | g << 6 | b << 1 | 1); }

void setUp() {}
void tearDown() {}

// ---------------------------------------------------------------- frame format

void test_default_frame() {
    MockOutput o;
    Crixel s(2, o, CRIXEL_3CH);
    TEST_ASSERT_TRUE(s.begin());
    TEST_ASSERT_EQUAL(1, o.writes);   // begin() sends a black frame right away
    s.show();
    TEST_ASSERT_EQUAL(2, o.writes);
    TEST_ASSERT_EQUAL(2 + 6 * 2, o.frame.size());
    TEST_ASSERT_EQUAL_HEX16(0xFFFF, o.word(0));   // 31/31/31 + check bit
    for (size_t i = 2; i < o.frame.size(); i++) TEST_ASSERT_EQUAL_HEX8(0, o.frame[i]);
}

void test_show_before_begin_sends_nothing() {
    MockOutput o;
    Crixel s(2, o);
    s.show();
    TEST_ASSERT_EQUAL(0, o.writes);
}

void test_raw_byte_order() {
    MockOutput o;
    Crixel s(2, o, CRIXEL_3CH);
    s.begin();
    s.setPixelRaw(1, 0x1234, 0x5678, 0x9ABC);
    s.show();
    // pixel 1 starts at byte 2 + 6
    TEST_ASSERT_EQUAL_HEX8(0x12, o.frame[8]);
    TEST_ASSERT_EQUAL_HEX8(0x34, o.frame[9]);
    TEST_ASSERT_EQUAL_HEX16(0x5678, o.out(1, 1));
    TEST_ASSERT_EQUAL_HEX16(0x9ABC, o.out(1, 2));
    TEST_ASSERT_EQUAL_HEX16(0, o.out(0, 0));
    TEST_ASSERT_EQUAL_HEX16(0x5678, s.getRaw(1, CRIXEL_WARM));
}

void test_out_of_range_is_ignored() {
    MockOutput o;
    Crixel s(2, o, CRIXEL_2CH);
    s.begin();
    s.setRaw(2, 0, 100);   // pixel out of range
    s.setRaw(0, 2, 100);   // channel out of range for 2CH
    TEST_ASSERT_EQUAL(0, s.getRaw(2, 0));
    TEST_ASSERT_EQUAL(0, s.getRaw(0, 2));
    s.show();
    for (size_t i = 2; i < o.frame.size(); i++) TEST_ASSERT_EQUAL_HEX8(0, o.frame[i]);
}

// ---------------------------------------------------------------- layouts

void test_layout_channel_counts() {
    TEST_ASSERT_EQUAL(3, CRIXEL_3CH.channels());
    TEST_ASSERT_EQUAL(2, CRIXEL_2CH.channels());
    TEST_ASSERT_EQUAL(1, CRIXEL_1CH.channels());
    TEST_ASSERT_EQUAL(3, CRIXEL_1CH.outputsOf(0));
    constexpr CrixelLayout custom = {{0, 0, 1}, {2700, 6500, 0}};
    TEST_ASSERT_EQUAL(2, custom.channels());
    TEST_ASSERT_EQUAL(2, custom.outputsOf(0));
    TEST_ASSERT_EQUAL(1, custom.outputsOf(1));
}

void test_1ch_drives_all_outputs() {
    MockOutput o;
    Crixel s(3, o, CRIXEL_FILAMENT);
    s.begin();
    TEST_ASSERT_EQUAL(1, s.numChannels());
    s.setRaw(1, 0, 40000);
    s.show();
    for (uint8_t out = 0; out < 3; out++) {
        TEST_ASSERT_EQUAL(40000, o.out(1, out));
        TEST_ASSERT_EQUAL(0, o.out(0, out));
    }
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 3 * 17.36f, s.channelCurrent(0));
}

void test_1ch_set_current_total() {
    MockOutput o;
    Crixel s(1, o, CRIXEL_1CH);
    s.begin();
    float got = s.setCurrent(50);   // 16.67 mA per output -> step 29 = 16.30 mA
    TEST_ASSERT_EQUAL(29, s.currentStep(0));
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 3 * 16.30f, got);
    s.show();
    TEST_ASSERT_EQUAL_HEX16(gainWord(29, 29, 29), o.word(0));
}

void test_2ch_unused_output_is_off() {
    MockOutput o;
    Crixel s(1, o, CRIXEL_2CH);
    s.begin();
    s.setPixelRaw(0, 1000, 2000, 3000);   // third value has no channel
    s.show();
    TEST_ASSERT_EQUAL(1000, o.out(0, 0));
    TEST_ASSERT_EQUAL(2000, o.out(0, 1));
    TEST_ASSERT_EQUAL(0, o.out(0, 2));
    TEST_ASSERT_EQUAL_HEX16(gainWord(31, 31, 0), o.word(0));
    s.setCurrentStep(10);   // must not switch the unused output on
    TEST_ASSERT_EQUAL_HEX16(gainWord(10, 10, 0), s.currentWord());
}

void test_custom_tied_layout() {
    MockOutput o;
    constexpr CrixelLayout custom = {{0, 0, 1}, {2700, 6500, 0}};
    Crixel s(1, o, custom);
    s.begin();
    float got = s.setCurrent(0, 20);   // 10 mA per output -> step 17 = 9.77 mA
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 2 * 9.77f, got);
    s.setCurrentStep(1, 5);
    TEST_ASSERT_EQUAL_HEX16(gainWord(17, 17, 5), s.currentWord());
    s.setPixelRaw(0, 111, 222);
    s.show();
    TEST_ASSERT_EQUAL(111, o.out(0, 0));
    TEST_ASSERT_EQUAL(111, o.out(0, 1));
    TEST_ASSERT_EQUAL(222, o.out(0, 2));
}

// ---------------------------------------------------------------- current word

void test_current_steps() {
    MockOutput o;
    Crixel s(1, o, CRIXEL_3CH);
    TEST_ASSERT_EQUAL_FLOAT(0.0f, Crixel::stepCurrent(0));
    TEST_ASSERT_EQUAL_FLOAT(17.36f, Crixel::stepCurrent(31));
    TEST_ASSERT_EQUAL_FLOAT(17.36f, Crixel::stepCurrent(200));
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 17.36f, s.setCurrent(17.36f));   // exact table value
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 17.36f, s.setCurrent(100.0f));   // clamps to max
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 0.0f, s.setCurrent(0.5f));       // below step 1
    s.setCurrentStep(CRIXEL_COLD, 1);
    s.setCurrentStep(CRIXEL_WARM, 16);
    s.setCurrentStep(CRIXEL_NEUTRAL, 31);
    TEST_ASSERT_EQUAL_HEX16(gainWord(1, 16, 31), s.currentWord());
    s.setCurrentStep(99);
    TEST_ASSERT_EQUAL_HEX16(0xFFFF, s.currentWord());
}

// ---------------------------------------------------------------- percent / gamma / scaling

void test_percent_gamma() {
    MockOutput o;
    Crixel s(1, o);
    TEST_ASSERT_EQUAL(0, s.percentToRaw(0));
    TEST_ASSERT_EQUAL(0, s.percentToRaw(-5));
    TEST_ASSERT_EQUAL(65535, s.percentToRaw(100));
    TEST_ASSERT_EQUAL(65535, s.percentToRaw(150));
    TEST_ASSERT_EQUAL((uint16_t)(powf(0.5f, 2.2f) * 65535 + 0.5f), s.percentToRaw(50));
    TEST_ASSERT_EQUAL(1, s.percentToRaw(0.001f));   // above zero stays on
    TEST_ASSERT_FLOAT_WITHIN(0.02f, 37.0f, s.rawToPercent(s.percentToRaw(37)));
    s.setGamma(1.0f);
    TEST_ASSERT_EQUAL(32768, s.percentToRaw(50));
}

void test_brightness_scales_output_not_values() {
    MockOutput o;
    Crixel s(1, o);
    s.begin();
    s.setRaw(0, 0, 65535);
    s.setRaw(0, 1, 1000);
    s.setBrightnessRaw(32768);
    s.show();
    TEST_ASSERT_EQUAL(32768, o.out(0, 0));
    TEST_ASSERT_EQUAL(500, o.out(0, 1));
    TEST_ASSERT_EQUAL(65535, s.getRaw(0, 0));
    s.setBrightness(100);
    TEST_ASSERT_EQUAL(65535, s.brightnessRaw());
    s.show();
    TEST_ASSERT_EQUAL(65535, o.out(0, 0));
}

void test_channel_scale() {
    MockOutput o;
    Crixel s(1, o, CRIXEL_1CH);
    s.begin();
    s.setChannelScale(0, 0.25f);
    s.setRaw(0, 0, 40000);
    s.show();
    for (uint8_t out = 0; out < 3; out++) TEST_ASSERT_EQUAL(10000, o.out(0, out));
}

void test_fill_ranges() {
    MockOutput o;
    Crixel s(5, o);
    s.fillRaw(1, 7, 1, 2);
    TEST_ASSERT_EQUAL(0, s.getRaw(0, 1));
    TEST_ASSERT_EQUAL(7, s.getRaw(1, 1));
    TEST_ASSERT_EQUAL(7, s.getRaw(2, 1));
    TEST_ASSERT_EQUAL(0, s.getRaw(3, 1));
    s.fillRaw(2, 9, 3);   // count 0 = to the end
    TEST_ASSERT_EQUAL(9, s.getRaw(4, 2));
    s.fillRaw(0, 1, 4, 100);   // clamps
    TEST_ASSERT_EQUAL(1, s.getRaw(4, 0));
    s.clear();
    TEST_ASSERT_EQUAL(0, s.getRaw(4, 2));
}

void test_update_length_keeps_values() {
    MockOutput o;
    Crixel s(2, o);
    s.begin();
    s.setRaw(1, 2, 1234);
    TEST_ASSERT_TRUE(s.updateLength(10));
    TEST_ASSERT_EQUAL(10, s.numPixels());
    TEST_ASSERT_EQUAL(1234, s.getRaw(1, 2));
    TEST_ASSERT_EQUAL(0, s.getRaw(9, 2));
    s.show();
    TEST_ASSERT_EQUAL(2 + 6 * 10, o.frame.size());
    TEST_ASSERT_TRUE(s.updateLength(1));
    s.show();
    TEST_ASSERT_EQUAL(2 + 6, o.frame.size());
}

// ---------------------------------------------------------------- white mixing

void test_white_on_led_cct_is_single_channel() {
    MockOutput o;
    Crixel s(1, o, CRIXEL_3CH);
    s.setWhite(0, 2700, 100);
    TEST_ASSERT_EQUAL(65535, s.getRaw(0, CRIXEL_WARM));
    TEST_ASSERT_EQUAL(0, s.getRaw(0, CRIXEL_COLD));
    TEST_ASSERT_EQUAL(0, s.getRaw(0, CRIXEL_NEUTRAL));
    s.setWhite(0, 4000, 100);
    TEST_ASSERT_EQUAL(65535, s.getRaw(0, CRIXEL_NEUTRAL));
    TEST_ASSERT_EQUAL(0, s.getRaw(0, CRIXEL_WARM));
    s.setWhite(0, 6500, 100);
    TEST_ASSERT_EQUAL(65535, s.getRaw(0, CRIXEL_COLD));
    TEST_ASSERT_EQUAL(0, s.getRaw(0, CRIXEL_NEUTRAL));
}

void test_white_mix_between_neutral_and_cold() {
    MockOutput o;
    Crixel s(1, o, CRIXEL_3CH);
    s.setWhite(0, 5000, 100);
    uint16_t cold = s.getRaw(0, CRIXEL_COLD), neutral = s.getRaw(0, CRIXEL_NEUTRAL);
    float mc = 1e6f / 6500, mn = 1e6f / 4000, mt = 1e6f / 5000;
    float t = (mt - mc) / (mn - mc);
    TEST_ASSERT_UINT16_WITHIN(1, (uint16_t)(65535 * t + 0.5f), neutral);
    TEST_ASSERT_UINT16_WITHIN(1, 65535, cold + neutral);
    TEST_ASSERT_EQUAL(0, s.getRaw(0, CRIXEL_WARM));
}

void test_white_outside_range_clamps() {
    MockOutput o;
    Crixel s(1, o, CRIXEL_3CH);
    s.setWhite(0, 1800, 100);
    TEST_ASSERT_EQUAL(65535, s.getRaw(0, CRIXEL_WARM));
    s.setWhite(0, 10000, 100);
    TEST_ASSERT_EQUAL(65535, s.getRaw(0, CRIXEL_COLD));
    TEST_ASSERT_EQUAL(0, s.getRaw(0, CRIXEL_WARM));
    TEST_ASSERT_EQUAL(2700, s.minCCT());
    TEST_ASSERT_EQUAL(6500, s.maxCCT());
}

void test_white_without_cct_sets_all_channels() {
    MockOutput o;
    Crixel s(2, o, CRIXEL_1CH);
    s.fillWhite(3000, 100);
    TEST_ASSERT_EQUAL(65535, s.getRaw(0, 0));
    TEST_ASSERT_EQUAL(65535, s.getRaw(1, 0));
    TEST_ASSERT_EQUAL(0, s.minCCT());
}

void test_white_two_channels_custom_cct() {
    MockOutput o;
    Crixel s(1, o, CRIXEL_2CH);
    s.setChannelCCT(0, 5000);
    s.setChannelCCT(1, 2200);
    s.setWhite(0, 2200, 50);
    TEST_ASSERT_EQUAL(s.percentToRaw(50), s.getRaw(0, 1));
    TEST_ASSERT_EQUAL(0, s.getRaw(0, 0));
    TEST_ASSERT_EQUAL(2200, s.minCCT());
}

// ---------------------------------------------------------------- supply current

void test_estimate_and_limit() {
    MockOutput o;
    Crixel s(10, o, CRIXEL_3CH);
    s.begin();
    for (uint8_t c = 0; c < 3; c++) s.fillRaw(c, 65535);
    s.show();
    float full = 10 * 3 * 17.36f + 10 * Crixel::QUIESCENT_MA;
    TEST_ASSERT_FLOAT_WITHIN(0.1f, full, s.estimatedCurrent());
    TEST_ASSERT_FLOAT_WITHIN(0.1f, full, s.requestedCurrent());
    TEST_ASSERT_EQUAL(65535, o.out(9, 2));

    s.setMaxCurrent(100);
    s.show();
    TEST_ASSERT_FLOAT_WITHIN(0.1f, 100.0f, s.estimatedCurrent());
    TEST_ASSERT_FLOAT_WITHIN(0.1f, full, s.requestedCurrent());   // what the frame wanted
    float k = (100 - 10 * Crixel::QUIESCENT_MA) / (10 * 3 * 17.36f);
    TEST_ASSERT_UINT16_WITHIN(2, (uint16_t)(65535 * k), o.out(5, 1));
    TEST_ASSERT_EQUAL(65535, s.getRaw(5, 1));   // stored values untouched

    s.setMaxCurrent(0);
    s.clear();
    s.show();
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 10 * Crixel::QUIESCENT_MA, s.estimatedCurrent());
}

void test_estimate_uses_current_word() {
    MockOutput o;
    Crixel s(1, o, CRIXEL_1CH);
    s.begin();
    s.setRaw(0, 0, 65535);
    s.setCurrentStep(15);   // 8.67 mA per output
    s.show();
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 3 * 8.67f + Crixel::QUIESCENT_MA, s.estimatedCurrent());
}


// ---------------------------------------------------------------- 0.3.0: linear setters, waitIdle

void test_linear_setters_round_to_16bit() {
    MockOutput o;
    Crixel s(2, o, CRIXEL_3CH);
    s.setLinear(0, 0, 1.0f);
    s.setLinear(0, 1, 0.5f);
    s.setLinear(0, 2, 3.0f / 65535.0f);
    TEST_ASSERT_EQUAL(65535, s.getRaw(0, 0));
    TEST_ASSERT_EQUAL(32768, s.getRaw(0, 1));
    TEST_ASSERT_EQUAL(3, s.getRaw(0, 2));   // the low end stays exact
    s.setPixelLinear(1, -1.0f, 2.0f, 0.25f);   // clamped
    TEST_ASSERT_EQUAL(0, s.getRaw(1, 0));
    TEST_ASSERT_EQUAL(65535, s.getRaw(1, 1));
    TEST_ASSERT_FLOAT_WITHIN(1e-5f, 0.25f, s.getLinear(1, 2));
}

void test_white_linear_matches_percent() {
    MockOutput o;
    Crixel s(2, o, CRIXEL_3CH);
    s.setWhite(0, 3300, 40);
    s.setWhiteLinear(1, 3300, s.percentToRaw(40) / 65535.0f);
    for (uint8_t c = 0; c < 3; c++) TEST_ASSERT_UINT16_WITHIN(1, s.getRaw(0, c), s.getRaw(1, c));
    s.setWhiteLinear(1, 4000.0f, 0.5f);   // exactly the 4000 K channel
    TEST_ASSERT_EQUAL(0, s.getRaw(1, CRIXEL_COLD));
    TEST_ASSERT_EQUAL(0, s.getRaw(1, CRIXEL_WARM));
    TEST_ASSERT_EQUAL(32768, s.getRaw(1, CRIXEL_NEUTRAL));
}

void test_wait_idle_waits_for_output() {
    MockOutput o;
    Crixel s(1, o, CRIXEL_3CH);
    s.waitIdle();   // before begin(): nothing to wait for
    TEST_ASSERT_EQUAL(0, o.waits);
    s.begin();
    int before = o.waits;
    s.waitIdle();
    TEST_ASSERT_EQUAL(before + 1, o.waits);
}

// ---------------------------------------------------------------- CrixelFx

void test_interpolate_curves() {
    TEST_ASSERT_EQUAL(0, crixelInterpolate(0, 65535, 0, CRIXEL_LINEAR));
    TEST_ASSERT_EQUAL(65535, crixelInterpolate(0, 65535, 1, CRIXEL_PERCEPTUAL));
    TEST_ASSERT_UINT16_WITHIN(1, 32768, crixelInterpolate(0, 65535, 0.5f, CRIXEL_LINEAR));
    // perceptual half way = 50 % perceived = 0.5^2.2 linear
    TEST_ASSERT_UINT16_WITHIN(2, (uint16_t)(powf(0.5f, 2.2f) * 65535 + 0.5f), crixelInterpolate(0, 65535, 0.5f));
    // ease: slower than perceptual at the start, same in the middle
    TEST_ASSERT_TRUE(crixelInterpolate(0, 65535, 0.1f, CRIXEL_EASE) < crixelInterpolate(0, 65535, 0.1f));
    TEST_ASSERT_UINT16_WITHIN(2, crixelInterpolate(0, 65535, 0.5f), crixelInterpolate(0, 65535, 0.5f, CRIXEL_EASE));
    // downwards works the same way
    TEST_ASSERT_UINT16_WITHIN(2, crixelInterpolate(0, 65535, 0.5f), crixelInterpolate(65535, 0, 0.5f));
}

void test_fade_time_and_wrap() {
    CrixelFade f;
    f.startAt(1000, 0, 60000, 2000, CRIXEL_LINEAR);
    TEST_ASSERT_EQUAL(0, f.valueAt(1000));
    TEST_ASSERT_EQUAL(30000, f.valueAt(2000));
    TEST_ASSERT_TRUE(f.runningAt(2999));
    TEST_ASSERT_FALSE(f.runningAt(3000));
    TEST_ASSERT_EQUAL(60000, f.valueAt(10000));
    // across the 32-bit millis() wrap
    f.startAt(0xFFFFFC18u, 0, 60000, 2000, CRIXEL_LINEAR);   // 1000 ms before the wrap
    TEST_ASSERT_EQUAL(30000, f.valueAt(0));
    // retarget continues from the current value
    f.startAt(0, 0, 60000, 1000, CRIXEL_LINEAR);
    f.retargetAt(500, 0, 1000);
    TEST_ASSERT_EQUAL(30000, f.valueAt(500));
    TEST_ASSERT_EQUAL(15000, f.valueAt(1000));
    // zero duration = jump
    f.startAt(0, 100, 200, 0);
    TEST_ASSERT_EQUAL(200, f.valueAt(0));
}

void test_glide_converges() {
    CrixelGlide g(100.0f, 0.0f);
    g.set(1.0f);
    g.updateAt(0);   // first call only takes the time
    TEST_ASSERT_FLOAT_WITHIN(1e-6f, 0.0f, g.value());
    g.updateAt(100);   // one time constant
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 0.632f, g.value());
    for (uint32_t t = 110; t <= 1000; t += 10) g.updateAt(t);
    TEST_ASSERT_TRUE(g.settled(0.001f));
    g.jump(5.0f);
    TEST_ASSERT_EQUAL_FLOAT(5.0f, g.value());
}

void test_blend_white_keeps_brightness() {
    float a[3] = {0.5f, 0, 0}, b[3] = {0, 0.5f, 0}, o[3];
    crixelBlend(a, b, o, 3, 0, 2.2f);
    TEST_ASSERT_FLOAT_WITHIN(1e-6f, 0.5f, o[0]);
    crixelBlend(a, b, o, 3, 1, 2.2f);
    TEST_ASSERT_FLOAT_WITHIN(1e-6f, 0.5f, o[1]);
    crixelBlend(a, b, o, 3, 0.5f, 2.2f);
    TEST_ASSERT_FLOAT_WITHIN(1e-5f, 0.5f, o[0] + o[1]);   // no dip between two equal whites
    TEST_ASSERT_FLOAT_WITHIN(1e-5f, o[0], o[1]);
    // from black: colour of the target from the start, brightness perceptual
    float k[3] = {0, 0, 0};
    crixelBlend(k, b, o, 3, 0.5f, 2.2f);
    TEST_ASSERT_FLOAT_WITHIN(1e-6f, 0.0f, o[0]);
    TEST_ASSERT_FLOAT_WITHIN(1e-4f, powf(0.5f * powf(0.5f, 1 / 2.2f), 2.2f), o[1]);
    crixelBlend(k, k, o, 3, 0.5f, 2.2f);
    TEST_ASSERT_EQUAL_FLOAT(0.0f, o[1]);
}

void test_ring_geometry() {
    CrixelRing r(60);
    TEST_ASSERT_EQUAL_FLOAT(0.0f, r.position(0));
    TEST_ASSERT_EQUAL_FLOAT(59.0f, r.position(59));
    TEST_ASSERT_EQUAL_FLOAT(2.0f, r.distance(59, 1));
    TEST_ASSERT_EQUAL_FLOAT(-2.0f, r.delta(1, 59));
    TEST_ASSERT_EQUAL_FLOAT(30.0f, r.distance(0, 30));
    TEST_ASSERT_EQUAL_FLOAT(15.0f, r.turn(0.25f));
    CrixelRing m(60, 10, true);   // position 0 at pixel 10, running backwards
    TEST_ASSERT_EQUAL_FLOAT(0.0f, m.position(10));
    TEST_ASSERT_EQUAL_FLOAT(1.0f, m.position(9));
    TEST_ASSERT_EQUAL_FLOAT(59.0f, m.position(11));
    TEST_ASSERT_EQUAL_FLOAT(9.0f, m.pixelAt(1));
    float x, y;
    r.xy(0, x, y);   // top
    TEST_ASSERT_FLOAT_WITHIN(1e-4f, 0.0f, x);
    TEST_ASSERT_FLOAT_WITHIN(1e-3f, -60 / 6.2831853f, y);
    r.xy(15, x, y);   // quarter turn clockwise = right
    TEST_ASSERT_FLOAT_WITHIN(1e-3f, 60 / 6.2831853f, x);
}

// ---------------------------------------------------------------- 0.4.0

void test_shorter_chain_switches_dropped_pixels_off() {
    MockOutput o;
    Crixel s(3, o, CRIXEL_3CH);
    s.begin();
    for (uint8_t c = 0; c < 3; c++) s.fillRaw(c, 5000);
    s.show();
    s.setRaw(0, 0, 9999);   // set but not shown yet: must not go out early
    TEST_ASSERT_TRUE(s.updateLength(1));
    TEST_ASSERT_EQUAL(2 + 6 * 3, o.frame.size());   // the old length, so the dropped pixels are reached
    TEST_ASSERT_EQUAL(5000, o.out(0, 0));
    for (uint8_t c = 0; c < 3; c++) {
        TEST_ASSERT_EQUAL(0, o.out(1, c));
        TEST_ASSERT_EQUAL(0, o.out(2, c));
    }
    int before = o.writes;
    TEST_ASSERT_TRUE(s.updateLength(4));   // longer: nothing to switch off
    TEST_ASSERT_EQUAL(before, o.writes);
    TEST_ASSERT_EQUAL(9999, s.getRaw(0, 0));
    TEST_ASSERT_TRUE(s.updateLength(2));   // shortened again without a show(): pixel 0 keeps its light
    TEST_ASSERT_EQUAL(5000, o.out(0, 0));
    TEST_ASSERT_EQUAL_HEX16(0xFFFF, o.word(0));
}

void test_auto_current_keeps_light_and_raises_duty() {
    MockOutput o;
    Crixel s(2, o, CRIXEL_3CH);
    s.begin();
    s.setPixelRaw(0, 65535, 6000, 100);
    s.setPixelRaw(1, 30000, 1500, 0);
    s.show();
    float mA = s.estimatedCurrent();
    uint16_t plain[2][3];
    for (uint8_t p = 0; p < 2; p++)
        for (uint8_t c = 0; c < 3; c++) plain[p][c] = o.out(p, c);
    s.setAutoCurrent(true);
    s.show();
    TEST_ASSERT_EQUAL(31, s.activeCurrentStep(0));   // full brightness needs the full current
    TEST_ASSERT_EQUAL(3, s.activeCurrentStep(1));    // 6000 / 65535 x 17.36 = 1.59 mA -> 1.77 mA
    TEST_ASSERT_EQUAL(1, s.activeCurrentStep(2));
    TEST_ASSERT_EQUAL_HEX16(gainWord(31, 3, 1), o.word(0));
    for (uint8_t p = 0; p < 2; p++)
        for (uint8_t c = 0; c < 3; c++) {
            float want = plain[p][c] * 17.36f, got = o.out(p, c) * Crixel::stepCurrent(s.activeCurrentStep(c));
            TEST_ASSERT_FLOAT_WITHIN(want * 0.001f + 17.36f, want, got);   // same mean current, up to rounding
        }
    TEST_ASSERT_FLOAT_WITHIN(0.01f, mA, s.estimatedCurrent());
    TEST_ASSERT_EQUAL_HEX16(0xFFFF, s.currentWord());   // the configured steps stay
    // every level: never clipped, never above the configured step, no overflow
    s.setCurrentStep(20);
    for (uint32_t v = 1; v <= 65535; v += 7) {
        s.setPixelRaw(0, v, v, v);
        s.setPixelRaw(1, 0, 0, 0);
        s.show();
        float want = v / 65535.0f * Crixel::stepCurrent(20);
        float got = o.out(0, 1) / 65535.0f * Crixel::stepCurrent(s.activeCurrentStep(1));
        TEST_ASSERT_TRUE(s.activeCurrentStep(1) >= 1 && s.activeCurrentStep(1) <= 20);
        TEST_ASSERT_FLOAT_WITHIN(0.0005f, want, got);
    }
    s.clear();
    s.show();
    for (uint8_t c = 0; c < 3; c++) TEST_ASSERT_EQUAL(0, o.out(0, c));
}

void test_auto_current_with_limit_and_tied_outputs() {
    MockOutput o;
    Crixel s(2, o, CRIXEL_1CH);
    s.begin();
    s.fillRaw(0, 65535);
    s.setMaxCurrent(20);
    s.setAutoCurrent(true);
    s.show();
    TEST_ASSERT_FLOAT_WITHIN(0.1f, 20.0f, s.estimatedCurrent());
    TEST_ASSERT_TRUE(s.activeCurrentStep(0) < 31);
    float mA = 0;
    for (uint8_t p = 0; p < 2; p++)
        for (uint8_t out = 0; out < 3; out++) mA += o.out(p, out) / 65535.0f * Crixel::stepCurrent(s.activeCurrentStep(0));
    TEST_ASSERT_FLOAT_WITHIN(0.1f, 20.0f - 2 * Crixel::QUIESCENT_MA, mA);
}

void test_sweep_shares() {
    const float overlaps[] = {0, 0.5f, 0.8f, 1};
    for (float ov : overlaps) {
        float a, b, c;
        crixelSweep(0, ov, a, b, c);
        TEST_ASSERT_FLOAT_WITHIN(1e-5f, 1, a);
        crixelSweep(1, ov, a, b, c);
        TEST_ASSERT_FLOAT_WITHIN(1e-5f, 1, c);
        for (int i = 0; i <= 1000; i++) {
            crixelSweep(i / 1000.0f, ov, a, b, c);
            TEST_ASSERT_FLOAT_WITHIN(1e-5f, 1, a + b + c);
            TEST_ASSERT_TRUE(a >= 0 && b >= 0 && c >= 0);
            float a2, b2, c2;   // the way back is the mirror image
            crixelSweep(1 - i / 1000.0f, ov, a2, b2, c2);
            TEST_ASSERT_FLOAT_WITHIN(1e-3f, a, c2);
        }
    }
}

void test_white_sweep_uses_cct_order() {
    MockOutput o;
    Crixel s(1, o, CRIXEL_3CH);
    s.setWhiteSweep(0, 0, 100);
    TEST_ASSERT_EQUAL(65535, s.getRaw(0, CRIXEL_WARM));
    TEST_ASSERT_EQUAL(0, s.getRaw(0, CRIXEL_NEUTRAL));
    s.setWhiteSweep(0, 1, 100);
    TEST_ASSERT_EQUAL(65535, s.getRaw(0, CRIXEL_COLD));
    TEST_ASSERT_EQUAL(0, s.getRaw(0, CRIXEL_WARM));
    s.setWhiteSweep(0, 0.5f, 60);
    uint32_t sum = 0;
    for (uint8_t c = 0; c < 3; c++) sum += s.getRaw(0, c);
    TEST_ASSERT_UINT32_WITHIN(2, s.percentToRaw(60), sum);
    TEST_ASSERT_TRUE(s.getRaw(0, CRIXEL_NEUTRAL) > s.getRaw(0, CRIXEL_WARM));
    Crixel t(1, o, CRIXEL_2CH);
    t.setWhiteSweep(0, 0.5f, 100);
    TEST_ASSERT_UINT16_WITHIN(1, 32768, t.getRaw(0, 0));
    TEST_ASSERT_UINT16_WITHIN(1, 32768, t.getRaw(0, 1));
    Crixel f(1, o, CRIXEL_1CH);
    f.setWhiteSweep(0, 0.5f, 100);
    TEST_ASSERT_EQUAL(65535, f.getRaw(0, 0));
}

void test_mix_kelvin_and_white_fade() {
    TEST_ASSERT_FLOAT_WITHIN(0.5f, 2700, crixelMixKelvin(2700, 6500, 0));
    TEST_ASSERT_FLOAT_WITHIN(0.5f, 6500, crixelMixKelvin(2700, 6500, 1));
    TEST_ASSERT_FLOAT_WITHIN(1, 2 * 2700.0f * 6500 / 9200, crixelMixKelvin(2700, 6500, 0.5f));
    CrixelWhiteFade w;
    w.startAt(0xFFFFFC18u, 0, 2700, 80, 6500, 2000, CRIXEL_PERCEPTUAL);   // across the millis() wrap
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 40, w.percentAt(0));
    TEST_ASSERT_FLOAT_WITHIN(1, crixelMixKelvin(2700, 6500, 0.5f), w.kelvinAt(0));
    TEST_ASSERT_TRUE(w.runningAt(999));
    TEST_ASSERT_FALSE(w.runningAt(1000));
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 80, w.percentAt(5000));
    w.startAt(0, 0, 2700, 80, 6500, 1000);
    float p = w.percentAt(300), k = w.kelvinAt(300);
    w.retargetAt(300, 10, 3000, 500);
    TEST_ASSERT_FLOAT_WITHIN(0.01f, p, w.percentAt(300));   // no jump
    TEST_ASSERT_FLOAT_WITHIN(1, k, w.kelvinAt(300));
    TEST_ASSERT_FLOAT_WITHIN(0.5f, 3000, w.kelvinAt(800));
    w.startAt(0, 5, 3000, 50, 4000, 0);   // zero duration = jump
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 50, w.percentAt(0));
}

void test_ease_soft() {
    TEST_ASSERT_EQUAL_FLOAT(0.5f, crixelSmoother(0.5f));
    TEST_ASSERT_EQUAL_FLOAT(0, crixelSmoother(-1));
    TEST_ASSERT_EQUAL_FLOAT(1, crixelSmoother(2));
    TEST_ASSERT_TRUE(crixelInterpolate(0, 65535, 0.1f, CRIXEL_EASE_SOFT) < crixelInterpolate(0, 65535, 0.1f, CRIXEL_EASE));
    TEST_ASSERT_EQUAL(65535, crixelInterpolate(0, 65535, 1, CRIXEL_EASE_SOFT));
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_default_frame);
    RUN_TEST(test_show_before_begin_sends_nothing);
    RUN_TEST(test_raw_byte_order);
    RUN_TEST(test_out_of_range_is_ignored);
    RUN_TEST(test_layout_channel_counts);
    RUN_TEST(test_1ch_drives_all_outputs);
    RUN_TEST(test_1ch_set_current_total);
    RUN_TEST(test_2ch_unused_output_is_off);
    RUN_TEST(test_custom_tied_layout);
    RUN_TEST(test_current_steps);
    RUN_TEST(test_percent_gamma);
    RUN_TEST(test_brightness_scales_output_not_values);
    RUN_TEST(test_channel_scale);
    RUN_TEST(test_fill_ranges);
    RUN_TEST(test_update_length_keeps_values);
    RUN_TEST(test_white_on_led_cct_is_single_channel);
    RUN_TEST(test_white_mix_between_neutral_and_cold);
    RUN_TEST(test_white_outside_range_clamps);
    RUN_TEST(test_white_without_cct_sets_all_channels);
    RUN_TEST(test_white_two_channels_custom_cct);
    RUN_TEST(test_estimate_and_limit);
    RUN_TEST(test_estimate_uses_current_word);
    RUN_TEST(test_linear_setters_round_to_16bit);
    RUN_TEST(test_white_linear_matches_percent);
    RUN_TEST(test_wait_idle_waits_for_output);
    RUN_TEST(test_interpolate_curves);
    RUN_TEST(test_fade_time_and_wrap);
    RUN_TEST(test_glide_converges);
    RUN_TEST(test_blend_white_keeps_brightness);
    RUN_TEST(test_ring_geometry);
    RUN_TEST(test_shorter_chain_switches_dropped_pixels_off);
    RUN_TEST(test_auto_current_keeps_light_and_raises_duty);
    RUN_TEST(test_auto_current_with_limit_and_tied_outputs);
    RUN_TEST(test_sweep_shares);
    RUN_TEST(test_white_sweep_uses_cct_order);
    RUN_TEST(test_mix_kelvin_and_white_fade);
    RUN_TEST(test_ease_soft);
    return UNITY_END();
}
