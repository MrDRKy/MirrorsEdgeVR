#pragma once
// Зона вентиля (29.11, видео 23:47): рядом с вентильным колесом работает только хват колеса. Хват двери/окружения (клаймб) в зоне отключён:
// после поворота игрок хватался за саму дверь, иногда ещё до того, как успевал взять колесо.
// Чистая математика (UE-см, мир игры): кисть внутри цилиндра вокруг центра колеса — её хват Traversal не видит.
#include <cmath>
namespace mevr {
struct ValveZoneParams {
    double marginH = 90.0;   // запас по горизонтали сверх радиуса колеса, см (дверь шире колеса: рамка, петли)
    double halfH = 120.0;    // по вертикали от центра колеса, см
};
inline bool InValveZone(const double hand[3], const double centre[3], double radius, const ValveZoneParams& p = {}) {
    if (!std::isfinite(hand[0]) || !std::isfinite(hand[1]) || !std::isfinite(hand[2]) || !(radius > 0.0)) return false;
    return std::hypot(hand[0] - centre[0], hand[1] - centre[1]) <= radius + p.marginH && std::fabs(hand[2] - centre[2]) <= p.halfH;
}
}  // namespace mevr
