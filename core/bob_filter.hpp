#pragma once
// Фильтр качания камеры по высоте: мёртвая зона вокруг сглаженной базы. Качание ходьбы (около 4 см) внутри зоны не передаётся
// в VR, реальное движение (подъём, прыжок, ступени) проходит с отставанием не больше зоны. Медленный возврат к реальной
// высоте убирает остаточное смещение. Измерено на ME: бег даёт ~4 UU размаха (UU = см) на ~4 Гц.
#include <cmath>
namespace mevr {
struct BobFilter {
    float dead = 5.f;      // UU
    float decay = 0.02f;   // доля возврата к входу за кадр
    float v = 0.f;
    bool valid = false;
    void Reset() { valid = false; }
    float Update(float in) {
        if (!valid || !std::isfinite(v)) { v = in; valid = true; return v; }
        const float d = in - v;
        if (std::fabs(d) > dead) v += d - (d > 0 ? dead : -dead);
        v += (in - v) * decay;
        return v;
    }
};
}  // namespace mevr
