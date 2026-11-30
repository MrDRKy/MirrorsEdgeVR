#include "harness.hpp"
#include "../core/visual_arm.hpp"
#include "../core/vr_menu.hpp"
using namespace mevr;
namespace {
Quat PivotQ(float yaw,float pitch,float roll) {
    const Quat y{0,std::sin(yaw/2),0,std::cos(yaw/2)},x{std::sin(pitch/2),0,0,std::cos(pitch/2)},z{0,0,std::sin(roll/2),std::cos(roll/2)};
    auto mul=[](Quat a,Quat b){return Quat{a.w*b.x+a.x*b.w+a.y*b.z-a.z*b.y,a.w*b.y-a.x*b.z+a.y*b.w+a.z*b.x,a.w*b.z+a.x*b.y-a.y*b.x+a.z*b.w,a.w*b.w-a.x*b.x-a.y*b.y-a.z*b.z};};
    return mul(mul(y,x),z);
}
Pose AroundNeck(Quat q) {
    const Vec3 o=Rotate(q,{0,-.1f,.1f});Pose h;h.q=q;h.p={-o.x,1.6f-o.y,-o.z};return h;
}
void SamePoint(coord::Vec a,coord::Vec b,double eps=1e-6){CHECK_NEAR(a.x,b.x,eps);CHECK_NEAR(a.y,b.y,eps);CHECK_NEAR(a.z,b.z,eps);}
}
TEST(shoulder_pivot_pitch_and_roll_preserve_fixed_neck_and_wrist_targets) {
    RigPose r;r.valid=true;r.yaw=.7;r.ox=3;r.oy=-1;r.oz=2;Pose hand;hand.q={0,0,0,1};hand.p={.3f,1.2f,-.4f};
    for(float yaw:{0.f,.8f,-2.4f})for(int h=0;h<2;++h){
        const auto base=VisualArmFromRig(r,AroundNeck(PivotQ(yaw,0,0)),hand,{0,0,-1},h);
        for(int axis=0;axis<2;++axis)for(int deg=-100;deg<=100;deg+=5){
            const float a=deg*3.14159265358979f/180;
            const auto v=VisualArmFromRig(r,AroundNeck(PivotQ(yaw,axis?0:a,axis?a:0)),hand,{0,0,-1},h);
            CHECK(v.valid);SamePoint(v.shoulder,base.shoulder);SamePoint(v.wrist,base.wrist);
        }
    }
}
TEST(shoulder_pivot_neutral_pose_translation_and_height_preserve_existing_calibration) {
    RigPose r;r.valid=true;Pose head;head.q={0,0,0,1};head.p={0,1.7f,0};Pose hand;hand.q=head.q;
    for(int h=0;h<2;++h){auto a=VisualArmFromRig(r,head,hand,{0,0,-1},h,8);
        SamePoint(a.shoulder,{h?.18:-.18,1.58,.10});
        head.p={.4f,1.2f,-.3f};auto b=VisualArmFromRig(r,head,hand,{0,0,-1},h,8);
        SamePoint(b.shoulder,{a.shoulder.x+.4,a.shoulder.y-.5,a.shoulder.z-.3});SamePoint(b.wrist,a.wrist);
        head.p={0,1.7f,0};
    }
}
TEST(shoulder_pivot_quaternion_sign_and_combined_tilt_remain_finite_and_horizontal) {
    RigPose r;r.valid=true;Pose hand;hand.q={0,0,0,1};
    for(float pitch:{-1.5707963f,0.f,1.5707963f,3.14159265f})for(float roll:{-1.5707963f,.5f,1.5707963f}){
        Pose head=AroundNeck(PivotQ(.8f,pitch,roll));auto l=VisualArmFromRig(r,head,hand,{0,0,-1},0),rr=VisualArmFromRig(r,head,hand,{0,0,-1},1);
        CHECK(l.valid&&rr.valid);CHECK_NEAR(l.shoulder.y,rr.shoulder.y,1e-6);
        CHECK_NEAR(std::hypot(rr.shoulder.x-l.shoulder.x,rr.shoulder.z-l.shoulder.z),.36,1e-6);
        head.q={-head.q.x,-head.q.y,-head.q.z,-head.q.w};auto neg=VisualArmFromRig(r,head,hand,{0,0,-1},0);SamePoint(neg.shoulder,l.shoulder);
    }
}
TEST(shoulder_pivot_controls_roundtrip_without_modifying_hand_or_length_values) {
    auto m=VrMenu::Default();auto* back=m.Find("arms.neckBack_cm");auto* down=m.Find("arms.neckDown_cm");CHECK(back&&down);if(!back||!down)return;
    CHECK_NEAR(back->def,10,1e-6);CHECK_NEAR(down->def,10,1e-6);CHECK_NEAR(back->min,0,1e-6);CHECK_NEAR(back->max,20,1e-6);
    back->value=12;down->value=8;auto n=VrMenu::Default();n.LoadHandProfile(m.SerializeParams());
    CHECK_NEAR(n.Find("arms.neckBack_cm")->value,12,1e-6);CHECK_NEAR(n.Find("arms.neckDown_cm")->value,8,1e-6);
    n.LoadHandProfile("arms.neckBack_cm=100\narms.neckDown_cm=-10\n");CHECK_NEAR(n.Find("arms.neckBack_cm")->value,20,1e-6);CHECK_NEAR(n.Find("arms.neckDown_cm")->value,0,1e-6);
    n.LoadHandProfile("arms.neckBack_cm=nan\narms.neckDown_cm=inf\n");CHECK_NEAR(n.Find("arms.neckBack_cm")->value,10,1e-6);CHECK_NEAR(n.Find("arms.neckDown_cm")->value,10,1e-6);
}
TEST(shoulder_pivot_custom_calibration_compensates_rotations_without_neutral_shift) {
    RigPose r;r.valid=true;Pose hand;hand.q={0,0,0,1};
    for(float back:{0.f,8.f,20.f})for(float down:{0.f,12.f,20.f})for(int h=0;h<2;++h){
        Pose neutral;neutral.q={0,0,0,1};neutral.p={0,1.7f,0};
        auto base=VisualArmFromRig(r,neutral,hand,{0,0,-1},h,0,back,down);
        SamePoint(base.shoulder,{h?.18:-.18,1.5,.1});
        const Vec3 originOffset{0,-down*.01f,back*.01f};
        for(float pitch:{-1.57f,-.8f,.8f,1.57f}){
            Pose moved=neutral;moved.q=PivotQ(0,pitch,0);const auto rotated=Rotate(moved.q,originOffset);
            moved.p={neutral.p.x+originOffset.x-rotated.x,neutral.p.y+originOffset.y-rotated.y,neutral.p.z+originOffset.z-rotated.z};
            const auto v=VisualArmFromRig(r,moved,hand,{0,0,-1},h,0,back,down);CHECK(v.valid);SamePoint(v.shoulder,base.shoulder);SamePoint(v.wrist,base.wrist);
        }
    }
}
TEST(shoulder_pivot_invalid_orientation_rejects_and_normalized_orientation_matches) {
    RigPose r;r.valid=true;Pose head=AroundNeck(PivotQ(.5f,.9f,0)),hand;
    auto a=VisualArmFromRig(r,head,hand,{0,0,-1},0);head.q={head.q.x*2,head.q.y*2,head.q.z*2,head.q.w*2};
    auto b=VisualArmFromRig(r,head,hand,{0,0,-1},0);CHECK(a.valid&&b.valid);SamePoint(a.shoulder,b.shoulder);
    head.q={0,0,0,0};CHECK(!VisualArmFromRig(r,head,hand,{0,0,-1},0).valid);
}
TEST(shoulder_pivot_combined_pitch_roll_does_not_turn_shoulders_at_fixed_heading) {
    RigPose r;r.valid=true;Pose hand;
    for(float yaw:{0.f,.8f,-2.4f})for(int h=0;h<2;++h){
        const auto base=VisualArmFromRig(r,AroundNeck(PivotQ(yaw,0,0)),hand,{0,0,-1},h);
        for(float pitch:{-.9f,.6f,1.04719755f})for(float roll:{-.9f,.6f,1.04719755f}){
            auto v=VisualArmFromRig(r,AroundNeck(PivotQ(yaw,pitch,roll)),hand,{0,0,-1},h);CHECK(v.valid);SamePoint(v.shoulder,base.shoulder);
        }
    }
}
TEST(shoulder_pivot_heading_history_crosses_vertical_without_roll_or_branch_jump) {
    RigPose r;r.valid=true;Pose hand;
    for(float yaw:{0.f,.8f,-2.4f})for(int h=0;h<2;++h){
        ShoulderHeading history;
        const auto base=VisualArmFromRig(r,AroundNeck(PivotQ(yaw,0,0)),hand,{0,0,-1},h,0,10,10,&history);
        for(int deg=0;deg<=100;++deg){
            const float pitch=deg*3.14159265358979f/180;
            const float roll=.7f*std::sin(pitch);
            auto v=VisualArmFromRig(r,AroundNeck(PivotQ(yaw,pitch,roll)),hand,{0,0,-1},h,0,10,10,&history);
            CHECK(v.valid);SamePoint(v.shoulder,base.shoulder);
        }
        history.Reset();CHECK(!history.known);
    }
}
TEST(shoulder_pivot_explicit_body_heading_follows_continuous_turn_and_reacquires_after_reset) {
    RigPose r;r.valid=true;Pose hand;ShoulderHeading history;
    for(int deg=0;deg<=360;deg+=2){
        float yaw=deg*3.14159265358979f/180;Pose head=AroundNeck(PivotQ(yaw,.5f,.6f));
        // The torso owner supplies body yaw; head yaw alone no longer owns it.
        history.right=InitialShoulderRight(PivotQ(yaw,0,0));history.known=true;
        auto v=VisualArmFromRig(r,head,hand,{0,0,-1},0,0,10,10,&history);
        auto neutral=VisualArmFromRig(r,AroundNeck(PivotQ(yaw,0,0)),hand,{0,0,-1},0);
        CHECK(v.valid);SamePoint(v.shoulder,neutral.shoulder);
    }
    history.Reset();auto v=VisualArmFromRig(r,AroundNeck(PivotQ(3.14f,0,0)),hand,{0,0,-1},0,0,10,10,&history);
    auto neutral=VisualArmFromRig(r,AroundNeck(PivotQ(3.14f,0,0)),hand,{0,0,-1},0);SamePoint(v.shoulder,neutral.shoulder);
}
TEST(shoulder_pivot_body_heading_holds_when_head_turns_while_looking_vertical) {
    RigPose r;r.valid=true;Pose hand;ShoulderHeading history;
    auto sample=[&](float yaw,float pitch){return VisualArmFromRig(r,AroundNeck(PivotQ(yaw,pitch,0)),hand,{0,0,-1},0,0,10,10,&history);};
    sample(0,0);for(int deg=0;deg<=90;++deg)sample(0,deg*kPi/180);
    for(int deg=0;deg<=180;++deg)sample(deg*kPi/180,kPi/2);
    for(int deg=90;deg>=0;--deg)sample(kPi,deg*kPi/180);
    auto actual=sample(kPi,0);auto expected=VisualArmFromRig(r,AroundNeck(PivotQ(0,0,0)),hand,{0,0,-1},0);
    CHECK(actual.valid);SamePoint(actual.shoulder,expected.shoulder);
}
TEST(shoulder_pivot_heading_does_not_flip_when_bank_changes_past_vertical) {
    RigPose r;r.valid=true;Pose hand;ShoulderHeading history;
    auto sample=[&](float pitch,float roll){return VisualArmFromRig(r,AroundNeck(PivotQ(0,pitch,roll)),hand,{0,0,-1},0,0,10,10,&history);};
    const auto base=sample(0,0);
    for(int deg=0;deg<=100;++deg)sample(deg*kPi/180,0);
    for(int deg=0;deg<=110;++deg){auto v=sample(100*kPi/180,deg*kPi/180);CHECK(v.valid);SamePoint(v.shoulder,base.shoulder);}
}
