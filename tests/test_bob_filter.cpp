// Пункт 6 спеки (комфорт камеры): фильтр качания по высоте.
#include <cmath>
#include "../core/bob_filter.hpp"
#include "harness.hpp"
using namespace mevr;

TEST(bob_static_input_is_unchanged) {
    BobFilter f; float o = 0;
    for (int i = 0; i < 200; ++i) o = f.Update(170.f);
    CHECK_NEAR(o, 170.0, 1e-4);
}
TEST(bob_walk_bobbing_inside_deadzone_is_flattened) {
    BobFilter f; float lo = 1e9f, hi = -1e9f;
    for (int i = 0; i < 400; ++i) {
        const float in = 170.f + 2.f * std::sin(i * 0.4f);   // +-2 UU
        const float o = f.Update(in);
        if (i > 100) { lo = std::fmin(lo, o); hi = std::fmax(hi, o); }
    }
    CHECK((hi - lo) < 0.8f);   // размах на выходе сильно меньше входного (4 UU)
}
TEST(bob_real_motion_tracks_with_bounded_lag) {
    BobFilter f; float maxLag = 0;
    for (int i = 0; i < 300; ++i) {
        const float in = 170.f + i * 1.5f;   // подъём 1.5 UU за кадр
        const float o = f.Update(in);
        if (i > 20) maxLag = std::fmax(maxLag, std::fabs(in - o));
    }
    CHECK(maxLag <= f.dead + 0.5f);
}
TEST(bob_large_step_is_followed_within_deadzone) {
    BobFilter f; f.Update(100.f);
    float o = 0; for (int i = 0; i < 10; ++i) o = f.Update(250.f);   // скачок 1.5 м (телепорт/респавн)
    CHECK(std::fabs(250.f - o) <= f.dead + 0.5f);
}
TEST(bob_decay_removes_residual_offset) {
    BobFilter f; f.Update(100.f);
    float o = 0; for (int i = 0; i < 400; ++i) o = f.Update(104.f);   // сдвиг в пределах зоны
    CHECK_NEAR(o, 104.0, 0.1);
}
TEST(bob_reset_and_nan_recover) {
    BobFilter f; f.Update(100.f); f.Reset();
    CHECK_NEAR(f.Update(500.f), 500.0, 1e-4);
    f.v = NAN;
    CHECK_NEAR(f.Update(10.f), 10.0, 1e-4);
}
