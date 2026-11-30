#include "harness.hpp"
#include "../core/local_frame.hpp"
#include <limits>
namespace {
using namespace mevr::local;
constexpr Gate freeGate{true,false,false,false,false};
void nearLocal(Vec a,Vec b,double eps=1e-9) { CHECK_NEAR(a.x,b.x,eps); CHECK_NEAR(a.y,b.y,eps); CHECK_NEAR(a.z,b.z,eps); }
Frame at(double deg,Vec origin={}) { Frame f; const double a=deg*mevr::coord::pi/180; CHECK(Make(origin,{std::cos(a),0,std::sin(a)},f)); return f; }
TEST(local_frame_known_wall_angles_and_normal_axis) {
    for(double deg:{0.,37.,90.,-37.,-90.,180.}) {
        Frame f=at(deg,{7,2,-5}); CHECK(f.Valid());
        nearLocal(f.ToLocalPoint(f.origin),{});
        nearLocal(f.ToLocalVector(f.x),{1,0,0}); nearLocal(f.ToLocalVector(f.z),{0,0,1});
        nearLocal(f.ToLocalVector({0,1,0}),{0,1,0});
        const Vec p{8,-3,17}; nearLocal(f.ToWorldPoint(f.ToLocalPoint(p)),p);
    }
    Frame f=at(90); nearLocal(f.ToLocalVector({1,0,0}),{0,0,-1}); // independent sign oracle
}
TEST(local_frame_reprojection_preserves_world_centre_velocity_gravity) {
    Frame f=at(0,{100,4,-200}); BodyState b{{3,.9,-7},{1,2,-9}};
    const Vec p=f.ToWorldPoint(b.centre),v=f.ToWorldVector(b.velocity);
    for(double deg:{37.,90.,-37.,180.,0.}) {
        Frame n=at(deg,{-20,10,40}); CHECK(Reframe(f,n,b,freeGate)==SwitchResult::Applied);
        nearLocal(f.ToWorldPoint(b.centre),p); nearLocal(f.ToWorldVector(b.velocity),v);
        CHECK_NEAR(b.velocity.y,2,1e-12);
    }
}
TEST(local_frame_switch_is_blocked_for_every_nonfree_or_anchor_owner) {
    Frame f=at(37,{1,2,3}); BodyState b{{4,5,6},{7,8,9}};
    for(Gate gate:{Gate{},Gate{true,true,false,false},Gate{true,false,true,false},Gate{true,false,false,true},Gate{true,false,false,false,true}}) {
        CHECK(SwitchWall(f,{9,8,7},{0,0,1},b,gate)==SwitchResult::Busy);
        nearLocal(f.origin,{1,2,3}); nearLocal(b.centre,{4,5,6}); nearLocal(b.velocity,{7,8,9});
    }
}
TEST(local_frame_invalid_or_floor_normal_is_transactional) {
    Frame f=at(0); BodyState b{{1,2,3},{4,5,6}};
    for(Vec n:{Vec{},Vec{0,1,0},Vec{1,.9,0},Vec{NAN,0,1}}) {
        CHECK(SwitchWall(f,{},n,b,freeGate)==SwitchResult::Invalid); nearLocal(b.centre,{1,2,3}); nearLocal(f.x,{1,0,0});
    }
    Frame next=at(90); next.z={0,0,1}; CHECK(Reframe(f,next,b,freeGate)==SwitchResult::Invalid);
    next=at(90); b.velocity.x=INFINITY; CHECK(Reframe(f,next,b,freeGate)==SwitchResult::Invalid); nearLocal(f.x,{1,0,0});
}
TEST(local_frame_identity_and_vertical_projection) {
    Frame f=at(37); BodyState b{{1,2,3},{4,5,6}}; const BodyState before=b;
    CHECK(Reframe(f,f,b,freeGate)==SwitchResult::Unchanged); nearLocal(b.centre,before.centre,0);
    Frame s; CHECK(Make({},{1,.1,0},s)); nearLocal(s.x,{1,0,0});
    CHECK(!Make({},{1,0,0},s,NAN)); CHECK(!Make({INFINITY,0,0},{1,0,0},s));
}
TEST(local_frame_dominant_support_is_not_largest_single_sample) {
    WallSample samples[]={{{1,0,0},1},{{.999,0,.03},1},{{0,0,1},1.5},{{0,1,0},999},{{-1,0,0},.5}};
    Vec n; CHECK(Dominant(samples,5,n)); CHECK(n.x>.999); CHECK(n.z>0&&n.z<.02);
    Frame f; CHECK(Make({},n,f)); CHECK_NEAR(f.ToLocalVector(n).x,1,1e-9);
}
TEST(local_frame_dominant_ties_bounds_invalid_and_large_weights) {
    Vec n{7,8,9}; WallSample a[]={{{1,0,0},1},{{0,0,1},1}};
    CHECK(Dominant(a,2,n)); nearLocal(n,{1,0,0});
    CHECK(!Dominant(nullptr,2,n)); CHECK(!Dominant(a,33,n)); CHECK(!Dominant(a,0,n));
    CHECK(!Dominant(a,2,n,NAN));
    WallSample bad[]={{{0,1,0},1},{{1,0,0},-1},{{1,0,0},NAN}};
    CHECK(!Dominant(bad,3,n)); nearLocal(n,{1,0,0});
    WallSample large[]={{{1,0,0},1e308},{{1,0,0},1e308},{{0,0,1},1e308}};
    CHECK(Dominant(large,3,n)); nearLocal(n,{1,0,0});
}
TEST(local_frame_roundtrip_many_switches_no_world_drift) {
    Frame f; BodyState b{{-9,.85,11},{-4,7,3}}; Vec p=b.centre,v=b.velocity;
    for(int i=0;i<500;++i) {
        const double deg=(i*37)%360; Frame next=at(deg,{double(i),double(i%7),double(-i)});
        const auto r=Reframe(f,next,b,freeGate); CHECK(r==SwitchResult::Applied||r==SwitchResult::Unchanged);
        nearLocal(f.ToWorldPoint(b.centre),p,1e-9); nearLocal(f.ToWorldVector(b.velocity),v,1e-9);
    }
}
TEST(local_frame_ue_wall_sign_and_extent_integration) {
    mevr::coord::Vec travNormal; CHECK(mevr::coord::UeNormal({0,-1,0},travNormal));
    Frame f; CHECK(Make({},travNormal,f)); nearLocal(f.x,{-1,0,0});
    mevr::coord::Map map; Vec centre; CHECK(map.UePoint({100,20,90},centre));
    BodyState b{centre,{0,0,-7}}; Frame old;
    CHECK(Reframe(old,f,b,freeGate)==SwitchResult::Applied); nearLocal(f.ToWorldPoint(b.centre),centre);
}
} // namespace
