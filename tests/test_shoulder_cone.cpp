#include "harness.hpp"
#include "../core/torso_heading.hpp"
#include <limits>
using namespace mevr;
namespace {
constexpr float rad=kPi/180;
Pose Head(float yaw,float pitch=0,float roll=0){
    Pose h;h.q=Mul(Mul(FromAxisAngle({0,1,0},yaw),FromAxisAngle({1,0,0},pitch)),FromAxisAngle({0,0,1},roll));
    auto off=Rotate(h.q,{0,-.1f,.1f});h.p={-off.x,1.6f-off.y,-off.z};return h;
}
struct Fixture {
    TorsoHeadingHistory body;Pose hands[2];bool ok[2]={true,true};uint64_t frame=0,now=1000;RigPose rig;
    Fixture(){rig.valid=true;hands[0].p={-.25f,1.2f,-.45f};hands[1].p={.25f,1.2f,-.45f};step();}
    void step(Pose head=Head(0)){UpdateTorsoHeading(body,head,hands,ok,++frame,now);now+=14;}
    double yaw(){return std::atan2(-body.heading.right.z,body.heading.right.x);}
    VisualArmTarget visual(int h,Pose head=Head(0)){return VisualArmFromRig(rig,head,hands[h],{0,0,-1},h,-6,10,10,&body.heading);}
};
double Gap(Vec3 a,Vec3 b){return std::atan2(double(a.x)*b.z-double(a.z)*b.x,double(a.x)*b.x+double(a.z)*b.z);}
void Same(coord::Vec a,coord::Vec b){CHECK_NEAR(a.x,b.x,1e-6);CHECK_NEAR(a.y,b.y,1e-6);CHECK_NEAR(a.z,b.z,1e-6);}
}
TEST(shoulder_cone_holds_inside_then_follows_both_boundaries){
    for(float sign:{-1.f,1.f}){Fixture f;
        for(int d=0;d<=15;++d){f.step(Head(sign*d*rad));CHECK_NEAR(f.yaw(),0,1e-6);}
        for(int d=16;d<=120;++d){f.step(Head(sign*d*rad));CHECK_NEAR(f.yaw(),sign*(d-15)*rad,1e-5);}
    }
}
TEST(shoulder_cone_reverse_motion_has_free_zone_without_snapback){
    Fixture f;f.step(Head(60*rad));CHECK_NEAR(f.yaw(),45*rad,1e-6);
    for(int d=60;d>=30;--d){f.step(Head(d*rad));CHECK_NEAR(f.yaw(),45*rad,1e-6);}
    f.step(Head(29*rad));CHECK_NEAR(f.yaw(),44*rad,1e-6);
}
TEST(shoulder_cone_wrap_and_full_circle_are_continuous){
    Fixture f;auto before=f.body.heading.right;
    for(int d=1;d<=720;++d){auto head=Head(d*rad);f.step(head);
        CHECK(std::abs(Gap(before,f.body.heading.right))<=rad+1e-5);
        CHECK(std::abs(Gap(InitialShoulderRight(head.q),f.body.heading.right))<=15*rad+1e-5);before=f.body.heading.right;
    }
}
TEST(shoulder_yaw_cannot_be_driven_by_swing_crossed_or_missing_hands){
    Fixture f;
    for(int n=0;n<200;++n){auto q=FromAxisAngle({0,1,0},n*.1f);f.hands[0].p=Rotate(q,{-.25f,1.2f,-.45f});f.hands[1].p=Rotate(q,{.25f,1.2f,-.45f});
        f.ok[0]=n%3!=0;f.ok[1]=n%5!=0;f.step();CHECK_NEAR(f.yaw(),0,1e-6);
    }
}
TEST(shoulder_cone_holds_at_vertical_and_recovers_unambiguous_yaw){
    for(float pitch:{89*rad,-89*rad,100*rad}){Fixture f;f.step(Head(70*rad,pitch));CHECK_NEAR(f.yaw(),0,1e-6);
        f.step(Head(70*rad));CHECK_NEAR(f.yaw(),55*rad,1e-6);}
    Fixture f;f.step(Head(70*rad,0,kPi));CHECK_NEAR(f.yaw(),0,1e-6);
    f.step(Head(70*rad,.6f,-.4f));CHECK_NEAR(f.yaw(),55*rad,1e-6);
}
TEST(shoulder_lift_is_independent_bounded_and_leaves_wrist_target_exact){
    Fixture f;auto left=f.visual(0),right=f.visual(1);f.hands[1].p.y=2.1f;
    for(int n=0;n<120;++n){auto prev=f.visual(1);f.step();auto next=f.visual(1);
        CHECK(next.shoulder.y>=prev.shoulder.y-1e-6);CHECK(next.shoulder.y<=right.shoulder.y+.080001);
        CHECK(next.shoulder.y-prev.shoulder.y<=.01);Same(next.wrist,RigPointFromStage(f.rig,f.hands[1].p));}
    CHECK_NEAR(f.visual(1).shoulder.y-right.shoulder.y,.08,1e-5);Same(f.visual(0).shoulder,left.shoulder);
    f.hands[1].p.y=1.2f;for(int n=0;n<120;++n)f.step();CHECK_NEAR(f.visual(1).shoulder.y,right.shoulder.y,1e-5);
}
TEST(shoulder_lift_lost_tracking_decays_and_invalid_hand_does_not_poison){
    Fixture f;f.hands[0].p.y=2.1f;for(int n=0;n<100;++n)f.step();auto raised=f.visual(0);
    f.ok[0]=false;f.hands[0].p.y=std::numeric_limits<float>::quiet_NaN();for(int n=0;n<100;++n)f.step();
    f.hands[0].p.y=1.2f;CHECK_NEAR(raised.shoulder.y-f.visual(0).shoulder.y,.08,1e-5);CHECK(f.visual(0).valid);
}
TEST(shoulder_cone_and_lift_preserve_neck_pivot_and_rig_transform){
    Fixture f;f.hands[0].p.y=2.f;for(int n=0;n<100;++n)f.step();auto base=f.visual(0);
    for(int d=-14;d<=14;++d){auto head=Head(d*rad,.4f,-.3f);f.step(head);auto v=f.visual(0,head);Same(v.shoulder,base.shoulder);Same(v.wrist,base.wrist);}
    f.rig.yaw=.7;f.rig.ox=3;f.rig.oy=2;f.rig.oz=-4;auto moved=f.visual(0);
    Same(moved.shoulder,RigPointFromStage(f.rig,{float(base.shoulder.x),float(base.shoulder.y),float(base.shoulder.z)}));
}
TEST(shoulder_history_deduplicates_and_rejects_invalid_head){
    Fixture f;auto bad=Head(1);bad.q={0,0,0,0};auto stamp=f.body.stamp_ms;
    UpdateTorsoHeading(f.body,bad,f.hands,f.ok,2,1014);CHECK(f.body.stamp_ms==stamp);
    f.hands[0].p.y=2.1f;f.step(Head(1));auto once=f.visual(0);auto yaw=f.yaw();
    UpdateTorsoHeading(f.body,Head(-1),f.hands,f.ok,f.frame,1030);Same(f.visual(0).shoulder,once.shoulder);CHECK_NEAR(f.yaw(),yaw,1e-6);
    UpdateTorsoHeading(f.body,Head(1),f.hands,f.ok,f.frame+1,f.body.stamp_ms);Same(f.visual(0).shoulder,once.shoulder);
}
TEST(shoulder_history_gap_rollback_and_source_reset_reacquire){
    for(int kind=0;kind<3;++kind){Fixture f;f.step(Head(1));
        const auto time=kind==0?f.body.stamp_ms+251:kind==1?uint64_t(900):f.body.stamp_ms+14;
        const auto frame=kind==2?uint64_t(1):f.frame+1;
        UpdateTorsoHeading(f.body,Head(-1),f.hands,f.ok,frame,time);CHECK_NEAR(f.yaw(),-1,1e-6);
        f.body.Reset();CHECK(!f.body.sampled&&!f.body.heading.known);CHECK(f.body.stamp_ms==0&&f.body.source_frame==0);
    }
    Fixture f;UpdateTorsoHeading(f.body,Head(1),f.hands,f.ok,2,1250);CHECK_NEAR(f.yaw(),1-15*rad,1e-6);
}
TEST(shoulder_invalid_head_cannot_reset_acquired_yaw_or_lift){
    for(int kind=0;kind<3;++kind){Fixture f;f.hands[0].p.y=2.1f;
        for(int n=0;n<100;++n)f.step(Head(1));
        auto before=f.visual(0);auto heading=f.body.heading;auto stamp=f.body.stamp_ms,frame=f.body.source_frame;
        auto bad=Head(-1);bad.q={0,0,0,0};
        UpdateTorsoHeading(f.body,bad,f.hands,f.ok,kind==2?1:frame+1,kind==0?stamp+251:kind==1?900:stamp+14);
        CHECK(f.body.heading.known);CHECK(f.body.stamp_ms==stamp&&f.body.source_frame==frame);
        CHECK_NEAR(f.body.heading.right.x,heading.right.x,1e-6);CHECK_NEAR(f.body.heading.right.z,heading.right.z,1e-6);
        Same(f.visual(0).shoulder,before.shoulder);
    }
}
