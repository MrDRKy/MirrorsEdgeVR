#include "harness.hpp"
#include "../core/autoplay_gap126.hpp"
using G=mevr::AutoplayGap126;
using P=G::Phase;
using O=mevr::AutoplayRouteObs;
namespace {
struct Scene {
    G control;
    O o{};
    uint64_t t=1000;
    Scene() {
        o.valid=o.gameplay=o.puppet=o.headingValid=true;
        o.pawn=1; o.x=-79.45; o.z=30; o.feet=57.8; o.centerZ=58.7;
    }
    G::Output tick(bool go=true, bool ground=true) { o.stampMs=t+=20; ++o.seq; return control.Step(o,t,go,true,ground); }
    void cue() {
        CHECK(tick().phase==P::Approach);
        o.z=12.1; o.vz=-7.2;
        CHECK(tick().phase==P::Cue);
    }
};
}
TEST(autoplay_gap126_full_lifecycle_approach_cue_flight_roof_stop){
    Scene s; s.cue();
    s.control.ObserveJump(s.o.centerZ);
    s.o.z=8; s.o.vy=2; s.o.centerZ+=.3;
    CHECK(s.tick().phase==P::Flight);
    s.o.z=4.4; s.o.vy=-2;
    CHECK(s.tick().phase==P::Flight);
    s.o.z=3.5; s.o.vy=0; s.o.feet=58.01;
    CHECK(s.tick().phase==P::Roof);
    s.o.z=2.2; CHECK(s.tick().phase==P::Stopped);
}
TEST(autoplay_gap126_corridor_edge_fails_neutral){
    Scene s; s.cue(); s.o.z=9.1;
    const auto r=s.tick();
    CHECK(r.phase==P::Failed); CHECK(!r.x); CHECK(!r.y); CHECK(!r.cue);
}
TEST(autoplay_gap126_cancel_stops_and_stays_stopped){
    Scene s; s.cue();
    const auto r=s.tick(false);
    CHECK(r.phase==P::Stopped); CHECK(!r.x); CHECK(!r.y);
    CHECK(s.tick().phase==P::Stopped);
}
TEST(autoplay_gap126_foreign_pawn_fails){
    Scene s; s.tick(); s.o.pawn=2;
    CHECK(s.tick().phase==P::Failed);
}
TEST(autoplay_gap126_stale_observation_fails){
    Scene s; s.tick();
    CHECK(s.control.Step(s.o,s.t+101,true,true,true).phase==P::Failed);
}
TEST(autoplay_gap126_no_ascent_before_landing_stays_flight){
    Scene s; s.cue(); s.control.ObserveJump(s.o.centerZ);
    s.o.z=3.5; s.o.feet=58.01; s.o.vy=0;
    CHECK(s.tick().phase==P::Flight);
}
TEST(autoplay_gap126_surveyed_curb_descent_allowed_then_air_fails){
    Scene s; s.tick();
    s.o.z=29.81; s.o.vy=-.356; s.o.feet=57.752;
    CHECK(s.tick(true,false).phase==P::Approach);
    s.o.z=27;
    CHECK(s.tick(true,false).phase==P::Failed);
}
TEST(autoplay_gap126_ramp_positive_vy_grounded_then_air_fails){
    Scene s; s.tick();
    s.o.z=13.69; s.o.feet=57.855; s.o.vy=1.017;
    CHECK(s.tick().phase==P::Approach);
    CHECK(s.tick(true,false).phase==P::Failed);
}
