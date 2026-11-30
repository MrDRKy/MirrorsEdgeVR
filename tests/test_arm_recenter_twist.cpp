#include "harness.hpp"
#include "../core/torso_heading.hpp"
#include "../core/controller_arm.hpp"
#include "../core/vr_menu.hpp"
using namespace mevr;
namespace {
Pose YawHead(double yaw){const double h=yaw*.5;return Pose{{0,1.7f,0},{0,float(std::sin(h)),0,float(std::cos(h))}};}
double Offset(const TorsoHeadingHistory& body,const Pose& head){
    const Vec3 target=InitialShoulderRight(head.q),r=body.heading.right;
    return std::atan2(double(r.x)*target.z-double(r.z)*target.x,double(r.x)*target.x+double(r.z)*target.z)*57.29577951308232;
}
struct Hands{Pose hand[2];bool ok[2]={false,false};};
double Hold(float recenter,double seconds,double headDeg,float cone,TorsoHeadingHistory& body){
    Hands h;uint64_t now=1000,frame=1;
    UpdateTorsoHeading(body,YawHead(0),h.hand,h.ok,frame++,now,10,10,cone,8,recenter);
    const Pose head=YawHead(headDeg*.017453292519943295);
    for(double t=0;t<seconds;t+=.014){now+=14;UpdateTorsoHeading(body,head,h.hand,h.ok,frame++,now,10,10,cone,8,recenter);}
    return std::fabs(Offset(body,head));
}
}
TEST(torso_recenter_off_keeps_offset_inside_free_zone_exactly){
    TorsoHeadingHistory body;const double offset=Hold(0,9,25,30,body);CHECK_NEAR(offset,25,.01);
}
TEST(torso_recenter_decays_offset_exponentially_toward_head){
    for(float tau:{2.f,4.f}){
        TorsoHeadingHistory a,b,c;
        const double one=Hold(tau,tau,25,30,a),three=Hold(tau,3*tau,25,30,b),ten=Hold(tau,10*tau,25,30,c);
        CHECK_NEAR(one,25*std::exp(-1.0),.6);CHECK_NEAR(three,25*std::exp(-3.0),.4);CHECK(ten<.05);
    }
}
TEST(torso_recenter_never_overshoots_or_flips_and_respects_the_cone){
    TorsoHeadingHistory body;Hands h;uint64_t now=1000,frame=1;
    UpdateTorsoHeading(body,YawHead(0),h.hand,h.ok,frame++,now,10,10,15,8,3);
    const Pose head=YawHead(60*.017453292519943295);double previous=1e9;
    for(int n=0;n<900;++n){now+=14;UpdateTorsoHeading(body,head,h.hand,h.ok,frame++,now,10,10,15,8,3);
        const double offset=std::fabs(Offset(body,head));CHECK(offset<=15.0001);CHECK(offset<=previous+1e-6);previous=offset;}
    CHECK(previous<.3);   // 15 градусов * exp(-12,6/3) ≈ 0,22
}
TEST(torso_recenter_is_frozen_when_head_yaw_is_unreliable_looking_straight_up){
    TorsoHeadingHistory body;Hands h;uint64_t now=1000,frame=1;
    UpdateTorsoHeading(body,YawHead(0),h.hand,h.ok,frame++,now,10,10,30,8,2);
    for(int n=0;n<100;++n){now+=14;UpdateTorsoHeading(body,YawHead(25*.017453292519943295),h.hand,h.ok,frame++,now,10,10,30,8,2);}
    const Vec3 before=body.heading.right;
    const double half=-1.5707963267948966*.5;const Pose up{{0,1.7f,0},{float(std::sin(half)),0,0,float(std::cos(half))}};   // взгляд вертикально вверх
    for(int n=0;n<300;++n){now+=14;UpdateTorsoHeading(body,up,h.hand,h.ok,frame++,now,10,10,30,8,2);}
    CHECK_NEAR(body.heading.right.x,before.x,1e-5);CHECK_NEAR(body.heading.right.z,before.z,1e-5);
}
namespace {
arm::ArmIn Twisted(float degrees){
    using namespace arm;ArmIn in;auto bone=[](V3 p){return Bone{{{1,0,0},{0,1,0},{0,0,1}},p};};
    in.shoulder=bone({});in.elbow=bone({25,0,0});in.wrist=bone({51,0,0});in.target={38,12,-14};in.pinMax=15;in.pole={.5f,-1,.35f};
    in.handFromController=true;in.fingers=Norm(V3{1,0,0});in.palm=RollAbout(V3{0,0,1},in.fingers,degrees*.0174532925199433f);in.fingersAxisSign={1,0,0};in.palmAxisSign={0,1,0};return in;
}
}
TEST(twist_chain_is_bounded_and_never_spins_the_long_way_through_the_wrap){
    using namespace arm;
    constexpr float limit=110*.0174532925199433f+1e-4f,maxStep=360*.0174532925199433f*.014f+1e-4f;
    // качаем контроллер ±170 градусов через шов ±180 туда-обратно, как в видео 9:06-9:14
    for(int cycle=0;cycle<3;++cycle){
        ControllerArmHistory history;uint64_t stamp=1000;float previous=0;float total=0;
        for(int degree=0;degree<=520;degree+=2){
            const float roll=degree<=260?degree:520-degree;
            SolveControllerArm(Twisted(roll),0,1,stamp+=14,history);
            CHECK(std::fabs(history.chainTwist)<=limit);
            if(degree>0){const float step=std::fabs(history.chainTwist-previous);CHECK(step<=maxStep);total+=step;}
            previous=history.chainTwist;
        }
        CHECK(total<=6*110*.0174532925199433f);      // без раскрутки на 290 градусов: полный ход не больше трёх размахов предела
    }
}
TEST(twist_small_angles_follow_controller_without_distortion_and_same_for_both_hands){
    using namespace arm;
    for(int hand=0;hand<2;++hand){
        ControllerArmHistory history;uint64_t stamp=1000;
        for(int degree:{20,40,60,80,100}){
            auto in=Twisted(float(degree));in.fingers=Norm(V3{hand?-1.f:1.f,0,0});in.palm=RollAbout(V3{0,0,1},in.fingers,degree*.0174532925199433f*(hand?-1.f:1.f));
            in.fingersAxisSign=hand?V3{-1,0,0}:V3{1,0,0};in.palmAxisSign=hand?V3{0,-1,0}:V3{0,1,0};in.target={(hand?-1.f:1.f)*38,12,-14};
            for(int n=0;n<40;++n)SolveControllerArm(in,hand,1,stamp+=14,history);
            CHECK_NEAR(std::fabs(history.chainTwist-history.lastResidual),0,.02);
        }
    }
}
TEST(recenter_setting_parses_clamps_and_persists_in_menu){
    auto p=ParseHandCalibration("");CHECK_NEAR(p.recenterSec,4,1e-6);
    p=ParseHandCalibration("arms.recenter_s=99\n");CHECK_NEAR(p.recenterSec,20,1e-6);
    p=ParseHandCalibration("arms.recenter_s=-3\n");CHECK_NEAR(p.recenterSec,0,1e-6);
    p=ParseHandCalibration("arms.recenter_s=nan\n");CHECK_NEAR(p.recenterSec,4,1e-6);
    auto menu=VrMenu::Default();CHECK(menu.Find("arms.recenter_s"));
    menu.LoadHandProfile("arms.recenter_s=7\n");auto restored=VrMenu::Default();restored.LoadHandProfile(menu.SerializeParams());
    CHECK_NEAR(restored.Find("arms.recenter_s")->value,7,1e-6);
}
