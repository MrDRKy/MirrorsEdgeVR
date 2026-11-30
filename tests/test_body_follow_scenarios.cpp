#include "harness.hpp"
#include "../host/sim_source.cpp" // runner compiles only tests/*.cpp; one TU owns these definitions
#include "../core/body_follow.hpp"
#include "../core/camera_state.hpp"
#include "../core/pose_math.hpp"
namespace {
struct ScenarioRig {
    mevr::BodyFollow body{100, 15, 10}; mevr::CameraState camera{false,3};
    mevr::Vec2 pawn{}; float wall = 1e8f;
    mevr::Vec2 Head(const mevr::ViewsPayload& v) { return {-v.head.p.z, v.head.p.x}; }
    mevr::BodyFollowOut Step(const mevr::ViewsPayload& v) {
        auto out = body.Update({Head(v),0,pawn});
        pawn.x = std::min(wall, pawn.x + out.desired_move_uu.x); pawn.y += out.desired_move_uu.y;
        return out;
    }
};
}
TEST(sim_source_deterministic_seed_and_eye_separation) {
    auto a = mevr::SimViews(mevr::SimScenario::Walking, 72);
    auto b = mevr::SimViews(mevr::SimScenario::Walking, 72);
    CHECK_NEAR(a.hand[0].p.y,b.hand[0].p.y,0);
    mevr::SimParams p; p.seed += 123;
    auto c = mevr::SimViews(mevr::SimScenario::Walking, 72,p);
    CHECK(a.hand[0].p.y != c.hand[0].p.y);
    CHECK_NEAR(a.eye[1].pose.p.x-a.eye[0].pose.p.x,0.064,1e-6);
    CHECK_NEAR(a.head.p.z,-0.5,1e-6); CHECK(a.frame_id==73); CHECK(a.host_time_ms==1000);
}
TEST(sim_body_half_meter_then_return_no_residual) {
    ScenarioRig r; r.body.Recenter({},r.Head(mevr::SimViews(mevr::SimScenario::Walking,0)),0);
    mevr::BodyFollowOut out;
    for (uint64_t f=0;f<=288;++f) {
        out=r.Step(mevr::SimViews(mevr::SimScenario::Walking,f));
        if (f==144) { CHECK_NEAR(r.pawn.x,50,1e-3); CHECK_NEAR(out.camera_lean_uu.x,0,1e-3); }
    }
    CHECK_NEAR(r.pawn.x,0,1e-3); CHECK_NEAR(r.pawn.y,0,1e-3);
    CHECK_NEAR(out.desired_move_uu.x,0,1e-3); CHECK_NEAR(out.camera_lean_uu.x,0,1e-3);
}
TEST(sim_standing_and_physical_turn_do_not_translate_pawn) {
    ScenarioRig r; r.body.Recenter({}, {},0);
    for (auto scenario : {mevr::SimScenario::Standing,mevr::SimScenario::Turn90})
        for (uint64_t f=0;f<=288;++f) r.Step(mevr::SimViews(scenario,f));
    CHECK_NEAR(r.pawn.x,0,1e-5); CHECK_NEAR(r.pawn.y,0,1e-5);
    auto head=mevr::XrToUePose(mevr::SimViews(mevr::SimScenario::Turn90,144).head,100);
    CHECK_NEAR(mevr::YawZ(head.q),mevr::kPi/2,1e-5);
}
TEST(sim_wall_clamps_collision_and_block_recovers) {
    ScenarioRig r; r.wall=20; r.body.Recenter({}, {},0); mevr::BodyFollowOut out;
    for (uint64_t f=0;f<=144;++f) {
        out=r.Step(mevr::SimViews(mevr::SimScenario::StepIntoWall,f));
        CHECK(r.pawn.x<=20.001); CHECK(std::hypot(out.camera_lean_uu.x,out.camera_lean_uu.y)<=15.001);
    }
    CHECK(out.blocked); CHECK_NEAR(r.pawn.x,20,1e-3);
    for (uint64_t f=145;f<=288;++f) out=r.Step(mevr::SimViews(mevr::SimScenario::StepIntoWall,f));
    CHECK(!out.blocked); CHECK_NEAR(r.pawn.x,0,1e-3); CHECK_NEAR(out.camera_lean_uu.x,0,1e-3);
}
TEST(sim_camera_scripted_exit_interrupt_and_loading_no_final_offset) {
    for (int interruption=0;interruption<3;++interruption) {
        mevr::CameraState c(false,3); mevr::CamFrameIn in{};
        in.game_cam.p={10,20,165};
        auto initial=c.Update(in);
        in.game_camera_scripted=true;
        for (int f=0;f<4;++f) c.Update(in);
        in.head_local.p={50,0,0}; in.game_cam.p={800,20,165}; in.game_cam.q=mevr::QuatYawZ(1);
        auto scripted=c.Update(in); CHECK(scripted.mode==mevr::CamMode::Scripted); CHECK_NEAR(mevr::YawZ(scripted.view.q),0,1e-5);
        if (interruption==1) { in.level_loading=true; CHECK(c.Update(in).mode==mevr::CamMode::Loading); }
        if (interruption==2) { in.game_camera_scripted=false; c.Update(in); in.level_loading=true; c.Update(in); }
        in.level_loading=false; in.game_camera_scripted=false; in.head_local={}; in.game_cam={}; in.game_cam.p={10,20,165};
        mevr::CamFrameOut final;
        for (int f=0;f<3;++f) final=c.Update(in);
        CHECK(final.mode==mevr::CamMode::Gameplay); CHECK_NEAR(final.view.p.x,initial.view.p.x,1e-5);
        CHECK_NEAR(final.view.p.y,initial.view.p.y,1e-5); CHECK_NEAR(mevr::YawZ(final.view.q),0,1e-5);
    }
}
TEST(sim_body_level_recenter_and_external_move_clear_pending_offset) {
    ScenarioRig r; r.body.Recenter({}, {},0);
    for (uint64_t f=0;f<=72;++f) r.Step(mevr::SimViews(mevr::SimScenario::Walking,f));
    auto held=mevr::SimViews(mevr::SimScenario::Walking,72);
    // Lifecycle caller must explicitly rebase after a level/script teleport.
    r.pawn={1000,2000}; r.body.Recenter(r.pawn,r.Head(held),0);
    auto out=r.Step(held); CHECK_NEAR(out.desired_move_uu.x,0,1e-4); CHECK(!out.blocked);
    r.pawn.x+=100; r.body.AddExternalMove({100,0}); out=r.Step(held);
    CHECK_NEAR(out.desired_move_uu.x,0,1e-4); CHECK_NEAR(r.pawn.x,1100,1e-4);
}
