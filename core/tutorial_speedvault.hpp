#pragma once
#include <cmath>
namespace mevr {
// Этап обучения EMC_SpeedVault: CP27 засчитывается событием ETE_SpeedVault, нативный волт у нас не играется.
// Засчитываем «взял препятствие»: прыжок с разбега, затем в течение окна — хват за уступ либо касание триггера CP38
// в воздухе при поджатых ногах (трасса 22.10: v прыжка 6.9–7.0 м/с, хват через ~0.4 с, откат объёма 50 через ~0.13 с).
struct SpeedVaultIn {
    double dt=0,jumpSpeed=0;
    bool stage=false,jumped=false,grabbed=false,cp38Touch=false,airborne=false,tucked=false;
};
class SpeedVaultCredit {
public:
    static constexpr double kMinSpeed=5.0,kWindow=1.0;
    bool Step(const SpeedVaultIn& i) {
        if(!i.stage||!std::isfinite(i.dt)||i.dt<=0||i.dt>.1){armed_=0;return false;}
        if(i.jumped)armed_=i.jumpSpeed>=kMinSpeed ? kWindow : 0;
        else if(armed_>0&&(armed_-=i.dt)<=0){armed_=0;return false;}
        if(armed_>0&&(i.grabbed||(i.cp38Touch&&i.airborne&&i.tucked))){armed_=0;return true;}
        return false;
    }
    void Reset(){armed_=0;}
private:
    double armed_=0;
};
}
