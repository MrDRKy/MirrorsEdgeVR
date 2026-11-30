#pragma once
#include "vpad.hpp"
namespace mevr {
// Host loop calls Tick even when there is no located pose/session is idle.
// No worker/thread/device ownership; same owner as VPadBridge. A blocked host
// loop cannot run this watchdog: integration must account for blocking XR calls.
class VPadLiveness {
public:
    explicit VPadLiveness(VPadBridge& bridge, uint64_t timeout_ms = 250)
        : bridge_(bridge), timeout_(timeout_ms ? timeout_ms : 250) {}
    VPadOutput Push(const ViewsPayload& v, ReadStatus status, uint64_t now_ms, float dt_s) {
        if (status != ReadStatus::Ok || v.session_state != 5 || v.frame_id == 0 ||
            v.host_time_ms > now_ms || now_ms - v.host_time_ms > timeout_ ||
            !std::isfinite(dt_s) || dt_s <= 0 || dt_s > 0.25f)
            return Neutral(status == ReadStatus::Ok ? ReadStatus::Stale : status);
        // Re-reading one frame never extends its deadline or repeats a snap/edge.
        if (live_ && v.frame_id == frame_ && v.host_time_ms == stamp_) {
            Tick(now_ms);
            VPadOutput duplicate; duplicate.report = live_ ? last_.report : XboxReport{};
            duplicate.delivered = neutral_delivered_ || (live_ && last_.delivered);
            return duplicate;
        }
        last_ = bridge_.Update(v, status, dt_s);
        frame_ = v.frame_id; stamp_ = v.host_time_ms; last_seen_ = v.host_time_ms;
        live_ = last_.delivered; neutral_delivered_ = false;
        return last_;
    }
    bool Tick(uint64_t now_ms) {
        if (live_ && (now_ms < last_seen_ || now_ms - last_seen_ > timeout_))
            return Neutral(ReadStatus::Stale).delivered;
        if (!live_ && !neutral_delivered_) return Neutral(ReadStatus::Stale).delivered;
        return true;
    }
    bool Live() const { return live_; }
private:
    VPadOutput Neutral(ReadStatus status) {
        auto out = bridge_.Update({}, status, 0);
        live_ = false; neutral_delivered_ = out.delivered; last_ = out;
        return out;
    }
    VPadBridge& bridge_; uint64_t timeout_, last_seen_ = 0, frame_ = 0, stamp_ = 0;
    bool live_ = false, neutral_delivered_ = false; VPadOutput last_;
};
} // namespace mevr
