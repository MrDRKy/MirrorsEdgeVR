#include "sim_source.hpp"
#include "../core/pose_tracking.hpp"
#include <algorithm>
#include <cmath>
namespace mevr {
ViewsPayload SimViews(SimScenario scenario, uint64_t frame, const SimParams& p) {
    ViewsPayload v{};
    const uint32_t hz = p.hz ? p.hz : 72;
    const float t = static_cast<float>(std::min(4.0, static_cast<double>(frame) / hz));
    float walk = t < 1 ? 0.5f * t : t < 2 ? 0.5f : t < 3 ? 0.5f * (3 - t) : 0;
    const float h = std::isfinite(p.head_height_m) && p.head_height_m > 0 ? p.head_height_m : 1.65f;
    const float ipd = std::isfinite(p.ipd_m) && p.ipd_m >= 0 && p.ipd_m < 0.2f ? p.ipd_m : 0.064f;
    v.frame_id = frame == UINT64_MAX ? UINT64_MAX : frame + 1;
    v.host_time_ms = frame / hz * 1000 + frame % hz * 1000 / hz;
    v.session_state = 5; v.flags = 3; v.rec_width = p.width; v.rec_height = p.height;
    SetViewsTracking(v, true, true, true); // explicit synthetic tracking
    v.head.p = {0, h, (scenario == SimScenario::Walking || scenario == SimScenario::StepIntoWall) ? -walk : 0};
    if (scenario == SimScenario::Turn90) v.head.q = FromAxisAngle({0,1,0}, -kPi * 0.5f * std::clamp(t - 1, 0.f, 1.f));
    for (int eye = 0; eye < 2; ++eye) {
        v.eye[eye].pose = {v.head.p + Rotate(v.head.q, {(eye ? 1 : -1) * ipd * 0.5f, 0, 0}), v.head.q};
        v.eye[eye].fov = {-0.85f, 0.85f, 0.9f, -0.9f};
    }
    uint32_t rng = p.seed ^ static_cast<uint32_t>(frame) ^ static_cast<uint32_t>(frame >> 32);
    rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5;
    const float noise = static_cast<float>(rng & 1023) / 1023.f * 0.002f - 0.001f;
    // Seed affects tiny hand jitter, never the room-scale oracle for the head.
    for (int hand = 0; hand < 2; ++hand) {
        v.hand[hand] = {v.head.p + Rotate(v.head.q, {(hand ? 1 : -1) * 0.25f, -0.4f + noise, -0.3f}), v.head.q};
    }
    return v;
}
} // namespace mevr
