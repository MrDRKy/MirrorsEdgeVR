#include "harness.hpp"
#include "../core/rig_eye.hpp"
using namespace mevr;
TEST(rig_eye_identity_rig_maps_stage_to_ue_axes) {
    RigPose r; r.valid = true;
    Pose eye; eye.p = {0, 1.7f, 0}; eye.q = {0, 0, 0, 1};
    EyeFrame f; CHECK(EyeFrameFromRig(r, eye, &f));
    CHECK_NEAR(f.pos.x, 0, 1e-3); CHECK_NEAR(f.pos.y, 0, 1e-3); CHECK_NEAR(f.pos.z, 170, 1e-3);
    CHECK_NEAR(f.fwd.x, 1, 1e-5); CHECK_NEAR(f.fwd.y, 0, 1e-5); CHECK_NEAR(f.up.z, 1, 1e-5); CHECK_NEAR(f.right.y, 1, 1e-5);
}
TEST(rig_eye_origin_translates_in_ue_units) {
    RigPose r; r.valid = true; r.ox = 2; r.oy = 0.5; r.oz = -3;   // trav: x вправо, z назад
    Pose eye; eye.p = {0, 1.0f, 0}; eye.q = {0, 0, 0, 1};
    EyeFrame f; CHECK(EyeFrameFromRig(r, eye, &f));
    CHECK_NEAR(f.pos.x, 300, 1e-3); CHECK_NEAR(f.pos.y, 200, 1e-3); CHECK_NEAR(f.pos.z, 150, 1e-3);   // UE.X=−z·100, UE.Y=x·100, UE.Z=y·100
}
TEST(rig_eye_yaw_rotates_view_about_up) {
    RigPose r; r.valid = true; r.yaw = 3.14159265358979 / 2;   // +90° по vrtest: вперёд (−Z) -> (−X)? x'=x cos−z sin, z'=x sin+z cos
    Pose eye; eye.p = {0, 1.7f, 0}; eye.q = {0, 0, 0, 1};
    EyeFrame f; CHECK(EyeFrameFromRig(r, eye, &f));
    // вперёд (0,0,−1) -> (+1,0,0) в trav -> UE (0,+1,0)
    CHECK_NEAR(f.fwd.x, 0, 1e-5); CHECK_NEAR(f.fwd.y, 1, 1e-5);
    // позиция глаза вне оси поворачивается вместе с ригом
    Pose e2 = eye; e2.p = {1, 1.7f, 0};
    EyeFrame g; CHECK(EyeFrameFromRig(r, e2, &g));
    CHECK_NEAR(g.pos.x, -100, 1e-2);
}
TEST(rig_eye_invalid_rig_rejected) {
    RigPose r; Pose eye; eye.q = {0, 0, 0, 1}; EyeFrame f;
    CHECK(!EyeFrameFromRig(r, eye, &f));
}
TEST(rig_eye_roll_pitch_flips_view_forward_about_right_axis) {   // кувырок с вращением: тангаж вперёд вокруг оси «вправо» рига
    const double pi = 3.14159265358979;
    Pose eye; eye.p = {0, 1.7f, 0}; eye.q = {0, 0, 0, 1};
    RigPose r; r.valid = true; EyeFrame f0; CHECK(EyeFrameFromRig(r, eye, &f0));
    r.pitch = pi / 2; EyeFrame f; CHECK(EyeFrameFromRig(r, eye, &f));
    CHECK_NEAR(f.fwd.x, 0, 1e-5); CHECK_NEAR(f.fwd.z, -1, 1e-5);   // взгляд вниз
    CHECK_NEAR(f.up.x, 1, 1e-5); CHECK_NEAR(f.right.y, 1, 1e-5);   // верх смотрит вперёд, правая ось не меняется
    CHECK_NEAR(f.pos.z, f0.pos.z, 1e-4);                           // позиция головы не уезжает
    r.pitch = 2 * pi; EyeFrame g; CHECK(EyeFrameFromRig(r, eye, &g));
    CHECK_NEAR(g.fwd.x, f0.fwd.x, 1e-5); CHECK_NEAR(g.up.z, f0.up.z, 1e-5);   // полный оборот = исходный вид
    r.pitch = pi / 2; r.yaw = pi / 2; EyeFrame h; CHECK(EyeFrameFromRig(r, eye, &h));   // ось поворачивается вместе с курсом
    CHECK_NEAR(h.fwd.z, -1, 1e-5); CHECK_NEAR(h.up.y, 1, 1e-5);
}
TEST(rig_eye_roll_axis_is_perpendicular_to_gaze_not_body) {   // взгляд вбок от тела: кувырок всё равно «вперёд по взгляду»
    const double pi = 3.14159265358979; const float s = (float)std::sqrt(0.5);
    Pose eye; eye.p = {0, 1.7f, 0}; eye.q = {0, s, 0, s};   // голова повёрнута на +90° вокруг вертикали: взгляд (−1,0,0) в trav
    RigPose r; r.valid = true; r.pitch = pi / 2; EyeFrame f; CHECK(EyeFrameFromRig(r, eye, &f));
    CHECK_NEAR(f.fwd.z, -1, 1e-4);   // взгляд ушёл вниз (UE Z вверх)
    r.pitch = pi; EyeFrame g; CHECK(EyeFrameFromRig(r, eye, &g));
    CHECK_NEAR(g.fwd.x, 0, 1e-4); CHECK_NEAR(g.fwd.y, 1, 1e-4);   // на половине оборота взгляд развёрнут назад по тому же горизонтальному направлению
}
