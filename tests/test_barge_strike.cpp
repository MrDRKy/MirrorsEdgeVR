#include "harness.hpp"
#include "../core/barge_strike.hpp"
namespace {
mevr::BargeIn In(){mevr::BargeIn i;i.dt=1.0/72;i.enabled=i.doorKnown=true;i.door[0]=-4178;i.door[1]=-6308;i.door[2]=4464;
    i.pawn[0]=-3900;i.pawn[1]=-6308;i.pawn[2]=4327;i.headFwd[0]=-1;i.headFwd[1]=0;i.handOk[0]=i.handOk[1]=true;
    for(int h=0;h<2;++h){i.hand[h][0]=-4050;i.hand[h][1]=-6308+(h?20:-20);i.hand[h][2]=4400;}return i;}
// кисть h за кадр смещается на (dx,dy,dz) см
mevr::BargeOut Hit(mevr::BargeStrike& s,int h,double dx,double dy=0,double dz=0,bool air=false){
    auto i=In();i.airborne=air;s.Step(i);i.hand[h][0]+=dx;i.hand[h][1]+=dy;i.hand[h][2]+=dz;return s.Step(i);}
}
TEST(barge_one_hand_strike_in_any_direction_fires_for_either_hand_and_reports_air) {
    for(int h=0;h<2;++h){mevr::BargeStrike s;auto o=Hit(s,h,-7);CHECK(o.fire);CHECK(o.hand==h);CHECK(!o.push);CHECK(o.speed>=250);}   // прямо вперёд 504 см/с
    {mevr::BargeStrike s;CHECK(Hit(s,1,-3,-3.5).fire);}     // косой удар (мимо центра двери)
    {mevr::BargeStrike s;CHECK(Hit(s,0,0,0,-5).fire);}      // удар сверху вниз
    {mevr::BargeStrike s;CHECK(Hit(s,0,0,5.5).fire);}       // боковой взмах, не от двери
    {mevr::BargeStrike s;CHECK(Hit(s,0,-7,0,0,true).air);}
}
TEST(barge_rejects_slow_retreating_far_unextended_not_facing_and_body_motion) {
    {mevr::BargeStrike s;CHECK(!Hit(s,0,-2).fire);}                        // медленно (144 см/с)
    {mevr::BargeStrike s;CHECK(!Hit(s,1,+7).fire);}                        // от двери
    {mevr::BargeStrike s;auto i=In();s.Step(i);i.pawn[0]=-3000;i.hand[0][0]-=7;CHECK(!s.Step(i).fire);}   // пешка далеко от двери
    {mevr::BargeStrike s;auto i=In();i.hand[0][0]=-3200;i.hand[1][0]=-3200;s.Step(i);i.hand[0][0]-=7;CHECK(!s.Step(i).fire);}   // кисть дальше kReach
    {mevr::BargeStrike s;auto i=In();i.hand[0][2]=4900;s.Step(i);i.hand[0][0]-=7;CHECK(!s.Step(i).fire);}   // по высоте мимо
    {mevr::BargeStrike s;auto i=In();for(int h=0;h<2;++h){i.hand[h][0]=-3910;}s.Step(i);i.hand[0][0]-=7;CHECK(!s.Step(i).fire);}   // кисть у тела (<35 см): не вынесена
    {mevr::BargeStrike s;auto i=In();i.headFwd[0]=1;s.Step(i);i.hand[0][0]-=7;CHECK(!s.Step(i).fire);}    // стоит спиной к двери
    {mevr::BargeStrike s;auto i=In();i.bodyVel[0]=-600;s.Step(i);for(int h=0;h<2;++h)i.hand[h][0]-=600.0/72;CHECK(!s.Step(i).fire);}   // рука едет вместе с телом
}
TEST(barge_two_hand_push_fires_after_short_hold_and_one_hand_slow_push_does_not) {
    mevr::BargeStrike s;auto i=In();s.Step(i);bool fired=false;mevr::BargeOut o;
    for(int k=0;k<12&&!fired;++k){for(int h=0;h<2;++h)i.hand[h][0]-=1.5;o=s.Step(i);fired=o.fire;}   // ~108 см/с обеими
    CHECK(fired);CHECK(o.push);CHECK(o.speed>=80);
    mevr::BargeStrike one;i=In();one.Step(i);bool f1=false;for(int k=0;k<20;++k){i.hand[0][0]-=1.5;f1|=one.Step(i).fire;}CHECK(!f1);   // одной медленно — не толчок
}
TEST(barge_cooldown_disabled_stage_and_untracked_hand) {
    mevr::BargeStrike s;CHECK(Hit(s,0,-7).fire);
    auto i=In();i.hand[0][0]-=20;CHECK(!s.Step(i).fire);   // кулдаун
    for(int k=0;k<60;++k){i=In();s.Step(i);}               // кулдаун 0.6 с истёк
    i=In();i.hand[0][0]-=7;CHECK(s.Step(i).fire);
    mevr::BargeStrike d;auto e=In();e.enabled=false;d.Step(e);e.hand[0][0]-=7;CHECK(!d.Step(e).fire);
    mevr::BargeStrike u;e=In();e.handOk[0]=false;u.Step(e);e.hand[0][0]-=7;CHECK(!u.Step(e).fire);
    mevr::BargeStrike n;e=In();e.doorKnown=false;n.Step(e);e.hand[0][0]-=7;CHECK(!n.Step(e).fire);
}
TEST(barge_target_change_discards_partial_push_and_keeps_cooldown) {
    mevr::BargeStrike s; auto i=In(); s.Step(i);
    for(int k=0;k<6;++k){for(int h=0;h<2;++h)i.hand[h][0]-=1.5;CHECK(!s.Step(i).fire);}
    s.TargetChanged();
    for(int k=0;k<3;++k){for(int h=0;h<2;++h)i.hand[h][0]-=1.5;CHECK(!s.Step(i).fire);}
    mevr::BargeStrike c; CHECK(Hit(c,0,-7).fire); c.TargetChanged();
    CHECK(!Hit(c,0,-7).fire);
}
TEST(barge_session_detects_new_level_by_pawn_or_teleport) {
    mevr::BargeSession s;
    CHECK(s.Observe(0x1000, false));            // первая сессия
    CHECK(!s.Observe(0x1000, false));
    CHECK(s.Observe(0x2000, false));            // новый pawn/уровень
    CHECK(!s.Observe(0x2000, false));
    CHECK(s.Observe(0x2000, true));             // телепорт с тем же адресом pawn
    CHECK(!s.Observe(0x2000, false));
    s.Reset();
    CHECK(s.Observe(0x2000, false));
}
TEST(barge_reset_clears_stale_history_and_cooldown_for_new_session) {
    mevr::BargeStrike s; CHECK(Hit(s,0,-7).fire);   // история и кулдаун от прошлой сессии
    s.Reset();
    CHECK(Hit(s,0,-7).fire);                       // чистый первый замах работает сразу
}
