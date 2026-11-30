#include "harness.hpp"
#include "../src/shared/gestures/traversal.hpp"
// Лог 02.11 (вентиляция, угол): присед на земле сжимает цилиндр пешки, игра на тик считает пешку «в воздухе» (центр ушёл вниз на 50 uu),
// ветка «в воздухе, сжата, места хватает» тут же вставала — капсула мигала присед/стойка каждый тик и игрок стоял на месте.
TEST(ground_crouch_not_undone_by_game_airborne_report) {
    trav::World world;trav::Params p;trav::Traversal t(p,&world);t.teleport(0,0,0);
    trav::Input i;i.dt=1./90;
    for(int n=0;n<30;++n)t.step(i);
    CHECK(t.body.grounded);CHECK_NEAR(t.body.hh,p.standHH,1e-6);
    i.crouch=true;t.step(i);
    CHECK(t.events.crouchBegan);CHECK_NEAR(t.body.hh,p.crouchHH,1e-6);
    int stood=0;
    for(int n=0;n<25;++n){   // ~0.28 с: игра держит пешку на 0.5 м над полом, присед удержан
        t.syncFromGame(t.body.x,0.5,t.body.z,0,-0.2,0,false);
        t.step(i);
        if(t.body.hh>p.crouchHH+1e-6)++stood;
    }
    CHECK(stood==0);
}
TEST(ground_crouch_debounced_against_flickering_input) {
    // лог 02.11 133.47-134.7: присед на земле начинался и отменялся каждый тик — вход приседа дребезжал; первые 0.25 с присед держится
    trav::World world;trav::Params p;trav::Traversal t(p,&world);t.teleport(0,0,0);
    trav::Input i;i.dt=1./90;
    for(int n=0;n<30;++n)t.step(i);
    int begins=0,stood=0;
    for(int n=0;n<20;++n){   // ~0.22 с, вход приседа через тик
        i.crouch=(n%2==0);t.step(i);
        if(t.events.crouchBegan)++begins;
        if(t.body.hh>p.crouchHH+1e-6)++stood;
    }
    CHECK(begins==1);CHECK(stood==0);
}
TEST(ground_crouch_released_after_debounce) {
    trav::World world;trav::Params p;trav::Traversal t(p,&world);t.teleport(0,0,0);
    trav::Input i;i.dt=1./90;
    for(int n=0;n<30;++n)t.step(i);
    i.crouch=true;for(int n=0;n<10;++n)t.step(i);
    i.crouch=false;for(int n=0;n<60;++n)t.step(i);   // 0.67 с без приседа — встали
    CHECK_NEAR(t.body.hh,p.standHH,1e-6);
}
