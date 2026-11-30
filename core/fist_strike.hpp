#pragma once
#include <algorithm>
#include <cmath>
namespace mevr {
// Бой кулаками (спека docs/specs/ME_FIST_COMBAT_2026_10_25.md). Единицы игры: см, см/с. Скорость кисти считается относительно тела.
// Удар кисти: быстрая кисть (>=kStrikeSpeed), вынесенная от пешки, сфера кисти пересекает цилиндр цели, пешка лицом к цели.
// Прыжок и подкат — режим «авто»: удар сам при сближении с целью (руки не нужны).
// kHandR=20: нативная сфера удара 12 см + запас на кисть/предплечье (тест: удар на 53 см от оси капсулы R=34 засчитывается).
enum class FistKind { Punch, Low, Air, Slide, None };
struct FistIn {
    double dt=0;
    bool enabled=false,targetKnown=false,airborne=false,crouching=false,sliding=false;
    double target[3]={},targetR=34,targetHalfH=90,pawn[3]={},bodyVel[3]={},headFwd[2]={1,0};   // headFwd — курс головы в плоскости (единичный)
    bool handOk[2]={false,false};
    double hand[2][3]={};
};
struct FistOut { bool fire=false,autoMode=false; int hand=-1; FistKind kind=FistKind::Punch; double speed=0,hit[3]={}; };
class FistStrike {
public:
    static constexpr double kStrikeSpeed=250,kHandR=20,kExtend=35,kFacingCos=0.35,kRetreat=0.25,kCooldown=0.6,kAutoReach=180,kAutoClose=150;
    double autoLead=0;   // с: опережение авто-удара (прыжок/подкат) — окно расширяется до closing*autoLead, чтобы анимация успела доиграть к контакту
    FistOut Step(const FistIn& in) {
        FistOut out;
        if(!in.enabled||!in.targetKnown||!std::isfinite(in.dt)||in.dt<=0||in.dt>.1||!Finite3(in.target)||!Finite3(in.pawn)||!Finite3(in.bodyVel)
           ||!std::isfinite(in.headFwd[0])||!std::isfinite(in.headFwd[1])||!std::isfinite(in.targetR)||!std::isfinite(in.targetHalfH)){Reset();return out;}
        if(cooldown_>0)cooldown_-=in.dt;
        const double px=in.target[0]-in.pawn[0],py=in.target[1]-in.pawn[1],pd=std::sqrt(px*px+py*py);
        const double ux=pd>1e-6?px/pd:0,uy=pd>1e-6?py/pd:0;
        const bool facing=pd>1e-6&&in.headFwd[0]*ux+in.headFwd[1]*uy>=kFacingCos;
        const double reachZ=in.targetHalfH+kHandR;
        // авто: подкат > прыжок (приоритет), сближение телом с целью
        if(in.sliding||in.airborne){
            const double closing=in.bodyVel[0]*ux+in.bodyVel[1]*uy;
            const double reach=std::max(kAutoReach,closing*autoLead+kHandR);
            const bool closeEnough=pd-in.targetR<=reach&&std::fabs(in.target[2]-in.pawn[2])<=reachZ;
            if(cooldown_<=0&&facing&&closeEnough&&closing>=kAutoClose){
                out.fire=out.autoMode=true;out.kind=in.sliding?FistKind::Slide:FistKind::Air;out.speed=closing;
                for(int k=0;k<3;++k)out.hit[k]=in.target[k];
                cooldown_=kCooldown;
            }
            ForgetHands();return out;
        }
        for(int h=0;h<2;++h){
            if(!in.handOk[h]||!Finite3(in.hand[h])){have_[h]=false;continue;}
            if(have_[h]){
                const double vx=(in.hand[h][0]-prev_[h][0])/in.dt-in.bodyVel[0],vy=(in.hand[h][1]-prev_[h][1])/in.dt-in.bodyVel[1],vz=(in.hand[h][2]-prev_[h][2])/in.dt-in.bodyVel[2];
                const double vh=std::sqrt(vx*vx+vy*vy),s=std::sqrt(vx*vx+vy*vy+vz*vz);
                const double toward=vx*ux+vy*uy;                // вдоль линии пешка→цель (кисть может быть уже за центром капсулы)
                const double dx=in.hand[h][0]-in.target[0],dy=in.hand[h][1]-in.target[1];
                const double ex=in.hand[h][0]-in.pawn[0],ey=in.hand[h][1]-in.pawn[1];
                const bool inReach=std::sqrt(dx*dx+dy*dy)<=in.targetR+kHandR&&std::fabs(in.hand[h][2]-in.target[2])<=reachZ&&std::sqrt(ex*ex+ey*ey)>=kExtend;
                if(inReach&&facing&&cooldown_<=0&&s>=kStrikeSpeed&&toward>=-kRetreat*vh&&s>out.speed){
                    out.fire=true;out.hand=h;out.speed=s;out.kind=in.crouching?FistKind::Low:FistKind::Punch;
                    for(int k=0;k<3;++k)out.hit[k]=in.hand[h][k];
                }
            }
            for(int k=0;k<3;++k)prev_[h][k]=in.hand[h][k];have_[h]=true;
        }
        if(out.fire)cooldown_=kCooldown;
        return out;
    }
    void Reset(){ForgetHands();cooldown_=0;}
private:
    static bool Finite3(const double* v){return std::isfinite(v[0])&&std::isfinite(v[1])&&std::isfinite(v[2]);}
    void ForgetHands(){have_[0]=have_[1]=false;}
    double prev_[2][3]={};bool have_[2]={false,false};double cooldown_=0;
};
// Подкат в цель: удар по контакту с капсулой, а не по таймеру (лог 02.11: контакт на 0.23 с, удар на 0.68 с, игрок 0.45 с давил в капсулу).
// dist — расстояние по горизонтали до цели, sumR — сумма радиусов (цель + тело), elapsed — с момента запуска клипа. До minDelay не бьём (клип только разгоняется).
inline bool SlideContactDue(double dist, double sumR, double elapsed, double minDelay = 0.15, double margin = 12.0) {
    return std::isfinite(dist) && std::isfinite(sumR) && elapsed >= minDelay && dist <= sumR + margin;
}
}
