#include "harness.hpp"
#include "../core/drive_core.hpp"
namespace {
mevr::DriveIn Running(){mevr::DriveIn i;i.dt=1./90;i.head.p={0,1.7f,0};i.hand[0].p={-.25f,1.2f,-.3f};i.hand[1].p={.25f,1.2f,-.3f};i.stickL[1]=1;i.runIntensity=1;return i;}
mevr::DriveObs Follow(const mevr::DriveOut& o){mevr::DriveObs b;b.valid=true;b.x=o.feet.x;b.feet=o.feet.y;b.z=o.feet.z;b.vx=o.vel.x;b.vy=o.vel.y;b.vz=o.vel.z;return b;}
int Contact(){trav::World w;trav::BoxWorld q(&w);mevr::DriveCore c(&q);mevr::DriveObs obs;obs.valid=true;obs.feet=5;obs.vz=-6;auto i=Running();
    for(int n=0;n<300;++n){auto o=c.step(i,obs);obs=Follow(o);if(c.trv().events.landed)return n;}return -1;}
}
TEST(roll_momentum_drive_core_loco_handoff_preserves_speed_when_run_is_held) {
    for(bool keep:{false,true}) {
    const int contact=Contact();CHECK(contact>0);trav::World w;trav::BoxWorld q(&w);mevr::DriveCore c(&q);mevr::DriveObs obs;obs.valid=true;obs.feet=5;obs.vz=-6;
    auto params=c.trv().params();params.rollKeepMomentum=keep;c.trv().setParams(params);
    auto i=Running();bool rolled=false,ended=false;double entry=0,minActive=1e9,exit=0,minAfter=1e9;int after=0;
    for(int n=0;n<contact+180;++n){i.crouchBtn=n>=contact-1&&!ended;auto o=c.step(i,obs);CHECK(o.active);obs=Follow(o);
        const double speed=std::hypot(o.vel.x,o.vel.z);
        if(c.trv().events.rolled){rolled=true;entry=speed;}
        if(rolled&&!ended)minActive=std::min(minActive,speed);
        if(rolled&&c.trv().events.slideEnded){ended=true;exit=speed;continue;}
        if(ended){minAfter=std::min(minAfter,speed);if(++after==10)break;}
    }
    CHECK(rolled&&ended&&after==10);
    if(keep){CHECK(entry>4);CHECK_NEAR(minActive,entry,1e-5);CHECK_NEAR(exit,entry,1e-5);CHECK(minAfter>=exit-.05);}
    else{CHECK(entry<4);CHECK(minActive<.1);CHECK(exit<.1);}
    std::printf("DRIVE_ROLL keep=%d entry=%.3f active_min=%.3f exit=%.3f after10_min=%.3f\n",int(keep),entry,minActive,exit,minAfter);
    }
}
