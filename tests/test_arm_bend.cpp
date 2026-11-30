#include "harness.hpp"
#include "../core/controller_arm.hpp"
#include "../core/vr_menu.hpp"
using namespace mevr::arm;
// Перенос из TRS ProtoArmIK: изгиб руки от горизонтальной скорости кисти (запас длины + локоть отстаёт) и защита от выброса трекинга.
// Мир Z вверх, правая рука (+X), плечо в нуле, кости 25+26 см.
namespace {
ArmIn Arm(int hand,V3 target){
    const float sign=hand?-1.f:1.f;ArmIn in;
    auto bone=[](V3 p){return Bone{{{1,0,0},{0,1,0},{0,0,1}},p};};
    in.shoulder=bone({});in.elbow=bone({25*sign,0,0});in.wrist=bone({51*sign,0,0});
    in.target=target;in.pinMax=15;in.pole=Norm(V3{sign*.5f,-.35f,-1});
    in.handFromController=true;in.fingers={sign,0,0};in.palm={0,0,1};in.fingersAxisSign={sign,0,0};in.palmAxisSign={0,sign,0};return in;
}
V3 OnArc(float radius,float theta){return {radius*std::cos(theta),radius*std::sin(theta),0};}   // горизонтальная дуга вокруг плеча
V3 OnVerticalLine(float radius,float theta){return {radius,0,radius*(theta-.3f)};}   // прямо вверх/вниз: чисто вертикальная скорость
// Кисть ходит по дуге со скоростью speed (см/с), кадры по 14 мс; возвращает последний результат.
ArmOut Run(float radius,float speed,bool vertical,ControllerArmHistory& h,const ArmBend& bend,float follow,float endTheta=.3f,int frames=40){
    const float omega=speed/radius,dt=.014f;ArmOut o;uint64_t t=1000;
    for(int n=0;n<frames;++n){
        const float theta=endTheta-omega*dt*(frames-1-n);
        o=SolveControllerArm(Arm(0,vertical?OnVerticalLine(radius,theta):OnArc(radius,theta)),0,1.f,t+=14,h,1,0,follow,bend);
    }
    return o;
}
}
TEST(bend_off_by_default_changes_nothing){
    ControllerArmHistory a,b;ArmBend off;
    const auto x=Run(50,300,false,a,off,1),y=Run(50,300,false,b,ArmBend{},1);
    CHECK(x.ok&&y.ok);CHECK_NEAR(Len(x.elbow.t-y.elbow.t),0,1e-6);CHECK_NEAR(x.scaleUsed,1,1e-7);
}
TEST(still_hand_stays_straight_with_bend_enabled){
    ArmBend on;on.pct=5;
    ControllerArmHistory h;const auto o=Run(50,0,false,h,on,1);
    CHECK(o.ok);CHECK_NEAR(o.scaleUsed,1,1e-6);CHECK_NEAR(h.bendT,0,1e-4);
}
TEST(fast_horizontal_motion_adds_bounded_slack_and_keeps_wrist_on_target){
    ArmBend on;on.pct=5;
    ControllerArmHistory h;const auto o=Run(50,320,false,h,on,1);
    CHECK(o.ok);CHECK(h.bendT>.95f);
    CHECK(o.scaleUsed>1.025f);CHECK(o.scaleUsed<=1.0501f);
    CHECK_NEAR(Len(o.wrist.t-OnArc(50,.3f)),0,.05);
    ControllerArmHistory h2,h3;const auto fast=Run(50,320,false,h2,on,1),still=Run(50,0,false,h3,on,1);
    const float lf=Len(fast.elbow.t-fast.shoulder.t)+Len(fast.wrist.t-fast.elbow.t),ls=Len(still.elbow.t-still.shoulder.t)+Len(still.wrist.t-still.elbow.t);
    CHECK(lf>ls+.5f);
}
TEST(slack_ramps_with_speed_and_is_zero_below_low_threshold){
    ArmBend on;on.pct=5;float prev=0;
    for(float v:{60.f,120.f,180.f,240.f,320.f}){ControllerArmHistory h;Run(50,v,false,h,on,1);CHECK(h.bendT+1e-6f>=prev);prev=h.bendT;if(v<=100.f)CHECK(h.bendT<.01f);}
    CHECK(prev>.95f);
}
TEST(vertical_motion_does_not_bend){
    ArmBend on;on.pct=5;ControllerArmHistory h;const auto o=Run(50,320,true,h,on,1,.3f,10);
    CHECK(o.ok);CHECK(h.bendT<.02f);CHECK_NEAR(o.scaleUsed,1,1e-3);
}
TEST(elbow_lags_behind_hand_motion){
    ArmBend on;on.pct=5;on.lag=1.f;
    ControllerArmHistory h;const auto fast=Run(50,320,false,h,on,0);
    ControllerArmHistory hs;const auto still=Run(50,0,false,hs,on,0);
    const float th=.3f;const V3 tangent{-std::sin(th),std::cos(th),0};
    CHECK(Dot(fast.elbow.t-still.elbow.t,tangent)<-.8f);                        // локоть сдвинут против движения кисти
    ArmBend noLag=on;noLag.lag=0;ControllerArmHistory hn;const auto flat=Run(50,320,false,hn,noLag,0);
    CHECK(Dot(flat.elbow.t-still.elbow.t,tangent)>Dot(fast.elbow.t-still.elbow.t,tangent)+.5f);
}
TEST(stale_history_does_not_make_a_speed_spike){
    ArmBend on;on.pct=5;ControllerArmHistory h;
    SolveControllerArm(Arm(0,OnArc(50,0)),0,1.f,1000,h,1,0,1,on);
    SolveControllerArm(Arm(0,OnArc(50,2.f)),0,1.f,1500,h,1,0,1,on);              // пауза 500 мс: скорость не считается
    CHECK(h.bendT<.01f);
    SolveControllerArm(Arm(0,OnArc(50,2.f)),0,1.f,1500,h,1,0,1,on);              // тот же тик: не делим на ноль
    CHECK(std::isfinite(h.bendT)&&h.bendT<.01f);
}
TEST(tracking_glitch_far_beyond_reach_is_rejected_not_dragged){
    for(int hand=0;hand<2;++hand){
        const float s=hand?-1.f:1.f;
        ControllerArmHistory h;
        CHECK(!SolveControllerArm(Arm(hand,{s*160,0,0}),hand,1.f,1000,h).ok);   // > 2 длин руки (51 см)
        ControllerArmHistory h2;CHECK(SolveControllerArm(Arm(hand,{s*90,0,0}),hand,1.f,1000,h2).ok);   // далеко, но ещё не выброс
        ControllerArmHistory h3;CHECK(!SolveControllerArm(Arm(hand,{s*130,0,0}),hand,1.15f,1000,h3).ok);
        ControllerArmHistory h4;CHECK(SolveControllerArm(Arm(hand,{s*130,0,0}),hand,1.4f,1000,h4).ok);          // порог растёт с масштабом руки
    }
}
TEST(bend_settings_parse_clamp_default_and_persist_in_menu){
    auto p=mevr::ParseHandCalibration("");CHECK_NEAR(p.bendPct,5,1e-6);CHECK_NEAR(p.bendLag,1,1e-6);
    p=mevr::ParseHandCalibration("arms.bend_pct=99\narms.bendLag_pct=-500\n");CHECK_NEAR(p.bendPct,15,1e-6);CHECK_NEAR(p.bendLag,-3,1e-6);
    p=mevr::ParseHandCalibration("arms.bend_pct=nan\narms.bendLag_pct=1000\n");CHECK_NEAR(p.bendPct,5,1e-6);CHECK_NEAR(p.bendLag,3,1e-6);
    auto menu=mevr::VrMenu::Default();CHECK(menu.Find("arms.bend_pct")&&menu.Find("arms.bendLag_pct"));
    menu.LoadHandProfile("arms.bend_pct=0\narms.bendLag_pct=50\n");
    auto restored=mevr::VrMenu::Default();restored.LoadHandProfile(menu.SerializeParams());
    CHECK_NEAR(restored.Find("arms.bend_pct")->value,0,1e-6);CHECK_NEAR(restored.Find("arms.bendLag_pct")->value,50,1e-6);
}
