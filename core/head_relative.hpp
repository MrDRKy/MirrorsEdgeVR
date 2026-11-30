#pragma once
// Движение относительно головы и опорная точка (ref), которой владеет хост: стик поворачивается на (yaw головы − ref.yaw),
// ref ставится на первом валидном кадре и по рекалибровке (оба клика стиков удержаны ≥0.5 с).
#include <cmath>
#include <cstdint>
#include "mevr_math.hpp"
#include "vr_view.hpp"
namespace mevr {
// lx вправо, ly вперёд; d — на сколько голова повёрнута влево относительно ref (рад)
inline void RotateStick(float lx, float ly, float d, float* ox, float* oy) {
    if (!std::isfinite(d)) d = 0.f;
    const float c = std::cos(d), s = std::sin(d);
    *ox = lx * c - ly * s; *oy = lx * s + ly * c;
}
struct RefTracker {
    Vec3 pos; float yaw = 0; bool valid = false;
    float hold_s = 0; bool fired = false; float recenter_hold_s = 0.5f;
    void Set(const Pose& head) { pos = head.p; yaw = HeadYawXr(head.q); valid = true; }
    void Update(const Pose& head, uint32_t buttons, float dt) {
        if (!valid) { Set(head); return; }
        const bool both = (buttons & 16u) && (buttons & 32u);
        if (!both) { hold_s = 0; fired = false; return; }
        hold_s += dt;
        if (!fired && hold_s >= recenter_hold_s) { Set(head); fired = true; }
    }
    float Delta(const Pose& head) const { return HeadYawXr(head.q) - yaw; }
};
}  // namespace mevr
