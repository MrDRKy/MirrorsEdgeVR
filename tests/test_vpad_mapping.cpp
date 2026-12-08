#include "harness.hpp"
#include "../host/vpad.cpp"
#include <vector>
namespace {
struct FakeReportSink : mevr::ReportSink {
    std::vector<mevr::XboxReport> reports; bool succeed=true;
    bool Send(const mevr::XboxReport& r) override { reports.push_back(r); return succeed; }
};
mevr::ViewsPayload Live() { mevr::ViewsPayload v{}; v.session_state=5; return v; }
bool Neutral(const mevr::XboxReport& r) { return !r.buttons&&!r.lt&&!r.rt&&!r.lx&&!r.ly&&!r.rx&&!r.ry; }
}
TEST(vpad_axes_deadzone_and_action_mapping_use_core) {
    FakeReportSink sink; mevr::VPadBridge bridge(sink); auto v=Live();
    v.stick[0]=0.1f; v.stick[1]=0.1f;
    CHECK(Neutral(bridge.Update(v,mevr::ReadStatus::Ok,0.02f).report));
    v.stick[0]=0; v.stick[1]=0.575f;
    auto o=bridge.Update(v,mevr::ReadStatus::Ok,0.02f); CHECK_NEAR(o.report.ly,16384,1); CHECK(o.report.lx==0);
    v.stick[0]=1; v.stick[1]=0; v.buttons=mevr::btn::A|mevr::btn::B|mevr::btn::X|mevr::btn::Y;
    o=bridge.Update(v,mevr::ReadStatus::Ok,0.02f); CHECK(o.report.lx==32767); CHECK(o.report.ly==0);
    CHECK(o.report.buttons==(mevr::xbox::LB|mevr::xbox::Start)); CHECK(o.report.lt==255);   // ME: прыжок=LB, присед/подкат=LT; X не жмёт A (07.12)
    CHECK(o.actions.pressed==(mevr::act::Jump|mevr::act::Slide|mevr::act::Menu));
    CHECK(o.delivered);
}
TEST(vpad_triggers_and_negative_axis) {
    FakeReportSink sink; mevr::VPadBridge bridge(sink); auto v=Live(); v.stick[1]=-1; v.trigger[0]=0.25f; v.trigger[1]=0.75f;
    auto o=bridge.Update(v,mevr::ReadStatus::Ok,0.02f);
    CHECK(o.report.ly==-32767); CHECK(o.report.lt==64); CHECK(o.report.rt==191); CHECK(o.actions.held&mevr::act::Reload);
    v.trigger[1]=0.4f; o=bridge.Update(v,mevr::ReadStatus::Ok,0.02f); CHECK(o.report.rt==0); CHECK(o.actions.released&mevr::act::Reload);
}
TEST(vpad_exact_turn_is_sideband_and_snap_rearms) {
    FakeReportSink sink; mevr::Config c; c.snap_turn=true; mevr::VPadBridge bridge(sink,c); auto v=Live(); v.stick[2]=1;
    auto o=bridge.Update(v,mevr::ReadStatus::Ok,0.02f); CHECK_NEAR(o.actions.turn_rad,mevr::kPi/6,1e-5); CHECK(o.report.rx==0);
    CHECK_NEAR(bridge.Update(v,mevr::ReadStatus::Ok,0.02f).actions.turn_rad,0,1e-6);
    v.stick[2]=0; bridge.Update(v,mevr::ReadStatus::Ok,0.02f); v.stick[2]=-1;
    CHECK_NEAR(bridge.Update(v,mevr::ReadStatus::Ok,0.02f).actions.turn_rad,-mevr::kPi/6,1e-5);
    mevr::VPadBridge smooth(sink); v.stick[2]=1;
    CHECK_NEAR(smooth.Update(v,mevr::ReadStatus::Ok,0.1f).actions.turn_rad,12*mevr::kPi/180,1e-5);
}
TEST(vpad_stale_and_all_failure_states_release_every_control) {
    for (auto status:{mevr::ReadStatus::Stale,mevr::ReadStatus::Busy,mevr::ReadStatus::BadVersion,mevr::ReadStatus::NotReady}) {
        FakeReportSink sink; mevr::VPadBridge bridge(sink); auto v=Live(); v.buttons=mevr::btn::A|mevr::btn::B; v.stick[0]=1; v.trigger[0]=v.trigger[1]=1;
        bridge.Update(v,mevr::ReadStatus::Ok,0.02f); auto o=bridge.Update(v,status,0.02f);
        CHECK(Neutral(o.report)); CHECK(Neutral(sink.reports.back())); CHECK(o.actions.released&mevr::act::Jump);
        CHECK_NEAR(o.actions.turn_rad,0,1e-6); CHECK(bridge.Update(v,mevr::ReadStatus::Ok,0.02f).actions.pressed&mevr::act::Jump);
    }
}
TEST(vpad_invalid_input_and_sink_error_fail_neutral) {
    FakeReportSink sink; { mevr::VPadBridge bridge(sink); auto v=Live(); v.stick[0]=NAN; v.stick[1]=INFINITY; v.trigger[0]=NAN;
        CHECK(Neutral(bridge.Update(v,mevr::ReadStatus::Ok,0.02f).report));
        v.buttons=mevr::btn::A; CHECK(Neutral(bridge.Update(v,mevr::ReadStatus::Ok,NAN).report));
        v.session_state=1; CHECK(Neutral(bridge.Update(v,mevr::ReadStatus::Ok,0.02f).report));
        v.session_state=5; sink.succeed=false; CHECK(!bridge.Update(v,mevr::ReadStatus::Ok,0.02f).delivered); CHECK(Neutral(sink.reports.back()));
    } CHECK(Neutral(sink.reports.back()));
}
TEST(vpad_stale_and_send_failure_preserve_snap_hysteresis) {
    FakeReportSink sink; mevr::Config c; c.snap_turn=true; mevr::VPadBridge bridge(sink,c); auto v=Live(); v.stick[2]=1;
    CHECK(bridge.Update(v,mevr::ReadStatus::Ok,0.02f).actions.turn_rad>0);
    bridge.Update(v,mevr::ReadStatus::Stale,0.02f);
    CHECK_NEAR(bridge.Update(v,mevr::ReadStatus::Ok,0.02f).actions.turn_rad,0,0);
    v.stick[2]=0; bridge.Update(v,mevr::ReadStatus::Ok,0.02f); v.stick[2]=1; sink.succeed=false;
    auto bad=bridge.Update(v,mevr::ReadStatus::Ok,0.02f);
    CHECK(!bad.delivered); CHECK(Neutral(bad.report)); CHECK_NEAR(bad.actions.turn_rad,0,0);
    sink.succeed=true; CHECK_NEAR(bridge.Update(v,mevr::ReadStatus::Ok,0.02f).actions.turn_rad,0,0);
    v.stick[2]=0; bridge.Update(v,mevr::ReadStatus::Ok,0.02f); v.stick[2]=1;
    CHECK(bridge.Update(v,mevr::ReadStatus::Ok,0.02f).actions.turn_rad>0);
}
TEST(vpad_public_parameters_remain_finite_and_pack_in_range) {
    for(float threshold:{-1.f,1.5f,INFINITY,NAN}) {
        FakeReportSink sink; mevr::Config c; c.smooth_turn_deg_s=NAN; c.stick_deadzone=1; c.snap_angle_deg=INFINITY;
        mevr::VPadBindings b; b.trigger_press=threshold; mevr::VPadBridge bridge(sink,c,b); auto v=Live();
        auto o=bridge.Update(v,mevr::ReadStatus::Ok,0.02f); CHECK(!(o.actions.held&mevr::act::Reload));
        v.buttons=mevr::btn::RTrig; v.stick[2]=1; o=bridge.Update(v,mevr::ReadStatus::Ok,0.02f);
        CHECK(std::isfinite(o.actions.turn_rad)); CHECK(o.actions.held&mevr::act::Reload);
        CHECK(o.report.rt==255);
    }
}
TEST(vpad_left_x_sends_no_use) {   // 07.12, пользователь: «Убирай» Use с левой X — X только задачи
    FakeReportSink sink; mevr::VPadBridge bridge(sink); auto v=Live(); v.buttons=mevr::btn::X;
    auto o=bridge.Update(v,mevr::ReadStatus::Ok,0.02f); CHECK(o.report.buttons==0); CHECK(o.actions.held==0);
}
TEST(vpad_physical_a_is_slowmo_not_jump) {
    FakeReportSink sink; mevr::VPadBridge bridge(sink); auto v=Live(); v.stick[1]=1; v.buttons=mevr::btn::PhysA;
    auto o=bridge.Update(v,mevr::ReadStatus::Ok,0.02f); CHECK(o.report.buttons==mevr::xbox::X); CHECK((o.actions.held&mevr::act::Jump)==0);
}
