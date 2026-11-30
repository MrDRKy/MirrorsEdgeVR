#pragma once
#include "drive_mail.hpp"
#include "visual_arm.hpp"
namespace mevr {
struct ArmPhaseComparison {bool known[2]={false,false};float solveErrorCm[2]{},rigDeltaCm[2]{},latestTargetErrorCm[2]{};};
inline ArmPhaseComparison CompareArmPhase(const ArmPoseWitness& pose,const ArmRenderMail& camera,uint64_t now){
    ArmPhaseComparison out;
    if(!pose.render.active||!camera.active||pose.render.pawn!=camera.pawn||pose.render.epoch!=camera.epoch||
       now<pose.stamp_ms||now-pose.stamp_ms>250||now<pose.render.stamp_ms||now-pose.render.stamp_ms>250||
       now<camera.stamp_ms||now-camera.stamp_ms>250)return out;
    auto target=[&](const ArmRenderMail& m,int h,arm::V3& p){
        const auto v=VisualArmFromRig(m.rig,m.in.head,m.in.hand[h],m.in.aim[h],h);
        p={(float)(-v.wrist.z*100),(float)(v.wrist.x*100),(float)(v.wrist.y*100)};
        arm::V3 f{-v.fingers.z,v.fingers.x,v.fingers.y},n{-v.palm.z,v.palm.x,v.palm.y};
        return v.valid&&CalibrateHand(pose.calibration.hand[h],p,f,n,h);
    };
    for(int h=0;h<2;++h){if(!pose.solved[h]||!camera.in.handOk[h])continue;
        const auto& a=pose.targetUE[h];const auto& b=pose.solvedUE[h];arm::V3 old{a.x,a.y,a.z},solved{b.x,b.y,b.z},latest{},rigOnly{};
        auto moved=pose.render;moved.rig=camera.rig;
        if(!arm::Finite(old)||!arm::Finite(solved)||!target(camera,h,latest)||!target(moved,h,rigOnly))continue;
        const float error=arm::Len(solved-old),delta=arm::Len(rigOnly-old),current=arm::Len(latest-solved);
        if(!std::isfinite(error+delta+current))continue;
        out.known[h]=true;out.solveErrorCm[h]=error;out.rigDeltaCm[h]=delta;out.latestTargetErrorCm[h]=current;
    }
    return out;
}
}
