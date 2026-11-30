#include "harness.hpp"
#include "../src/shared/gestures/traversal.hpp"
namespace {
double FallHeight(bool tuck,double height) {
    trav::World world;trav::Params p;p.tuckEnabled=tuck;trav::Traversal t(p,&world);t.teleport(0,height,0);
    for(int n=0;n<400;++n){trav::Input i;i.dt=1./90;t.step(i);if(t.events.landed)break;}
    return t.lastFallHeight();
}
}
TEST(fall_height_does_not_depend_on_air_tuck) {
    // падение с 5 м: поджатие в воздухе не должно добавлять 0.55 м к измеренной высоте (кувырок/rollMaxFall считают от стоячих ног)
    const double stand=FallHeight(false,5),tucked=FallHeight(true,5);
    CHECK_NEAR(stand,5.0,0.2);CHECK_NEAR(tucked,stand,0.1);
}
