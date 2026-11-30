#pragma once
#include <cmath>
namespace mevr {
// Обезоруживание (спека docs/specs/ME_FIST_COMBAT_2026_10_25.md): хват кистью у вооружённого врага + рывок кисти к себе.
// Ворота как у нативного TdMOVE_Disarm.CanDoMove: цель рядом, разница высот <=70, пешка лицом к цели. front — враг лицом к игроку (SnatchFwd), иначе сзади (SnatchBack).
// Единицы: см, см/с. Заготовка: поведение в игре не проверено.
struct DisarmIn {
    double dt=0;
    bool enabled=false,targetKnown=false,targetArmed=false;
    double target[3]={},targetR=34,targetHalfH=90,targetFwd[2]={1,0},pawn[3]={},bodyVel[3]={},headFwd[2]={1,0};
    bool handOk[2]={false,false},grip[2]={false,false};
    double hand[2][3]={};
};
struct DisarmOut { bool fire=false,front=false; int hand=-1; double speed=0; };
class DisarmDetect {
public:
    static constexpr double kReach=200,kDz=70,kHandR=20,kFacingCos=0.35,kPullSpeed=200,kHold=1.0,kCooldown=1.0;
    DisarmOut Step(const DisarmIn& in) {
        DisarmOut out;
        if(!in.enabled||!in.targetKnown||!std::isfinite(in.dt)||in.dt<=0||in.dt>.1||!Finite3(in.target)||!Finite3(in.pawn)||!Finite3(in.bodyVel)
           ||!std::isfinite(in.headFwd[0])||!std::isfinite(in.headFwd[1])||!std::isfinite(in.targetFwd[0])||!std::isfinite(in.targetFwd[1])
           ||!std::isfinite(in.targetR)||!std::isfinite(in.targetHalfH)){Reset();return out;}
        if(cooldown_>0)cooldown_-=in.dt;
        const double px=in.target[0]-in.pawn[0],py=in.target[1]-in.pawn[1],pd=std::sqrt(px*px+py*py);
        const double ux=pd>1e-6?px/pd:0,uy=pd>1e-6?py/pd:0;
        const bool gate=in.targetArmed&&pd<=kReach&&std::fabs(in.target[2]-in.pawn[2])<=kDz&&pd>1e-6&&in.headFwd[0]*ux+in.headFwd[1]*uy>=kFacingCos;
        for(int h=0;h<2;++h){
            if(!in.handOk[h]||!Finite3(in.hand[h])){have_[h]=false;gripPrev_[h]=false;armed_[h]=false;continue;}
            if(!gate||!in.grip[h]){armed_[h]=false;}
            else if(!gripPrev_[h]){
                const double dx=in.hand[h][0]-in.target[0],dy=in.hand[h][1]-in.target[1];
                armed_[h]=std::sqrt(dx*dx+dy*dy)<=in.targetR+kHandR&&std::fabs(in.hand[h][2]-in.target[2])<=in.targetHalfH+kHandR;   // хват начат у врага
                armT_[h]=0;
            }
            gripPrev_[h]=in.grip[h];
            if(armed_[h]){
                armT_[h]+=in.dt;
                if(armT_[h]>kHold)armed_[h]=false;
                else if(have_[h]&&cooldown_<=0){
                    const double vx=(in.hand[h][0]-prev_[h][0])/in.dt-in.bodyVel[0],vy=(in.hand[h][1]-prev_[h][1])/in.dt-in.bodyVel[1];
                    const double pull=-(vx*ux+vy*uy);                      // рывок к себе: от цели к пешке
                    if(pull>=kPullSpeed&&pull>out.speed){out.fire=true;out.hand=h;out.speed=pull;}
                }
            }
            for(int k=0;k<3;++k)prev_[h][k]=in.hand[h][k];have_[h]=true;
        }
        if(out.fire){
            out.front=in.targetFwd[0]*-ux+in.targetFwd[1]*-uy>0;           // враг смотрит на игрока
            cooldown_=kCooldown;armed_[0]=armed_[1]=false;
        }
        return out;
    }
    void Reset(){have_[0]=have_[1]=gripPrev_[0]=gripPrev_[1]=armed_[0]=armed_[1]=false;cooldown_=0;}
private:
    static bool Finite3(const double* v){return std::isfinite(v[0])&&std::isfinite(v[1])&&std::isfinite(v[2]);}
    double prev_[2][3]={},armT_[2]={0,0};bool have_[2]={false,false},gripPrev_[2]={false,false},armed_[2]={false,false};double cooldown_=0;
};
}
