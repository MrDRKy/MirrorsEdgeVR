#pragma once

#include "weapon_math.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>

namespace mevr { namespace menu {

using wpn::Pose;
using wpn::Q;
using wpn::V3;

struct PanelConfig {
    double distance = 1.15;
    double dropFromHead = 0.30;
    double width = 1.10;
    double height = 0.62;
    double floorY = 0.0;
    double legClearance = 0.95;
};

struct Panel {
    Pose pose;
    double width = 1.10;
    double height = 0.62;
};

struct Ray { V3 origin; V3 direction; };
struct RayHit {
    bool hit = false;
    double u = 0.0;
    double v = 0.0;
    double distance = std::numeric_limits<double>::infinity();
};

struct PanelAnchorState {
    Pose pose;
    std::uint64_t menuEpoch = 0;
    std::uint64_t referenceSpace = 0;
    bool valid = false;
};

namespace detail {
inline bool Finite(Pose p) { return wpn::Finite(p.pos) && wpn::Finite(p.rot); }
inline bool ValidPose(Pose p) {
    return Finite(p) && p.rot.w*p.rot.w + p.rot.x*p.rot.x + p.rot.y*p.rot.y + p.rot.z*p.rot.z > 1e-12;
}
inline bool ValidConfig(const PanelConfig& c) {
    return std::isfinite(c.distance) && c.distance >= 0.0 &&
           std::isfinite(c.dropFromHead) && c.dropFromHead >= 0.0 &&
           std::isfinite(c.width) && c.width > 0.0 &&
           std::isfinite(c.height) && c.height > 0.0 &&
           std::isfinite(c.floorY) && std::isfinite(c.legClearance) && c.legClearance >= 0.0;
}
inline double Clamp01(double x) { return std::max(0.0, std::min(1.0, x)); }
}

// Y-up; head forward is local -Z, panel's visible normal is local +Z.
// Pitch and roll are discarded by projecting the head-forward vector onto the horizontal plane.
inline bool PlaceAnchor(Pose head, const PanelConfig& c, Pose& out) {
    if (!detail::ValidPose(head) || !detail::ValidConfig(c)) return false;
    const Q headRot = wpn::Normalize(head.rot);
    const V3 forward = wpn::Rotate(headRot, {0.0, 0.0, -1.0});
    const double horizontal = std::hypot(forward.x, forward.z);
    double yaw = 0.0;
    if (horizontal > 1e-8) {
        yaw = std::atan2(-forward.x, -forward.z);
    } else {
        // Near-vertical gaze has no horizontal forward vector; use the quaternion's Y-yaw component.
        yaw = std::atan2(2.0 * (headRot.w * headRot.y + headRot.x * headRot.z),
                         1.0 - 2.0 * (headRot.y * headRot.y + headRot.x * headRot.x));
    }
    const V3 panelForward{-std::sin(yaw), 0.0, -std::cos(yaw)};
    out.pos = head.pos + panelForward * c.distance;
    out.pos.y = std::max(head.pos.y - c.dropFromHead, c.floorY + c.legClearance + c.height * 0.5);
    out.rot = wpn::AxisAngle({0.0, 1.0, 0.0}, yaw);
    return detail::Finite(out);
}

inline bool UpdatePanelAnchor(PanelAnchorState& s, Pose head, const PanelConfig& c,
                              bool tracking, bool menuOpen, std::uint64_t menuEpoch,
                              std::uint64_t referenceSpace) {
    if (!tracking || !menuOpen) { s.valid = false; return false; }
    if (s.valid && s.menuEpoch == menuEpoch && s.referenceSpace == referenceSpace) return true;
    Pose next;
    if (!PlaceAnchor(head, c, next)) { s.valid = false; return false; }
    s.pose = next;
    s.menuEpoch = menuEpoch;
    s.referenceSpace = referenceSpace;
    s.valid = true;
    return true;
}

inline RayHit RayPanelHit(const Ray& ray, const Panel& panel) {
    RayHit miss;
    if (!detail::ValidPose(panel.pose) || !wpn::Finite(ray.origin) || !wpn::Finite(ray.direction) ||
        !std::isfinite(panel.width) || !std::isfinite(panel.height) || panel.width <= 0.0 || panel.height <= 0.0)
        return miss;
    const double rayLen = wpn::Len(ray.direction);
    if (!(rayLen > 1e-12) || !std::isfinite(rayLen)) return miss;
    const Q inv = wpn::Conj(wpn::Normalize(panel.pose.rot));
    const V3 origin = wpn::Rotate(inv, ray.origin - panel.pose.pos);
    const V3 direction = wpn::Rotate(inv, ray.direction * (1.0 / rayLen));
    if (!(direction.z < -1e-9)) return miss; // parallel or back-facing
    const double distance = -origin.z / direction.z;
    if (!(distance >= 0.0) || !std::isfinite(distance)) return miss;
    const V3 local = origin + direction * distance;
    const double u = local.x / panel.width + 0.5;
    const double v = 0.5 - local.y / panel.height; // image UV: origin at top-left
    constexpr double edgeEpsilon = 1e-9;
    if (!std::isfinite(u) || !std::isfinite(v) || u < -edgeEpsilon || u > 1.0 + edgeEpsilon ||
        v < -edgeEpsilon || v > 1.0 + edgeEpsilon) return miss;
    return {true, detail::Clamp01(u), detail::Clamp01(v), distance};
}

// Renderer policy: persist the world panel while its menu anchor is valid, independent of head/FOV.
inline bool ShouldRenderPanel(bool menuOpen, bool anchorValid) { return menuOpen && anchorValid; }

}} // namespace mevr::menu
