#pragma once
#include <memory>
#include "../core/shm_protocol.hpp"
#include "../core/input_map.hpp"
namespace mevr {
struct XboxReport {
    uint16_t buttons=0; uint8_t lt=0, rt=0;
    int16_t lx=0, ly=0, rx=0, ry=0;
};
namespace xbox { constexpr uint16_t A=0x1000, B=0x2000, X=0x4000, Y=0x8000, Start=0x0010, Back=0x0020, LB=0x0100; }
struct ReportSink { virtual ~ReportSink()=default; virtual bool Send(const XboxReport&)=0; };
struct VPadBindings {
    uint16_t jump=xbox::LB, slide=0,   // ME (TdInput.ini): Jump=LeftShoulder, Crouch/slide=LeftTrigger (slide выдаётся как lt=255)
         interact=xbox::A, menu=xbox::Start, slowmo=xbox::X;   // GBA_Use = XboxTypeS_A; Xbox X в ME = ReactionTime (слоумо) — 24.10 снят с кнопки X
    // Reload is an RT report; confirm/remap the game's native binding before use.
    float trigger_press=0.5f;
};
struct VPadOutput {
    XboxReport report;
    MoveOut actions; // authoritative turn_rad goes to native camera hook (snap AND smooth)
    bool delivered=false;
};
// Sink must outlive bridge. Single update owner; no background threads or auto-connect.
class VPadBridge {
public:
    VPadBridge(ReportSink& sink, Config config={}, VPadBindings bindings={});
    ~VPadBridge();
    VPadBridge(const VPadBridge&)=delete;
    VPadBridge& operator=(const VPadBridge&)=delete;
    VPadOutput Update(const ViewsPayload&, ReadStatus status, float dt_s);
    bool Release();
    uint16_t extra_buttons=0;   // кнопки поверх маппинга, выставляет владелец (импульс Back пропуска катсцены, core/cine_skip.hpp)
    float rx_extra=0;   // [-1..1]: правый стик, выставляется владельцем (тело следует за головой + стик пользователя)
private:
    MoveOut NeutralActions();
    ReportSink& sink_; Config config_; VPadBindings bindings_; InputMapper mapper_; float last_turn_axis_=0;
};
#ifdef MEVR_WITH_VIGEM
class ViGEmSink : public ReportSink {
public:
    ViGEmSink(); ~ViGEmSink();
    ViGEmSink(const ViGEmSink&)=delete; ViGEmSink& operator=(const ViGEmSink&)=delete;
    bool Open(); bool Send(const XboxReport&) override; void Close();
    uint32_t LastError() const;
private:
    struct Impl; std::unique_ptr<Impl> impl_;
};
#endif
} // namespace mevr
