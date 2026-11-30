#include "harness.hpp"
#include "../core/disarm_detect.hpp"
#include <cmath>
namespace {
// враг в 120 см перед пешкой (смотрит в -X), с оружием, лицом к игроку (targetFwd +X = фронтальный приём); кисти у пояса
mevr::DisarmIn In(){mevr::DisarmIn i;i.dt=1.0/72;i.enabled=i.targetKnown=i.targetArmed=true;i.target[0]=-120;i.target[2]=90;i.targetFwd[0]=1;i.targetFwd[1]=0;
    i.pawn[2]=90;i.headFwd[0]=-1;i.headFwd[1]=0;i.handOk[0]=i.handOk[1]=true;
    for(int h=0;h<2;++h){i.hand[h][0]=-60;i.hand[h][1]=h?20:-20;i.hand[h][2]=100;}return i;}
// хват h у врага (кисть в капсуле), затем рывок на dx см за кадр (к себе = +X); возвращает результат рывка
mevr::DisarmOut Pull(mevr::DisarmDetect& d,int h,double dx,mevr::DisarmIn i=In()){
    i.hand[h][0]=-130;i.grip[h]=false;d.Step(i);i.grip[h]=true;d.Step(i);i.hand[h][0]+=dx;return d.Step(i);}
}
TEST(disarm_grip_on_armed_target_then_pull_fires_front_and_rear) {
    for(int h=0;h<2;++h){mevr::DisarmDetect d;auto o=Pull(d,h,4);CHECK(o.fire);CHECK(o.hand==h);CHECK(o.front);CHECK(o.speed>=200);}
    mevr::DisarmDetect d;auto i=In();i.targetFwd[0]=-1;auto o=Pull(d,0,4,i);CHECK(o.fire);CHECK(!o.front);   // враг спиной — приём сзади
}
TEST(disarm_needs_grip_before_pull_and_grip_must_start_at_target) {
    {mevr::DisarmDetect d;auto i=In();i.hand[0][0]=-130;d.Step(i);i.hand[0][0]+=4;CHECK(!d.Step(i).fire);}          // рывок без хвата
    {mevr::DisarmDetect d;auto i=In();i.hand[0][0]=-60;d.Step(i);i.grip[0]=true;d.Step(i);i.hand[0][0]+=4;CHECK(!d.Step(i).fire);}  // хват не у врага
    {mevr::DisarmDetect d;auto i=In();i.hand[0][0]=-130;d.Step(i);i.grip[0]=true;d.Step(i);i.grip[0]=false;i.hand[0][0]+=4;CHECK(!d.Step(i).fire);}  // отпустил до рывка
}
TEST(disarm_rejects_slow_pull_unarmed_far_height_backturned_and_untracked) {
    {mevr::DisarmDetect d;CHECK(!Pull(d,0,1).fire);}                                                                // медленно (72 см/с)
    {mevr::DisarmDetect d;CHECK(!Pull(d,0,-4).fire);}                                                               // от себя
    {mevr::DisarmDetect d;auto i=In();i.targetArmed=false;CHECK(!Pull(d,0,4,i).fire);}
    {mevr::DisarmDetect d;auto i=In();i.target[0]=-600;CHECK(!Pull(d,0,4,i).fire);}                                 // далеко
    {mevr::DisarmDetect d;auto i=In();i.target[2]=300;CHECK(!Pull(d,0,4,i).fire);}                                  // по высоте >70
    {mevr::DisarmDetect d;auto i=In();i.headFwd[0]=1;CHECK(!Pull(d,0,4,i).fire);}                                   // спиной
    {mevr::DisarmDetect d;auto i=In();i.handOk[0]=false;CHECK(!Pull(d,0,4,i).fire);}
    {mevr::DisarmDetect d;auto i=In();i.enabled=false;CHECK(!Pull(d,0,4,i).fire);}
    {mevr::DisarmDetect d;auto i=In();i.targetKnown=false;CHECK(!Pull(d,0,4,i).fire);}
}
TEST(disarm_body_motion_is_not_a_pull_and_cooldown_blocks_repeat) {
    {mevr::DisarmDetect d;auto i=In();i.bodyVel[0]=300;i.hand[0][0]=-130;d.Step(i);i.grip[0]=true;d.Step(i);i.hand[0][0]+=300.0/72;CHECK(!d.Step(i).fire);}   // откатился вместе с рукой
    mevr::DisarmDetect d;CHECK(Pull(d,0,4).fire);
    auto i=In();i.hand[0][0]=-130;d.Step(i);i.grip[0]=true;d.Step(i);i.hand[0][0]+=4;CHECK(!d.Step(i).fire);                  // новый хват и рывок сразу после приёма — кулдаун
    for(int k=0;k<80;++k){i=In();i.hand[0][0]=-130;d.Step(i);}                                                       // >1 с
    i=In();i.hand[0][0]=-130;d.Step(i);i.grip[0]=true;d.Step(i);i.hand[0][0]+=4;CHECK(d.Step(i).fire);
}
TEST(disarm_nan_input_never_fires_or_throws) {
    mevr::DisarmDetect d;auto i=In();i.hand[0][0]=-130;d.Step(i);i.grip[0]=true;d.Step(i);i.hand[0][0]=std::nan("");CHECK(!d.Step(i).fire);
    auto j=In();j.dt=std::nan("");CHECK(!d.Step(j).fire);
    auto k=In();k.target[0]=INFINITY;CHECK(!d.Step(k).fire);
}
