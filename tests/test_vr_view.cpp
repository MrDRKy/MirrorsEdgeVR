// Пункт 5 спеки (стерео/камера): поза глаза XR (STAGE, правые оси, метры) -> кадр глаза в мировых осях игры (UU),
// относительно игровой камеры (она задаёт позицию персонажа и курс); питч и крен игровой камеры отбрасываются.
#include <cmath>
#include "../core/vr_view.hpp"
#include "harness.hpp"
using namespace mevr;

namespace {
// игровая камера: смотрит по +X (с наклоном вверх 0.3 и креном, чтобы проверить отбрасывание), вправо +Y, вверх +Z (UE)
SceneCam GameCam(float yaw = 0, float pitch = 0.3f) {
    SceneCam c;
    const float cy = std::cos(yaw), sy = std::sin(yaw), cp = std::cos(pitch), sp = std::sin(pitch);
    c.fwd = {cy * cp, sy * cp, sp};
    c.right = {-sy, cy, 0};
    c.up = {-cy * sp, -sy * sp, cp};   // right = up x fwd (как в UE/D3D LH тут)
    c.pos = {1000, 2000, 170}; c.fx = 1; c.fy = 1.7778f;
    return c;
}
Pose HeadAt(float x, float y, float z, float yaw = 0) { Pose p; p.p = {x, y, z}; p.q = FromAxisAngle({0, 1, 0}, yaw); return p; }
}  // namespace

TEST(vrview_handedness_detected) {
    CHECK(IsRightUpCrossFwd(GameCam()));
    SceneCam c = GameCam(); c.right = c.right * -1.f;
    CHECK(!IsRightUpCrossFwd(c));
}
TEST(vrview_at_reference_pose_matches_game_level_frame) {
    VrRef ref{{0.1f, 1.6f, -0.2f}, 0.f};
    EyeFrame e; CHECK(EyeFrameInGame(GameCam(), HeadAt(0.1f, 1.6f, -0.2f), ref, 100.f, &e));
    CHECK_NEAR(e.fwd.x, 1.0, 1e-5); CHECK_NEAR(e.fwd.y, 0.0, 1e-5); CHECK_NEAR(e.fwd.z, 0.0, 1e-5);   // питч игровой камеры отброшен
    CHECK_NEAR(e.right.y, 1.0, 1e-5); CHECK_NEAR(e.up.z, 1.0, 1e-5);
    CHECK_NEAR(e.pos.x, 1000.0, 1e-3); CHECK_NEAR(e.pos.y, 2000.0, 1e-3); CHECK_NEAR(e.pos.z, 170.0, 1e-3);
}
TEST(vrview_head_translation_maps_to_game_axes) {
    VrRef ref{{0, 1.6f, 0}, 0.f};
    EyeFrame e;
    // 0.5 м вправо, 0.2 м вверх, 0.3 м вперёд (XR: -z вперёд)
    CHECK(EyeFrameInGame(GameCam(), HeadAt(0.5f, 1.8f, -0.3f), ref, 100.f, &e));
    CHECK_NEAR(e.pos.x, 1000.0 + 30.0, 1e-3);    // вперёд = +X
    CHECK_NEAR(e.pos.y, 2000.0 + 50.0, 1e-3);    // вправо = +Y
    CHECK_NEAR(e.pos.z, 170.0 + 20.0, 1e-3);     // вверх = +Z
}
TEST(vrview_follows_game_yaw) {
    VrRef ref{{0, 1.6f, 0}, 0.f};
    EyeFrame e;
    const float a = 1.0f;   // игровая камера повернута на 1 рад
    CHECK(EyeFrameInGame(GameCam(a), HeadAt(0.5f, 1.6f, 0), ref, 100.f, &e));
    CHECK_NEAR(e.fwd.x, std::cos(a), 1e-5); CHECK_NEAR(e.fwd.y, std::sin(a), 1e-5);
    CHECK_NEAR(e.pos.x, 1000.0 + 50.0 * (-std::sin(a)), 1e-3);   // вправо в курсе камеры
    CHECK_NEAR(e.pos.y, 2000.0 + 50.0 * std::cos(a), 1e-3);
}
TEST(vrview_head_yaw_turns_eye) {
    VrRef ref{{0, 1.6f, 0}, 0.f};
    EyeFrame e;
    // поворот головы налево на 90 градусов (положительный yaw вокруг +y в XR) -> взгляд на -вправо игры
    CHECK(EyeFrameInGame(GameCam(), HeadAt(0, 1.6f, 0, 1.5707963f), ref, 100.f, &e));
    CHECK_NEAR(e.fwd.x, 0.0, 1e-4); CHECK_NEAR(e.fwd.y, -1.0, 1e-4);
    CHECK_NEAR(e.right.x, 1.0, 1e-4);
}
TEST(vrview_reference_yaw_is_removed) {
    // при рекалибровке голова смотрела под 0.7 рад: в этой позе взгляд должен совпасть с курсом игры
    VrRef ref{{0, 1.6f, 0}, 0.7f};
    EyeFrame e; CHECK(EyeFrameInGame(GameCam(), HeadAt(0, 1.6f, 0, 0.7f), ref, 100.f, &e));
    CHECK_NEAR(e.fwd.x, 1.0, 1e-4); CHECK_NEAR(e.fwd.y, 0.0, 1e-4);
    // смещение в комнате «вперёд по тому же взгляду» = вперёд в игре
    float yaw = 0.7f;   // XR: взгляд f = (-sin yaw, 0, -cos yaw)
    CHECK(EyeFrameInGame(GameCam(), HeadAt(-std::sin(yaw) * 0.4f, 1.6f, -std::cos(yaw) * 0.4f, yaw), ref, 100.f, &e));
    CHECK_NEAR(e.pos.x, 1000.0 + 40.0, 1e-2); CHECK_NEAR(e.pos.y, 2000.0, 1e-2);
}
TEST(vrview_ipd_offset_is_along_right) {
    VrRef ref{{0, 1.6f, 0}, 0.f};
    EyeFrame l, r;
    CHECK(EyeFrameInGame(GameCam(), HeadAt(-0.032f, 1.6f, 0), ref, 100.f, &l));
    CHECK(EyeFrameInGame(GameCam(), HeadAt(0.032f, 1.6f, 0), ref, 100.f, &r));
    CHECK_NEAR(r.pos.y - l.pos.y, 6.4, 1e-3);
    CHECK_NEAR(r.pos.x - l.pos.x, 0.0, 1e-3);
}
TEST(vrview_degenerate_game_camera_is_rejected) {
    SceneCam c = GameCam(); c.fwd = {0, 0, 1}; c.right = {1, 0, 0}; c.up = {0, -1, 0};   // смотрит строго вверх
    VrRef ref{{0, 1.6f, 0}, 0.f}; EyeFrame e;
    CHECK(!EyeFrameInGame(c, HeadAt(0, 1.6f, 0), ref, 100.f, &e));
}
TEST(vrview_left_handed_world_mirrors_right_axis) {
    // если в игре right = fwd x up (обратная ручность), «вправо» в XR всё равно должно быть вправо на экране игры
    SceneCam c = GameCam(); c.right = c.right * -1.f;
    VrRef ref{{0, 1.6f, 0}, 0.f}; EyeFrame e;
    CHECK(EyeFrameInGame(c, HeadAt(0.5f, 1.6f, 0), ref, 100.f, &e));
    CHECK_NEAR(e.pos.y, 2000.0 - 50.0, 1e-3);
    CHECK_NEAR(e.right.y, -1.0, 1e-5);
}
