#pragma once
// Масштаб мира под рост игрока (спека docs/specs/ME_HEIGHT_WORLD_SCALE_2026_11_03.md). Чистое ядро, в игру не подключено; числа - вкусовые стартовые.
#include <cmath>
#include <algorithm>
namespace mevr {
struct HeightScaleCfg { float refEye = 1.65f, k = 0.5f, sMin = 0.90f, sMax = 1.15f; };
inline float EyeFromHeightCm(float cm) { return 0.936f * cm / 100.f; }
// s>1 - мир крупнее относительно игрока. Недопустимый ввод (не число, глаза вне 1.0-2.4 м) - 1.0.
inline float WorldScaleFromEye(float eyeM, const HeightScaleCfg& c) {
    if (!std::isfinite(eyeM) || eyeM < 1.0f || eyeM > 2.4f || !(c.refEye > 0.f) || !std::isfinite(c.k)) return 1.0f;
    return std::clamp(1.0f + c.k * (eyeM / c.refEye - 1.0f), c.sMin, c.sMax);
}
inline float UuPerMetreForScale(float s) { return std::isfinite(s) && s > 0.05f ? 100.f / s : 100.f; }
struct ScaleSmoother {
    float s = 1.0f;
    void Step(float target, float dt, float tau) {
        if (!std::isfinite(target) || !std::isfinite(dt) || dt <= 0.f || !std::isfinite(tau)) return;
        const float a = tau > 1e-4f ? 1.f - std::exp(-dt / tau) : 1.f;
        s += (target - s) * a;
    }
};
struct HeightCalib {
    bool set = false; float eye = 0;
    void Capture(float e) { if (std::isfinite(e) && e >= 1.0f && e <= 2.4f) { eye = e; set = true; } }
    void Reset() { set = false; }
    float Eye(float livePeak) const { return set ? eye : livePeak; }
};
}  // namespace mevr
