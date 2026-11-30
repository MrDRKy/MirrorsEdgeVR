#include "harness.hpp"
#include "../core/controller_arm.hpp"
using namespace mevr::arm;
namespace {
Bone CB(V3 t){return {{{1,0,0},{0,1,0},{0,0,1}},t};}
ArmIn CI(int hand){const float sign=hand?-1.f:1.f;ArmIn i;i.shoulder=CB({});i.elbow=CB({25*sign,0,0});i.wrist=CB({51*sign,0,0});i.target={30*sign,0,10};i.pole={0,1,0};i.handFromController=true;i.fingers={sign,0,0};i.palm={0,0,1};i.fingersAxisSign={sign,0,0};i.palmAxisSign={0,sign,0};return i;}
}
TEST(controller_arm_ignores_animation_axial_roll_but_preserves_target_and_lengths) {
    for(int h=0;h<2;++h){auto i=CI(h),j=i;for(Bone* b:{&j.shoulder,&j.elbow})for(auto& ax:b->ax)ax=RollAbout(ax,{1,0,0},2.1f);
        ControllerArmHistory a,b;auto x=SolveControllerArm(i,h,1.1f,1000,a),y=SolveControllerArm(j,h,1.1f,1000,b);CHECK(x.ok&&y.ok);
        for(int k=0;k<3;++k){CHECK_NEAR(Len(x.shoulder.ax[k]-y.shoulder.ax[k]),0,1e-5);CHECK_NEAR(Len(x.elbow.ax[k]-y.elbow.ax[k]),0,1e-5);}
        CHECK_NEAR(Len(x.wrist.t-i.target),0,1e-4);CHECK_NEAR(Len(x.elbow.t-x.shoulder.t),27.5,1e-4);CHECK_NEAR(Len(x.wrist.t-x.elbow.t),28.6,1e-4);
    }
}
TEST(controller_arm_wrist_rotation_engages_elbow_and_proximal_chain) {
    for(int h=0;h<2;++h){auto i=CI(h);ControllerArmHistory a,b;auto x=SolveControllerArm(i,h,1,1000,a);
        i.palm=RollAbout(i.palm,i.fingers,1.2f);auto y=SolveControllerArm(i,h,1,1000,b);CHECK(x.ok&&y.ok);
        CHECK(Len(x.elbow.t-y.elbow.t)>.1f);CHECK(Len(x.shoulder.ax[1]-y.shoulder.ax[1])>.05f);CHECK(Len(x.elbow.ax[1]-y.elbow.ax[1])>.1f);
        CHECK_NEAR(Len(y.wrist.t-i.target),0,1e-4);CHECK_NEAR(Dot(y.wrist.ax[1],Norm(i.palm)*(h?-1.f:1.f)),1,1e-5);
    }
}
TEST(controller_arm_full_turn_sweep_is_finite_continuous_and_returns_to_neutral) {
    constexpr float rad=.0174532925199433f;
    for(int h=0;h<2;++h)for(float scale:{1.f,1.1f,1.4f})for(int direction:{-1,1}){
        ControllerArmHistory history;auto in=CI(h);ArmOut previous,first;uint64_t stamp=1000;
        for(int n=0;n<=800;++n){const float angle=direction*(n<=400?n:800-n)*rad;
            in.palm=RollAbout(V3{0,0,1},in.fingers,angle);auto out=SolveControllerArm(in,h,scale,stamp,history);stamp+=14;
            CHECK(out.ok&&out.distributed);CHECK(ValidFrame(out.shoulder)&&ValidFrame(out.elbow)&&ValidFrame(out.helper)&&ValidFrame(out.wrist));
            CHECK_NEAR(Len(out.wrist.t-in.target),0,1e-4);
            if(n){CHECK(Len(out.elbow.t-previous.elbow.t)<1.5f);CHECK(Len(out.helper.ax[1]-previous.helper.ax[1])<.13f);}else first=out;
            previous=out;
        }
        // Let the elbow plane settle after the sweep.
        for(int n=0;n<80;++n){previous=SolveControllerArm(in,h,scale,stamp,history);stamp+=14;}
        CHECK_NEAR(Len(previous.elbow.ax[1]-first.elbow.ax[1]),0,.01);
        history.Reset();CHECK(!history.known);
    }
}
TEST(controller_arm_near_straight_parallel_pole_and_invalid_source) {
    for(int h=0;h<2;++h){auto in=CI(h);ControllerArmHistory history;const float side=h?-1.f:1.f;
        in.target={50.999f*side,0,0};in.pole={side,0,0};
        const auto out=SolveControllerArm(in,h,1,1000,history);CHECK(out.ok);CHECK(ValidFrame(out.elbow));
        in.elbow.ax[1]=in.elbow.ax[0];CHECK(!SolveControllerArm(in,h,1,1014,history).ok);
    }
}
TEST(controller_arm_target_crossing_anatomical_pole_does_not_flip_elbow) {
    auto in=CI(0);ControllerArmHistory history;in.target={.01f,30,0};
    auto a=SolveControllerArm(in,0,1,1000,history);in.target={-.01f,30,0};
    auto b=SolveControllerArm(in,0,1,1014,history);CHECK(a.ok&&b.ok);CHECK(Len(a.elbow.t-b.elbow.t)<1.5f);
}
TEST(controller_arm_antiparallel_wrist_does_not_invent_half_turn_twist) {
    auto in=CI(0);ControllerArmHistory history;auto neutral=SolveControllerArm(in,0,1,1000,history);
    const auto foreX=Norm(neutral.wrist.t-neutral.elbow.t),Y=Norm(Cross(Norm(neutral.wrist.t-neutral.shoulder.t),history.pole));
    in.palm=Y;ArmOut previous;
    for(int n=-10;n<=10;++n){in.fingers=RollAbout(foreX*-1,Y,n*.0002f);auto o=SolveControllerArm(in,0,1,1000,history);
        if(n>-10)CHECK(Len(o.helper.ax[1]-previous.helper.ax[1])<.05f);previous=o;
    }
}
TEST(controller_arm_elbow_settle_is_consistent_at_30_60_90_120_hz) {
    for(int h=0;h<2;++h){V3 reference{};
        for(int hz:{30,60,90,120}){auto in=CI(h);ControllerArmHistory history;SolveControllerArm(in,h,1,1000,history);
            in.palm=RollAbout(in.palm,in.fingers,1.4f);ArmOut out;
            for(int n=1;n<=hz;++n)out=SolveControllerArm(in,h,1,1000+uint64_t(n)*1000/hz,history);
            if(hz==30)reference=out.elbow.t;else CHECK_NEAR(Len(out.elbow.t-reference),0,.02);
        }
    }
}
TEST(controller_arm_closed_rotation_does_not_leave_persistent_non_neutral_chain) {
    constexpr float rad=.0174532925199433f;
    for(int h=0;h<2;++h)for(int direction:{-1,1}){
        auto in=CI(h);ControllerArmHistory history,fresh;uint64_t stamp=1000;
        SolveControllerArm(in,h,1.1f,stamp,history);ArmOut out,neutral;
        for(int n=1;n<=360;++n){in.palm=RollAbout(V3{0,0,1},in.fingers,direction*n*rad);stamp+=14;out=SolveControllerArm(in,h,1.1f,stamp,history);}
        in.palm={0,0,1};
        for(int n=0;n<150;++n){stamp+=14;out=SolveControllerArm(in,h,1.1f,stamp,history);neutral=SolveControllerArm(in,h,1.1f,stamp,fresh);}
        CHECK_NEAR(Len(out.wrist.t-neutral.wrist.t),0,1e-4);
        CHECK_NEAR(Len(out.wrist.ax[1]-neutral.wrist.ax[1]),0,.01);
        CHECK_NEAR(Len(out.elbow.ax[1]-neutral.elbow.ax[1]),0,.02);
        CHECK_NEAR(Len(out.helper.ax[1]-neutral.helper.ax[1]),0,.02);
        CHECK_NEAR(Len(out.shoulder.ax[1]-neutral.shoulder.ax[1]),0,.02);
    }
}
TEST(controller_arm_twist_gap_does_not_snap_across_the_principal_angle_seam) {
    // Схема скрутки изменена 22.10 (видео 21:17, 9:05-9:14): кратчайший путь + предел 110 градусов вместо unwrap+clamp до pi.
    // Инвариант шва остаётся: на переходе остатка через +-180 цепочка не прыгает и не разворачивается в другую сторону.
    auto in=CI(0);ControllerArmHistory history;uint64_t stamp=1000;bool found=false;float previousResidual=0;
    for(int degree=0;degree<=270;++degree){
        in.palm=RollAbout(V3{0,0,1},in.fingers,degree*.0174532925199433f);stamp+=14;
        SolveControllerArm(in,0,1,stamp,history);
        if(degree>10&&std::fabs(history.lastResidual-previousResidual)>3.f){found=true;break;}
        previousResidual=history.lastResidual;
    }
    CHECK(found);if(!found)return;
    auto a=history,b=history;const auto oa=SolveControllerArm(in,0,1,stamp+100,a),ob=SolveControllerArm(in,0,1,stamp+101,b);
    CHECK_NEAR(Len(oa.wrist.t-ob.wrist.t),0,1e-4);
    CHECK(std::fabs(b.chainTwist-history.chainTwist)<.64f);
    CHECK(std::fabs(a.chainTwist-b.chainTwist)<.65f);
    CHECK(Len(oa.helper.ax[1]-ob.helper.ax[1])<.55f);
}
TEST(controller_arm_actual_bind_trim_matches_me74_offline_fk) {
    // RefSkeleton 1190BEB0...B972, original_rig.py raw-Hamilton FK; this is not a skin/HMD assertion.
    const Bone shoulders[2]={
        {{{.696545280f,.715123659f,-.058504915f},{-.712614394f,.698997963f,.059854608f},{.083698263f,0,.996491144f}},{16.396379f,-148.452526f,-1.172297f}},
        {{{.696545280f,-.715123659f,.058504915f},{-.712614394f,-.698997963f,-.059854608f},{.083698263f,0,-.996491144f}},{-16.396400f,-148.453000f,-1.172300f}}};
    const Bone elbows[2]={
        {{{.521396842f,.535303627f,.664526417f},{-.716350678f,.697740429f,0},{-.463666948f,-.476033949f,.747264773f}},{33.513171f,-130.879193f,-2.609987f}},
        {{{.521396840f,-.535303630f,-.664526418f},{-.716350681f,-.697740426f,0},{-.463666947f,.476033950f,-.747264773f}},{-33.513199f,-130.878999f,-2.609990f}}};
    const V3 wrists[2]={{46.967947f,-117.065549f,14.538284f},{-46.967898f,-117.066000f,14.538301f}};
    for(int h=0;h<2;++h){ArmIn in;in.shoulder=shoulders[h];in.elbow=elbows[h];in.wrist=elbows[h];in.wrist.t=wrists[h];in.target=wrists[h];in.pole=in.elbow.t-in.shoulder.t;
        const float side=h?-1.f:1.f;in.handFromController=true;in.fingers=in.wrist.ax[0]*side;in.palm=in.wrist.ax[1]*side;in.fingersAxisSign={side,0,0};in.palmAxisSign={0,side,0};
        ControllerArmHistory history;auto out=SolveControllerArm(in,h,1,1000,history);CHECK(out.ok);
        for(int k=0;k<3;++k){CHECK_NEAR(Len(out.shoulder.ax[k]-in.shoulder.ax[k]),0,.0002);CHECK_NEAR(Len(out.elbow.ax[k]-in.elbow.ax[k]),0,.0002);}
    }
}
