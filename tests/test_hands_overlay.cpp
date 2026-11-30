#include "harness.hpp"
#include "../host/hands_overlay.hpp"
namespace {
using namespace mevr;
EyeDraw Eye(float l, float r, float u, float d, Quat q = {0, 0, 0, 1}) { EyeDraw e; e.pose = {{0, 0, 0}, q}; e.left = l; e.right = r; e.up = u; e.down = d; return e; }
const float kQ = 0.78539816f;   // 45°
}
TEST(hands_proj_center_and_edges_symmetric_fov) {
    const EyeDraw e = Eye(-kQ, kQ, kQ, -kQ); float x = 9, y = 9;
    CHECK(ProjectPoint(e, {0, 0, -1}, &x, &y)); CHECK_NEAR(x, 0, 1e-5); CHECK_NEAR(y, 0, 1e-5);
    CHECK(ProjectPoint(e, {1, 0, -1}, &x, &y)); CHECK_NEAR(x, 1, 1e-5);
    CHECK(ProjectPoint(e, {-1, 0, -1}, &x, &y)); CHECK_NEAR(x, -1, 1e-5);
    CHECK(ProjectPoint(e, {0, 1, -1}, &x, &y)); CHECK_NEAR(y, 1, 1e-5);
    CHECK(ProjectPoint(e, {0, -1, -2}, &x, &y)); CHECK_NEAR(y, -0.5, 1e-5);
}
TEST(hands_proj_behind_camera_rejected) { float x, y; CHECK(!ProjectPoint(Eye(-kQ, kQ, kQ, -kQ), {0, 0, 1}, &x, &y)); }
TEST(hands_proj_asymmetric_fov_edges) {
    const EyeDraw e = Eye(-0.5f, 0.8f, 0.6f, -0.9f); float x, y;
    CHECK(ProjectPoint(e, {std::tan(0.8f), 0, -1}, &x, &y)); CHECK_NEAR(x, 1, 1e-5);
    CHECK(ProjectPoint(e, {std::tan(-0.5f), 0, -1}, &x, &y)); CHECK_NEAR(x, -1, 1e-5);
    CHECK(ProjectPoint(e, {0, std::tan(0.6f), -1}, &x, &y)); CHECK_NEAR(y, 1, 1e-5);
    CHECK(ProjectPoint(e, {0, std::tan(-0.9f), -1}, &x, &y)); CHECK_NEAR(y, -1, 1e-5);
}
TEST(hands_view_follows_eye_pose_and_rotation) {
    EyeDraw e = Eye(-kQ, kQ, kQ, -kQ, FromAxisAngle({0, 1, 0}, 1.57079633f));   // повернут влево на 90°: смотрит в -X
    e.pose.p = {1, 1.5f, 2}; float x, y;
    CHECK(ProjectPoint(e, {0, 1.5f, 2}, &x, &y)); CHECK_NEAR(x, 0, 1e-4); CHECK_NEAR(y, 0, 1e-4);
    CHECK(ProjectPoint(e, {0, 1.5f, 1}, &x, &y)); CHECK(x > 0.9f);   // справа от оси взгляда (+x в кадре) — это мировая -Z при взгляде в -X
    CHECK(!ProjectPoint(e, {3, 1.5f, 2}, &x, &y));
}
TEST(hands_axes_forward_along_aim_up_toward_world_up) {
    HandDraw h; h.aim = {0, 0, -1}; Vec3 r, u, b;
    HandsOverlay::HandAxes(h, &r, &u, &b);
    CHECK_NEAR(r.x, 1, 1e-5); CHECK_NEAR(u.y, 1, 1e-5); CHECK_NEAR(b.z, 1, 1e-5);
    h.aim = {0, 1, 0};   // вертикально вверх — запасной «право» вместо NaN
    HandsOverlay::HandAxes(h, &r, &u, &b);
    CHECK(std::isfinite(r.x + r.y + r.z + u.x + u.y + u.z)); CHECK_NEAR(HDot(r, r), 1, 1e-4); CHECK_NEAR(HDot(u, b), 0, 1e-4);
}
TEST(hands_box_world_places_center_in_hand_frame) {
    const Mat4 m = BoxWorld({1, 0, 0}, {0, 1, 0}, {0, 0, 1}, {1, 2, 3}, {0, 0, -0.1f}, {0.1f, 0.2f, 0.3f});
    CHECK_NEAR(m.m[3][0], 1, 1e-6); CHECK_NEAR(m.m[3][1], 2, 1e-6); CHECK_NEAR(m.m[3][2], 2.9, 1e-6);
    CHECK_NEAR(m.m[0][0], 0.1, 1e-6); CHECK_NEAR(m.m[1][1], 0.2, 1e-6); CHECK_NEAR(m.m[2][2], 0.3, 1e-6);
}
