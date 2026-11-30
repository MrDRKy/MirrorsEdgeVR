#pragma once
// Вторая рука на оружии (docs/specs/ME_WEAPON_SYSTEM_2026_10_29.md §2): автомат захвата с гистерезисом, режимы грипа,
// режим «рядом» для пистолета и двухточечный прицел. Чистая логика без движка; расстояния в метрах.
#include "weapon_math.hpp"
namespace mevr {

// Ближайшая точка внутри длины оружия, координаты в сантиметрах UE.
// Несуществующий/вырожденный сокет намеренно не создаёт область хвата.
inline double SupportDistanceToBarrelCm(wpn::V3 hand, wpn::V3 main, wpn::V3 muzzle) {
    if (!wpn::Finite(hand) || !wpn::Finite(main) || !wpn::Finite(muzzle)) return 1e9;
    const wpn::V3 axis = muzzle - main;
    const double length2 = wpn::Dot(axis, axis);
    if (!(length2 >= 100.0 && length2 <= 40000.0)) return 1e9;
    const double t = std::clamp(wpn::Dot(hand - main, axis) / length2, 0.12, 0.82);
    return wpn::Len(hand - (main + axis * t));
}

enum class GripMode { Hold, Toggle, Hybrid };
enum class SupportState { Idle, Joining, Held, Leaving };

struct SupportParams {
    double enterR = 0.09, exitR = 0.20, exitTime = 0.25, blendIn = 0.12, blendOut = 0.20;
    double gripOn = 0.6, gripOff = 0.35, tapTime = 0.25;
    double nearR = 0.12, nearWeight = 0.3;     // пистолет: кисть рядом без грипа
    GripMode mode = GripMode::Hybrid;
    bool allowNear = false;                    // true для пистолета
    bool releaseWhenFar = true;                 // длинное оружие держится до отпускания грипа
};

struct SupportIn {
    double dt = 0.0;
    double dist = 1e9;          // м: опорная кисть -> точка ложа
    double distMain = 1e9;      // м: опорная кисть -> ведущая кисть (для режима «рядом»)
    double grip = 0.0;          // аналог грипа опорной руки 0..1
    bool tracked = true;
    bool consumed = false;      // опорная рука занята (магазин, предмет, лазание)
    bool enabled = true;        // оружие в руке и не меню
};

struct SupportOut {
    SupportState state = SupportState::Idle;
    double w = 0.0;             // вес опорной руки на прицеле 0..1
    bool twoHanded = false;     // w >= 0.5 и хват активен
    bool nearAssist = false;
    bool latched = false;
};

class SupportGrip {
public:
    SupportParams p;
    SupportOut Step(const SupportIn& in) {
        const double dt = (std::isfinite(in.dt) && in.dt > 0) ? in.dt : 0.0;
        const bool grabOk = in.enabled && in.tracked && !in.consumed && std::isfinite(in.dist);
        const bool gripDown = in.grip >= (gripWas_ ? p.gripOff : p.gripOn);
        const bool press = gripDown && !gripWas_, release = !gripDown && gripWas_;
        gripWas_ = gripDown;
        if (press) pressT_ = 0; else if (gripDown) pressT_ += dt;
        const bool active = state_ == SupportState::Joining || state_ == SupportState::Held;
        if (!grabOk) {
            if (active) Leave();
        } else if (state_ == SupportState::Idle || state_ == SupportState::Leaving) {
            if (press && in.dist <= p.enterR) { state_ = SupportState::Joining; latched_ = (p.mode == GripMode::Toggle); farT_ = 0; }
        } else {
            if (in.dist > p.exitR) farT_ += dt; else farT_ = 0;
            bool leave = p.releaseWhenFar && farT_ >= p.exitTime;
            switch (p.mode) {
                case GripMode::Hold: if (!gripDown) leave = true; break;
                case GripMode::Toggle: if (press) leave = true; break;
                case GripMode::Hybrid:
                    if (release) { if (pressT_ < p.tapTime) latched_ = true; else if (!latched_) leave = true; }
                    else if (press && latched_) leave = true;
                    break;
            }
            if (leave) Leave();
        }
        // вес: линейный прогресс к цели с blendIn/blendOut, наружу — smoothstep; «рядом» — отдельный канал с потолком nearWeight
        const double full = (state_ == SupportState::Joining || state_ == SupportState::Held) ? 1.0 : 0.0;
        const bool nearNow = p.allowNear && state_ == SupportState::Idle && grabOk && in.distMain <= p.nearR;
        const double stIn = p.blendIn > 1e-6 ? dt / p.blendIn : 1.0, stOut = p.blendOut > 1e-6 ? dt / p.blendOut : 1.0;
        if (full > lin_) lin_ = std::min(full, lin_ + stIn); else if (full < lin_) lin_ = std::max(full, lin_ - stOut);
        const double nt = nearNow ? 1.0 : 0.0;
        if (nt > nearLin_) nearLin_ = std::min(nt, nearLin_ + stIn); else if (nt < nearLin_) nearLin_ = std::max(nt, nearLin_ - stOut);
        if (state_ == SupportState::Joining && lin_ >= 1.0 - 1e-9) state_ = SupportState::Held;
        if (state_ == SupportState::Leaving && lin_ <= 1e-9) state_ = SupportState::Idle;
        SupportOut o; o.state = state_; o.w = std::max(wpn::Smooth(lin_), p.nearWeight * wpn::Smooth(nearLin_));
        o.twoHanded = (state_ == SupportState::Joining || state_ == SupportState::Held) && o.w >= 0.5;
        o.nearAssist = nearNow; o.latched = latched_;
        w_ = o.w; return o;
    }
    void Reset() { state_ = SupportState::Idle; lin_ = 0; nearLin_ = 0; w_ = 0; farT_ = 0; pressT_ = 0; gripWas_ = false; latched_ = false; }
    double weight() const { return w_; }
    SupportState state() const { return state_; }
private:
    void Leave() { state_ = SupportState::Leaving; latched_ = false; farT_ = 0; }
    SupportState state_ = SupportState::Idle;
    double lin_ = 0, nearLin_ = 0, w_ = 0, farT_ = 0, pressT_ = 0; bool gripWas_ = false, latched_ = false;
};

// Двухточечный прицел. В момент захвата запоминаем линию «ведущая кисть -> опорная кисть» в осях ведущей руки (CaptureLine);
// дальше ориентация оружия поворачивается так, чтобы эта линия в мире совпала с текущей линией кистей: рука, держащая ложе,
// ведёт ствол, а положение хвата игрока (кисть под стволом, сбоку) не навязывается. w — вес (0 = только ведущая рука).
inline wpn::V3 CaptureLine(const wpn::Q& mainRot, const wpn::V3& mainGripWorld, const wpn::V3& supportWorld) {
    return wpn::Rotate(wpn::Conj(mainRot), supportWorld - mainGripWorld);
}
inline wpn::Q TwoPointAim(const wpn::Q& mainRot, const wpn::V3& mainGripWorld, const wpn::V3& supportWorld,
                          const wpn::V3& lineLocal0, double w, double minDist = 0.05) {
    const wpn::V3 expected = wpn::Rotate(mainRot, lineLocal0);
    const wpn::V3 line = supportWorld - mainGripWorld;
    if (!wpn::Finite(line) || !wpn::Finite(lineLocal0) || wpn::Len(line) < minDist || wpn::Len(expected) < minDist || !(w > 0)) return mainRot;
    const wpn::Q fix = wpn::FromTo(expected, line);
    const wpn::Q two = wpn::Normalize(wpn::Mul(fix, mainRot));
    return wpn::Slerp(mainRot, two, std::clamp(w, 0.0, 1.0));
}
}  // namespace mevr
