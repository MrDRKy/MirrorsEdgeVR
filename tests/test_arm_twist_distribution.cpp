#include "harness.hpp"
#include "../core/me_arm_pose.hpp"
#include "../core/arm_scale.hpp"
#include <array>
using namespace mevr::arm;
namespace {
Bone TwistBone(V3 t,float rad=0) {Bone b{};b.t=t;b.ax[0]={1,0,0};b.ax[1]=RollAbout({0,1,0},{1,0,0},rad);b.ax[2]=RollAbout({0,0,1},{1,0,0},rad);return b;}
}
TEST(forearm_midpoint_receives_half_wrist_twist_without_moving_chain) {
    for(int h=0;h<2;++h){std::array<Bone,74> p;for(auto& b:p)b=TwistBone({});
        const int e=MeForearm(h),w=MeWrist(h),r=h?71:41;const float side=h?-1.f:1.f;
        p[e]=TwistBone({25*side,0,0});p[w]=TwistBone({51*side,0,0});p[r]=TwistBone({38*side,0,0});
        ArmOut out;out.ok=true;out.shoulder=p[MeShoulder(h)];out.elbow=p[e];out.wrist=TwistBone(p[w].t,1.57079632679f);
        CHECK(ApplyMeArmPose(p.data(),74,h,out,1));
        CHECK_NEAR(Dot(p[r].ax[1],V3{0,1,0}),.70710678,1e-5);
        CHECK_NEAR(Dot(p[r].ax[1],V3{0,0,1}),.70710678,1e-5);
        CHECK_NEAR(Len(p[r].t-V3{38*side,0,0}),0,1e-5);CHECK_NEAR(Len(p[w].t-out.wrist.t),0,1e-5);
        CHECK_NEAR(Len(p[e].t-out.elbow.t),0,1e-5);
    }
}
TEST(forearm_midpoint_twist_is_continuous_across_180_and_has_bounded_winding) {
    constexpr float rad=.0174532925199433f;
    for(int h=0;h<2;++h){ForearmTwistHistory history;float previous=0;
        for(int degree=0;degree<=400;++degree){const float angle=degree*rad;
            const float principal=std::atan2(std::sin(angle),std::cos(angle));const float half=history.Half(principal);
            CHECK_NEAR(half,std::min(degree,360)*rad*.5,1e-4);CHECK(std::fabs(half-previous)<rad*.51f);previous=half;
        }
        for(int degree=399;degree>=0;--degree){const float angle=degree*rad;
            CHECK_NEAR(history.Half(std::atan2(std::sin(angle),std::cos(angle))),std::min(degree,360)*rad*.5,1e-4);
        }
        history.Reset();CHECK_NEAR(history.Half(0),0,1e-6);
        for(int degree=-1;degree>=-200;--degree){const float angle=degree*rad;
            CHECK_NEAR(history.Half(std::atan2(std::sin(angle),std::cos(angle))),angle*.5,1e-4);
        }
        history.Reset();CHECK_NEAR(history.Half(0),0,1e-6);
    }
}
TEST(forearm_overlay_sweep_keeps_midpoint_continuous_in_actual_pose_writer) {
    constexpr float rad=.0174532925199433f;
    for(int h=0;h<2;++h){ForearmTwistHistory history;V3 previous{0,1,0};
        for(int degree=0;degree<=210;++degree){std::array<Bone,74> p;for(auto& b:p)b=TwistBone({});
            const int e=MeForearm(h),w=MeWrist(h),r=h?71:41;const float side=h?-1.f:1.f;
            p[e]=TwistBone({25*side,0,0});p[w]=TwistBone({51*side,0,0});p[r]=TwistBone({38*side,0,0});
            ArmOut out;out.ok=true;out.shoulder=p[MeShoulder(h)];out.elbow=p[e];out.wrist=TwistBone(p[w].t,degree*rad);
            CHECK(ApplyMeArmPose(p.data(),74,h,out,1,true,&history));
            CHECK_NEAR(Len(p[r].ax[1]-RollAbout({0,1,0},{1,0,0},degree*rad*.5f)),0,1e-4);
            CHECK(Len(p[r].ax[1]-previous)<.009f);previous=p[r].ax[1];
            for(int id:{e,w,r})CHECK(ValidFrame(p[id]));
        }
    }
}
TEST(arm_length_scales_both_segments_and_helper_but_keeps_hand_size_separate) {
    for(int h=0;h<2;++h){std::array<Bone,74> p;for(auto& b:p)b=TwistBone({100,100,100});
        const int s=MeShoulder(h),e=MeForearm(h),w=MeWrist(h),r=h?71:41;const float side=h?-1.f:1.f;
        p[s]=TwistBone({});p[e]=TwistBone({25*side,0,0});p[w]=TwistBone({51*side,0,0});p[r]=TwistBone({38*side,0,0});
        ArmIn in;in.shoulder=p[s];in.elbow=p[e];in.wrist=p[w];in.target={55*side,0,5};in.pole={0,1,0};
        const auto out=SolveScaledArm(in,1.3f);CHECK(out.ok);CHECK(!out.clamped);
        const auto before=p;CHECK(ApplyMeArmPose(p.data(),74,h,out,1.2f,true,nullptr,1.3f));
        CHECK_NEAR(Len(p[e].t-p[s].t),32.5,1e-4);CHECK_NEAR(Len(p[w].t-p[e].t),33.8,1e-4);
        CHECK_NEAR(Len(p[r].t-p[e].t),16.9,1e-4);
        CHECK_NEAR(Len(p[s].ax[0]),1.3,1e-5);CHECK_NEAR(Len(p[e].ax[0]),1.3,1e-5);CHECK_NEAR(Len(p[r].ax[0]),1.3,1e-5);
        CHECK_NEAR(Len(p[w].ax[0]),1.2,1e-5);CHECK_NEAR(Len(p[e].ax[1]),1,1e-5);
        for(int id=0;id<74;++id)if(!MeArmOwned(h,id))CHECK(std::memcmp(&p[id],&before[id],sizeof(Bone))==0);
    }
}
