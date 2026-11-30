#include "harness.hpp"
#include "../src/shared/gestures/traversal.hpp"
// D41: поза глайда (Т) не должна узнаваться на арм-свинге бега; Т — должна.
namespace {
trav::Input Pose(double lx, double ly, double lz, double rx, double ry, double rz) {
    trav::Input in; in.head = {0, 1.7, 0}; in.fx = 0; in.fz = -1;   // вправо = +X
    in.hand[0].pos = {lx, ly, lz}; in.hand[1].pos = {rx, ry, rz};
    return in;
}
}
TEST(glide_pose_T_pose_recognized) {
    trav::World w; trav::Params p; trav::Traversal t(p, &w); CHECK(t.glidePoseNow(Pose(-0.6, 1.5, -0.1, 0.6, 1.5, -0.1)));
}
TEST(glide_pose_arm_swing_not_recognized) {
    trav::World w; trav::Params p; trav::Traversal t(p, &w);
    for (int k = 0; k < 20; ++k) {   // руки у корпуса, чередуются вперёд/назад, ширина плеч
        const double ph = k * 0.3, z = 0.35 * std::sin(ph);
        CHECK(!t.glidePoseNow(Pose(-0.25, 1.15, -z, 0.25, 1.15, z)));
    }
}
TEST(glide_pose_hands_close_or_high_not_recognized) {
    trav::World w; trav::Params p; trav::Traversal t(p, &w);
    CHECK(!t.glidePoseNow(Pose(-0.3, 1.5, -0.1, 0.3, 1.5, -0.1)));    // ближе 0.9 м
    CHECK(!t.glidePoseNow(Pose(-0.6, 1.0, -0.1, 0.6, 1.0, -0.1)));    // ниже головы на 0.7 > 0.6
    CHECK(!t.glidePoseNow(Pose(-0.6, 1.5, -0.1, 0.6, 1.0, -0.1)));    // крен
}
