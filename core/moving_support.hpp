#pragma once
// Опора, которая едет (T-25A14A44, docs/tasks): если игрок стоит на движущемся акторе, тело должно ехать вместе с ним.
// Чистая логика, единицы — uu, мировые оси UE (x,y,z). Мост и чтение акторов — game/drive_service.hpp.
#include <cmath>
namespace mevr {
// Ось-ориентированный бокс опоры: центр и полуразмеры Bounds актора (FBoxSphereBounds: Origin + BoxExtent).
struct SupportBox { double cx = 0, cy = 0, cz = 0, ex = 0, ey = 0, ez = 0; };
// Опора под ступнями: ступни внутри бокса по горизонтали, верх бокса в допуске tol по высоте. Индекс или -1.
inline int PickSupport(const double* feet, const SupportBox* boxes, int n, double tol) {
    int best = -1; double bestGap = tol < 0 ? 0 : tol;
    for (int i = 0; i < n; ++i) {
        const SupportBox& b = boxes[i];
        if (b.ex <= 0 || b.ey <= 0 || b.ez <= 0) continue;
        if (std::fabs(feet[0] - b.cx) > b.ex || std::fabs(feet[1] - b.cy) > b.ey) continue;
        const double gap = std::fabs(feet[2] - (b.cz + b.ez));
        if (gap <= bestGap) { bestGap = gap; best = i; }
    }
    return best;
}
struct SupportCarry { double dx = 0, dy = 0, dz = 0; bool moved = false; };
// Приращение движения опоры между тиками. Шаг больше maxStep — телепорт или смена актора: не переносим.
inline SupportCarry CarryDelta(const SupportBox& prev, const SupportBox& cur, double maxStep) {
    SupportCarry c;
    c.dx = cur.cx - prev.cx; c.dy = cur.cy - prev.cy; c.dz = cur.cz - prev.cz;
    const double d = std::sqrt(c.dx * c.dx + c.dy * c.dy + c.dz * c.dz);
    if (d < 1e-9 || d > maxStep) { c.dx = c.dy = c.dz = 0; return c; }
    c.moved = true;
    return c;
}
}  // namespace mevr
