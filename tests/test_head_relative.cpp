// Движение относительно головы и опорная точка (ref) на стороне хоста: стик поворачивается на (yaw головы - ref.yaw);
// ref задаётся на первом валидном кадре и по рекалибровке (оба клика стиков удержаны).
#include <cmath>
#include "../core/head_relative.hpp"
#include "harness.hpp"
using namespace mevr;
namespace { const float kPi2 = 1.5707963f; }
TEST(headrel_zero_delta_is_identity) {
    float x, y; RotateStick(0.3f, 0.8f, 0.f, &x, &y); CHECK_NEAR(x, 0.3, 1e-6); CHECK_NEAR(y, 0.8, 1e-6);
}
TEST(headrel_head_left_90_forward_goes_left) {
    float x, y; RotateStick(0.f, 1.f, kPi2, &x, &y); CHECK_NEAR(x, -1.0, 1e-5); CHECK_NEAR(y, 0.0, 1e-5);
}
TEST(headrel_head_left_90_right_stick_goes_forward) {
    float x, y; RotateStick(1.f, 0.f, kPi2, &x, &y); CHECK_NEAR(x, 0.0, 1e-5); CHECK_NEAR(y, 1.0, 1e-5);
}
TEST(headrel_preserves_magnitude_and_ignores_nonfinite) {
    float x, y; RotateStick(0.6f, 0.8f, 0.7f, &x, &y); CHECK_NEAR(std::hypot(x, y), 1.0, 1e-5);
    RotateStick(0.f, 1.f, NAN, &x, &y); CHECK_NEAR(x, 0.0, 1e-6); CHECK_NEAR(y, 1.0, 1e-6);
}
TEST(refTracker_sets_on_first_valid_head) {
    RefTracker t; Pose h; h.p = {0.1f, 1.6f, 0.2f}; h.q = FromAxisAngle({0, 1, 0}, 0.4f);
    CHECK(!t.valid); t.Update(h, 0, 0.014f); CHECK(t.valid);
    CHECK_NEAR(t.yaw, 0.4, 1e-4); CHECK_NEAR(t.pos.x, 0.1, 1e-6);
}
TEST(refTracker_recenters_when_both_clicks_held_long_enough) {
    RefTracker t; Pose h; h.q = FromAxisAngle({0, 1, 0}, 0.f); t.Update(h, 0, 0.014f);
    h.q = FromAxisAngle({0, 1, 0}, 1.0f);
    for (int i = 0; i < 20; ++i) t.Update(h, 16 | 32, 0.014f);   // 0.28 c: рано
    CHECK_NEAR(t.yaw, 0.0, 1e-5);
    for (int i = 0; i < 30; ++i) t.Update(h, 16 | 32, 0.014f);   // >0.5 c
    CHECK_NEAR(t.yaw, 1.0, 1e-4);
    // не повторяется, пока кнопки не отпущены и нажаты снова
    h.q = FromAxisAngle({0, 1, 0}, 2.0f);
    for (int i = 0; i < 60; ++i) t.Update(h, 16 | 32, 0.014f);
    CHECK_NEAR(t.yaw, 1.0, 1e-4);
    t.Update(h, 0, 0.014f);
    for (int i = 0; i < 50; ++i) t.Update(h, 16 | 32, 0.014f);
    CHECK_NEAR(t.yaw, 2.0, 1e-4);
}
TEST(refTracker_one_click_does_not_recenter) {
    RefTracker t; Pose h; t.Update(h, 0, 0.014f); h.q = FromAxisAngle({0, 1, 0}, 1.0f);
    for (int i = 0; i < 100; ++i) t.Update(h, 16, 0.014f);
    CHECK_NEAR(t.yaw, 0.0, 1e-5);
}
