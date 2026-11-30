#include "harness.hpp"
#include "../core/hand_spin.hpp"
// 30.10: бросок оружия не передавал вращение — угловая скорость кисти по ориентациям в мире.
TEST(hand_spin_measures_rotation_rate_about_world_axis) {
    mevr::HandSpin s; s.smooth = 1.0; using namespace mevr::wpn;
    const double rate = 10.0, dt = 1.0 / 72; double a = 0;
    for (int i = 0; i < 20; ++i) { a += rate * dt; s.Step(dt, AxisAngle({0, 0, 1}, a)); }
    CHECK(std::fabs(s.w[2] - rate) < 0.05 && std::fabs(s.w[0]) < 0.05 && std::fabs(s.w[1]) < 0.05);
}
TEST(hand_spin_peak_holds_then_decays) {
    mevr::HandSpin s; s.smooth = 1.0; using namespace mevr::wpn;
    const double dt = 1.0 / 72; double a = 0;
    for (int i = 0; i < 10; ++i) { a += 12.0 * dt; s.Step(dt, AxisAngle({1, 0, 0}, a)); }
    CHECK(s.peak[0] > 11.0);
    for (int i = 0; i < 6; ++i) s.Step(dt, AxisAngle({1, 0, 0}, a));   // рука замерла
    CHECK(s.peak[0] > 1.0 && s.peak[0] < 11.0);
    for (int i = 0; i < 20; ++i) s.Step(dt, AxisAngle({1, 0, 0}, a));
    CHECK(s.peak[0] < 2.0);   // затухает (~0.15 с постоянной)
}
TEST(hand_spin_ignores_first_sample_and_long_gaps) {
    mevr::HandSpin s; using namespace mevr::wpn;
    s.Step(1.0 / 72, AxisAngle({0, 1, 0}, 1.0));
    CHECK(s.w[1] == 0);
    s.Step(1.0, AxisAngle({0, 1, 0}, 2.0));   // пауза в секунду — не скорость
    CHECK(s.w[1] == 0);
}
