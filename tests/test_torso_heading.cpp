#include "harness.hpp"
#include "../core/visual_arm.hpp"
#include "../core/torso_heading.hpp"
#include <limits>
using namespace mevr;
namespace {
Pose TorsoHead(float yaw,float pitch=0,float roll=0) {
    Pose h;h.q=Mul(Mul(FromAxisAngle({0,1,0},yaw),FromAxisAngle({1,0,0},pitch)),FromAxisAngle({0,0,1},roll));
    const auto off=Rotate(h.q,{0,-.1f,.1f});h.p={-off.x,1.6f-off.y,-off.z};return h;
}
void TorsoSame(coord::Vec a,coord::Vec b){CHECK_NEAR(a.x,b.x,1e-6);CHECK_NEAR(a.y,b.y,1e-6);CHECK_NEAR(a.z,b.z,1e-6);}
void TorsoHands(Pose hands[2],float yaw) {
    const auto q=FromAxisAngle({0,1,0},yaw);
    hands[0].p=Rotate(q,{-.25f,1.2f,-.45f});hands[1].p=Rotate(q,{.25f,1.2f,-.45f});
}
double TorsoAngle(Vec3 a,Vec3 b){return std::atan2(double(a.x)*b.z-double(a.z)*b.x,double(a.x)*b.x+double(a.z)*b.z);}
}
TEST(torso_heading_duplicate_frame_and_zero_dt_do_not_integrate_twice) {
    Pose hands[2];TorsoHands(hands,0);const bool ok[2]={true,true};TorsoHeadingHistory body;
    UpdateTorsoHeading(body,TorsoHead(0),hands,ok,1,1000);TorsoHands(hands,1);
    UpdateTorsoHeading(body,TorsoHead(1),hands,ok,2,1014);const auto once=body.heading.right;
    for(int n=0;n<20;++n)UpdateTorsoHeading(body,TorsoHead(1),hands,ok,2,1014+n);
    CHECK_NEAR(body.heading.right.x,once.x,1e-6);CHECK_NEAR(body.heading.right.z,once.z,1e-6);
    UpdateTorsoHeading(body,TorsoHead(1),hands,ok,3,1014);CHECK_NEAR(body.heading.right.z,once.z,1e-6);
}
TEST(torso_heading_gap_rollback_frame_reset_clear_all_state_and_reacquire) {
    Pose hands[2];TorsoHands(hands,0);const bool ok[2]={true,true};TorsoHeadingHistory body;
    UpdateTorsoHeading(body,TorsoHead(0),hands,ok,100,1000);TorsoHands(hands,1);
    UpdateTorsoHeading(body,TorsoHead(1),hands,ok,101,1251);CHECK_NEAR(TorsoAngle(body.heading.right,InitialShoulderRight(FromAxisAngle({0,1,0},1))),0,1e-6);
    TorsoHands(hands,-1);UpdateTorsoHeading(body,TorsoHead(-1),hands,ok,102,900);CHECK_NEAR(TorsoAngle(body.heading.right,InitialShoulderRight(FromAxisAngle({0,1,0},-1))),0,1e-6);
    TorsoHands(hands,0);UpdateTorsoHeading(body,TorsoHead(0),hands,ok,1,914);CHECK_NEAR(body.heading.right.x,1,1e-6);
    body.Reset();CHECK(!body.sampled&&!body.heading.known);CHECK(body.source_frame==0&&body.stamp_ms==0);
    UpdateTorsoHeading(body,TorsoHead(0),hands,ok,1,914);CHECK(body.heading.known);
}
TEST(torso_heading_low_or_overhead_hands_cannot_turn_body) {
    Pose hands[2];const bool ok[2]={true,true};TorsoHeadingHistory body;TorsoHands(hands,0);
    UpdateTorsoHeading(body,TorsoHead(0),hands,ok,1,1000);const auto base=body.heading.right;
    for(float height:{.5f,2.f}){
        TorsoHands(hands,1);hands[0].p.y=hands[1].p.y=height;
        UpdateTorsoHeading(body,TorsoHead(0),hands,ok,height<1?2:3,height<1?1014:1028);
        CHECK_NEAR(body.heading.right.x,base.x,1e-6);CHECK_NEAR(body.heading.right.z,base.z,1e-6);
    }
}
TEST(torso_heading_rig_turn_and_room_translation_do_not_reinterpret_body_heading) {
    Pose hands[2];TorsoHands(hands,0);const bool ok[2]={true,true};TorsoHeadingHistory body;auto head=TorsoHead(0);
    UpdateTorsoHeading(body,head,hands,ok,1,1000);RigPose rig;rig.valid=true;
    auto base=VisualArmFromRig(rig,head,hands[0],{0,0,-1},0,0,10,10,&body.heading);
    const Vec3 shift{.4f,-.4f,.3f};head.p=head.p+shift;for(auto& hand:hands)hand.p=hand.p+shift;
    UpdateTorsoHeading(body,head,hands,ok,2,1014);
    auto moved=VisualArmFromRig(rig,head,hands[0],{0,0,-1},0,0,10,10,&body.heading);
    TorsoSame(moved.shoulder,{base.shoulder.x+.4,base.shoulder.y-.4,base.shoulder.z+.3});
    rig.yaw=kPi/2;auto turned=VisualArmFromRig(rig,head,hands[0],{0,0,-1},0,0,10,10,&body.heading);
    TorsoSame(turned.wrist,RigPointFromStage(rig,hands[0].p));
    TorsoSame(turned.shoulder,RigPointFromStage(rig,{float(moved.shoulder.x),float(moved.shoulder.y),float(moved.shoulder.z)}));
    CHECK_NEAR(body.heading.right.x,1,1e-6);CHECK_NEAR(body.heading.right.z,0,1e-6);
}
TEST(torso_heading_invalid_head_holds_and_exact_gap_boundary_does_not_reset) {
    Pose hands[2];TorsoHands(hands,0);const bool ok[2]={true,true},none[2]={false,false};TorsoHeadingHistory body;
    UpdateTorsoHeading(body,TorsoHead(0),hands,ok,1,1000);auto bad=TorsoHead(1);bad.q={0,0,0,0};
    UpdateTorsoHeading(body,bad,hands,ok,2,1014);CHECK_NEAR(body.heading.right.x,1,1e-6);CHECK(body.source_frame==1);
    UpdateTorsoHeading(body,TorsoHead(1),hands,none,3,1250);CHECK_NEAR(body.heading.right.x,std::cos(1-15*kPi/180),1e-6);
    UpdateTorsoHeading(body,TorsoHead(1),hands,none,4,1501);CHECK_NEAR(TorsoAngle(body.heading.right,InitialShoulderRight(FromAxisAngle({0,1,0},1))),0,1e-6);
}
TEST(torso_heading_fixed_controllers_head_turn_does_not_move_shoulders) {
    RigPose r;r.valid=true;r.yaw=.6;r.ox=3;r.oy=2;r.oz=-4;
    Pose hands[2];hands[0].p={-.25f,1.2f,-.45f};hands[1].p={.25f,1.2f,-.45f};
    for(int h=0;h<2;++h){
        ShoulderHeading body;const auto base=VisualArmFromRig(r,TorsoHead(0),hands[h],{0,0,-1},h,0,10,10,&body);
        for(int deg=-80;deg<=80;deg+=5){
            const auto v=VisualArmFromRig(r,TorsoHead(deg*kPi/180,.4f,-.3f),hands[h],{0,0,-1},h,0,10,10,&body);
            CHECK(v.valid);TorsoSame(v.shoulder,base.shoulder);TorsoSame(v.wrist,base.wrist);
        }
    }
}
