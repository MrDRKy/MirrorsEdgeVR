#include "harness.hpp"
#include "../core/gesture_bridge.hpp"
#include "../src/shared/gestures/traversal.hpp"
namespace {
mevr::GestureBridgeIn Base(double t) {
    mevr::GestureBridgeIn in; in.time = t; in.head_tracked = true; in.hands_tracked = true;
    in.head.p = {0, 1.7f, 0}; in.head.q = {0, 0, 0, 1};
    in.hand[0].p = {-0.25f, 1.2f, -0.2f}; in.hand[1].p = {0.25f, 1.2f, -0.2f};
    in.hand[0].q = in.hand[1].q = {0, 0, 0, 1};
    in.gameplay = true; in.stick[1] = 1.f;
    return in;
}
// Синтетический взмах обеих рук вверх: ~4 м/с
bool RunJump(bool gameplay, int* jumps) {
    mevr::GestureBridge g; double t = 0; *jumps = 0;
    for (int i = 0; i < 40; ++i, t += 1.0 / 72) { auto in = Base(t); in.gameplay = gameplay; g.Update(in); }
    for (int i = 0; i < 12; ++i, t += 1.0 / 72) {
        auto in = Base(t); in.gameplay = gameplay; float up = 0.055f * i;
        in.hand[0].p.y += up; in.hand[1].p.y += up;
        if (g.Update(in).jump) ++*jumps;
    }
    return *jumps > 0;
}
}
TEST(gesture_bridge_upward_two_hand_swing_jumps_once) { int n; CHECK(RunJump(true, &n)); CHECK(n == 1); }
TEST(gesture_bridge_second_swing_can_rearm_before_cooldown_finishes) {
    for(double hz : {60.,72.,90.,120.}) {
        mevr::GestureBridge g;int n=0;double last=-100;
        for(int k=0;k<int(2.1*hz);++k){double t=k/hz,y=0;
            if(t>=1 && t<1.18)y=(t-1)*4;
            else if(t>=1.18 && t<1.30)y=.72-(t-1.18)*6;
            else if(t>=1.38 && t<1.56)y=(t-1.38)*4;
            else if(t>=1.56)y=.72;
            auto in=Base(t);in.hand[0].p.y+=float(y);in.hand[1].p.y+=float(y);
            if(g.Update(in).jump){CHECK(t-last>=.40-1e-8);last=t;++n;}
        }
        CHECK(n==2);
    }
}
TEST(gesture_bridge_early_completed_swing_is_not_replayed_after_cooldown) {
    for(double hz : {60.,72.,90.,120.}){
        mevr::GestureBridge g;int n=0;
        for(int k=0;k<int(2*hz);++k){double t=k/hz,y=0;
            if(t>=1&&t<1.18)y=(t-1)*4;
            else if(t>=1.18&&t<1.27)y=.72*(1-(t-1.18)/.09);
            else if(t>=1.28&&t<1.39)y=(t-1.28)*(.72/.11);
            else if(t>=1.39&&t<1.48)y=.72*(1-(t-1.39)/.09);
            auto in=Base(t);in.hand[0].p.y+=float(y);in.hand[1].p.y+=float(y);n+=g.Update(in).jump;
        }CHECK(n==1);
    }
}
TEST(gesture_bridge_early_swing_then_hold_does_not_fire_from_window_history) {
    for(double hz : {60.,72.,90.,120.}){
        mevr::GestureBridge g;int n=0;
        for(int k=0;k<int(2*hz);++k){double t=k/hz,y=0;
            if(t>=1&&t<1.18)y=(t-1)*4;
            else if(t>=1.18&&t<1.30)y=.72-(t-1.18)*6;
            else if(t>=1.38&&t<1.49)y=(t-1.38)*4;
            else if(t>=1.49)y=.44;
            auto in=Base(t);in.hand[0].p.y+=float(y);in.hand[1].p.y+=float(y);n+=g.Update(in).jump;
        }CHECK(n==1);
    }
}
TEST(gesture_bridge_second_swing_reaches_jump_after_landing_on_ledge) {
    for(double hz : {60.,72.,90.,120.}){
        trav::World world;world.boxes.push_back({{0,0,-2},{3,.7,2}});
        trav::Params p;p.wallKickEnabled=p.wallRunEnabled=p.wallJumpEnabled=p.slideEnabled=p.hookEnabled=p.glideEnabled=false;p.springGroundJump=false;p.bounceWindow=0;
        trav::Traversal tr(p,&world);tr.teleport(-.6,0,0);mevr::GestureBridge g;int jumps=0;bool landed=false;
        for(int k=0;k<int(2.8*hz);++k){double t=k/hz,y=0;
            if(t>=1&&t<1.18)y=(t-1)*4;
            else if(t>=1.18&&t<1.30)y=.72-(t-1.18)*6;
            else if(t>=1.38&&t<1.56)y=(t-1.38)*4;
            else if(t>=1.56)y=.72;
            auto in=Base(t);in.hand[0].p.y+=float(y);in.hand[1].p.y+=float(y);
            trav::Input ti;ti.dt=1/hz;ti.fx=1;ti.fz=0;ti.jump=g.Update(in).jump;
            if(jumps>0&&!landed)tr.body.vx=3;else tr.body.vx=0;
            tr.step(ti);if(tr.events.jumped||tr.events.landed)std::printf("GESTURE_LANDING hz=%.0f t=%.3f base=%.3f jump=%d land=%d\n",hz,t,tr.baseY(),int(tr.events.jumped),int(tr.events.landed));
            if(tr.events.landed&&jumps==1){landed=true;CHECK(tr.baseY()>.65);}
            if(tr.events.jumped){if(jumps==1)CHECK(landed);++jumps;}
        }CHECK(landed);CHECK(jumps==2);
    }
}
TEST(gesture_bridge_closed_gameplay_gate_blocks_jump) { int n; CHECK(!RunJump(false, &n)); CHECK(n == 0); }
TEST(gesture_bridge_still_hands_give_no_run_and_stick_scale_is_bounded) {
    mevr::GestureBridge g; double t = 0; mevr::GestureBridgeOut o;
    for (int i = 0; i < 80; ++i, t += 1.0 / 72) o = g.Update(Base(t));
    CHECK(o.run_intensity == 0.f);
    CHECK(o.stick_scale > 0.f && o.stick_scale <= 1.f);
    CHECK(!o.jump);
}
TEST(gesture_bridge_alternating_arm_swing_raises_run_intensity) {
    mevr::GestureBridge g; double t = 0; float best = 0;
    for (int i = 0; i < 144; ++i, t += 1.0 / 72) {
        auto in = Base(t); float z = 0.25f * std::sin(i / 72.f * 2 * 3.14159f * 1.8f);
        in.hand[0].p.z += z; in.hand[1].p.z -= z;
        auto o = g.Update(in); best = std::fmax(best, o.run_intensity);
    }
    CHECK(best > 0.3f);
}
TEST(gesture_bridge_invalid_input_is_safe) {
    mevr::GestureBridge g; auto in = Base(0); in.head.p.x = NAN;
    auto o = g.Update(in); CHECK(!o.jump); CHECK(o.run_intensity == 0.f);
    in = Base(0.01); in.head_tracked = false; o = g.Update(in); CHECK(!o.jump);
}
TEST(gesture_bridge_short_head_tracking_gap_cannot_become_a_jump) {
    for(double hz : {60.,72.,90.,120.}){
        mevr::GestureBridge g;int k=0;const int warm=int(hz),gap=int(.06*hz);
        for(;k<warm;++k)g.Update(Base(k/hz));
        for(int j=0;j<gap;++j,++k){auto in=Base(k/hz);in.head_tracked=false;auto out=g.Update(in);CHECK(!out.jump);CHECK(out.run_intensity==0);CHECK(out.blocked & vrgest::BlockHeadLost);}
        auto resumed=Base(k/hz);resumed.hand[0].p.y+=.65f;resumed.hand[1].p.y+=.65f;
        auto out=g.Update(resumed);CHECK(!out.jump);CHECK(out.run_intensity==0);CHECK(out.blocked & vrgest::BlockSettling);
    }
}
TEST(gesture_bridge_recovery_accepts_a_later_real_swing_once) {
    for(double hz : {60.,72.,90.,120.}){
        mevr::GestureBridge g;int k=0;int jumps=0;
        for(;k<int(hz);++k)g.Update(Base(k/hz));
        auto lost=Base(k++/hz);lost.head_tracked=false;g.Update(lost);
        const int resumed=k;
        for(;k<resumed+int(hz);++k){double age=(k-resumed)/hz;float y=.65f;
            if(age>=.45&&age<.63)y+=float((age-.45)*4);
            else if(age>=.63)y+=.72f;
            auto in=Base(k/hz);in.hand[0].p.y+=y;in.hand[1].p.y+=y;
            if(g.Update(in).jump){CHECK(age>=.45);++jumps;}
        }CHECK(jumps==1);
    }
}
TEST(gesture_bridge_invalid_head_pose_cancels_tracking_history) {
    for(int component=0;component<4;++component){
        mevr::GestureBridge g;for(int k=0;k<72;++k)g.Update(Base(k/72.));
        auto bad=Base(1);if(component==0)bad.head.p.x=NAN;if(component==1)bad.head.q.w=NAN;if(component==2)bad.head.q.x=NAN;if(component==3)bad.head.q={0,0,0,0};
        auto out=g.Update(bad);CHECK(!out.jump);CHECK(out.run_intensity==0);CHECK(out.blocked & vrgest::BlockHeadLost);
        auto restored=Base(1+1/72.);restored.hand[0].p.y+=.5f;restored.hand[1].p.y+=.5f;
        CHECK(!g.Update(restored).jump);
    }
}
TEST(gesture_bridge_tracking_cancel_wins_over_duplicate_timestamp_cache) {
    for(int fault=0;fault<4;++fault){
        mevr::GestureBridge g;mevr::GestureBridgeIn last;mevr::GestureBridgeOut out;
        for(int k=0;k<180;++k){last=Base(k/72.);float z=.25f*std::sin(k/72.f*2*3.14159f*1.8f);last.hand[0].p.z+=z;last.hand[1].p.z-=z;out=g.Update(last);}
        CHECK(out.run_intensity>.1f);
        auto lost=last;if(fault==0)lost.head_tracked=false;if(fault==1)lost.head.p.x=NAN;if(fault==2)lost.head.q.x=NAN;if(fault==3)lost.head.q={0,0,0,0};
        out=g.Update(lost);CHECK(!out.jump);CHECK(out.run_intensity==0);CHECK(out.blocked & vrgest::BlockHeadLost);CHECK_NEAR(out.stick_scale,1,1e-6);
        last.time+=1/72.;out=g.Update(last);CHECK(!out.jump);CHECK(out.run_intensity==0);CHECK(out.blocked & vrgest::BlockSettling);
    }
}
TEST(gesture_bridge_head_norm_contract_matches_tracker_boundaries) {
    for(float w : {.5f,2.f,0.f,1.f,-1.f,1.5f}){
        const bool expected=std::fabs(w)>.5f&&std::fabs(w)<2.f;
        auto in=Base(0);in.head.q={0,0,0,w};
        CHECK((vrgest::HeadPoseNorm({0,1.7,0},{0,0,0,w})>0)==expected);
        mevr::GestureBridge g;auto out=g.Update(in);CHECK(bool(out.blocked & vrgest::BlockHeadLost)==!expected);
    }
    CHECK(vrgest::HeadPoseNorm({NAN,0,0},{})==0);
    CHECK(vrgest::HeadPoseNorm({0,0,0},{INFINITY,0,0,1})==0);
}
TEST(gesture_bridge_duplicate_cancellation_cannot_keep_cached_run) {
    for(int fault=0;fault<6;++fault){
        mevr::GestureBridge g;mevr::GestureBridgeIn last;mevr::GestureBridgeOut out;
        for(int k=0;k<180;++k){last=Base(k/72.);float z=.25f*std::sin(k/72.f*2*3.14159f*1.8f);last.hand[0].p.z+=z;last.hand[1].p.z-=z;out=g.Update(last);}
        CHECK(out.run_intensity>.1f);
        if(fault==0)last.hands_tracked=false;
        if(fault==1)last.hand[0].p.x=last.hand[1].p.x=NAN;
        if(fault==2)last.gameplay=false;
        if(fault==3)last.menu=true;
        if(fault==4)last.cutscene=true;
        if(fault==5)++last.origin_gen;
        out=g.Update(last);CHECK(!out.jump);CHECK(out.run_intensity==0);
        if(fault<2)CHECK(out.blocked & vrgest::BlockNoUsableHand);
        if(fault==2)CHECK(out.blocked & vrgest::BlockGameplayInactive);
        if(fault==3)CHECK(out.blocked & vrgest::BlockMenu);
        if(fault==4)CHECK(out.blocked & vrgest::BlockCutscene);
        if(fault==5)CHECK(out.blocked & vrgest::BlockSettling);
    }
}
TEST(gesture_bridge_duplicate_hand_loss_breaks_partial_jump_history) {
    mevr::GestureBridge g;for(int k=0;k<72;++k)g.Update(Base(k/72.));
    for(int k=72;k<=77;++k){auto i=Base(k/72.);i.hand[0].p.y+=.045f*(k-71);i.hand[1].p.y+=.045f*(k-71);CHECK(!g.Update(i).jump);}
    auto lost=Base(77/72.);lost.hands_tracked=false;g.Update(lost);
    auto resumed=Base(78/72.);resumed.hand[0].p.y+=.45f;resumed.hand[1].p.y+=.45f;CHECK(!g.Update(resumed).jump);
    int jumps=0;
    for(int k=79;k<160;++k){auto i=Base(k/72.);float y=.45f;double age=(k-78)/72.;if(age>.45)y+=float(std::min(.18,age-.45)*4);i.hand[0].p.y+=y;i.hand[1].p.y+=y;if(g.Update(i).jump){CHECK(age>.45);++jumps;}}
    CHECK(jumps==1);
}
TEST(gesture_bridge_ordinary_duplicate_preserves_run) {
    mevr::GestureBridge g;mevr::GestureBridgeIn last;mevr::GestureBridgeOut out;
    for(int k=0;k<180;++k){last=Base(k/72.);float z=.25f*std::sin(k/72.f*2*3.14159f*1.8f);last.hand[0].p.z+=z;last.hand[1].p.z-=z;out=g.Update(last);}
    auto dup=g.Update(last);CHECK(out.run_intensity>.1f);CHECK_NEAR(dup.run_intensity,out.run_intensity,1e-6);CHECK(!dup.jump);CHECK(dup.blocked & vrgest::BlockDuplicateTime);
}
TEST(gesture_bridge_known_missing_hand_does_not_reset_other_hand_on_duplicate) {
    mevr::GestureBridge g;float best=0;
    for(int k=0;k<180;++k){auto in=Base(k/72.);in.hand[0].p.x=NAN;in.hand[1].p.z+=.25f*std::sin(k/72.f*2*3.14159f*1.8f);
        auto out=g.Update(in);auto dup=g.Update(in);best=std::fmax(best,out.run_intensity);
        CHECK_NEAR(dup.run_intensity,out.run_intensity,1e-6);CHECK(!dup.jump);
    }CHECK(best>.1f);
}
