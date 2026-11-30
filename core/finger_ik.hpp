#pragma once
// ИК указательного пальца на спуске (docs: пользователь 30.10): кончик пальца ведётся в точку, а не «сгибом по триггеру».
// Палец сгибается по запечённой кривой «открытая рука -> кулак» (core/me_fingers_data.hpp), поэтому плоскость и оси суставов настоящие.
// Две степени свободы: a — сгиб основания (MCP), b — сгиб среднего сустава и кончика. Решатель — демпфированный Гаусс-Ньютон по 2D, чистая логика:
// положение кончика отдаёт функция fk(a, b).
#include <algorithm>
#include <cmath>
#include "arm_solve.hpp"
namespace mevr::fingerik {
using mevr::arm::V3; using mevr::arm::Len; using mevr::arm::Dot; using mevr::arm::Cross; using mevr::arm::Norm;

// Подбирает a, b ∈ [0,1] так, чтобы fk(a, b) попал в target. Старт — с переданных a, b (непрерывность от кадра к кадру); если после итераций
// промах больше tol и разрешена сетка (grid — первый кадр), пробуется сетка стартов. Возвращает расстояние промаха.
template <class Fk>
float Solve(Fk&& fk, const V3& target, float* a, float* b, bool grid = true, float tol = 0.05f) {
    auto clamp01 = [](float v) { return v < 0.f ? 0.f : v > 1.f ? 1.f : v; };
    auto err = [&](float x, float y) { return Len(fk(x, y) - target); };
    auto refine = [&](float x, float y, float* ox, float* oy) {
        float lam = 0.02f; float cur = err(x, y);
        for (int it = 0; it < 10 && cur > tol * 0.2f; ++it) {
            const float h = 0.02f; const V3 p0 = fk(x, y) - target, px = (fk(clamp01(x + h), y) - fk(clamp01(x - h), y)) * (1.f / (clamp01(x + h) - clamp01(x - h))),
                       py = (fk(x, clamp01(y + h)) - fk(x, clamp01(y - h))) * (1.f / (clamp01(y + h) - clamp01(y - h)));
            const float jxx = Dot(px, px) + lam, jxy = Dot(px, py), jyy = Dot(py, py) + lam, gx = Dot(px, p0), gy = Dot(py, p0), det = jxx * jyy - jxy * jxy;
            if (std::fabs(det) < 1e-12f) break;
            const float dx = -(jyy * gx - jxy * gy) / det, dy = -(-jxy * gx + jxx * gy) / det;
            const float nx = clamp01(x + dx), ny = clamp01(y + dy), e = err(nx, ny);
            if (e < cur) { x = nx; y = ny; cur = e; lam = std::max(1e-4f, lam * 0.5f); } else lam *= 4.f;
        }
        *ox = x; *oy = y; return cur;
    };
    float x = clamp01(*a), y = clamp01(*b), best = refine(x, y, &x, &y);
    if (grid && best > tol) {
        for (int i = 0; i < 4; ++i) for (int j = 0; j < 4; ++j) {
            float sx, sy; const float e = refine(i / 3.f, j / 3.f, &sx, &sy);
            if (e < best) { best = e; x = sx; y = sy; }
        }
    }
    *a = x; *b = y; return best;
}

// Кадр кисти в осях пальца: fwd — вдоль выпрямленного указательного, palm — в сторону ладони (куда сгибается палец), side — поперёк.
struct Frame { V3 fwd, palm, side; bool ok = false; };
inline Frame MakeFrame(const V3& tipOpen, const V3& tipFist, const V3& knuckle) {
    Frame f; f.fwd = Norm(tipOpen - knuckle, V3{1, 0, 0});
    V3 c = tipFist - tipOpen; c = c - f.fwd * Dot(c, f.fwd);
    if (Len(c) < 1e-4f) return f;
    f.palm = Norm(c); f.side = Cross(f.fwd, f.palm); f.ok = true; return f;
}
// Цель кончика: точка касания спуска (contact) плюс ход вдоль направления выстрела назад. tilt — наклон направления хода от fwd в сторону ладони (рад).
inline V3 PullTarget(const V3& contact, const Frame& f, float trig, float travel, float tiltRad) {
    const V3 dir = (f.fwd * std::cos(tiltRad) + f.palm * std::sin(tiltRad)) * -1.f;
    return contact + dir * (travel * std::clamp(trig, 0.f, 1.f));
}
// Сглаживание a, b к цели (скорость rate, 1/с)
inline void Follow(float* a, float* b, float ga, float gb, double dt, float rate) {
    const float k = std::min(1.f, float(dt) * rate); *a += (ga - *a) * k; *b += (gb - *b) * k;
}
}  // namespace mevr::fingerik
