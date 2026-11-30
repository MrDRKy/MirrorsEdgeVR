#pragma once
// Жест «посмотреть на руку как на часы»: кисть у лица (<= maxDist), не сильно ниже головы, взгляд направлен на кисть, удержание hold секунд -> одно срабатывание
// (потом пауза cooldown). Используется для вызова экрана задач миссии в туториале без кнопки.
#include <cmath>
#include "mevr_math.hpp"
namespace mevr {
struct WatchGestureParams { float maxDist = 0.40f, maxBelow = 0.32f, gazeDeg = 30.f, hold = 0.6f, cooldown = 4.f; };
class WatchGesture {
public:
    explicit WatchGesture(WatchGestureParams p = {}) : p_(p) {}
    bool Update(const Pose& head, const Pose& hand, bool handOk, float dt) {
        if (cool_ > 0) cool_ -= dt;
        if (!(dt > 0) || !std::isfinite(dt)) return false;
        const float vx = hand.p.x - head.p.x, vy = hand.p.y - head.p.y, vz = hand.p.z - head.p.z;
        const float d = std::sqrt(vx * vx + vy * vy + vz * vz);
        bool in = handOk && std::isfinite(d) && d > 0.05f && d <= p_.maxDist && vy >= -p_.maxBelow;
        if (in) {   // взгляд: вперёд головы = q * (0,0,-1) (оси OpenXR)
            const Quat& q = head.q; const float fx = -2.f * (q.x * q.z + q.w * q.y), fy = -2.f * (q.y * q.z - q.w * q.x), fz = -(1.f - 2.f * (q.x * q.x + q.y * q.y));
            const float c = (fx * vx + fy * vy + fz * vz) / d; in = c >= std::cos(p_.gazeDeg * 3.14159265f / 180.f);
        }
        if (!in) { t_ = 0; armed_ = true; return false; }
        t_ += dt;
        if (armed_ && t_ >= p_.hold && cool_ <= 0) { armed_ = false; cool_ = p_.cooldown; return true; }
        return false;
    }
private:
    WatchGestureParams p_; float t_ = 0, cool_ = 0; bool armed_ = true;
};
}  // namespace mevr
