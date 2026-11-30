#include "harness.hpp"
#include "../core/pose_sample_clock.hpp"
#include "../core/gesture_bridge.hpp"
using namespace mevr;
TEST(pose_sample_clock_derivatives_do_not_depend_on_host_arrival_jitter) {
    GestureBridge regular,jittered;PoseSampleClock a,b;float maxRun=0;
    for(int k=0;k<260;++k){const auto ns=1000000000ll+int64_t(k)*13888889ll;
        const uint64_t hostA=1000+uint64_t(k)*14,hostB=1000+uint64_t(k/2)*28+uint64_t(k%2);
        auto ta=a.Step(hostA,{ns,true}),tb=b.Step(hostB,{ns,true});CHECK_NEAR(ta.dt,tb.dt,1e-10);
        GestureBridgeIn in;in.head_tracked=in.hands_tracked=in.gameplay=true;in.head.p={0,1.7f,0};in.head.q={0,0,0,1};in.stick[1]=1;
        const float z=.2f*std::sin(k*.138f);in.hand[0].p={-.25f,1.2f,-.4f+z};in.hand[1].p={.25f,1.2f,-.4f-z};
        in.time=ta.time;const auto x=regular.Update(in);in.time=tb.time;const auto y=jittered.Update(in);
        CHECK(x.blocked==y.blocked);CHECK_NEAR(x.run_intensity,y.run_intensity,1e-6);CHECK(x.jump==y.jump);maxRun=std::max(maxRun,x.run_intensity);
    }CHECK(maxRun>.5f);
}
TEST(pose_sample_clock_duplicate_rollback_gap_and_domain_change) {
    PoseSampleClock c;CHECK(c.Step(1000,{1000000000,true}).reset);
    auto s=c.Step(1001,{1014000000,true});CHECK(!s.reset);CHECK_NEAR(s.dt,.014,1e-10);
    s=c.Step(1028,{1014000000,true});CHECK(!s.reset);CHECK_NEAR(s.dt,0,1e-10);
    CHECK(c.Step(1029,{1010000000,true}).reset);CHECK(c.Step(1030,{2000000000,true}).reset);
    CHECK(c.Step(1031,{0,false}).reset);CHECK_NEAR(c.Step(1045,{0,false}).dt,.014,1e-10);
}
