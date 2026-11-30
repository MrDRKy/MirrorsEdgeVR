#include "harness.hpp"
#include "../core/visual_arm.hpp"
using namespace mevr;
// Кувырок с вращением (rig.pitch): руки поворачиваются вместе с камерой вокруг головы (та же ось и знак, что в EyeFrameFromRig)
static VisualArmTarget Arm(double pitch, int h = 1) {
    RigPose r; r.valid = true; r.pitch = pitch;
    Pose head; head.p = {0, 1.7f, 0}; head.q = {0, 0, 0, 1};
    Pose hand; hand.p = {0.2f, 1.4f, -0.4f}; hand.q = {0, 0, 0, 1};
    return VisualArmFromRig(r, head, hand, Vec3{0, 0, -1}, h);
}
TEST(visual_arm_roll_zero_pitch_unchanged) {
    const auto a = Arm(0);
    CHECK(a.valid);
    CHECK_NEAR(a.wrist.x, 0.2, 1e-6); CHECK_NEAR(a.wrist.y, 1.4, 1e-6); CHECK_NEAR(a.wrist.z, -0.4, 1e-6);
    CHECK_NEAR(a.fingers.z, -1, 1e-6);
}
TEST(visual_arm_roll_half_turn_flips_hand_about_head) {
    const auto a = Arm(3.14159265358979);   // полоборота вперёд: ось «вправо от взгляда» = +X, y и z меняют знак относительно головы
    CHECK(a.valid);
    CHECK_NEAR(a.head.y, 1.7, 1e-6);
    CHECK_NEAR(a.wrist.x, 0.2, 1e-5); CHECK_NEAR(a.wrist.y, 2.0, 1e-5); CHECK_NEAR(a.wrist.z, 0.4, 1e-5);
    CHECK_NEAR(a.fingers.z, 1, 1e-5);
}
TEST(visual_arm_roll_quarter_turn_matches_camera_sense) {
    const auto a = Arm(3.14159265358979 / 2);   // тот же знак, что у камеры: взгляд (0,0,-1) уходит вниз (0,-1,0)
    CHECK_NEAR(a.fingers.y, -1, 1e-5); CHECK_NEAR(a.fingers.z, 0, 1e-5);
    CHECK_NEAR(a.wrist.y - a.head.y, -0.4, 1e-5); CHECK_NEAR(a.wrist.z - a.head.z, 0.3, 1e-5);
}
TEST(visual_arm_roll_keeps_distance_to_head) {
    for (double p : {0.4, 1.9, 4.0}) {
        const auto a = Arm(p, 0);
        const double d = std::sqrt(std::pow(a.wrist.x - a.head.x, 2) + std::pow(a.wrist.y - a.head.y, 2) + std::pow(a.wrist.z - a.head.z, 2));
        CHECK_NEAR(d, std::sqrt(0.04 + 0.09 + 0.16), 1e-5);
    }
}

// Взгляд вниз: курс от горизонтали взгляда плывёт, за вертикалью разворачивается на 180° — ось кувырка берётся от «верха» головы и не прыгает
static Quat Qx(double a) { return Quat{(float)std::sin(a / 2), 0, 0, (float)std::cos(a / 2)}; }
TEST(roll_axis_stable_when_looking_down_past_vertical) {
    RigPose r; r.valid = true;
    Pose a, b; a.q = Qx(-85 * 3.14159265358979 / 180); b.q = Qx(-95 * 3.14159265358979 / 180);   // до и за вертикалью
    const auto x = RollAxis(r, a), y = RollAxis(r, b);
    CHECK(x.x * y.x + x.z * y.z > 0.99);
    CHECK_NEAR(std::fabs(x.x), 1, 1e-4);   // голова смотрит вдоль -Z: ось «вправо» = +X
}
TEST(roll_axis_fixed_is_used_as_is) {
    RigPose r; r.valid = true; r.axisFixed = true; r.axx = 0; r.axz = 1;
    Pose h; h.q = {0, 0, 0, 1};
    const auto x = RollAxis(r, h);
    CHECK_NEAR(x.x, 0, 1e-9); CHECK_NEAR(x.z, 1, 1e-9);
}
