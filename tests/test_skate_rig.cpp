#include "harness.hpp"
#include "../src/shared/skate/skate_rig.hpp"
using namespace mevr;
using S = SkateBoardState;
namespace {
SkateRigIn In(float dt = 0.05f) { SkateRigIn i; i.allow = true; i.grounded = true; i.dt = dt; i.hl[0] = 0.3f; i.hl[1] = -0.3f; i.hr[0] = 0.3f; i.hr[1] = 0.3f; return i; }
void AtSlotL(SkateRigIn& i) { i.hl[0] = -0.20f; i.hl[1] = -0.20f; i.hl[2] = -0.30f; }
SkateRigOut PickLeft(SkateRig& r) { auto in = In(); AtSlotL(in); r.Update(in); in.grip_l = true; return r.Update(in); }
// берём доску, отводим руку (вперёд, у груди), отпускаем грип; grounded задаёт место отпускания
SkateRigOut ReleaseAway(SkateRig& r, bool grounded) {
    PickLeft(r); auto in = In(); in.grip_l = true; in.grounded = grounded; r.Update(in);
    in.grip_l = false; return r.Update(in);
}
}
TEST(skate_rig_r1_slot_geometry_follows_body_yaw) {
    SkateRig r; auto in = In(); AtSlotL(in); auto o = r.Update(in);
    CHECK_NEAR(o.l_slot_dist, 0.f, 1e-3); CHECK_NEAR(o.r_slot_dist, std::sqrt(0.5f * 0.5f + 0.1f * 0.1f + 0.3f * 0.3f), 1e-3);
    SkateRig q; in = In(); in.body_yaw = 1.57079633f; in.hl[0] = 0.20f; in.hl[1] = -0.20f; in.hl[2] = -0.30f;   // тело повёрнуто на +90°
    o = q.Update(in); CHECK_NEAR(o.l_slot_dist, 0.f, 1e-3);
    SkateRig p; in = In(); in.hr[0] = -0.20f; in.hr[1] = 0.20f; in.hr[2] = -0.30f; o = p.Update(in); CHECK_NEAR(o.r_slot_dist, 0.f, 1e-3);   // правый слот зеркален
}
TEST(skate_rig_r2_pickup_from_slot_consumes_grip) {
    SkateRig r; auto o = PickLeft(r);
    CHECK(o.board.state == S::InHand); CHECK(o.board.consume_grip_l); CHECK(!o.write);
}
TEST(skate_rig_r3_grab_available_blocks_pickup) {
    SkateRig r; auto in = In(); AtSlotL(in); in.grab_l = true; r.Update(in); in.grip_l = true;
    auto o = r.Update(in); CHECK(o.board.state == S::Stowed); CHECK(!o.board.consume_grip_l);
}
TEST(skate_rig_r4_drive_writes_only_when_riding) {
    SkateRig r; auto o = ReleaseAway(r, true); CHECK(o.board.state == S::Placing); CHECK(!o.write);
    auto in = In(); in.hl[0] = 0.3f; in.hl[1] = 0; in.hr[0] = -0.3f; in.hr[1] = 0; in.stick_y = 1.f;   // ось рук вдоль X
    for (int i = 0; i < 8; i++) { o = r.Update(in); }
    CHECK(o.board.state == S::Riding); CHECK(o.write); CHECK(o.drive.vx > 0.f);
    in.dismount = true; o = r.Update(in); CHECK(o.board.state == S::Stowed); CHECK(!o.write);
}
TEST(skate_rig_r5_air_release_no_write_in_air) {
    SkateRig r; ReleaseAway(r, false); auto in = In(); in.grounded = false; in.height = 1.f; SkateRigOut o;
    for (int i = 0; i < 8; i++) o = r.Update(in);
    CHECK(o.board.state == S::Air); CHECK(!o.write);
    in.grounded = true; for (int i = 0; i < 4; i++) o = r.Update(in); CHECK(o.board.state == S::Riding); CHECK(o.write);
}
TEST(skate_rig_r6_not_allowed_is_inert) {
    SkateRig r; PickLeft(r); auto in = In(); in.allow = false; AtSlotL(in); auto o = r.Update(in);
    CHECK(o.board.state == S::Stowed); CHECK(!o.write); CHECK(!o.board.consume_grip_l);
}
TEST(skate_rig_r7_hands_steer_drive_heading) {
    SkateRig r; ReleaseAway(r, true); auto in = In();
    in.hl[0] = 0; in.hl[1] = 0.3f; in.hr[0] = 0; in.hr[1] = -0.3f; in.stick_y = 1.f;   // ось рук вдоль Y
    SkateRigOut o; for (int i = 0; i < 12; i++) o = r.Update(in);
    CHECK(o.write); CHECK(std::fabs(std::sin(o.drive.board_yaw)) > 0.9f);
}
