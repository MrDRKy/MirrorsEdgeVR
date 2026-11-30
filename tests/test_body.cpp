#include <cmath>
#include "../core/body_follow.hpp"
#include "harness.hpp"
using namespace mevr;

namespace {
struct Sim {
    BodyFollow bf;
    Vec2 pawn;
    float wall_x = 1e9f;   // персонаж не может зайти за x > wall_x
    float yaw = 0;
    Sim(float lean_max = 15, float max_step = 60) : bf(100.f, lean_max, max_step) {}
    BodyFollowOut Step(Vec2 head_m) {
        BodyFollowIn in; in.head_room_m = head_m; in.room_yaw = yaw; in.pawn_xy_uu = pawn;
        BodyFollowOut o = bf.Update(in);
        pawn.x += o.desired_move_uu.x; pawn.y += o.desired_move_uu.y;
        if (pawn.x > wall_x) pawn.x = wall_x;           // игра применила коллизию
        return o;
    }
};
}  // namespace

TEST(body_free_walk_pawn_matches_head) {
    Sim s; s.bf.Recenter(s.pawn, {0, 0}, 0);
    BodyFollowOut o;
    for (int i = 1; i <= 5; ++i) o = s.Step({0.1f * i, 0});
    for (int i = 0; i < 3; ++i) o = s.Step({0.5f, 0});
    CHECK_NEAR(s.pawn.x, 50, 0.1); CHECK_NEAR(s.pawn.y, 0, 0.1);
    CHECK_NEAR(o.camera_lean_uu.x, 0, 0.1);
    CHECK(!o.blocked);
}
TEST(body_return_to_start_leaves_no_residual) {
    Sim s; s.bf.Recenter(s.pawn, {0, 0}, 0);
    for (int i = 1; i <= 5; ++i) s.Step({0.1f * i, 0.05f * i});
    BodyFollowOut o;
    for (int i = 5; i >= 0; --i) o = s.Step({0.1f * i, 0.05f * i});
    for (int i = 0; i < 3; ++i) o = s.Step({0, 0});
    CHECK_NEAR(s.pawn.x, 0, 0.1); CHECK_NEAR(s.pawn.y, 0, 0.1);
    CHECK_NEAR(o.camera_lean_uu.x, 0, 0.1); CHECK_NEAR(o.camera_lean_uu.y, 0, 0.1);
}
TEST(body_room_yaw_rotates_motion) {
    Sim s; s.yaw = kPi / 2; s.bf.Recenter(s.pawn, {0, 0}, s.yaw);
    for (int i = 1; i <= 5; ++i) s.Step({0.1f * i, 0});
    for (int i = 0; i < 3; ++i) s.Step({0.5f, 0});
    CHECK_NEAR(s.pawn.x, 0, 0.2); CHECK_NEAR(s.pawn.y, 50, 0.2);
}
TEST(body_wall_blocks_and_lean_is_clamped) {
    Sim s(15, 60); s.wall_x = 20; s.bf.Recenter(s.pawn, {0, 0}, 0);
    BodyFollowOut o;
    for (int i = 1; i <= 5; ++i) o = s.Step({0.1f * i, 0});
    for (int i = 0; i < 3; ++i) o = s.Step({0.5f, 0});
    CHECK_NEAR(s.pawn.x, 20, 1e-3);
    CHECK_NEAR(o.camera_lean_uu.x, 15, 0.1);   // остаток 30 > lean_max 15
    CHECK(o.blocked);
}
TEST(body_wall_small_residual_is_not_blocked_and_recovers) {
    Sim s(15, 60); s.wall_x = 20; s.bf.Recenter(s.pawn, {0, 0}, 0);
    BodyFollowOut o;
    for (int i = 0; i < 3; ++i) o = s.Step({0.3f, 0});   // голова на 30, стена на 20: остаток 10
    CHECK_NEAR(o.camera_lean_uu.x, 10, 0.1);
    CHECK(!o.blocked);
    for (int i = 0; i < 3; ++i) o = s.Step({0.1f, 0});   // назад до 10
    CHECK_NEAR(s.pawn.x, 10, 0.1);
    CHECK_NEAR(o.camera_lean_uu.x, 0, 0.1);
    CHECK(!o.blocked);
}
TEST(body_external_move_does_not_pull_pawn_back) {
    Sim s; s.bf.Recenter(s.pawn, {0, 0}, 0);
    s.pawn.x += 100;                     // игра двинула персонажа стиком
    s.bf.AddExternalMove({100, 0});
    BodyFollowOut o = s.Step({0, 0});
    CHECK_NEAR(o.desired_move_uu.x, 0, 0.1);
    CHECK_NEAR(o.camera_lean_uu.x, 0, 0.1);
    CHECK_NEAR(s.pawn.x, 100, 0.1);
}
TEST(body_tracking_jump_is_rate_limited) {
    Sim s(15, 60); s.bf.Recenter(s.pawn, {0, 0}, 0);
    BodyFollowOut o = s.Step({5.0f, 0});   // скачок на 5 м
    CHECK(std::hypot(o.desired_move_uu.x, o.desired_move_uu.y) <= 60.01);
}
TEST(body_recenter_removes_pending_offset) {
    Sim s; s.bf.Recenter(s.pawn, {0, 0}, 0);
    for (int i = 1; i <= 5; ++i) s.Step({0.1f * i, 0});
    s.bf.Recenter(s.pawn, {0.5f, 0}, 0);
    BodyFollowOut o = s.Step({0.5f, 0});
    CHECK_NEAR(o.desired_move_uu.x, 0, 0.1);
}
