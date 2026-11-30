#pragma once
// Затвор пистолета: на выстрел отходит назад и возвращается; на последнем патроне остаётся сзади (задержка затвора), пока оружие не перезаряжено/заменено.
// Родная анимация затвора идёт из анимации рук и в VR то есть, то нет, поэтому положение кости Wep_Slide задаём сами (game/drive_service.hpp::OnPose).
#include <algorithm>
namespace mevr {
struct WeaponSlide {
    double travel = 3.2;        // ход назад, uu меша (~см)
    double backS = 0.025, returnS = 0.07;   // отход / возврат, с
    void Reset() { pos_ = 0; phase_ = Idle; locked_ = false; }
    // Выстрел сделан; emptyAfter — патронов не осталось
    void Shot(bool emptyAfter) { phase_ = Back; if (emptyAfter) locked_ = true; }
    void Lock() { locked_ = true; phase_ = Idle; pos_ = 1.0; }
    void SetAmmo(int ammo) { if (ammo > 0 && locked_) { locked_ = false; if (phase_ == Idle) phase_ = Return; } }
    void Step(double dt) {
        if (phase_ == Back) { pos_ += dt / std::max(1e-3, backS); if (pos_ >= 1.0) { pos_ = 1.0; phase_ = locked_ ? Idle : Return; } }
        else if (phase_ == Return) { pos_ -= dt / std::max(1e-3, returnS); if (pos_ <= 0.0) { pos_ = 0.0; phase_ = Idle; } }
        else if (phase_ == Idle && locked_) pos_ = 1.0;
    }
    double Offset() const { return pos_ * travel; }   // смещение назад, uu
    bool Locked() const { return locked_; }
private:
    enum Phase { Idle, Back, Return } phase_ = Idle; double pos_ = 0; bool locked_ = false;
};
}  // namespace mevr
