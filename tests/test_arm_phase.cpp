#include "harness.hpp"
#include "../core/arm_phase.hpp"
using namespace mevr;
TEST(arm_phase_separates_solve_error_and_new_camera_rig_motion) {
    ArmPoseWitness pose;pose.render.active=true;pose.render.pawn=10;pose.render.epoch=3;pose.render.rig.valid=true;
    pose.render.in.head.p={0,1.7f,0};pose.render.in.hand[0].p={.2f,1,-.3f};pose.render.in.hand[0].q={0,0,0,1};pose.render.in.aim[0]={0,0,-1};
    pose.render.in.handOk[0]=true;pose.stamp_ms=1000;pose.render.stamp_ms=1000;pose.solved[0]=true;
    pose.targetUE[0]={30,20,100};pose.solvedUE[0]={30,20,100};
    auto camera=pose.render;camera.rig.ox=.2;
    auto diff=CompareArmPhase(pose,camera,1010);CHECK(diff.known[0]);CHECK(!diff.known[1]);
    CHECK_NEAR(diff.solveErrorCm[0],0,1e-5);CHECK_NEAR(diff.rigDeltaCm[0],20,1e-4);CHECK_NEAR(diff.latestTargetErrorCm[0],20,1e-4);
    pose.solvedUE[0].x+=3;diff=CompareArmPhase(pose,pose.render,1010);CHECK_NEAR(diff.solveErrorCm[0],3,1e-5);CHECK_NEAR(diff.rigDeltaCm[0],0,1e-4);
    camera.epoch=4;CHECK(!CompareArmPhase(pose,camera,1010).known[0]);
    CHECK(!CompareArmPhase(pose,pose.render,1251).known[0]);CHECK(!CompareArmPhase(pose,pose.render,999).known[0]);
    camera=pose.render;pose.render.stamp_ms=700;pose.stamp_ms=1000;CHECK(!CompareArmPhase(pose,camera,1010).known[0]);
}
