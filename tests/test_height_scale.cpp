#include "harness.hpp"
#include "../core/height_scale.hpp"
using namespace mevr;
// H4 (ночь 02-03.11): масштаб мира от роста. Формула - предложение (см. docs/specs/ME_HEIGHT_WORLD_SCALE_2026_11_03.md), числа вкусовые.
TEST(height_scale_reference_eye_is_one) { HeightScaleCfg c; CHECK(std::fabs(WorldScaleFromEye(1.65f, c) - 1.0f) < 1e-6f); }
TEST(height_scale_heights_in_range) {
    HeightScaleCfg c;
    const float s160 = WorldScaleFromEye(EyeFromHeightCm(160), c), s175 = WorldScaleFromEye(EyeFromHeightCm(175), c), s185 = WorldScaleFromEye(EyeFromHeightCm(185), c), s190 = WorldScaleFromEye(EyeFromHeightCm(190), c);
    std::printf("HS 160=%.3f 175=%.3f 185=%.3f 190=%.3f\n", s160, s175, s185, s190);
    CHECK(s160 < 1.0f); CHECK(s185 > 1.0f && s185 < 1.06f); CHECK(s160 < s175 && s175 < s185 && s185 < s190);
}
TEST(height_scale_clamps_and_rejects_bad) {
    HeightScaleCfg c;
    CHECK(WorldScaleFromEye(NAN, c) == 1.0f); CHECK(WorldScaleFromEye(0.f, c) == 1.0f); CHECK(WorldScaleFromEye(0.5f, c) == 1.0f); CHECK(WorldScaleFromEye(3.0f, c) == 1.0f);
    c.k = 10.f; CHECK(WorldScaleFromEye(2.2f, c) == c.sMax); CHECK(WorldScaleFromEye(1.1f, c) == c.sMin);
}
TEST(height_scale_smoother_converges_without_overshoot) {
    ScaleSmoother sm; float prev = sm.s;
    for (int i = 0; i < 600; ++i) { sm.Step(1.1f, 0.016f, 1.0f); CHECK(sm.s >= prev - 1e-7f && sm.s <= 1.1f + 1e-6f); prev = sm.s; }
    CHECK(std::fabs(sm.s - 1.1f) < 0.005f);
    ScaleSmoother bad; bad.Step(NAN, 0.016f, 1.f); CHECK(bad.s == 1.0f); bad.Step(1.1f, -1.f, 1.f); CHECK(bad.s == 1.0f);
}
TEST(height_calibration_overrides_live_peak_and_resets) {
    HeightCalib cal; CHECK(std::fabs(cal.Eye(1.70f) - 1.70f) < 1e-6f);
    cal.Capture(1.73f); CHECK(std::fabs(cal.Eye(1.90f) - 1.73f) < 1e-6f);
    cal.Capture(NAN); CHECK(std::fabs(cal.Eye(1.90f) - 1.73f) < 1e-6f);   // мусор не затирает
    cal.Capture(0.5f); CHECK(std::fabs(cal.Eye(1.90f) - 1.73f) < 1e-6f);
    cal.Reset(); CHECK(std::fabs(cal.Eye(1.90f) - 1.90f) < 1e-6f);
}
TEST(height_scale_hand_stays_on_controller_for_any_s) {
    // кисть в мире = глаз + (рука_м - голова_м)*upm; отношение смещения кисти к смещению в метрах = upm при любом s, направление не меняется
    const float head[3] = {0.1f, 1.7f, -0.2f}, hand[3] = {0.4f, 1.3f, -0.6f};
    for (float s : {0.9f, 1.0f, 1.08f, 1.15f}) {
        const float upm = UuPerMetreForScale(s);
        for (int i = 0; i < 3; ++i) CHECK(std::fabs((hand[i] - head[i]) * upm - (hand[i] - head[i]) * 100.f / s) < 1e-3f);
        const float ipdM = 0.063f; CHECK(std::fabs(ipdM * upm - ipdM * 100.f / s) < 1e-4f);
    }
    CHECK(std::fabs(UuPerMetreForScale(1.0f) - 100.f) < 1e-6f); CHECK(UuPerMetreForScale(NAN) == 100.f); CHECK(UuPerMetreForScale(0.f) == 100.f);
}
