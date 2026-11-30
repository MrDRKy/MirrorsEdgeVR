// Звуки кувырка: в режиме марионетки анимация fallinglandroll (1.267 с) не играет, поэтому её Footstep-нотифаи
// (AnimNotify_Footstep.FootDown, selected-movement-notifies.json) выдаём по таймеру. Тип 34 — «Roll», ±22 — руки, ±5/±2 — ноги.
// Нотифаи дыхания и одежды (TdAnimNotify_CharacterSound) здесь не воспроизводятся.
#pragma once
#include <cmath>
namespace mevr {
class RollSounds {
public:
    // scale — во сколько раз наш кувырок короче анимации ME (1.0 — как в ME); не конечное или <= 0 — таймлайн не запускается.
    void Start(double scale) { next_ = 0; t_ = 0; active_ = std::isfinite(scale) && scale > 0; scale_ = scale; }
    void Stop() { active_ = false; }
    bool Active() const { return active_; }
    // Возвращает число FootDown, выданных за dt (до cap штук).
    int Step(double dt, int* out, int cap) {
        if (!active_) return 0;
        t_ += dt; int n = 0;
        while (next_ < kCount && t_ >= kTime[next_] * scale_) { if (n < cap) out[n++] = kFoot[next_]; ++next_; }
        if (next_ >= kCount) active_ = false;
        return n;
    }
private:
    static constexpr int kCount = 9;
    static constexpr double kTime[kCount] = {0.049, 0.169, 0.179, 0.352, 0.368, 0.379, 0.587, 0.862, 0.964};
    static constexpr int kFoot[kCount] = {10, 22, -22, 34, 5, -5, 34, 2, -2};
    int next_ = 0; double t_ = 0, scale_ = 1; bool active_ = false;
};
}
