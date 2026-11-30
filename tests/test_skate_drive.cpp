#include "harness.hpp"
#include "../src/shared/skate/skate_drive.hpp"
using namespace mevr;
namespace {
const float PI = 3.14159265f;
// Руки по оси X (L−R = +X): ось доски вдоль +X, взгляд +X → езда в +X.
SkateIn In(float dt = 0.1f) {
    SkateIn i; i.lx = 0.3f; i.ly = 0; i.rx = -0.3f; i.ry = 0; i.aim_yaw_ue = 0; i.dt = dt;
    i.riding = true; i.allow = true; i.grounded = true; return i;
}
float AxisDiff(float a, float b) {   // разность углов по модулю π, в (−π/2, π/2]
    float d = std::fmod(a - b, PI); if (d > PI / 2) d -= PI; if (d <= -PI / 2) d += PI; return d;
}
SkateDrive Fast() { SkateDrive d; d.max_speed = 300.f; d.accel = 1e9f; d.coast_decel = 60.f; d.brake_decel = 600.f; return d; }
float Spd(const SkateOut& o) { return std::sqrt(o.vx * o.vx + o.vy * o.vy); }
}
// 1
TEST(skate_throttle_by_stick_depth) {
    SkateDrive d = Fast(); auto in = In(); in.stick_y = 0.5f;
    auto o = d.Update(in); CHECK(o.write); CHECK_NEAR(o.vx, 150.f, 1e-2); CHECK_NEAR(o.vy, 0.f, 1e-2);
    SkateDrive e; e.max_speed = 300.f; e.accel = 400.f; e.coast_decel = 0; in.stick_y = 1.f;
    o = e.Update(in); CHECK_NEAR(o.vx, 40.f, 1e-2);   // accel 400 * dt 0.1
    o = e.Update(in); CHECK_NEAR(o.vx, 80.f, 1e-2);
}
// 2
TEST(skate_coast_decays_monotonic_never_negative) {
    SkateDrive d = Fast(); auto in = In(0.2f); in.stick_y = 1.f;   // dt < 0.25 — иначе невалиден (как в PawnDrive)
    d.Update(in); in.stick_y = 0;
    auto o = d.Update(in); CHECK_NEAR(o.vx, 288.f, 1e-2);   // coast 60 * 0.2 = 12
    float prev = o.vx;
    for (int i = 0; i < 30; i++) { o = d.Update(in); CHECK(o.vx <= prev + 1e-4f); CHECK(o.vx >= -1e-4f); prev = o.vx; }
    CHECK_NEAR(o.vx, 0.f, 1e-2);
}
// 3
TEST(skate_brake_stronger_than_coast_and_no_reverse) {
    SkateDrive d = Fast(); auto in = In(); in.stick_y = 1.f; d.Update(in);
    in.stick_y = -1.f; auto o = d.Update(in); CHECK_NEAR(o.vx, 240.f, 1e-2);
    in.stick_y = -0.5f; o = d.Update(in); CHECK_NEAR(o.vx, 210.f, 1e-2);   // brake 600 * 0.5 * 0.1 = 30
    in.stick_y = -1.f; for (int i = 0; i < 20; i++) { o = d.Update(in); CHECK(o.vx >= -1e-4f); }
    CHECK_NEAR(o.vx, 0.f, 1e-3);
}
// 4
TEST(skate_heading_from_hands_axis) {
    SkateDrive d = Fast(); auto in = In(); in.lx = 0; in.ly = -0.3f; in.rx = 0; in.ry = 0.3f;
    auto o = d.Update(in); CHECK(o.hands_valid);
    CHECK_NEAR(std::fabs(std::sin(o.board_yaw)), 1.f, 1e-3); CHECK_NEAR(std::cos(o.board_yaw), 0.f, 1e-3);
}
// 5
TEST(skate_close_hands_hold_course_with_hysteresis) {
    SkateDrive d = Fast(); auto in = In(0.2f); auto o = d.Update(in); CHECK_NEAR(AxisDiff(o.board_yaw, 0.f), 0.f, 1e-3);
    auto Hands = [&](float sep) { in.lx = 0; in.ly = sep / 2; in.rx = 0; in.ry = -sep / 2; };   // ось вдоль Y
    Hands(0.05f); o = d.Update(in); CHECK(!o.hands_valid); CHECK_NEAR(AxisDiff(o.board_yaw, 0.f), 0.f, 1e-3);
    Hands(0.12f); o = d.Update(in); CHECK(!o.hands_valid); CHECK_NEAR(AxisDiff(o.board_yaw, 0.f), 0.f, 1e-3);   // между in/out — ещё держим
    Hands(0.2f);  o = d.Update(in); CHECK(o.hands_valid); CHECK_NEAR(AxisDiff(o.board_yaw, PI / 2), 0.f, 1e-2);
}
// 6
TEST(skate_swapping_hands_does_not_flip_180) {
    SkateDrive d = Fast(); auto in = In(0.05f); auto o = d.Update(in); float prev = o.board_yaw;
    in.lx = -0.3f; in.rx = 0.3f;   // оси совпадают, направление обратное
    o = d.Update(in); CHECK(std::fabs(o.board_yaw - prev) < 0.2f);
}
// 7
TEST(skate_turn_rate_limited) {
    SkateDrive d = Fast(); auto in = In(0.05f); d.Update(in);
    in.lx = 0; in.ly = 0.3f; in.rx = 0; in.ry = -0.3f;   // ось Y: +90°
    auto o = d.Update(in); CHECK(std::fabs(AxisDiff(o.board_yaw, 0.f)) <= d.max_turn_rate * 0.05f + 1e-3f);
    CHECK(std::fabs(AxisDiff(o.board_yaw, 0.f)) > 0.4f);
}
// 8
TEST(skate_lateral_friction_aligned_kills_sideways_fast) {
    SkateDrive d; d.max_speed = 600.f; d.coast_decel = 60.f; auto in = In(0.1f);
    in.meas_valid = true; in.meas_vx = 300.f; in.meas_vy = 100.f;
    auto o = d.Update(in); in.meas_valid = false;
    for (int i = 0; i < 2; i++) o = d.Update(in);   // 0.3 с
    CHECK_NEAR(o.vy, 0.f, 1e-2); CHECK(o.vx > 280.f);
}
TEST(skate_lateral_friction_sideways_slides_monotonic) {
    SkateDrive d; d.max_speed = 600.f; auto in = In(0.1f);
    in.meas_valid = true; in.meas_vx = 0.f; in.meas_vy = 300.f;
    auto o = d.Update(in); in.meas_valid = false; float prev = Spd(o);
    for (int i = 0; i < 2; i++) { o = d.Update(in); CHECK(Spd(o) <= prev + 1e-3f); prev = Spd(o); }
    CHECK(o.vy > 100.f); CHECK(o.vy < 300.f);   // скользит, но трение есть
}
// 9
TEST(skate_slope_gravity) {
    const float th = 0.2f; SkateDrive d; d.max_speed = 600.f; d.coast_decel = 0.f; d.gravity = 1000.f;
    auto in = In(0.1f); in.nx = std::sin(th); in.nz = std::cos(th);   // спуск к +X
    auto o = d.Update(in); CHECK_NEAR(o.vx, 1000.f * std::cos(th) * std::sin(th) * 0.1f, 0.5);
    SkateDrive u; u.max_speed = 600.f; u.coast_decel = 0.f; u.gravity = 1000.f;
    in.nx = -std::sin(th); in.meas_valid = true; in.meas_vx = 100.f;   // подъём
    o = u.Update(in); CHECK_NEAR(o.vx, 100.f - 1000.f * std::cos(th) * std::sin(th) * 0.1f, 0.5);
    SkateDrive f; f.coast_decel = 0.f; in = In(0.1f); o = f.Update(in); CHECK_NEAR(o.vx, 0.f, 1e-3);
}
// 10
TEST(skate_speed_clamped_by_overspeed) {
    SkateDrive d; d.max_speed = 300.f; d.coast_decel = 0.f; d.gravity = 1000.f; d.overspeed = 1.5f;
    auto in = In(0.1f); in.nx = std::sin(0.5f); in.nz = std::cos(0.5f);
    SkateOut o; for (int i = 0; i < 20; i++) o = d.Update(in);
    CHECK_NEAR(o.vx, 450.f, 1e-2);
}
// 11
TEST(skate_sync_with_measured_velocity_after_wall_hit) {
    SkateDrive d; d.max_speed = 600.f; d.sync_margin = 40.f; d.coast_decel = 0.f; auto in = In(0.1f);
    in.meas_valid = true; in.meas_vx = 300.f; auto o = d.Update(in); CHECK_NEAR(o.vx, 300.f, 1e-2);   // подхват скорости при входе
    in.meas_vx = 0.f; o = d.Update(in); CHECK(Spd(o) <= 40.f + 1.f);
}
// 12
TEST(skate_upright_ground_takeoff_and_descent) {
    SkateDrive d = Fast(); auto in = In(0.05f); SkateOut o;
    for (int i = 0; i < 5; i++) o = d.Update(in); CHECK(o.upright >= 0.99f);
    in.grounded = false; in.height = 1.0f; in.vz = 100.f;
    for (int i = 0; i < 3; i++) o = d.Update(in); CHECK(o.upright <= 0.01f);   // руки рулят
    in.height = 2.0f; in.vz = -300.f; o = d.Update(in); CHECK(o.upright <= 0.01f);   // высоко — не выравниваем
    in.height = 0.3f; float prev = o.upright;
    for (int i = 0; i < 4; i++) { o = d.Update(in); CHECK(o.upright >= prev - 1e-4f); prev = o.upright; }
    CHECK(o.upright >= 0.99f);
}
// 13
TEST(skate_airborne_no_write_keeps_speed_and_updates_heading) {
    SkateDrive d = Fast(); d.coast_decel = 60.f; auto in = In(0.1f); in.stick_y = 1.f; d.Update(in); in.stick_y = 0;
    in.grounded = false; in.height = 1.f; in.vz = 0;
    SkateOut o; for (int i = 0; i < 5; i++) { o = d.Update(in); CHECK(!o.write); }
    in.lx = 0; in.ly = 0.3f; in.rx = 0; in.ry = -0.3f; o = d.Update(in); CHECK(!o.write);
    CHECK(std::fabs(AxisDiff(o.board_yaw, 0.f)) > 0.1f);   // курс обновляется в воздухе
    in = In(0.1f); in.stick_y = 0; o = d.Update(in); CHECK(o.write); CHECK(Spd(o) > 290.f);   // скорость сохранилась
}
// 14
TEST(skate_disallowed_or_invalid_resets_and_never_writes) {
    SkateDrive d; d.max_speed = 300.f; d.accel = 400.f; d.coast_decel = 0.f; auto in = In(0.1f); in.stick_y = 1.f;
    d.Update(in); d.Update(in);
    in.allow = false; CHECK(!d.Update(in).write);
    in.allow = true; in.riding = false; CHECK(!d.Update(in).write);
    in.riding = true; in.lx = NAN; CHECK(!d.Update(in).write);
    in.lx = 0.3f; auto o = d.Update(in); CHECK(o.write); CHECK_NEAR(o.vx, 40.f, 1e-2);   // разгон заново
}
// 15
TEST(skate_heading_defaults_to_aim_then_snaps_to_first_valid_hands) {
    SkateDrive d = Fast(); auto in = In(0.01f); in.lx = 0; in.ly = 0; in.rx = 0; in.ry = 0; in.aim_yaw_ue = 1.0f;
    auto o = d.Update(in); CHECK(!o.hands_valid); CHECK_NEAR(AxisDiff(o.board_yaw, 1.0f), 0.f, 1e-3);
    in.lx = 0.3f; in.rx = -0.3f; o = d.Update(in); CHECK(o.hands_valid);
    CHECK_NEAR(AxisDiff(o.board_yaw, 0.f), 0.f, 1e-3);   // без доворота, несмотря на dt=0.01
}
