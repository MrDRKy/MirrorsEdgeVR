#pragma once
// Физический присед: голова ниже «стоячей» высоты на enter_m — присед (в ME: B = присед/подкат на бегу), выход при подъёме
// выше exit_m. Стоячая высота подтягивается вверх с τ=0.5 с (короткий скачок головы её не фиксирует), а вниз сползает медленно (адаптация позы), вне приседа.
#include <cmath>
namespace mevr {
struct CrouchDetect {
    float enter_m = 0.22f, exit_m = 0.12f, sink_m_s = 0.01f, rise_tau_s = 0.5f;
    float stand = 0; bool valid = false, crouching = false;
    void Reset() { valid = false; crouching = false; }
    bool Update(float head_y, float dt) {
        if (!std::isfinite(head_y)) return crouching;
        if (!valid) { stand = head_y; valid = true; return crouching = false; }
        if (!(dt > 0.f) || !std::isfinite(dt)) return crouching;   // dt<=0 / NaN: база не двигается (иначе отрицательный dt тянет её в обратную сторону)
        if (head_y > stand) stand += (head_y - stand) * (1.f - std::exp(-dt / rise_tau_s));   // не прыгает за коротким скачком головы (прыжок/подъём)
        else if (!crouching && stand - head_y < enter_m) stand -= sink_m_s * dt;   // стоит ниже, но не в приседе: стоячая высота медленно подстраивается
        const float drop = stand - head_y;
        if (!crouching && drop > enter_m) crouching = true;
        else if (crouching && drop < exit_m) crouching = false;
        return crouching;
    }
};
}  // namespace mevr
