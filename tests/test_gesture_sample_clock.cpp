#include "harness.hpp"
#include "../core/gesture_sample_clock.hpp"
#include "../core/gesture_bridge.hpp"
#include "../core/session_record.hpp"

// Same behavioural contract as the red run against the previous live clock.
using GestureClockUnderTest=mevr::GestureSampleClock;
using namespace mevr;

TEST(gesture_clock_coalesces_near_duplicate_without_advancing_derivatives) {
    GestureClockUnderTest c;c.Step(1000,{1000000000,true});
    const auto accepted=c.Step(1014,{1013888889,true});
    const auto near=c.Step(1029,{1013888890,true});
    CHECK(!near.reset);CHECK_NEAR(near.time,accepted.time,1e-12);CHECK_NEAR(near.dt,0,1e-12);
    const auto next=c.Step(1043,{1027777778,true});
    CHECK(!next.reset);CHECK_NEAR(next.dt,.013888889,1e-10);
}
TEST(gesture_clock_accumulates_against_admitted_time_and_observes_raw_rollback) {
    GestureClockUnderTest c;const auto first=c.Step(1000,{1000000000,true});
    CHECK_NEAR(c.Step(1001,{1000040000,true}).time,first.time,1e-12);
    CHECK_NEAR(c.Step(1002,{1000080000,true}).time,first.time,1e-12);
    auto next=c.Step(1003,{1000120000,true});CHECK_NEAR(next.dt,.00012,1e-10);
    c.Step(1004,{1000160000,true});
    CHECK(c.Step(1005,{1000140000,true}).reset); // Still above last admitted; raw went backwards.
}
TEST(gesture_clock_stalled_prediction_expires_without_using_arrival_derivative) {
    GestureClockUnderTest c;c.Step(1000,{1000000000,true});
    auto s=c.Step(1050,{1000000001,true});CHECK(!s.reset);CHECK_NEAR(s.dt,0,1e-12);
    s=c.Step(1101,{1000000002,true});CHECK(s.reset);CHECK_NEAR(s.dt,0,1e-12);
    CHECK(c.Step(1102,{2000000000,true}).reset);
    CHECK(c.Step(1103,{0,false}).reset);
    CHECK_NEAR(c.Step(1117,{0,false}).dt,.014,1e-10);
}
static GestureBridgeIn MovingInput(int k) {
    GestureBridgeIn in;in.head_tracked=in.hands_tracked=in.gameplay=true;
    in.head.p={0,1.7f,0};in.head.q={0,0,0,1};in.stick[1]=1;
    const float z=.2f*std::sin(k*.138f);
    in.hand[0].p={-.25f,1.2f,-.4f+z};in.hand[1].p={.25f,1.2f,-.4f-z};return in;
}
TEST(gesture_clock_near_duplicate_head_noise_preserves_run_and_cancellation) {
    for(int cancel=0;cancel<5;++cancel){
        GestureClockUnderTest clock;GestureBridge bridge;GestureBridgeOut out;GestureBridgeIn in;
        int k=0;int64_t ns=0;uint64_t arrival=0;
        for(;k<260;++k){ns=1000000000ll+int64_t(k)*13888889ll;arrival=1000+k*14;
            auto t=clock.Step(arrival,{ns,true});in=MovingInput(k);in.time=t.time;out=bridge.Update(in);
            if(out.run_intensity>.7f)break;
        }
        CHECK(out.run_intensity>.7f);const float previous=out.run_intensity;
        const auto t=clock.Step(arrival+15,{ns+1,true});in.time=t.time;in.head.p.x+=.0002f;
        if(cancel==1)in.hands_tracked=false;
        if(cancel==2)in.menu=true;
        if(cancel==3)++in.origin_gen;
        if(cancel==4)in.head_tracked=false;
        out=bridge.Update(in);CHECK(!out.jump);
        if(cancel)CHECK_NEAR(out.run_intensity,0,1e-6);
        else CHECK_NEAR(out.run_intensity,previous,1e-6);
        if(cancel){
            // Recovery must seed history, never complete a cached partial jump.
            in.hands_tracked=in.head_tracked=true;in.menu=false;
            in.hand[0].p.y+=.7f;in.hand[1].p.y+=.7f;
            in.time=clock.Step(arrival+16,{ns+2,true}).time;
            out=bridge.Update(in);CHECK(!out.jump);CHECK_NEAR(out.run_intensity,0,1e-6);
            in.time=clock.Step(arrival+29,{ns+13888889,true}).time;
            CHECK(!bridge.Update(in).jump);
        }
    }
}
TEST(gesture_clock_live_and_raw_session_replay_share_temporal_policy) {
    GestureSampleClock clock;GestureBridge live;SessionReplay replay;
    int64_t ns=1000000000;bool sawCoalesced=false;
    for(int k=0;k<300;++k){
        if(k)ns+=(k%7==0?1:13888889);
        SessionRow row;row.t_ms=1000+k*14;row.pose_time={ns,true};row.gestures=true;
        row.reset=k==0;row.input=MovingInput(k);row.input.time=clock.Step(row.t_ms,row.pose_time).time;
        if(k%7==0&&k){row.input.head.p.x+=.0002f;sawCoalesced=true;}
        auto expected=live.Update(row.input);SessionRow decoded;
        CHECK(DecodeSessionRow(EncodeSessionRow(row),decoded));auto got=replay.Apply(decoded);
        CHECK(got.jump==expected.jump);CHECK(got.blocked==expected.blocked);
        CHECK_NEAR(got.run_intensity,expected.run_intensity,1e-6);
    }
    CHECK(sawCoalesced);
}
TEST(gesture_clock_keeps_regular_prediction_independent_of_arrival_jitter) {
    GestureClockUnderTest a,b;
    for(int k=0;k<260;++k){const int64_t ns=1000000000ll+int64_t(k)*13888889ll;
        auto x=a.Step(1000+k*14,{ns,true});auto y=b.Step(1000+(k/2)*28+(k%2),{ns,true});
        CHECK(x.reset==y.reset);CHECK_NEAR(x.dt,y.dt,1e-10);CHECK_NEAR(x.time,y.time,1e-10);
    }
}
TEST(gesture_clock_tracking_recovery_reset_matches_replay_at_admission_boundary) {
    GestureSampleClock clock;GestureBridge live;SessionReplay replay;
    SessionRow row;row.t_ms=1000;row.pose_time={1000000000,true};row.gestures=true;
    row.input=MovingInput(0);row.input.time=clock.Step(row.t_ms,row.pose_time).time;
    live.Update(row.input);replay.Apply(row);
    // xrLocate failure emits no CSV row. Host resets both clocks and bridge;
    // the recovery row carries reset so the replay performs the same operation.
    clock.Reset();live.Reset();row.reset=true;row.t_ms=1014;row.pose_time.ns=1000000100;
    row.input.time=clock.Step(row.t_ms,row.pose_time).time;
    auto expected=live.Update(row.input);auto got=replay.Apply(row);CHECK(got.blocked==expected.blocked);
    row.reset=false;row.t_ms=1028;row.pose_time.ns=1000100050;
    row.input.time=clock.Step(row.t_ms,row.pose_time).time;
    expected=live.Update(row.input);got=replay.Apply(row);
    CHECK(got.blocked==expected.blocked);CHECK(!got.jump);CHECK_NEAR(got.run_intensity,0,1e-6);
}
