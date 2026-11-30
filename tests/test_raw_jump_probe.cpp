#include "harness.hpp"
#include "../core/raw_jump_probe.hpp"
#include "../core/gesture_bridge.hpp"
using P = mevr::RawJumpProbe;
TEST(raw_probe_waits_for_explicit_go_and_ready) {
    P p; CHECK(p.Step(false,true,100).state==P::State::Idle);
    CHECK(p.Step(true,false,200).state==P::State::Idle);
    CHECK(p.Step(true,true,300).state==P::State::Active);
}
TEST(raw_probe_bounded_single_swing_returns_neutral) {
    P p; float peak=0;
    for(uint64_t t=0;t<=3000;t+=10) { auto s=p.Step(true,true,t);peak=std::fmax(peak,s.handRise);
        CHECK(s.handRise>=0 && s.handRise<=.65001f);
        if(t==700) CHECK_NEAR(s.handRise,.4f,.0001);
        if(t==3000) {CHECK(s.state==P::State::Done);CHECK(s.handRise==0);}
    }
    CHECK_NEAR(peak,.65,.0001); CHECK(p.Step(true,true,4000).state==P::State::Done);
    p.Step(false,true,4010); CHECK(p.Step(true,true,4020).state==P::State::Active);
}
TEST(raw_probe_cancel_requires_release_before_restart) {
    for(int cause=0;cause<4;++cause) { P p;p.Step(true,true,1000);p.Step(true,true,1050);
        auto s=p.Step(cause!=0,cause!=1,cause==2?1040:cause==3?1200:1100);
        CHECK(s.state==P::State::Cancelled);CHECK(s.handRise==0);
        CHECK(p.Step(true,true,1250).state==P::State::Cancelled);
        p.Step(false,true,1300);CHECK(p.Step(true,true,1350).state==P::State::Active);
    }
}
static int ProbeJumps(bool gameplay,int hz) {
    P p;mevr::GestureBridge g;g.SetJumpScale(1.1f);int n=0;
    for(int i=0;i<=hz*4;++i) {
        uint64_t ms=uint64_t(i*1000/hz);auto s=p.Step(true,true,ms);
        mevr::GestureBridgeIn in;in.time=double(ms)*.001;in.head_tracked=in.hands_tracked=true;
        in.gameplay=gameplay;in.head.p={0,1.6f,0};in.head.q={0,0,0,1};
        for(int h=0;h<2;++h){in.hand[h].p={h?.25f:-.25f,1.2f+s.handRise,-.3f};in.hand[h].q={0,0,0,1};}
        n+=g.Update(in).jump;
    }return n;
}
TEST(raw_probe_real_detector_one_jump_at_multiple_rates) {
    for(int hz : {60,72,90,120}) CHECK(ProbeJumps(true,hz)==1);
}
TEST(raw_probe_gameplay_gate_blocks_same_motion) {
    for(int hz : {60,72,90,120}) CHECK(ProbeJumps(false,hz)==0);
}
