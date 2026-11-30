#include <cmath>
#include "../core/camera_state.hpp"
#include "harness.hpp"
using namespace mevr;

static CamFrameIn In(bool scripted, Pose game, Pose head = {}, bool loading = false) {
    CamFrameIn i; i.game_camera_scripted = scripted; i.level_loading = loading; i.game_cam = game; i.head_local = head; return i;
}
static Pose At(float x, float yaw) { Pose p; p.p = {x, 0, 0}; p.q = QuatYawZ(yaw); return p; }

TEST(camera_gameplay_ignores_game_pitch_and_roll) {
    CameraState c;
    Pose g; g.p = {5, 6, 7};
    // рыскание 30°, крен 10°, тангаж 5° — тряска/боб игры
    Quat yaw = QuatYawZ(0.5236f), roll = FromAxisAngle({1, 0, 0}, 0.1745f), pitch = FromAxisAngle({0, 1, 0}, 0.0873f);
    g.q = Mul(yaw, Mul(pitch, roll));
    auto o = c.Update(In(false, g));
    CHECK(o.mode == CamMode::Gameplay);
    CHECK_NEAR(o.view.p.x, 5, 1e-3); CHECK_NEAR(o.view.p.z, 7, 1e-3);
    CHECK_NEAR(YawZ(o.view.q), 0.5236, 1e-3);
    Vec3 up = Rotate(o.view.q, {0, 0, 1});       // «вверх» головы остаётся вертикальным
    CHECK_NEAR(up.x, 0, 1e-3); CHECK_NEAR(up.y, 0, 1e-3); CHECK_NEAR(up.z, 1, 1e-3);
}
TEST(camera_gameplay_head_offset_follows_game_yaw) {
    CameraState c;
    Pose g = At(0, kPi / 2);
    Pose h; h.p = {10, 0, 0};
    auto o = c.Update(In(false, g, h));
    CHECK_NEAR(o.view.p.x, 0, 1e-3); CHECK_NEAR(o.view.p.y, 10, 1e-3);
}
TEST(camera_scripted_debounce_requires_n_frames) {
    CameraState c(true, 3);
    Pose g = At(0, 0);
    CHECK(c.Update(In(true, g)).mode == CamMode::Gameplay);
    CHECK(c.Update(In(true, g)).mode == CamMode::Gameplay);
    CHECK(c.Update(In(true, g)).mode == CamMode::Scripted);
}
TEST(camera_short_scripted_blip_is_ignored) {
    CameraState c(true, 3);
    Pose g = At(0, 0);
    c.Update(In(true, g)); c.Update(In(true, g));
    c.Update(In(false, g));
    for (int i = 0; i < 5; ++i) CHECK(c.Update(In(false, g)).mode == CamMode::Gameplay);
}
TEST(camera_scripted_game_rotation_does_not_turn_head) {
    CameraState c(true, 3);
    for (int i = 0; i < 3; ++i) c.Update(In(true, At(0, 0)));
    // игровая камера крутится на 90°, голова смотрит прямо
    for (int i = 1; i <= 10; ++i) {
        auto o = c.Update(In(true, At(0, kPi / 2 * i / 10)));
        CHECK(o.mode == CamMode::Scripted);
        CHECK_NEAR(YawZ(o.view.q), 0, 1e-3);
    }
}
TEST(camera_scripted_head_rotation_is_free) {
    CameraState c(true, 3);
    for (int i = 0; i < 3; ++i) c.Update(In(true, At(0, 0.3f)));
    Pose h; h.q = QuatYawZ(0.5f);
    auto o = c.Update(In(true, At(0, 1.2f), h));
    CHECK_NEAR(YawZ(o.view.q), 0.3 + 0.5, 1e-3);
}
TEST(camera_scripted_translation_follow_vs_freeze) {
    CameraState fol(true, 3), fre(false, 3);
    for (int i = 0; i < 3; ++i) { fol.Update(In(true, At(0, 0))); fre.Update(In(true, At(0, 0))); }
    auto a = fol.Update(In(true, At(500, 0)));
    auto b = fre.Update(In(true, At(500, 0)));
    CHECK_NEAR(a.view.p.x, 500, 1e-2);
    CHECK_NEAR(b.view.p.x, 0, 1e-2);
}
TEST(camera_exit_requires_debounce_and_fades) {
    CameraState c(true, 3);
    for (int i = 0; i < 3; ++i) c.Update(In(true, At(0, 0)));
    CHECK(c.Update(In(false, At(0, 0))).mode == CamMode::Scripted);
    CHECK(c.Update(In(false, At(0, 0))).mode == CamMode::Scripted);
    auto o = c.Update(In(false, At(0, 0)));
    CHECK(o.mode == CamMode::Gameplay);
    CHECK(o.fade);
}
TEST(camera_entry_sets_fade) {
    CameraState c(true, 3);
    c.Update(In(true, At(0, 0))); c.Update(In(true, At(0, 0)));
    CHECK(c.Update(In(true, At(0, 0))).fade);
}
TEST(camera_loading_holds_last_view) {
    CameraState c;
    auto a = c.Update(In(false, At(11, 0.2f)));
    auto l = c.Update(In(false, At(999, 2.0f), {}, true));
    CHECK(l.mode == CamMode::Loading);
    CHECK_NEAR(l.view.p.x, a.view.p.x, 1e-4);
    CHECK_NEAR(YawZ(l.view.q), YawZ(a.view.q), 1e-4);
    auto b = c.Update(In(false, At(40, 0.1f)));
    CHECK(b.mode == CamMode::Gameplay);
    CHECK_NEAR(b.view.p.x, 40, 1e-3);
}
