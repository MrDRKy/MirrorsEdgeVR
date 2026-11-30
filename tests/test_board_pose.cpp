#include "harness.hpp"
#include "../src/shared/skate/board_pose.hpp"
#include "../core/body_drive.hpp"
using namespace mevr;
namespace {
BoardPoseIn In(unsigned st) {
    BoardPoseIn i; i.state = st; i.head[0] = 1.f; i.head[1] = 1.7f; i.head[2] = -2.f; i.dir_x = 1.f; i.dir_z = 0.f;
    i.hand_pos[0][0] = 0.8f; i.hand_pos[0][1] = 1.0f; i.hand_pos[0][2] = -2.2f; i.hand_pos[1][0] = 1.3f; i.hand_pos[1][1] = 1.1f; i.hand_pos[1][2] = -2.1f;
    i.hand_aim[0][0] = 0; i.hand_aim[0][2] = -1.f; i.hand_aim[1][0] = 1.f; i.hand_aim[1][2] = 0; i.floor_y = 0.f; return i;
}
float Dot(const float* a, const float* b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
void Ortho(const BoardPoseOut& o) {
    CHECK_NEAR(Dot(o.f, o.f), 1.f, 1e-4); CHECK_NEAR(Dot(o.u, o.u), 1.f, 1e-4); CHECK_NEAR(Dot(o.r, o.r), 1.f, 1e-4);
    CHECK_NEAR(Dot(o.f, o.u), 0.f, 1e-4); CHECK_NEAR(Dot(o.f, o.r), 0.f, 1e-4); CHECK_NEAR(Dot(o.u, o.r), 0.f, 1e-4);
    const float cx = o.f[1] * o.u[2] - o.f[2] * o.u[1], cy = o.f[2] * o.u[0] - o.f[0] * o.u[2], cz = o.f[0] * o.u[1] - o.f[1] * o.u[0];
    CHECK_NEAR(cx, o.r[0], 1e-4); CHECK_NEAR(cy, o.r[1], 1e-4); CHECK_NEAR(cz, o.r[2], 1e-4);   // r = f×u
}
}
TEST(board_pose_p1_stowed_invisible) { CHECK(!BoardPose(In(0)).visible); }
TEST(board_pose_p2_in_hand_follows_hand_aim) {
    auto o = BoardPose(In(1)); // hand 0 → не выбрана
    BoardPoseIn a = In(1); a.hand = 1; o = BoardPose(a);
    CHECK(o.visible); CHECK_NEAR(o.p[0], 0.8f, 1e-5); CHECK_NEAR(o.p[1], 1.0f, 1e-5); CHECK_NEAR(o.p[2], -2.2f, 1e-5);
    CHECK_NEAR(o.f[2], -1.f, 1e-4); Ortho(o);
    BoardPoseIn b = In(1); b.hand = 2; o = BoardPose(b); CHECK_NEAR(o.p[0], 1.3f, 1e-5); CHECK_NEAR(o.f[0], 1.f, 1e-4); Ortho(o);
}
TEST(board_pose_p3_riding_and_air_under_head_on_floor) {
    for (unsigned st : {3u, 4u}) {
        BoardPoseIn a = In(st); a.floor_y = 0.1f; auto o = BoardPose(a);
        CHECK(o.visible); CHECK_NEAR(o.p[0], 1.f, 1e-5); CHECK_NEAR(o.p[2], -2.f, 1e-5); CHECK_NEAR(o.p[1], 0.1f + kBoardRideHeight, 1e-5);
        CHECK_NEAR(o.f[0], 1.f, 1e-4); CHECK_NEAR(o.f[1], 0.f, 1e-4); CHECK_NEAR(o.u[1], 1.f, 1e-4); Ortho(o);
    }
}
TEST(board_pose_p4_placing_blends_hand_to_ground) {
    BoardPoseIn a = In(2); a.hand = 1; a.place_t = 0.f; auto o0 = BoardPose(a);
    CHECK_NEAR(o0.p[1], 1.0f, 1e-5); CHECK_NEAR(o0.p[0], 0.8f, 1e-5);
    a.place_t = 1.f; auto o1 = BoardPose(a); CHECK_NEAR(o1.p[1], kBoardRideHeight, 1e-5); CHECK_NEAR(o1.p[0], 1.f, 1e-5); CHECK_NEAR(o1.f[0], 1.f, 1e-4);
    float prev = o0.p[1];
    for (int i = 1; i <= 10; i++) { a.place_t = i / 10.f; auto o = BoardPose(a); CHECK(o.p[1] <= prev + 1e-5f); prev = o.p[1]; Ortho(o); }
    CHECK_NEAR(prev, kBoardRideHeight, 1e-5);
}
TEST(board_pose_p5_degenerate_dir_falls_back_to_head_forward) {
    BoardPoseIn a = In(3); a.dir_x = 0; a.dir_z = 0; a.head_fwd_x = 0; a.head_fwd_z = -1.f; auto o = BoardPose(a);
    CHECK_NEAR(o.f[2], -1.f, 1e-4); Ortho(o);
}
TEST(board_pose_p6_nan_is_invisible) {
    BoardPoseIn a = In(3); a.head[0] = NAN; CHECK(!BoardPose(a).visible);
    BoardPoseIn b = In(1); b.hand = 1; b.hand_pos[0][1] = NAN; CHECK(!BoardPose(b).visible);
    BoardPoseIn c = In(3); c.dir_x = INFINITY; c.head_fwd_x = 0; c.head_fwd_z = -1.f; auto oc = BoardPose(c); CHECK(oc.visible); CHECK_NEAR(oc.f[2], -1.f, 1e-4);   // битый курс → курс головы
    c.head_fwd_x = NAN; CHECK(!BoardPose(c).visible);   // и курс головы битый → не рисуем
}
TEST(board_pose_p7_stage_dir_from_world_roundtrip) {
    for (float ref = -2.f; ref <= 2.f; ref += 0.7f) for (float base = -3.f; base <= 3.f; base += 0.9f) for (float yaw = -3.f; yaw < 3.2f; yaw += 0.8f) {
        float dx = 0, dz = 0; CHECK(StageDirFromWorld(std::cos(yaw), std::sin(yaw), ref, base, &dx, &dz));
        const BodyFollowOut w = BodyFollow(dx, dz, ref, base, 1.f, 1e9f);
        CHECK_NEAR(w.dx, std::cos(yaw), 1e-4); CHECK_NEAR(w.dy, std::sin(yaw), 1e-4);
    }
    float a, b; CHECK(!StageDirFromWorld(NAN, 0, 0, 0, &a, &b)); CHECK(!StageDirFromWorld(0, 0, 0, 0, &a, &b));
}
