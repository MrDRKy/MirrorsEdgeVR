#include "harness.hpp"
#include "../core/pawn_drive.hpp"
using namespace mevr;
namespace {
PawnDriveIn In(float sx, float sy, float yaw_ue) {
    PawnDriveIn i; i.stick_x = sx; i.stick_y = sy; i.aim_yaw_ue = yaw_ue; i.walking = true; i.allow = true; i.dt = 1.f; return i;
}
}
TEST(pawn_drive_forward_follows_aim_yaw) {
    PawnDrive d; d.max_speed = 400.f; d.accel = 1e9f; d.comp = 1.f;
    auto o = d.Update(In(0, 1, 0)); CHECK(o.write); CHECK_NEAR(o.vx, 400.f, 1e-2); CHECK_NEAR(o.vy, 0.f, 1e-2);
    PawnDrive e; e.max_speed = 400.f; e.accel = 1e9f; e.comp = 1.f;
    o = e.Update(In(0, 1, 1.5707963f)); CHECK_NEAR(o.vx, 0.f, 1e-1); CHECK_NEAR(o.vy, 400.f, 1e-1);
}
TEST(pawn_drive_stick_right_is_ue_right) {
    PawnDrive d; d.max_speed = 400.f; d.accel = 1e9f; d.comp = 1.f;
    auto o = d.Update(In(1, 0, 0)); CHECK_NEAR(o.vx, 0.f, 1e-2); CHECK_NEAR(o.vy, 400.f, 1e-2);
}
TEST(pawn_drive_zero_stick_stops_and_length_clamped) {
    PawnDrive d; d.max_speed = 400.f; d.accel = 1e9f; d.comp = 1.f;
    auto o = d.Update(In(1, 1, 0)); CHECK_NEAR(std::sqrt(o.vx * o.vx + o.vy * o.vy), 400.f, 1e-1);
    o = d.Update(In(0, 0, 0)); CHECK(o.write); CHECK_NEAR(o.vx, 0.f, 1e-3); CHECK_NEAR(o.vy, 0.f, 1e-3);
}
TEST(pawn_drive_accel_limits_speed_change) {
    PawnDrive d; d.max_speed = 400.f; d.accel = 1000.f; d.comp = 1.f;
    auto in = In(0, 1, 0); in.dt = 0.1f;
    auto o = d.Update(in); CHECK_NEAR(o.vx, 100.f, 1e-2);
    o = d.Update(in); CHECK_NEAR(o.vx, 200.f, 1e-2);
}
TEST(pawn_drive_comp_scales_command_not_state) {
    PawnDrive d; d.max_speed = 400.f; d.accel = 1e9f; d.comp = 1.12f;
    auto o = d.Update(In(0, 1, 0)); CHECK_NEAR(o.vx, 448.f, 1e-1);
}
TEST(pawn_drive_disallowed_or_invalid_resets_and_never_writes) {
    PawnDrive d; d.max_speed = 400.f; d.accel = 1000.f; d.comp = 1.f;
    auto in = In(0, 1, 0); in.dt = 0.2f;
    d.Update(in); d.Update(in);
    in.allow = false; CHECK(!d.Update(in).write);
    in.allow = true; in.walking = false; CHECK(!d.Update(in).write);
    in.walking = true; in.aim_yaw_ue = NAN; CHECK(!d.Update(in).write);
    in.aim_yaw_ue = 0; auto o = d.Update(in); CHECK(o.write); CHECK_NEAR(o.vx, 200.f, 1e-2);   // разгон начался заново
}
