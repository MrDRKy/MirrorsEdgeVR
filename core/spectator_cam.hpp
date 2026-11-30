#pragma once
// Камера спектатора: центр между глазами, ориентация головы (жёстко, без сглаживания), симметричный FOV (спека S3).
#include <cmath>
#include "mevr_math.hpp"
#include "shm_protocol.hpp"
namespace mevr {
// hfovDeg — полный горизонтальный угол; aspect = ширина/высота панели.
inline EyeView MakeSpectatorView(const EyeView& l, const EyeView& r, const Pose& head, float hfovDeg, float aspect) {
    EyeView s;
    s.pose.p = (l.pose.p + r.pose.p) * 0.5f;
    s.pose.q = head.q;
    const float half = hfovDeg * 0.5f * kPi / 180.f, tv = std::tan(half) / (aspect > 1e-3f ? aspect : 1.f);
    s.fov.left = -half; s.fov.right = half; s.fov.up = std::atan(tv); s.fov.down = -s.fov.up;
    return s;
}
}  // namespace mevr
