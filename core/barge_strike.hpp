#pragma once
#include <cmath>
#include <cstdint>
namespace mevr {
// Удар/толчок рукой по двери (EMC_Barge): нативный Barge бьёт цель с bInteractable уроном 100, Kismet SeqEvent_TakeDamage открывает дверь.
// Единицы игры (см, см/с). Скорость кисти считается относительно тела: бег сам по себе не бьёт.
// Засчитываются: (1) удар одной рукой в любом направлении (не от двери), (2) толчок двумя руками вперёд.
// Трасса 23.10: пик кисти вперёд 4.5–6.5 м/с, вынос от головы ~0.5 м; детектор «к центру двери» занижал проекцию и пропускал правую руку.
struct BargeIn {
    double dt=0;
    bool enabled=false,doorKnown=false,airborne=false;
    double door[3]={},pawn[3]={},bodyVel[3]={},headFwd[2]={1,0};   // headFwd — курс головы в плоскости (единичный)
    bool handOk[2]={false,false};
    double hand[2][3]={};
};
struct BargeOut { bool fire=false,air=false,push=false; int hand=-1; double speed=0,hit[3]={};
    // диагностика промахов (13.11): что именно не дало удара
    double dbgPd=0,dbgFacing=0,dbgD[2]={},dbgDz[2]={},dbgExt[2]={},dbgS[2]={},dbgToward[2]={},dbgCd=0; bool dbgValid=false; };
class BargeStrike {
public:
    static constexpr double kStrikeSpeed=250,kReach = 208,kDz=260,kPawnReach = 304,kExtend=35,kFacingCos=0.35,kRetreat=0.25,
        kPushSpeed=80,kPushTime=0.10,kCooldown=0.6;
    BargeOut Step(const BargeIn& in) {
        BargeOut out;
        if(!in.enabled||!in.doorKnown||!std::isfinite(in.dt)||in.dt<=0||in.dt>.1){Reset();return out;}
        if(cooldown_>0)cooldown_-=in.dt;
        const double px=in.door[0]-in.pawn[0],py=in.door[1]-in.pawn[1],pd=std::sqrt(px*px+py*py);
        const bool pawnNear=pd<=kPawnReach;
        const double facingCos=pd>1e-6?(in.headFwd[0]*px+in.headFwd[1]*py)/pd:0;
        const bool facing=pd>1e-6&&facingCos>=kFacingCos;
        out.dbgValid=true;out.dbgPd=pd;out.dbgFacing=facingCos;out.dbgCd=cooldown_;
        double push[2]={0,0};bool inR[2]={false,false};
        for(int h=0;h<2;++h){
            if(!in.handOk[h]){have_[h]=false;continue;}
            const double dx=in.door[0]-in.hand[h][0],dy=in.door[1]-in.hand[h][1],d=std::sqrt(dx*dx+dy*dy);
            const double ex=in.hand[h][0]-in.pawn[0],ey=in.hand[h][1]-in.pawn[1];
            out.dbgD[h]=d;out.dbgDz[h]=in.hand[h][2]-in.door[2];out.dbgExt[h]=std::sqrt(ex*ex+ey*ey);
            const bool inReach=d<=kReach&&std::fabs(in.hand[h][2]-in.door[2])<=kDz&&std::sqrt(ex*ex+ey*ey)>=kExtend;
            inR[h]=inReach&&pawnNear&&facing;
            if(have_[h]){
                const double vx=(in.hand[h][0]-prev_[h][0])/in.dt-in.bodyVel[0],vy=(in.hand[h][1]-prev_[h][1])/in.dt-in.bodyVel[1],vz=(in.hand[h][2]-prev_[h][2])/in.dt-in.bodyVel[2];
                const double vh=std::sqrt(vx*vx+vy*vy),s=std::sqrt(vx*vx+vy*vy+vz*vz);
                const double toward=d>1e-6?(vx*dx+vy*dy)/d:0;
                push[h]=vx*in.headFwd[0]+vy*in.headFwd[1];out.dbgS[h]=s;out.dbgToward[h]=toward;
                if(inR[h]&&cooldown_<=0&&s>=kStrikeSpeed&&toward>=-kRetreat*vh&&s>out.speed){
                    out.fire=true;out.hand=h;out.speed=s;out.air=in.airborne;
                    for(int k=0;k<3;++k)out.hit[k]=in.hand[h][k];
                }
            }
            for(int k=0;k<3;++k)prev_[h][k]=in.hand[h][k];have_[h]=true;
        }
        // толчок двумя руками: обе кисти у двери и вперёд ≥ kPushSpeed дольше kPushTime
        if(inR[0]&&inR[1]&&push[0]>=kPushSpeed&&push[1]>=kPushSpeed)pushT_+=in.dt;else pushT_=0;
        if(!out.fire&&cooldown_<=0&&pushT_>=kPushTime){
            out.fire=true;out.push=true;out.hand=0;out.speed=0.5*(push[0]+push[1]);out.air=in.airborne;
            for(int k=0;k<3;++k)out.hit[k]=0.5*(in.hand[0][k]+in.hand[1][k]);
        }
        if(out.fire){cooldown_=kCooldown;pushT_=0;}
        return out;
    }
    // A gesture belongs to its original target; retain the strike cooldown across retargets.
    void TargetChanged(){have_[0]=have_[1]=false;pushT_=0;}
    void Reset(){TargetChanged();cooldown_=0;}
private:
    double prev_[2][3]={};bool have_[2]={false,false};double cooldown_=0,pushT_=0;
};
// Смена уровня/pawn (в том числе перезапуск через главное меню) — старые позиции кистей
// и выбранная цель двери не должны переноситься в новый мир: иначе первый замах считает
// скорость от кисти прошлой сессии и получает нереальные значения.
struct BargeSession {
    uint32_t pawn = 0; bool seen = false;
    bool Observe(uint32_t newPawn, bool teleported) {
        const bool changed = !seen || teleported || (newPawn && pawn && newPawn != pawn);
        pawn = newPawn; seen = true; return changed;
    }
    void Reset() { pawn = 0; seen = false; }
};
}
