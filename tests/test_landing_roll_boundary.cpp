#include "harness.hpp"
#include "../src/shared/gestures/traversal.hpp"
namespace {
struct LandingResult {bool landed=false,rolled=false,slid=false,geometryFits=true;int contact=-1;};
struct LandingSpace : trav::BoxWorld {
    explicit LandingSpace(const trav::World* world):trav::BoxWorld(world){}
    bool active=false;double width=0;
    bool fits(const trav::Aabb& a) const override {
        return trav::BoxWorld::fits(a)&&(!active||(a.hi[0]-a.lo[0]<=width&&a.hi[1]<=.85+1e-6));
    }
};
LandingResult LandingAt(int offset,bool groundCrouch,double height=5,double corridorWidth=0) {
    trav::World world;trav::Params p;p.diveEnabled=false;p.rollSpin=true;p.rollMaxFall=7;p.groundCrouch=groundCrouch;
    // Find the exact contact tick without changing the timing through head motion.
    int contact=-1;
    {trav::Traversal t(p,&world);t.teleport(0,height,0);
        for(int n=0;n<300;++n){trav::Input i;i.dt=1./90;t.body.vx=6;t.step(i);if(t.events.landed){contact=n;break;}}}
    CHECK(contact>0);trav::Traversal t(p,&world);t.teleport(0,height,0);LandingResult out;LandingSpace space(&world);space.width=corridorWidth;t.useQuery(&space);
    for(int n=0;n<contact+35;++n){trav::Input i;i.dt=1./90;i.crouch=n>=contact+offset;
        if(!t.body.grounded)t.body.vx=6;t.step(i);
        out.landed|=t.events.landed;out.rolled|=t.events.rolled;out.slid|=t.events.slideBegan;
        if(t.events.landed){out.contact=n;if(corridorWidth>0)space.active=true;}
        if(space.active){const auto& b=t.body;trav::Aabb a{{b.x-b.r,b.c-b.hh,b.z-b.r},{b.x+b.r,b.c+b.hh,b.z+b.r}};out.geometryFits&=space.fits(a);}
    }
    if(offset==0||offset==1)CHECK(out.contact==contact);
    return out;
}
}
TEST(roll_accepts_held_crouch_around_contact_including_exact_contact_tick) {
    for(bool ground:{false,true})for(int offset:{-1,0,1}){
        auto out=LandingAt(offset,ground);CHECK(out.landed);if(!out.rolled)std::printf("  boundary offset=%d groundCrouch=%d\n",offset,int(ground));CHECK(out.rolled);
    }
}
TEST(roll_from_landing_crouch_checks_its_own_capsule_without_requiring_full_height) {
    // After contact an external query admits only a low/narrow shape. This tests
    // roll admission dimensions, not movement into a real corridor from above.
    auto narrow=LandingAt(0,true,5,.44),wide=LandingAt(0,true,5,.52);
    CHECK(narrow.landed&&wide.landed);CHECK(!narrow.rolled&&!narrow.slid);CHECK(wide.rolled);
    CHECK(narrow.geometryFits&&wide.geometryFits);
}
TEST(high_fall_cannot_turn_buffered_crouch_into_ordinary_slide) {
    for(bool ground:{false,true})for(int offset:{-1,0,1}){
        auto out=LandingAt(offset,ground,8);CHECK(out.landed);CHECK(!out.rolled);CHECK(!out.slid);
    }
}
// 27.11 (HMD 22:42: «перекат чаще всего не работает», ни одного кувырка при падениях 7.6-9.4 м): присед через ~0.3 с после касания (поздняя реакция в VR) принимается окном 0.35 с.
TEST(roll_accepts_late_crouch_inside_widened_window) {
    trav::World world;trav::Params p;p.diveEnabled=false;p.rollMaxFall=9;
    trav::Traversal t(p,&world);t.teleport(0,6,0);int contact=-1;bool rolled=false;
    for(int n=0;n<400;++n){trav::Input i;i.dt=1./90;i.crouch=contact>=0&&n>=contact+int(.30*90);
        if(!t.body.grounded)t.body.vx=4;t.step(i);if(contact<0&&t.events.landed)contact=n;rolled|=t.events.rolled;}
    CHECK(contact>0);CHECK(rolled);
}
