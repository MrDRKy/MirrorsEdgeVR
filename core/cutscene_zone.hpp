#pragma once
// Зона свободы в катсцене (интервью: свобода зависит от сцены, у границы мир сдвигается, а не пускает дальше). Чистое ядро, в игру не подключено.
// offset - позиция головы относительно якоря в плоскости пола (м), radius - радиус зоны сцены; radius < 0 или не число - зона выключена.
// Возвращаемый shift - сдвиг мира за кадр (м) в сторону якоря, ограниченный maxRate*dt, чтобы не рывком.
#include <cmath>
#include <string>
#include <vector>
namespace mevr {
struct ZoneVec { float x = 0, z = 0; };
struct ZoneOut { ZoneVec shift; bool outside = false; };
inline ZoneOut ZoneStep(ZoneVec offset, float radius, ZoneVec /*anchor*/, float dt, float maxRate) {
    ZoneOut o;
    if (!std::isfinite(offset.x) || !std::isfinite(offset.z) || !std::isfinite(radius) || radius < 0.f || !std::isfinite(dt) || dt <= 0.f) return o;
    const float d = std::sqrt(offset.x * offset.x + offset.z * offset.z);
    if (d <= radius || d < 1e-6f) return o;
    o.outside = true;
    float need = d - radius; const float cap = std::isfinite(maxRate) && maxRate >= 0.f ? maxRate * dt : need;
    if (need > cap) need = cap;
    o.shift = {offset.x / d * need, offset.z / d * need};
    return o;
}
struct ZoneConfig {
    float def = 2.0f;
    void Set(const std::string& scene, float r) { for (auto& e : items_) if (e.first == scene) { e.second = r; return; } items_.emplace_back(scene, r); }
    float Radius(const std::string& scene) const { if (!scene.empty()) for (const auto& e : items_) if (e.first == scene) return e.second; return def; }
private:
    std::vector<std::pair<std::string, float>> items_;
};
}  // namespace mevr
