#include "harness.hpp"
#include "../core/vr_menu.hpp"
#include "../core/torso_heading.hpp"
using namespace mevr;
TEST(shoulder_settings_are_visible_and_persist_in_shared_profile){
    auto menu=VrMenu::Default();auto* yaw=menu.Find("arms.yawFree_deg");auto* lift=menu.Find("arms.raise_cm");
    CHECK(yaw&&lift);if(!yaw||!lift)return;
    CHECK_NEAR(yaw->value,15,1e-6);CHECK_NEAR(lift->value,8,1e-6);
    menu.LoadHandProfile("arms.yawFree_deg=25\narms.raise_cm=12\n");
    CHECK_NEAR(yaw->value,25,1e-6);CHECK_NEAR(lift->value,12,1e-6);
    auto restored=VrMenu::Default();restored.LoadHandProfile(menu.SerializeParams());
    CHECK_NEAR(restored.Find("arms.yawFree_deg")->value,25,1e-6);CHECK_NEAR(restored.Find("arms.raise_cm")->value,12,1e-6);
}
TEST(arm_settings_have_one_home_for_length_shoulders_and_wrist_fit){
    auto menu=VrMenu::Default();int armTab=-1,pinCount=0;
    for(int t=0;t<int(menu.tabs.size());++t)if(menu.tabs[t].name==u8"Руки")armTab=t;
    CHECK(armTab>=0);if(armTab<0)return;
    for(const auto& key:{"arms.length_pct","armPin_cm","arms.shoulderHeight_cm","arms.raise_cm","arms.yawFree_deg","hands.offF_cm"}){
        bool found=false;for(const auto& it:menu.tabs[armTab].items)found|=it.key==key;CHECK(found);
    }
    for(const auto& tab:menu.tabs)for(const auto& it:tab.items)if(it.key=="armPin_cm")++pinCount;CHECK(pinCount==1);
}
TEST(shoulder_settings_clamp_and_reject_malformed_numbers){
    auto p=ParseHandCalibration("arms.yawFree_deg=100\narms.raise_cm=-10\n");CHECK_NEAR(p.yawFreeDeg,60,1e-6);CHECK_NEAR(p.raiseCm,0,1e-6);
    p=ParseHandCalibration("arms.yawFree_deg=-10\narms.raise_cm=100\n");CHECK_NEAR(p.yawFreeDeg,0,1e-6);CHECK_NEAR(p.raiseCm,15,1e-6);
    p=ParseHandCalibration("arms.yawFree_deg=nan\narms.raise_cm=inf\n");CHECK_NEAR(p.yawFreeDeg,15,1e-6);CHECK_NEAR(p.raiseCm,8,1e-6);
    p=ParseHandCalibration("arms.yawFree_deg=25garbage\narms.raise_cm=12garbage\n");CHECK_NEAR(p.yawFreeDeg,15,1e-6);CHECK_NEAR(p.raiseCm,8,1e-6);
}
TEST(shoulder_profile_controls_change_yaw_and_lift_without_moving_wrist){
    for(const auto text:{"arms.yawFree_deg=0\narms.raise_cm=0\n","arms.yawFree_deg=60\narms.raise_cm=12\n"}){
        const auto p=ParseHandCalibration(text);TorsoHeadingHistory history;Pose head;head.p={0,1.7f,0};Pose hands[2];hands[0].p={-.25f,2.2f,-.4f};hands[1].p={.25f,1.2f,-.4f};bool ok[2]={true,true};
        UpdateTorsoHeading(history,head,hands,ok,1,1000,10,10,p.yawFreeDeg,p.raiseCm);
        head.q=FromAxisAngle({0,1,0},.7f);
        for(int n=1;n<=100;++n)UpdateTorsoHeading(history,head,hands,ok,n+1,1000+n*14,10,10,p.yawFreeDeg,p.raiseCm);
        const float yaw=std::atan2(-history.heading.right.z,history.heading.right.x);
        CHECK_NEAR(yaw,p.yawFreeDeg==0?.7f:0,1e-6);CHECK_NEAR(history.heading.lift[0],p.raiseCm*.01f,1e-5);CHECK_NEAR(history.heading.lift[1],0,1e-6);
        RigPose rig;rig.valid=true;const auto visual=VisualArmFromRig(rig,head,hands[0],{0,0,-1},0,0,10,10,&history.heading);
        const auto expected=RigPointFromStage(rig,hands[0].p);CHECK_NEAR(visual.wrist.x,expected.x,1e-6);CHECK_NEAR(visual.wrist.y,expected.y,1e-6);CHECK_NEAR(visual.wrist.z,expected.z,1e-6);
    }
}
