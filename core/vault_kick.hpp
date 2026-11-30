#pragma once
#include <cmath>
namespace mevr {
// Пинок через перемахивание (тутор, этап 28 EMC_SpeedVaultAttack, DamageType TdDmgType_MeleeVaultKick -> ETE_SpeedVaultAttack).
// Нативный TdMove_MeleeVault проверяет цель в 140 см и dot>0.4. У нас перемахивания нет, поэтому: прыжок с разбега >= kMinSpeed при цели
// впереди (до kArmReach) взводит окно kWindow; в окне при сближении до kHitReach (от капсулы) один раз бьём. Единицы: см, см/с, jumpSpeed в м/с.
struct VaultKickIn {
    double dt=0;
    bool stage=false,targetKnown=false,jumped=false,airborne=false;
    double jumpSpeed=0,pawn[3]={},target[3]={},targetR=34,headFwd[2]={1,0};
};
struct VaultKickOut { bool fire=false; };
class VaultKick {
public:
    static constexpr double kMinSpeed=4.0,kArmReach=800,kHitReach=180,kFacingCos=0.4,kWindow=1.5;
    VaultKickOut Step(const VaultKickIn& in) {
        VaultKickOut out;
        if(!in.stage||!in.targetKnown||!std::isfinite(in.dt)||in.dt<=0||in.dt>.1){armed_=0;return out;}
        const double px=in.target[0]-in.pawn[0],py=in.target[1]-in.pawn[1],pd=std::sqrt(px*px+py*py);
        const bool facing=pd>1e-6&&(in.headFwd[0]*px+in.headFwd[1]*py)/pd>=kFacingCos;
        if(in.jumped&&in.jumpSpeed>=kMinSpeed&&facing&&pd<=kArmReach)armed_=kWindow;
        else if(armed_>0)armed_-=in.dt;
        if(armed_>0&&facing&&pd-in.targetR<=kHitReach){armed_=0;out.fire=true;}
        return out;
    }
    void Reset(){armed_=0;}
private:
    double armed_=0;
};
}
