#pragma once
// Угловая скорость кисти для броска оружия (game/weapon_probe.hpp): по двум последовательным ориентациям кисти в мире.
// Как и пик линейной скорости, держим максимум за ~0.15 с: отпускание грипа запаздывает за взмахом.
#include <algorithm>
#include <cmath>
#include "weapon_math.hpp"
namespace mevr {
struct HandSpin {
    double w[3] = {0, 0, 0};      // угловая скорость, рад/с, мировая система (ось * скорость)
    double peak[3] = {0, 0, 0};   // пик за последние ~holdS секунд
    double smooth = 0.5, holdS = 0.15;
    void Reset() { have_ = false; for (int i = 0; i < 3; ++i) w[i] = peak[i] = 0; }
    void Step(double dt, wpn::Q rot) {
        using namespace wpn;
        rot = Normalize(rot);
        if (have_ && dt > 1e-4 && dt < 0.25) {
            Q d = Normalize(Mul(rot, Conj(prev_)));
            if (d.w < 0) d = {-d.w, -d.x, -d.y, -d.z};   // кратчайший поворот
            const double s = std::sqrt(d.x * d.x + d.y * d.y + d.z * d.z);
            double ax[3] = {0, 0, 0};
            if (s > 1e-9) { const double ang = 2.0 * std::atan2(s, d.w); for (int i = 0; i < 3; ++i) ax[i] = (i == 0 ? d.x : i == 1 ? d.y : d.z) / s * ang / dt; }
            for (int i = 0; i < 3; ++i) w[i] = w[i] * (1.0 - smooth) + ax[i] * smooth;
            const double sw = Len3(w), sp = Len3(peak);
            if (sw >= sp) for (int i = 0; i < 3; ++i) peak[i] = w[i];
            else { const double f = std::max(0.0, 1.0 - dt / holdS); for (int i = 0; i < 3; ++i) peak[i] *= f; }
        }
        prev_ = rot; have_ = true;
    }
private:
    static double Len3(const double v[3]) { return std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]); }
    wpn::Q prev_; bool have_ = false;
};
}  // namespace mevr
