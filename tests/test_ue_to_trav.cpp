#include "harness.hpp"
#include "../core/ue_to_trav.hpp"
#include "../core/pose_math.hpp"
#include <limits>
namespace {
using namespace mevr::coord;
void nearVec(Vec a,Vec b,double eps=1e-9) { CHECK_NEAR(a.x,b.x,eps); CHECK_NEAR(a.y,b.y,eps); CHECK_NEAR(a.z,b.z,eps); }
Vec rotate(Quat q,Vec v) { // independent expanded quaternion rotation
    return {(1-2*q.y*q.y-2*q.z*q.z)*v.x+2*(q.x*q.y-q.w*q.z)*v.y+2*(q.x*q.z+q.w*q.y)*v.z,
      2*(q.x*q.y+q.w*q.z)*v.x+(1-2*q.x*q.x-2*q.z*q.z)*v.y+2*(q.y*q.z-q.w*q.x)*v.z,
      2*(q.x*q.z-q.w*q.y)*v.x+2*(q.y*q.z+q.w*q.x)*v.y+(1-2*q.x*q.x-2*q.y*q.y)*v.z};
}
TEST(ue_trav_known_axes_scale_and_origin) {
    Map m; Vec v;
    CHECK(m.UePoint({100,0,0},v)); nearVec(v,{0,0,-1});
    CHECK(m.UeVector({0,100,0},v)); nearVec(v,{1,0,0});
    CHECK(m.UeVector({0,0,100},v)); nearVec(v,{0,1,0});
    m.originUe={700,-300,90}; CHECK(m.UePoint({900,-200,270},v)); nearVec(v,{1,1.8,-2});
    CHECK(m.TravPoint(v,v)); nearVec(v,{900,-200,270});
    CHECK(m.UeVector({100,0,0},v)); nearVec(v,{0,0,-1}); // origin cannot leak into velocity
}
TEST(ue_trav_roundtrip_negative_and_custom_scale) {
    for(double scale:{100.,50.,200.}) {
        Map m{scale,{1234,-5678,910}};
        for(Vec p:{Vec{0,0,0},Vec{-431,925,-288},Vec{50000,-35000,999}}) {
            Vec t,u; CHECK(m.UePoint(p,t)); CHECK(m.TravPoint(t,u)); nearVec(u,p,1e-8);
            CHECK(m.UeVector(p,t)); CHECK(m.TravVector(t,u)); nearVec(u,p,1e-8);
        }
    }
}
TEST(ue_trav_extent_has_no_forward_minus_sign) {
    Map m; Vec t,u;
    CHECK(m.UeExtent({30,40,90},t)); nearVec(t,{.4,.9,.3});
    CHECK(m.TravExtent(t,u)); nearVec(u,{30,40,90});
    CHECK(!m.UeExtent({-30,40,90},u)); CHECK(!m.TravExtent({0,-1,0},u));
}
TEST(ue_trav_normals_are_unit_scale_independent) {
    Vec n,u; CHECK(UeNormal({-3,4,0},n)); nearVec(n,{.8,0,.6});
    CHECK(TravNormal(n,u)); nearVec(u,{-.6,.8,0});
    CHECK(!UeNormal({0,0,0},u)); CHECK(!TravNormal({NAN,1,0},u));
}
TEST(ue_trav_yaw_oracle_0_37_90_and_signs) {
    for(double deg:{0.,37.,90.,-37.,-90.,180.}) {
        double a=deg*pi/180; Quat t;
        CHECK(UeRotation({0,0,std::sin(a/2),std::cos(a/2)},t));
        const Vec f=rotate(t,{0,0,-1}); nearVec(f,{std::sin(a),0,-std::cos(a)});
        CHECK_NEAR(UeYawRadiansToTrav(a),-a,1e-12);
        int32_t units=0; CHECK(TravYawToUeUnits(-a,units));
        CHECK_NEAR(std::remainder(UeYawUnitsToTrav(units)+a,2*pi),0,pi/65536+1e-12);
    }
    CHECK_NEAR(UeYawUnitsToTrav(16384),-pi/2,1e-12);
    CHECK_NEAR(UeYawUnitsToTrav(-16384),pi/2,1e-12);
}
TEST(ue_trav_pitch_roll_oracles) {
    const double s=std::sqrt(.5); Quat t;
    CHECK(UeRotation({s,0,0,s},t)); nearVec(rotate(t,{1,0,0}),{0,1,0}); // roll: UE right -> up
    CHECK(UeRotation({0,s,0,s},t)); nearVec(rotate(t,{0,0,-1}),{0,-1,0}); // quaternion +Y: forward -> down
    CHECK(UeRotation({0,0,s,s},t)); nearVec(rotate(t,{0,0,-1}),{1,0,0});
}
TEST(ue_trav_quaternion_commutes_with_basis_and_roundtrips) {
    Quat u,t,back; CHECK(Unit(Quat{.17,-.31,.48,.72},u)); CHECK(UeRotation(u,t)); CHECK(TravRotation(t,back));
    CHECK_NEAR(back.x,u.x,1e-12); CHECK_NEAR(back.y,u.y,1e-12); CHECK_NEAR(back.z,u.z,1e-12); CHECK_NEAR(back.w,u.w,1e-12);
    for(Vec p:{Vec{1,0,0},Vec{0,1,0},Vec{0,0,1},Vec{-7,2,5}}) nearVec(rotate(t,UeAxes(p)),UeAxes(rotate(u,p)));
}
TEST(ue_trav_agrees_with_existing_xr_mapping) {
    mevr::Vec3 xr{.7f,1.8f,-2.3f}; auto ue=mevr::XrToUeVec(xr,100);
    Map m; Vec v; CHECK(m.UeVector({ue.x,ue.y,ue.z},v)); nearVec(v,{xr.x,xr.y,xr.z},1e-6);
    mevr::Quat xrq=mevr::Normalize({.2f,-.3f,.4f,.8f}); auto ueq=mevr::XrToUeQuat(xrq); Quat tq;
    CHECK(UeRotation({ueq.x,ueq.y,ueq.z,ueq.w},tq)); CHECK_NEAR(tq.x,xrq.x,1e-6); CHECK_NEAR(tq.y,xrq.y,1e-6); CHECK_NEAR(tq.z,xrq.z,1e-6); CHECK_NEAR(tq.w,xrq.w,1e-6);
}
TEST(ue_trav_invalid_is_transactional_and_yaw_wraps) {
    Vec out{7,8,9}; Map m{0,{}}; CHECK(!m.UePoint({1,2,3},out)); nearVec(out,{7,8,9});
    m.uuPerMetre=NAN; CHECK(!m.TravPoint({1,2,3},out));
    m.uuPerMetre=100; CHECK(!m.UePoint({INFINITY,0,0},out)); nearVec(out,{7,8,9});
    Quat q{7,8,9,10}; CHECK(!UeRotation({0,0,0,0},q)); CHECK_NEAR(q.w,10,0);
    int32_t u=99; CHECK(!TravYawToUeUnits(INFINITY,u)); CHECK(u==99);
    CHECK(TravYawToUeUnits(-pi,u)); CHECK(u==-32768);
    CHECK(TravYawToUeUnits(20*pi-pi/2,u)); CHECK(u==16384);
}
} // namespace
