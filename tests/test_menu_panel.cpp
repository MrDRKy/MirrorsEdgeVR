#include "harness.hpp"
#include "../core/menu_panel.hpp"
#include <cmath>

using namespace mevr::menu;
using mevr::wpn::Pose;
using mevr::wpn::Q;
using mevr::wpn::V3;

namespace {
Q QMul(Q a, Q b) {
    return {a.w*b.w-a.x*b.x-a.y*b.y-a.z*b.z,
            a.w*b.x+a.x*b.w+a.y*b.z-a.z*b.y,
            a.w*b.y-a.x*b.z+a.y*b.w+a.z*b.x,
            a.w*b.z+a.x*b.y-a.y*b.x+a.z*b.w};
}
Q Axis(double angle, V3 axis) {
    const double s=std::sin(angle*.5), c=std::cos(angle*.5);
    return {c,axis.x*s,axis.y*s,axis.z*s};
}
PanelConfig Config() { PanelConfig c; c.distance=1.2; c.dropFromHead=.30; c.width=1.0; c.height=.6; c.floorY=0; c.legClearance=1.0; return c; }
Panel FlatPanel() { Panel p; p.pose.pos={0,1.5,-1}; p.pose.rot={1,0,0,0}; p.width=1; p.height=.6; return p; }
}

TEST(menu_panel_anchor_uses_yaw_and_ignores_pitch_roll) {
    const double yaw=.7;
    Q q=QMul(QMul(Axis(yaw,{0,1,0}),Axis(.45,{1,0,0})),Axis(.8,{0,0,1}));
    PanelConfig c=Config(); Pose a,b;
    CHECK(PlaceAnchor({{1,1.7,2},q},c,a));
    CHECK(PlaceAnchor({{1,1.7,2},Axis(yaw,{0,1,0})},c,b));
    CHECK_NEAR(a.pos.x,b.pos.x,1e-9); CHECK_NEAR(a.pos.y,b.pos.y,1e-9); CHECK_NEAR(a.pos.z,b.pos.z,1e-9);
    CHECK_NEAR(a.rot.x,0,1e-9); CHECK_NEAR(a.rot.z,0,1e-9);
    CHECK_NEAR(a.rot.y,std::sin(yaw*.5),1e-9); CHECK_NEAR(a.rot.w,std::cos(yaw*.5),1e-9);
}

TEST(menu_panel_anchor_stays_worldlocked_then_recreates_on_epoch_or_reopen) {
    PanelConfig c=Config(); PanelAnchorState s; Pose p1{{0,1.7,0},{1,0,0,0}}, p2{{3,1.9,0},Axis(1.0,{0,1,0})};
    CHECK(UpdatePanelAnchor(s,p1,c,true,true,1,10)); const Pose first=s.pose;
    CHECK(UpdatePanelAnchor(s,p2,c,true,true,1,10)); CHECK_NEAR(s.pose.pos.x,first.pos.x,1e-9);
    CHECK(UpdatePanelAnchor(s,p2,c,true,true,2,10)); CHECK(std::fabs(s.pose.pos.x-first.pos.x)>.5);
    const double beforeLoss=s.pose.pos.x;
    CHECK(!UpdatePanelAnchor(s,p1,c,false,true,2,10)); CHECK(!s.valid);
    CHECK(UpdatePanelAnchor(s,p1,c,true,true,2,10)); CHECK(s.valid); CHECK(std::fabs(s.pose.pos.x-beforeLoss)>.5);
}

TEST(menu_panel_anchor_recreates_for_reference_space_change) {
    PanelAnchorState s; PanelConfig c=Config();
    CHECK(UpdatePanelAnchor(s,{{0,1.7,0},{1,0,0,0}},c,true,true,4,100)); const double oldX=s.pose.pos.x;
    CHECK(UpdatePanelAnchor(s,{{2,1.7,0},{1,0,0,0}},c,true,true,4,101));
    CHECK(std::fabs(s.pose.pos.x-oldX)>1.0);
}

TEST(menu_panel_anchor_keeps_bottom_above_floor_leg_clearance) {
    PanelConfig c=Config(); Pose p;
    CHECK(PlaceAnchor({{0,1.1,0},{1,0,0,0}},c,p));
    CHECK(p.pos.y-c.height*.5 >= c.floorY+c.legClearance-1e-9);
}

TEST(menu_panel_ray_center_and_edges_map_to_uv) {
    Panel p=FlatPanel(); Ray center{{0,1.5,0},{0,0,-1}};
    RayHit h=RayPanelHit(center,p); CHECK(h.hit); CHECK_NEAR(h.u,.5,1e-9); CHECK_NEAR(h.v,.5,1e-9); CHECK_NEAR(h.distance,1,1e-9);
    Ray edge{{p.pose.pos.x+p.width*.5,p.pose.pos.y+p.height*.5,0},{0,0,-1}};
    h=RayPanelHit(edge,p); CHECK(h.hit); CHECK_NEAR(h.u,1,1e-9); CHECK_NEAR(h.v,0,1e-9);
    RayHit out=RayPanelHit({{p.pose.pos.x+p.width*.5+.01,p.pose.pos.y,0},{0,0,-1}},p); CHECK(!out.hit);
}

TEST(menu_panel_parallel_backface_and_invalid_rays_miss) {
    Panel p=FlatPanel(); CHECK(!RayPanelHit({{0,1.5,0},{1,0,0}},p).hit);
    CHECK(!RayPanelHit({{0,1.5,-2},{0,0,1}},p).hit);
    CHECK(!RayPanelHit({{0,1.5,0},{0,0,0}},p).hit);
}

TEST(menu_panel_invalid_pose_and_configuration_are_rejected) {
    PanelConfig c=Config(); Pose out; CHECK(!PlaceAnchor({{0,1.7,0},{0,0,0,0}},c,out));
    c.width=0; CHECK(!PlaceAnchor({{0,1.7,0},{1,0,0,0}},c,out));
    Panel p=FlatPanel(); p.pose.rot={0,0,0,0}; CHECK(!RayPanelHit({{0,1.5,0},{0,0,-1}},p).hit);
}

TEST(menu_panel_visibility_does_not_depend_on_head_direction) {
    CHECK(ShouldRenderPanel(true,true)); CHECK(!ShouldRenderPanel(true,false)); CHECK(!ShouldRenderPanel(false,true));
}
