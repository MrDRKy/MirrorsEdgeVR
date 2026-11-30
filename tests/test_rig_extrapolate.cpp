#include "harness.hpp"
#include "../core/drive_mail.hpp"
using namespace mevr;
TEST(rig_extrapolation_moves_rig_by_velocity_and_age) {
    RigPose r;r.valid=true;r.ox=1;r.oz=-2;r.oy=1.5;
    ExtrapolateRig(r,8.0f,-4.0f,0.020);
    CHECK_NEAR(r.ox,1.16,1e-6);CHECK_NEAR(r.oz,-2.08,1e-6);CHECK_NEAR(r.oy,1.5,1e-9);
}
TEST(rig_extrapolation_caps_age_and_ignores_negative) {
    RigPose r;r.valid=true;
    ExtrapolateRig(r,10.0f,0.0f,0.200);CHECK_NEAR(r.ox,0.35,1e-6);
    RigPose s;s.valid=true;ExtrapolateRig(s,10.0f,10.0f,-0.01);CHECK_NEAR(s.ox,0,1e-12);CHECK_NEAR(s.oz,0,1e-12);
}
