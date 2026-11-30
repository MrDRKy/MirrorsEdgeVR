#pragma once
#include "head_relative.hpp"
namespace mevr {
// Right-positive radians from InputMapper. Rotate the room reference around
// the current physical head, preserving its rendered world position.
// Pure candidate: the caller commits it only after successful input delivery.
inline bool RoomTurnCandidate(const RefTracker& ref, const Pose& head, float turn_rad, RefTracker* candidate) {
    if (!candidate || !ref.valid || !std::isfinite(ref.yaw) || !std::isfinite(turn_rad) ||
        !std::isfinite(ref.pos.x) || !std::isfinite(ref.pos.y) || !std::isfinite(ref.pos.z) ||
        !std::isfinite(head.p.x) || !std::isfinite(head.p.y) || !std::isfinite(head.p.z)) return false;
    RefTracker out = ref;
    // Reduce first, so very large finite rotations cannot overflow intermediate yaw.
    const float delta = std::remainder(turn_rad, 2 * kPi);
    out.pos = head.p - vrdetail::RotYaw(head.p - ref.pos, delta);
    out.yaw = std::remainder(std::remainder(ref.yaw, 2 * kPi) + delta, 2 * kPi);
    if (!std::isfinite(out.pos.x) || !std::isfinite(out.pos.y) || !std::isfinite(out.pos.z)) return false;
    *candidate = out; return true;
}
} // namespace mevr
