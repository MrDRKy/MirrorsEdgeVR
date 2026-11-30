#include "harness.hpp"
#include "../core/fist_strike.hpp"
#include <cmath>
namespace {
// цель в 100 см перед пешкой (пешка смотрит в -X), кисти у пояса, вынесены на ~60 см
mevr::FistIn In(){mevr::FistIn i;i.dt=1.0/72;i.enabled=i.targetKnown=true;i.target[0]=-100;i.target[1]=0;i.target[2]=90;
    i.targetR=34;i.targetHalfH=90;i.pawn[0]=0;i.pawn[1]=0;i.pawn[2]=90;i.headFwd[0]=-1;i.headFwd[1]=0;i.handOk[0]=i.handOk[1]=true;
    for(int h=0;h<2;++h){i.hand[h][0]=-60;i.hand[h][1]=h?20:-20;i.hand[h][2]=100;}return i;}
mevr::FistOut Hit(mevr::FistStrike& s,int h,double dx,mevr::FistIn i=In()){s.Step(i);i.hand[h][0]+=dx;return s.Step(i);}
}
TEST(fist_punch_fires_for_either_hand_and_reports_kind_and_hit) {
    for(int h=0;h<2;++h){mevr::FistStrike s;auto o=Hit(s,h,-7);CHECK(o.fire);CHECK(o.hand==h);CHECK(o.kind==mevr::FistKind::Punch);CHECK(!o.autoMode);CHECK(o.speed>=250);CHECK(std::fabs(o.hit[0]-(-67))<1e-6);}
}
TEST(fist_rejects_slow_retreating_out_of_cylinder_unextended_back_and_body_motion) {
    {mevr::FistStrike s;CHECK(!Hit(s,0,-2).fire);}                                   // медленно
    {mevr::FistStrike s;CHECK(!Hit(s,1,+7).fire);}                                   // от цели
    {mevr::FistStrike s;auto i=In();i.target[1]=300;CHECK(!Hit(s,0,-7,i).fire);}     // мимо по XY
    {mevr::FistStrike s;auto i=In();i.target[2]=600;CHECK(!Hit(s,0,-7,i).fire);}     // мимо по Z
    {mevr::FistStrike s;auto i=In();for(int h=0;h<2;++h)i.hand[h][0]=-10;CHECK(!Hit(s,0,-7,i).fire);}   // кисть у тела
    {mevr::FistStrike s;auto i=In();i.headFwd[0]=1;CHECK(!Hit(s,0,-7,i).fire);}      // спиной
    {mevr::FistStrike s;auto i=In();i.bodyVel[0]=-600;s.Step(i);for(int h=0;h<2;++h)i.hand[h][0]-=600.0/72;CHECK(!s.Step(i).fire);}   // рука едет с телом
    {mevr::FistStrike s;auto i=In();i.handOk[0]=false;CHECK(!Hit(s,0,-7,i).fire);}   // не отслеживается
    {mevr::FistStrike s;auto i=In();i.enabled=false;CHECK(!Hit(s,0,-7,i).fire);}
    {mevr::FistStrike s;auto i=In();i.targetKnown=false;CHECK(!Hit(s,0,-7,i).fire);}
}
TEST(fist_cooldown_is_shared_between_hands) {
    mevr::FistStrike s;CHECK(Hit(s,0,-7).fire);
    auto i=In();i.hand[1][0]-=20;CHECK(!s.Step(i).fire);
    for(int k=0;k<60;++k){i=In();s.Step(i);}
    i=In();i.hand[1][0]-=7;CHECK(s.Step(i).fire);
}
TEST(fist_crouching_punch_is_low_and_priority_slide_air_crouch) {
    {mevr::FistStrike s;auto i=In();i.crouching=true;CHECK(Hit(s,0,-7,i).kind==mevr::FistKind::Low);}
    // подкат: авто, руки не нужны; сближение 300 см/с
    {mevr::FistStrike s;auto i=In();i.sliding=true;i.crouching=true;i.airborne=true;i.handOk[0]=i.handOk[1]=false;i.target[0]=-100;i.bodyVel[0]=-300;
     auto o=s.Step(i);CHECK(o.fire);CHECK(o.kind==mevr::FistKind::Slide);CHECK(o.autoMode);CHECK(o.hand==-1);CHECK(std::fabs(o.hit[0]+100)<1e-6);}
    {mevr::FistStrike s;auto i=In();i.airborne=true;i.handOk[0]=i.handOk[1]=false;i.bodyVel[0]=-300;auto o=s.Step(i);CHECK(o.fire);CHECK(o.kind==mevr::FistKind::Air);CHECK(o.autoMode);}
}
TEST(fist_auto_mode_needs_closing_speed_reach_height_and_facing) {
    auto A=[](){auto i=In();i.sliding=true;i.handOk[0]=i.handOk[1]=false;i.bodyVel[0]=-300;return i;};
    {mevr::FistStrike s;auto i=A();i.bodyVel[0]=-50;CHECK(!s.Step(i).fire);}         // стоит рядом
    {mevr::FistStrike s;auto i=A();i.target[0]=-600;CHECK(!s.Step(i).fire);}         // далеко
    {mevr::FistStrike s;auto i=A();i.target[2]=500;CHECK(!s.Step(i).fire);}          // по высоте мимо
    {mevr::FistStrike s;auto i=A();i.headFwd[0]=1;CHECK(!s.Step(i).fire);}           // спиной
    {mevr::FistStrike s;auto i=A();CHECK(s.Step(i).fire);auto j=A();CHECK(!s.Step(j).fire);}   // кулдаун
}
TEST(fist_nan_input_never_fires_or_throws) {
    mevr::FistStrike s;auto i=In();s.Step(i);i.hand[0][0]=std::nan("");CHECK(!s.Step(i).fire);
    auto j=In();j.dt=std::nan("");CHECK(!s.Step(j).fire);
    auto k=In();k.sliding=true;k.target[0]=INFINITY;k.bodyVel[0]=-300;CHECK(!s.Step(k).fire);
}
TEST(fist_auto_lead_starts_kick_earlier_in_proportion_to_closing_speed) {
    auto A=[](double closing){auto i=In();i.airborne=true;i.handOk[0]=i.handOk[1]=false;i.target[0]=-250;i.bodyVel[0]=-closing;return i;};   // зазор до капсулы 216 см
    {mevr::FistStrike s;CHECK(!s.Step(A(450)).fire);}                                  // по умолчанию 180 см
    {mevr::FistStrike s;s.autoLead=0.5;CHECK(s.Step(A(450)).fire);}                    // 450*0.5+20 = 245 >= 216
    {mevr::FistStrike s;s.autoLead=0.5;CHECK(!s.Step(A(200)).fire);}                   // медленное сближение: окно остаётся 180
    {mevr::FistStrike s;s.autoLead=0.5;auto i=A(450);i.target[0]=-400;CHECK(!s.Step(i).fire);}   // слишком далеко даже с опережением
}
