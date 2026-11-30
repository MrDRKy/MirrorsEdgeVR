#include "harness.hpp"
#include "../core/arm_ik_visual.hpp"
#include "../core/arm_owner.hpp"
#include <limits>
using namespace mevr;
namespace {
float Dist(Vec3 a, Vec3 b) { return armik_detail::Len(a - b); }
const float Upper=.2457f, Fore=.2580f;
}
TEST(arm_visual_crossing_pole_axis_does_not_flip_elbow_or_delay_wrist) {
    ArmIkVisual filter; Vec3 prev{}; float worst = 0, rawWorst = 0; Vec3 rawPrev{};
    for (int frame=0; frame<=200; ++frame) {
        // Малая траектория через вырожденную ось наружу-вниз: у stateless solve меняется ветвь.
        const Vec3 target{.18f, -.003f + frame*.00003f, -.24f};
        const auto raw=SolveArm({},target,{.6f,0,-.8f},Upper,Fore);
        const auto out=filter.Step({},target,{.6f,0,-.8f},Upper,Fore,.01,true,1);
        CHECK(out.usable);
        CHECK_NEAR(Dist(out.arm.hand,target),0,1e-5);
        CHECK_NEAR(Dist(out.arm.elbow,{}),Upper,1e-4);
        CHECK_NEAR(Dist(out.arm.hand,out.arm.elbow),Fore,1e-4);
        if(frame) { worst=std::max(worst,Dist(out.arm.elbow,prev)); rawWorst=std::max(rawWorst,Dist(raw.elbow,rawPrev)); }
        prev=out.arm.elbow; rawPrev=raw.elbow;
    }
    CHECK(rawWorst > .2f); // fixture действительно пересекает проблемную ветвь
    CHECK(worst < .02f);
    std::printf("[arm_visual] pole crossing: stateless worst %.6f m, visual worst %.6f m\n",rawWorst,worst);
}
TEST(arm_visual_fast_reachable_hand_motion_has_no_wrist_filter_lag) {
    ArmIkVisual filter;
    for (int frame=0; frame<90; ++frame) {
        const float angle=frame*.13f;
        const Vec3 target{.25f*std::sin(angle), .30f, .15f*std::cos(angle)};
        const auto o=filter.Step({},target,{1,0,-1},Upper,Fore,1./90.,true,1);
        CHECK(o.usable); CHECK_NEAR(Dist(o.arm.hand,target),0,1e-5);
    }
}
TEST(arm_visual_loss_bad_time_and_world_change_clear_history) {
    for(int cause=0;cause<5;++cause) {
        ArmIkVisual filter; filter.Step({}, {0,.3f,0}, {1,0,-1}, Upper,Fore,.01,true,1);
        auto o=filter.Step({}, {0,.3f,0}, {1,0,-1}, Upper,Fore,
                          cause==2 ? .2 : (cause==3 ? std::numeric_limits<double>::quiet_NaN() : .01),
                          cause!=0, cause==4 ? 2 : 1);
        if(cause==1) o=filter.Step({}, {NAN,0,0}, {1,0,-1}, Upper,Fore,.01,true,1);
        CHECK(!o.usable && o.resetHistory);
        auto recovered=filter.Step({}, {.1f,.3f,.1f}, {1,0,-1}, Upper,Fore,.01,true,cause==4 ? 2 : 1);
        CHECK(recovered.usable && recovered.resetHistory);
        filter.Reset(); CHECK(filter.Step({}, {.1f,.3f,.1f}, {1,0,-1}, Upper,Fore,.01,true,1).resetHistory);
    }
}
TEST(arm_visual_recovery_uses_owner_fade_after_tracking_garbage) {
    ArmIkVisual visual; ArmOwner owner; ArmOwnerInput i;
    i.enabled=i.gameplay=i.focused=i.trackingValid=i.trackingFresh=i.nativePoseValid=true; i.generation=1;
    for(int n=0;n<20;++n) owner.Step(i,.02);
    auto lost=visual.Step({}, {NAN,0,0}, {1,0,-1}, Upper,Fore,.02,true,1);
    i.trackingValid=lost.usable;
    CHECK(!owner.Step(i,.02).allowWrite);
    auto recovered=visual.Step({}, {.2f,.2f,0}, {1,0,-1}, Upper,Fore,.02,true,1);
    i.trackingValid=recovered.usable;
    CHECK_NEAR(owner.Step(i,.02).ikWeight,.12,1e-6);
}
