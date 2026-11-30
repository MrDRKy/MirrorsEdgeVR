#include "harness.hpp"
#include "../core/hand_calibration.hpp"
#include "../core/visual_arm.hpp"
#include "../core/controller_arm.hpp"
#include <limits>
using namespace mevr;
TEST(arm_controls_parse_defaults_limits_and_reject_invalid_values) {
    auto defaults=ParseHandCalibration("");CHECK_NEAR(defaults.shoulderHeightCm,0,1e-6);CHECK_NEAR(defaults.ikSpeedScale,1,1e-6);
    auto p=ParseHandCalibration("arms.shoulderHeight_cm=8\narms.ikSpeed_pct=175\n");
    CHECK_NEAR(p.shoulderHeightCm,8,1e-6);CHECK_NEAR(p.ikSpeedScale,1.75,1e-6);
    p=ParseHandCalibration("arms.shoulderHeight_cm=-100\narms.ikSpeed_pct=10000\n");
    CHECK_NEAR(p.shoulderHeightCm,-15,1e-6);CHECK_NEAR(p.ikSpeedScale,3,1e-6);
    p=ParseHandCalibration("arms.shoulderHeight_cm=100\narms.ikSpeed_pct=-9\n");
    CHECK_NEAR(p.shoulderHeightCm,15,1e-6);CHECK_NEAR(p.ikSpeedScale,.25,1e-6);
    p=ParseHandCalibration("arms.shoulderHeight_cm=nan\narms.ikSpeed_pct=inf\n");
    CHECK_NEAR(p.shoulderHeightCm,0,1e-6);CHECK_NEAR(p.ikSpeedScale,1,1e-6);
}
TEST(arm_height_changes_only_shared_visual_shoulder_vertical_position) {
    RigPose rig;rig.valid=true;rig.yaw=.7;rig.ox=3;rig.oy=2;rig.oz=-1;
    Pose head{},hand{};head.p={0,1.7f,0};hand.p={.3f,1.2f,-.4f};head.q=hand.q={0,0,0,1};
    for(int h=0;h<2;++h){
        auto a=VisualArmFromRig(rig,head,hand,{0,0,-1},h),b=VisualArmFromRig(rig,head,hand,{0,0,-1},h,8);
        CHECK(a.valid&&b.valid);CHECK_NEAR(b.shoulder.y-a.shoulder.y,.08,1e-6);
        CHECK_NEAR(b.shoulder.x,a.shoulder.x,1e-6);CHECK_NEAR(b.shoulder.z,a.shoulder.z,1e-6);
        CHECK_NEAR(b.wrist.x,a.wrist.x,1e-6);CHECK_NEAR(b.wrist.y,a.wrist.y,1e-6);CHECK_NEAR(b.wrist.z,a.wrist.z,1e-6);
        CHECK_NEAR(b.head.y,a.head.y,1e-6);
    }
}
TEST(arm_response_changes_elbow_transient_not_wrist_or_settled_solution) {
    using namespace arm;
    for(int h=0;h<2;++h){
        const float sign=h?-1.f:1.f;auto bone=[](V3 t){return Bone{{{1,0,0},{0,1,0},{0,0,1}},t};};
        ArmIn in;in.shoulder=bone({});in.elbow=bone({25*sign,0,0});in.wrist=bone({51*sign,0,0});
        in.target={30*sign,0,10};in.pole={0,1,0};in.handFromController=true;in.fingers={sign,0,0};in.palm={0,0,1};
        in.fingersAxisSign={sign,0,0};in.palmAxisSign={0,sign,0};
        ControllerArmHistory slow,fast;auto first=SolveControllerArm(in,h,1.1f,1000,slow,.25f);SolveControllerArm(in,h,1.1f,1000,fast,3);
        in.palm=RollAbout(in.palm,in.fingers,1.4f);
        auto a=SolveControllerArm(in,h,1.1f,1014,slow,.25f),b=SolveControllerArm(in,h,1.1f,1014,fast,3);
        CHECK(a.ok&&b.ok);CHECK(Len(b.elbow.t-first.elbow.t)>Len(a.elbow.t-first.elbow.t));
        for(uint64_t t=1028;t<11000;t+=14){a=SolveControllerArm(in,h,1.1f,t,slow,.25f);b=SolveControllerArm(in,h,1.1f,t,fast,3);}
        CHECK_NEAR(Len(a.elbow.t-b.elbow.t),0,.01);CHECK_NEAR(Len(a.wrist.t-in.target),0,1e-4);CHECK_NEAR(Len(b.wrist.t-in.target),0,1e-4);
        CHECK_NEAR(Len(a.elbow.t-a.shoulder.t),27.5,1e-4);CHECK_NEAR(Len(b.wrist.t-b.elbow.t),28.6,1e-4);
        ControllerArmHistory invalid;CHECK(SolveControllerArm(in,h,1,1000,invalid,std::numeric_limits<float>::quiet_NaN()).ok);
    }
}
