#include "vpad.hpp"
#include <algorithm>
#include <cmath>
namespace mevr {
namespace {
float Axis(float x) { return std::isfinite(x) ? std::clamp(x,-1.f,1.f) : 0.f; }
float Trigger(float x) { return std::isfinite(x) ? std::clamp(x,0.f,1.f) : 0.f; }
int16_t PackAxis(float x) { return static_cast<int16_t>(std::lround(Axis(x)*32767.f)); }
Config SafeConfig(Config c) {
    Config defaults;
    if (!std::isfinite(c.stick_deadzone)||c.stick_deadzone<0||c.stick_deadzone>0.9f) c.stick_deadzone=defaults.stick_deadzone;
    if (!std::isfinite(c.snap_angle_deg)||c.snap_angle_deg<5||c.snap_angle_deg>90) c.snap_angle_deg=defaults.snap_angle_deg;
    if (!std::isfinite(c.smooth_turn_deg_s)||c.smooth_turn_deg_s<10||c.smooth_turn_deg_s>360) c.smooth_turn_deg_s=defaults.smooth_turn_deg_s;
    return c;
}
}
VPadBridge::VPadBridge(ReportSink& s, Config c, VPadBindings b) : sink_(s), config_(SafeConfig(c)), bindings_(b), mapper_(config_) {
    bindings_.trigger_press=std::isfinite(b.trigger_press)?std::clamp(b.trigger_press,0.f,1.f):0.5f;
}
VPadBridge::~VPadBridge() { Release(); }
MoveOut VPadBridge::NeutralActions() {
    // Preserve the mapper's turn hysteresis through a lost frame. Sending RX=0
    // to the mapper would falsely rearm a still-held snap stick on reconnect.
    auto actions=mapper_.Update({0,0,last_turn_axis_,0,0},0); actions.turn_rad=0; return actions;
}
bool VPadBridge::Release() { NeutralActions(); return sink_.Send({}); }
VPadOutput VPadBridge::Update(const ViewsPayload& v, ReadStatus status, float dt) {
    VPadOutput out;
    if (status!=ReadStatus::Ok || v.session_state<3 || v.session_state>6 || !std::isfinite(dt) || dt<=0 || dt>0.25f) {
        out.actions=NeutralActions();
        out.delivered=sink_.Send({}); return out;
    }
    PadIn in{Axis(v.stick[0]),Axis(v.stick[1]),Axis(v.stick[2]),Axis(v.stick[3]),v.buttons};
    if (Trigger(v.trigger[1])>bindings_.trigger_press) in.buttons|=btn::RTrig;
    out.actions=mapper_.Update(in,dt); last_turn_axis_=in.rx; // mapper owns deadzone/actions/snap
    out.report.lx=PackAxis(out.actions.move.y); out.report.ly=PackAxis(out.actions.move.x);
    if (out.actions.held&act::Jump) out.report.buttons|=bindings_.jump;
    if (out.actions.held&act::Slide) out.report.buttons|=bindings_.slide;
    if (out.actions.held&act::Interact) out.report.buttons|=bindings_.interact;
    if (out.actions.held&act::Menu) out.report.buttons|=bindings_.menu;
    if (out.actions.held&act::SlowMo) out.report.buttons|=bindings_.slowmo;
    out.report.lt=static_cast<uint8_t>(std::lround(Trigger(v.trigger[0])*255));
    if (out.actions.held&act::Slide) out.report.lt=255;
    if (out.actions.held&act::Reload) {
        const float pressure=Trigger(v.trigger[1]);
        // An explicit digital RTrig flag still works if no analogue value exists.
        out.report.rt=static_cast<uint8_t>(std::lround((pressure>bindings_.trigger_press?pressure:1.f)*255));
    }
    out.report.rx=PackAxis(rx_extra);
    out.report.buttons|=extra_buttons;
    // XInput axes cannot express an exact snap angle. Right axes remain neutral;
    // one native consumer must apply actions.turn_rad to the room/game yaw.
    out.delivered=sink_.Send(out.report);
    if (!out.delivered) { sink_.Send({}); out.report={}; out.actions=NeutralActions(); }
    return out;
}
} // namespace mevr
#ifdef MEVR_WITH_VIGEM
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <ViGEm/Client.h>
namespace mevr {
struct ViGEmSink::Impl { PVIGEM_CLIENT client=nullptr; PVIGEM_TARGET target=nullptr; uint32_t error=0; };
ViGEmSink::ViGEmSink() : impl_(new Impl) {}
ViGEmSink::~ViGEmSink() { Close(); }
bool ViGEmSink::Open() {
    if (impl_->target) return true;
    impl_->client=vigem_alloc();
    if (!impl_->client) { impl_->error=VIGEM_ERROR_WINAPI; return false; }
    impl_->error=vigem_connect(impl_->client);
    if (!VIGEM_SUCCESS(impl_->error)) { Close(); return false; }
    impl_->target=vigem_target_x360_alloc();
    if (!impl_->target) { impl_->error=VIGEM_ERROR_WINAPI; Close(); return false; }
    impl_->error=vigem_target_add(impl_->client,impl_->target);
    if (!VIGEM_SUCCESS(impl_->error)) { vigem_target_free(impl_->target); impl_->target=nullptr; Close(); return false; }
    if (!Send({})) { Close(); return false; }
    return true;
}
bool ViGEmSink::Send(const XboxReport& r) {
    if (!impl_->target) return false;
    XUSB_REPORT x{}; x.wButtons=r.buttons; x.bLeftTrigger=r.lt; x.bRightTrigger=r.rt;
    x.sThumbLX=r.lx; x.sThumbLY=r.ly; x.sThumbRX=r.rx; x.sThumbRY=r.ry;
    impl_->error=vigem_target_x360_update(impl_->client,impl_->target,x); return VIGEM_SUCCESS(impl_->error);
}
void ViGEmSink::Close() {
    uint32_t error=impl_->error;
    if (impl_->target) { Send({}); vigem_target_remove(impl_->client,impl_->target); vigem_target_free(impl_->target); impl_->target=nullptr; }
    if (impl_->client) { vigem_disconnect(impl_->client); vigem_free(impl_->client); impl_->client=nullptr; }
    impl_->error=error;
}
uint32_t ViGEmSink::LastError() const { return impl_->error; }
} // namespace mevr
#endif
