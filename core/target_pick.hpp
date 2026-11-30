#pragma once
#include <cmath>
namespace mevr {
// Выбор цели боя среди врагов (см, плоскость XY): ближайший с поправкой на то, куда смотрит игрок — враг за спиной «дальше» вдвое по kBehind.
// Возвращает индекс или -1 (нет кандидатов в kMaxDist / нечисловые координаты).
inline int PickTarget(const double (*c)[3], int n, const double* pawn, const double* headFwd) {
    constexpr double kMaxDist = 1500, kBehind = 600;
    int best = -1; double bs = 1e30;
    for (int i = 0; i < n; ++i) {
        const double dx = c[i][0] - pawn[0], dy = c[i][1] - pawn[1], d = std::sqrt(dx * dx + dy * dy);
        if (!std::isfinite(d) || d > kMaxDist) continue;
        const double cs = d > 1e-6 ? (headFwd[0] * dx + headFwd[1] * dy) / d : 1.0;
        const double sc = d + kBehind * (1.0 - cs) * 0.5;   // 0 впереди … kBehind сзади
        if (sc < bs) { bs = sc; best = i; }
    }
    return best;
}
}
