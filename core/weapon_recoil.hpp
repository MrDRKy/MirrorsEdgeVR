#pragma once
// Отдача оружия (docs/specs/ME_WEAPON_SYSTEM_2026_10_29.md §3): пружина-демпфер по трём осям + параметры хаптики по классу.
// Каналы раздельные: визуальный (подъём ствола, откат назад, крен), хаптика, камера (0 по умолчанию, отключаема).
#include "weapon_weight.hpp"
namespace mevr {

struct RecoilProfile {
    double kickPitchDeg, kickBackCm, kickRollDeg;   // импульс на выстрел
    double omega, zeta;                              // собственная частота (рад/с) и затухание пружины
    double hapticAmp, hapticMs, hapticHz;            // хаптика на выстрел
};
inline RecoilProfile RecoilFor(WeaponClass c) {
    switch (c) {
        case WeaponClass::Light: return {4.0, 2.0, 0.6, 38.0, 0.45, 0.9, 45.0, 160.0};
        case WeaponClass::Heavy: return {6.0, 3.2, 0.9, 24.0, 0.55, 1.0, 90.0, 110.0};
        default: return {3.0, 1.6, 0.5, 30.0, 0.50, 0.7, 60.0, 140.0};
    }
}

struct RecoilScales {                     // множители из контекста
    double global = 1.0, twoHand = 0.5, ads = 0.7, nearAssist = 0.8, camera = 0.0, random = 1.0;   // random: сила случайного разброса (в стороны и по высоте)
};

struct RecoilOut {
    double pitchDeg = 0, rollDeg = 0, backCm = 0, yawDeg = 0;   // смещение ствола (yawDeg — вбок вокруг вертикали)
    double cameraPitchDeg = 0;                        // канал камеры (по умолчанию 0)
};

class WeaponRecoil {
public:
    WeaponClass cls = WeaponClass::Light;
    RecoilScales scales;
    // Выстрел: импульс скорости; множитель по контексту. Возвращает параметры хаптики этого выстрела (амплитуда уже с множителем).
    struct Haptic { double amp = 0, ms = 0, hz = 0; };
    // rY, rP — случайные числа -1..1 от вызывающего (тесты подставляют своё): вбок и по высоте. Ноль — прежняя отдача без разброса.
    Haptic Fire(bool twoHanded, bool ads, bool nearAssist, double rollSign = 1.0, double rY = 0.0, double rP = 0.0) {
        const RecoilProfile r = RecoilFor(cls);
        double m = scales.global * (twoHanded ? scales.twoHand : 1.0) * (ads ? scales.ads : 1.0) * (nearAssist ? scales.nearAssist : 1.0);
        if (!(m > 0) || !std::isfinite(m)) return {};
        const double rnd = std::max(0.0, scales.random);
        v_[0] += r.kickPitchDeg * m * r.omega * std::max(0.0, 1.0 + 0.4 * rnd * rP); v_[1] += r.kickBackCm * m * r.omega;
        v_[2] += r.kickRollDeg * m * r.omega * (rollSign < 0 ? -1.0 : 1.0) * (1.0 + 0.5 * rnd * rY);
        v_[3] += r.kickPitchDeg * 0.45 * rnd * rY * m * r.omega;   // в стороны: до ±45% подброса, знак и величина случайны
        return {r.hapticAmp * std::min(1.0, m), r.hapticMs, r.hapticHz};
    }
    // Шаг пружины, полунеявный Эйлер с подшагами: устойчиво на любом dt
    void Step(double dt) {
        if (!(dt > 0) || !std::isfinite(dt)) return;
        const RecoilProfile r = RecoilFor(cls);
        const int n = std::max(1, int(std::ceil(dt / 0.004)));
        const double h = dt / n;
        for (int s = 0; s < n; ++s)
            for (int i = 0; i < 4; ++i) {
                const double a = -r.omega * r.omega * x_[i] - 2.0 * r.zeta * r.omega * v_[i];
                v_[i] += a * h; x_[i] += v_[i] * h;
            }
        for (int i = 0; i < 4; ++i) if (std::fabs(x_[i]) < 1e-6 && std::fabs(v_[i]) < 1e-5) { x_[i] = 0; v_[i] = 0; }
    }
    RecoilOut Out() const {
        RecoilOut o; o.pitchDeg = x_[0]; o.backCm = x_[1]; o.rollDeg = x_[2]; o.yawDeg = x_[3]; o.cameraPitchDeg = x_[0] * scales.camera; return o;
    }
    bool Settled() const { for (int i = 0; i < 4; ++i) if (x_[i] != 0 || v_[i] != 0) return false; return true; }
    void Reset() { for (int i = 0; i < 4; ++i) x_[i] = v_[i] = 0; }
private:
    double x_[4] = {0, 0, 0, 0}, v_[4] = {0, 0, 0, 0};
};

}  // namespace mevr
