#include "harness.hpp"
#include "../src/shared/gestures/traversal.hpp"
namespace {
struct RollRun {bool rolled=false,ended=false,jumped=false;double minSpeed=1e9,maxSpeed=0,entry=0,exit=0,lastZ=0,wallZ=0;int active=0;};
RollRun Roll(double speed,int hz,bool keep=true,bool wall=false,bool jump=false) {
    trav::World world;trav::Params p;p.diveEnabled=false;p.rollSpin=true;p.rollMaxFall=9;
    if(!keep)trav::setParam(p,"rollKeepMomentum",0);
    int contact=-1;
    {trav::Traversal t(p,&world);t.teleport(0,5,0);for(int n=0;n<hz*3;++n){trav::Input in;in.dt=1./hz;t.body.vz=-speed;t.step(in);if(t.events.landed){contact=n;break;}}}
    CHECK(contact>0);trav::Traversal t(p,&world);t.teleport(0,5,0);RollRun out;int start=-1;
    for(int n=0;n<contact+hz*2;++n){
        trav::Input in;in.dt=1./hz;in.crouch=n>=contact-1;
        if(!t.body.grounded&&t.mode()!=trav::Traversal::Mode::Slide)t.body.vz=-speed;
        if(jump&&start>=0&&n-start>=hz/10)in.jump=true;
        t.step(in);
        if(t.events.rolled){out.rolled=true;start=n;out.entry=std::hypot(t.body.vx,t.body.vz);if(wall){out.wallZ=t.body.z-.8;world.boxes.push_back({{-1,0,out.wallZ-.1},{1,3,out.wallZ+.1}});}}
        if(out.rolled&&t.mode()==trav::Traversal::Mode::Slide){const double sp=std::hypot(t.body.vx,t.body.vz);out.minSpeed=std::min(out.minSpeed,sp);out.maxSpeed=std::max(out.maxSpeed,sp);out.active++;CHECK(std::abs(t.body.vx)<1e-6);CHECK(t.body.vz<=1e-6);}
        if(out.rolled&&t.events.jumped)out.jumped=true;
        if(out.rolled&&t.events.slideEnded){out.ended=true;out.exit=std::hypot(t.body.vx,t.body.vz);out.lastZ=t.body.z;break;}
    }
    return out;
}
}
TEST(roll_momentum_preserves_entry_active_and_exit_speed_and_finishes_while_crouch_held) {
    for(int hz:{60,90,120})for(double speed:{6.,8.}){
        auto r=Roll(speed,hz);CHECK(r.rolled&&r.ended);CHECK(r.active>5);CHECK(r.active<=hz);
        CHECK_NEAR(r.entry,speed,1e-6);CHECK_NEAR(r.minSpeed,speed,1e-6);CHECK_NEAR(r.maxSpeed,speed,1e-6);CHECK_NEAR(r.exit,speed,1e-6);
    }
}
TEST(roll_momentum_legacy_negative_control_keeps_old_cap_and_braking) {
    auto r=Roll(6,90,false);CHECK(r.rolled&&r.ended);CHECK(r.minSpeed<1);CHECK(r.maxSpeed<=6);CHECK(r.exit<1);
}
TEST(roll_momentum_does_not_bypass_walls_or_jump_interrupt) {
    auto wall=Roll(6,90,true,true);CHECK(wall.rolled&&wall.ended);CHECK(wall.lastZ>=wall.wallZ+.1-1e-3);
    auto jump=Roll(6,90,true,false,true);CHECK(jump.rolled&&jump.ended&&jump.jumped);
}
TEST(roll_momentum_does_not_change_ordinary_slide) {
    trav::World world;trav::Params a,b;CHECK(trav::setParam(b,"rollKeepMomentum",0));
    trav::Traversal keep(a,&world),old(b,&world);keep.teleport(0,0,0);old.teleport(0,0,0);
    bool slid=false;
    for(int n=0;n<90;++n){trav::Input in;in.dt=1./90;in.crouch=n>2;
        if(n<4){keep.body.vz=old.body.vz=-6;}
        keep.step(in);old.step(in);slid|=keep.events.slideBegan;CHECK(!keep.events.rolled&&!old.events.rolled);
        CHECK_NEAR(keep.body.z,old.body.z,1e-9);CHECK_NEAR(keep.body.vz,old.body.vz,1e-9);CHECK(keep.mode()==old.mode());
    }
    CHECK(slid);
}
