#include "harness.hpp"
#include "../host/vpad_liveness.hpp"
namespace {
struct DeadlineSink : mevr::ReportSink {
    mevr::XboxReport latest{}; int attempts = 0; bool works = true;
    bool Send(const mevr::XboxReport& r) override { ++attempts; if (works) latest = r; return works; }
};
mevr::ViewsPayload Frame(uint64_t id, uint64_t time) {
    mevr::ViewsPayload v{}; v.session_state = 5; v.frame_id = id; v.host_time_ms = time;
    v.buttons = mevr::btn::A; v.stick[1] = 1; return v;
}
}
TEST(vpad_liveness_idle_deadline_releases_once_and_recovers) {
    DeadlineSink sink; mevr::VPadBridge bridge(sink); mevr::VPadLiveness guard(bridge,250);
    CHECK(guard.Push(Frame(1,1000),mevr::ReadStatus::Ok,1000,0.02f).delivered);
    CHECK(sink.latest.buttons&mevr::xbox::LB); CHECK(guard.Live());
    CHECK(guard.Tick(1250)); CHECK(guard.Live());
    CHECK(guard.Tick(1251)); CHECK(!guard.Live()); CHECK(sink.latest.buttons==0); CHECK(sink.latest.ly==0);
    int attempts = sink.attempts; CHECK(guard.Tick(1300)); CHECK(sink.attempts==attempts);
    CHECK(guard.Push(Frame(2,1301),mevr::ReadStatus::Ok,1301,0.02f).delivered); CHECK(guard.Live());
}
TEST(vpad_liveness_duplicate_does_not_keep_controls_or_repeat_turn) {
    DeadlineSink sink; mevr::Config cfg; cfg.snap_turn = true;
    mevr::VPadBridge bridge(sink,cfg); mevr::VPadLiveness guard(bridge,250);
    auto v = Frame(1,1000); v.stick[2] = 1;
    CHECK(guard.Push(v,mevr::ReadStatus::Ok,1000,0.02f).actions.turn_rad>0);
    auto dup = guard.Push(v,mevr::ReadStatus::Ok,1100,0.02f);
    CHECK(dup.actions.turn_rad==0); CHECK(dup.actions.pressed==0);
    guard.Push(v,mevr::ReadStatus::Ok,1251,0.02f); CHECK(!guard.Live()); CHECK(sink.latest.buttons==0);
    v.frame_id = 2; v.host_time_ms = 1260;
    CHECK(guard.Push(v,mevr::ReadStatus::Ok,1260,0.02f).actions.turn_rad==0);
}
TEST(vpad_liveness_focus_invalid_timestamp_and_clock_reversal_neutralize) {
    for (int reason=0; reason<5; ++reason) {
        DeadlineSink sink; mevr::VPadBridge bridge(sink); mevr::VPadLiveness guard(bridge);
        auto v = Frame(1,1000); guard.Push(v,mevr::ReadStatus::Ok,1000,0.02f);
        v.frame_id = 2;
        if (reason==0) v.session_state = 4;
        if (reason==1) v.host_time_ms = 2000;
        if (reason==2) v.frame_id = 0;
        if (reason==3) v.host_time_ms = 700;
        if (reason==4) guard.Tick(900);
        else guard.Push(v,mevr::ReadStatus::Ok,1100,0.02f);
        CHECK(!guard.Live()); CHECK(sink.latest.buttons==0); CHECK(sink.latest.ly==0);
    }
}
TEST(vpad_liveness_failed_neutral_retries_but_cannot_claim_release) {
    DeadlineSink sink; mevr::VPadBridge bridge(sink); mevr::VPadLiveness guard(bridge);
    guard.Push(Frame(1,1000),mevr::ReadStatus::Ok,1000,0.02f); sink.works = false;
    CHECK(!guard.Tick(1300)); CHECK(sink.latest.buttons&mevr::xbox::LB); CHECK(!guard.Live());
    int attempts = sink.attempts; CHECK(!guard.Tick(1310)); CHECK(sink.attempts>attempts);
    sink.works = true; CHECK(guard.Tick(1320)); CHECK(sink.latest.buttons==0);
}
TEST(vpad_liveness_delayed_arrival_does_not_extend_publication_deadline) {
    DeadlineSink sink; mevr::VPadBridge bridge(sink); mevr::VPadLiveness guard(bridge);
    guard.Push(Frame(1,1000),mevr::ReadStatus::Ok,1200,0.02f);
    CHECK(guard.Live()); guard.Tick(1251); CHECK(!guard.Live()); CHECK(sink.latest.buttons==0);
}
