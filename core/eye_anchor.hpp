#pragma once
// Привязка глаз к Location pawn (Stage 3b): камера ME отстаёт от pawn (сглаживание, боб), поэтому базу глаз берём от pawn.
// Смещение камеры относительно pawn (вперёд/вправо в системе курса, uu) калибруется, пока тело стоит; в движении используем его же.
#include <cmath>
namespace mevr {
inline bool EyeStill(float vx, float vy, float thresh) { return std::sqrt(vx * vx + vy * vy) < thresh; }
// yaw — UE (вправо +): вперёд (cos,sin), вправо (-sin,cos).
inline void EyeAnchorLocal(float camx, float camy, float locx, float locy, float yaw, float* of, float* orr) {
    const float c = std::cos(yaw), s = std::sin(yaw), dx = camx - locx, dy = camy - locy;
    *of = dx * c + dy * s; *orr = -dx * s + dy * c;
}
// Положение базы глаз в кадре рендера: Location + скорость·dt (рендер идёт после следующего тика) + смещение камеры.
inline bool EyeAnchorWorld(float locx, float locy, float vx, float vy, float dt, float of, float orr, float yaw, float* ex, float* ey) {
    if (!std::isfinite(locx) || !std::isfinite(locy) || !std::isfinite(vx) || !std::isfinite(vy) || !std::isfinite(yaw) || !std::isfinite(of) || !std::isfinite(orr)) return false;
    const float c = std::cos(yaw), s = std::sin(yaw);
    *ex = locx + vx * dt + of * c - orr * s; *ey = locy + vy * dt + of * s + orr * c;
    return true;
}
}  // namespace mevr
