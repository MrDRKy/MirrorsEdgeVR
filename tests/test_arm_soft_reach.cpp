#include "harness.hpp"
#include "../core/controller_arm.hpp"
#include "../core/vr_menu.hpp"
using namespace mevr::arm;
namespace {
ArmIn Reach(int hand,float distance){
    const float sign=hand?-1.f:1.f;ArmIn in;
    auto bone=[](V3 p){return Bone{{{1,0,0},{0,1,0},{0,0,1}},p};};
    in.shoulder=bone({});in.elbow=bone({25*sign,0,0});in.wrist=bone({51*sign,0,0});
    in.target={sign*distance,0,0};in.pinMax=15;in.pole=V3{sign*.5f,-1,.35f};
    in.handFromController=true;in.fingers={sign,0,0};in.palm={0,0,1};in.fingersAxisSign={sign,0,0};in.palmAxisSign={0,sign,0};return in;
}
}
TEST(soft_reach_scale_is_neutral_inside_reach_monotone_and_capped){
    CHECK_NEAR(SoftReachScale(40,50,6),1,1e-7);CHECK_NEAR(SoftReachScale(50,50,6),1,1e-7);
    CHECK_NEAR(SoftReachScale(60,50,0),1,1e-7);CHECK_NEAR(SoftReachScale(NAN,50,6),1,1e-7);CHECK_NEAR(SoftReachScale(60,NAN,6),1,1e-7);
    float previous=1;for(int mm=500;mm<=2000;mm+=5){const float m=SoftReachScale(mm*.1f,50,6);CHECK(m+1e-7f>=previous);CHECK(m<=1.0601f);previous=m;}
    CHECK(previous>1.059f);
    CHECK(SoftReachScale(999,50,99)<=1.1201f);                       // потолок меню 12%
    const float first=(SoftReachScale(50.2f,50,6)-1)*50;CHECK_NEAR(first,.2,.01);   // у предела растяжение поглощает почти весь избыток
}
TEST(soft_reach_keeps_wrist_on_target_with_smaller_shoulder_pull){
    for(int hand=0;hand<2;++hand)for(float d:{52.f,55.f,58.f,60.f,64.f}){
        ControllerArmHistory a,b;const auto in=Reach(hand,d);
        const auto hard=SolveControllerArm(in,hand,1.f,1000,a),soft=SolveControllerArm(in,hand,1.f,1000,b,1,6);
        CHECK(hard.ok&&soft.ok);
        CHECK_NEAR(Len(soft.wrist.t-in.target),0,.02);
        CHECK(Len(soft.shoulder.t)<Len(hard.shoulder.t)-.2f);          // плечо тянется меньше
        const float len=Len(soft.elbow.t-soft.shoulder.t)+Len(soft.wrist.t-soft.elbow.t);
        CHECK(len<=(25+26)*1.0601f+.01f);CHECK(soft.scaleUsed>=1.f&&soft.scaleUsed<=1.0601f);
        CHECK_NEAR(hard.scaleUsed,1,1e-7);
    }
}
TEST(soft_reach_does_not_change_comfortable_poses){
    for(int hand=0;hand<2;++hand)for(float d:{20.f,35.f,48.f}){
        ControllerArmHistory a,b;const auto in=Reach(hand,d);
        const auto hard=SolveControllerArm(in,hand,1.f,1000,a),soft=SolveControllerArm(in,hand,1.f,1000,b,1,6);
        CHECK_NEAR(Len(soft.elbow.t-hard.elbow.t),0,1e-5);CHECK_NEAR(Len(soft.shoulder.t-hard.shoulder.t),0,1e-5);CHECK_NEAR(soft.scaleUsed,1,1e-7);
    }
}
TEST(soft_reach_removes_the_shoulder_velocity_kink_at_full_extension){
    auto worstKink=[&](float pct){
        float prev=0,prevSlope=0,worst=0;
        for(int mm=450;mm<=620;mm+=2){
            ControllerArmHistory h;const auto o=SolveControllerArm(Reach(0,mm*.1f),0,1.f,1000,h,1,pct);
            const float shift=Len(o.shoulder.t),slope=(shift-prev)/.2f;
            if(mm>450)worst=std::max(worst,std::fabs(slope-prevSlope));prevSlope=slope;prev=shift;
        }
        return worst;
    };
    const float hard=worstKink(0),soft=worstKink(6);
    CHECK(hard>.8f);CHECK(soft<hard*.25f);
}
TEST(soft_reach_scale_composes_with_user_length_scale){
    for(float user:{1.f,1.15f,1.4f}){
        ControllerArmHistory h;auto in=Reach(0,75.f);const auto o=SolveControllerArm(in,0,user,1000,h,1,6);
        CHECK(o.ok);CHECK(o.scaleUsed>=user-1e-6f&&o.scaleUsed<=1.4f+1e-6f);
    }
}
TEST(elbow_follow_zero_keeps_static_pole_plane_and_default_is_unchanged){
    for(int hand=0;hand<2;++hand){
        ControllerArmHistory off,def,explicitDef;auto in=Reach(hand,40.f);in.fingers=Norm(V3{(hand?-1.f:1.f),.5f,.8f});
        const auto none=SolveControllerArm(in,hand,1.f,1000,off,1,0,0);
        const auto base=SolveControllerArm(in,hand,1.f,1000,def);
        const auto same=SolveControllerArm(in,hand,1.f,1000,explicitDef,1,0,1);
        CHECK(none.ok&&base.ok&&same.ok);
        CHECK_NEAR(Len(base.elbow.t-same.elbow.t),0,1e-6);
        const V3 S=none.shoulder.t,W=none.wrist.t,u=Norm(W-S);
        auto flat=[&](V3 v){return Norm(v-u*Dot(v,u));};
        CHECK(Dot(flat(none.elbow.t-S),flat(in.pole))>.9999f);
    }
}
TEST(elbow_follow_widens_controller_influence_beyond_default){
    ControllerArmHistory a,b,c;auto in=Reach(0,40.f);in.fingers=Norm(V3{1,.9f,-.9f});in.palm=Norm(V3{0,.4f,1});
    auto swing=[&](float follow,ControllerArmHistory& h){
        const auto o=SolveControllerArm(in,0,1.f,1000,h,1,0,follow);const V3 S=o.shoulder.t,u=Norm(o.wrist.t-S);
        auto flat=[&](V3 v){return Norm(v-u*Dot(v,u));};return std::acos(std::min(1.f,Dot(flat(o.elbow.t-S),flat(in.pole))));};
    const float zero=swing(0,a),one=swing(1,b),two=swing(2,c);
    CHECK_NEAR(zero,0,1e-3);CHECK(one>=zero);CHECK(two>=one-1e-6f);CHECK(two<=1.5f*1.0472f+1e-3f);
}
TEST(soft_reach_and_elbow_follow_settings_parse_clamp_and_persist){
    auto p=mevr::ParseHandCalibration("");CHECK_NEAR(p.softReachPct,6,1e-6);CHECK_NEAR(p.elbowFollow,1,1e-6);
    p=mevr::ParseHandCalibration("arms.reachSoft_pct=99\narms.elbowFollow_pct=-5\n");CHECK_NEAR(p.softReachPct,12,1e-6);CHECK_NEAR(p.elbowFollow,0,1e-6);
    p=mevr::ParseHandCalibration("arms.reachSoft_pct=nan\narms.elbowFollow_pct=500\n");CHECK_NEAR(p.softReachPct,6,1e-6);CHECK_NEAR(p.elbowFollow,2,1e-6);
    auto menu=mevr::VrMenu::Default();
    CHECK(menu.Find("arms.reachSoft_pct")&&menu.Find("arms.elbowFollow_pct"));
    menu.LoadHandProfile("arms.reachSoft_pct=3\narms.elbowFollow_pct=50\n");
    auto restored=mevr::VrMenu::Default();restored.LoadHandProfile(menu.SerializeParams());
    CHECK_NEAR(restored.Find("arms.reachSoft_pct")->value,3,1e-6);CHECK_NEAR(restored.Find("arms.elbowFollow_pct")->value,50,1e-6);
}
