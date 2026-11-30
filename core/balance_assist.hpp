#pragma once
// Балка ME (D58): жест → ввод равновесия и показ BF (крен вида, тряска, вибрация).
// Жест: боковой сдвиг головы и кистей (относительно головы) от позы при входе вдоль +n балки (см. balance_rail.hpp); вправо по ходу = как стик вправо.
#include <algorithm>
#include <cmath>
namespace mevr {
struct BalanceParams {
    double handGainPerM = 4.0, headGainPerM = 6.7, deadzone = 0.03, baselineTau = 2.5, tiltGainPerM = 2.5, tiltTau = 8.0;   // tilt: рука на стороне заваливания выше на 0.4 м → полное выправление (по позам пользователя 23.10: разводит руки и поднимает одну на 30–40 см)
    //   // кисти 0.25 м → 1, голова 0.15 м → 1; позой «покоя» считается медленно плывущая поза (дрейф по комнате не должен ронять)
    double maxRollDeg = 7.0, rollTau = 0.08, rollOutTau = 0.25;
    double shakeStart = 0.6, shakeDeg = 1.4, shakeHz = 11.0;
    double hapticStart = 0.45, hapticMax = 0.8, hapticMs = 110;
};
struct BalanceIn {
    double dt = 1.0 / 72;
    bool active = false;
    double bf = 0; bool danger = false, fallen = false;
    double headLat = 0, handLat = 0, handTilt = 0;   // handTilt: высота кисти на стороне +n минус высота кисти на другой стороне, м
    //     // м, +n: голова от оси балки; середина кистей относительно головы
    bool handsOk = true;
    int rollSign = 1;                    // +1, если +n — справа от взгляда
};
struct BalanceOut { double control = 0, rollRad = 0; float haptic[2] = {0, 0}; bool hapticNow = false; };
class BalanceAssist {
public:
    explicit BalanceAssist(BalanceParams p = {}) : p_(p) {}
    BalanceOut Step(const BalanceIn& in) {
        BalanceOut o; const double kRad = 3.14159265358979 / 180.0;
        if (!std::isfinite(in.dt) || in.dt <= 0 || in.dt > 0.1) return o;
        if (!in.active) { entered_ = false; prevM_ = impr_ = 0; roll_ += (0.0 - roll_) * (1.0 - std::exp(-in.dt / p_.rollOutTau)); o.rollRad = roll_; t_ = 0; hapT_ = 0; return o; }
        t_ += in.dt;
        if (!entered_) { entered_ = true; head0_ = in.headLat; hand0_ = in.handsOk ? in.handLat : 0.0; tilt0_ = in.handsOk ? in.handTilt : 0.0; }
        { const double k = 1.0 - std::exp(-in.dt / p_.baselineTau); head0_ += (in.headLat - head0_) * k; if (in.handsOk) { hand0_ += (in.handLat - hand0_) * k; tilt0_ += (in.handTilt - tilt0_) * (1.0 - std::exp(-in.dt / p_.tiltTau)); } }
        double c = 0;
        if (!in.fallen) {
            c = p_.headGainPerM * (in.headLat - head0_) + (in.handsOk ? p_.handGainPerM * (in.handLat - hand0_) - p_.tiltGainPerM * (in.handTilt - tilt0_) : 0.0);   // выше рука на стороне +n — против заваливания в +n
            if (std::fabs(c) < p_.deadzone) c = 0; else c -= std::copysign(p_.deadzone, c);
            c = std::clamp(c, -1.0, 1.0);
        }
        o.control = c;
        const double a = std::clamp(in.bf, -1.0, 1.0), m = std::fabs(a), s = (a < 0 ? -1.0 : 1.0) * in.rollSign;
        const double target = a * in.rollSign * p_.maxRollDeg * kRad;
        roll_ += (target - roll_) * (1.0 - std::exp(-in.dt / p_.rollTau));
        o.rollRad = roll_;
        const double dm = (m - prevM_) / in.dt; prevM_ = m;   // выправляемся (|BF| падает) — тряска и вибрация слабеют, чтобы чувствовать прогресс
        impr_ += ((dm < -0.12 ? 1.0 : 0.0) - impr_) * (1.0 - std::exp(-in.dt / 0.2));
        const double calm = 1.0 - 0.7 * impr_;
        const double shakeAmp = calm * (in.danger ? 1.0 : std::clamp((m - p_.shakeStart) / (1.0 - p_.shakeStart), 0.0, 1.0));
        if (shakeAmp > 0) o.rollRad += s * shakeAmp * p_.shakeDeg * kRad * (0.5 + 0.5 * std::sin(6.283185307 * p_.shakeHz * t_));   // тряска поверх сглаженного крена, только в сторону заваливания
        hapT_ += in.dt;
        if (m >= p_.hapticStart && !in.fallen && hapT_ >= p_.hapticMs / 1000.0) {   // сторона заваливания; в опасном режиме — пульс на обеих
            hapT_ = 0; const double k = std::clamp((m - p_.hapticStart) / (1.0 - p_.hapticStart), 0.0, 1.0);
            const float amp = (float)((0.2 + (p_.hapticMax - 0.2) * k) * calm);
            o.hapticNow = true;
            if (in.danger) { if (std::fmod(t_, 0.3) < 0.15) o.haptic[0] = o.haptic[1] = amp; else o.hapticNow = false; }
            else o.haptic[s > 0 ? 1 : 0] = amp;
        }
        return o;
    }
private:
    BalanceParams p_; bool entered_ = false; double head0_ = 0, hand0_ = 0, tilt0_ = 0, roll_ = 0, t_ = 0, hapT_ = 0, prevM_ = 0, impr_ = 0;
};
}  // namespace mevr
