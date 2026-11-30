#include "harness.hpp"
#include "../core/watch_intent.hpp"
#include <limits>
using namespace mevr;
namespace {
struct WatchFixture {
 WatchIntent gate;WatchIntentIn in;int fired=0,lastHand=-1;
 explicit WatchFixture(WatchIntentConfig c={}):gate(c){in.eligible=in.focused=in.headTracked=true;in.headPosition={0,1.75f,0};Neutral();gate.Update(in);}
 void Neutral(int side=-1){for(int h=0;h<2;++h)if(side<0||side==h){in.hand[h].position={h?.3f:-.3f,1,-.8f};in.hand[h].palmNormal={0,1,2};in.hand[h].positionTracked=in.hand[h].orientationTracked=true;}}
 void Pose(int h){in.hand[h].position={0,1.625f,-.25f};in.hand[h].palmNormal={0,1,2};}
 WatchIntentOut Sample(bool advance=true){if(advance)in.time+=.0625;const auto out=gate.Update(in);if(out.request){++fired;lastHand=out.hand;}return out;}
 void Run(int count){for(int n=0;n<count;++n)Sample();}
 void Arm(){Neutral();Sample(false);Run(4);}
};
}
TEST(watch_intent_neutral_then_exact_hold_once_and_rearm){
 WatchFixture f;f.Arm();f.Pose(0);f.Run(8);CHECK(f.fired==0);f.Sample();CHECK(f.fired==1&&f.lastHand==0);
 f.Run(80);CHECK(f.fired==1);f.Neutral();f.Run(5);f.Pose(0);f.Run(9);CHECK(f.fired==2);
}
TEST(watch_intent_right_and_simultaneous_hands_have_one_request){
 WatchFixture right;right.Arm();right.Pose(1);right.Run(9);CHECK(right.fired==1&&right.lastHand==1);
 WatchFixture both;both.Arm();both.Pose(0);both.Pose(1);both.Run(30);CHECK(both.fired==1&&both.lastHand==0);
}
TEST(watch_intent_startup_held_pose_needs_observed_neutral){
 WatchFixture f;f.Pose(0);f.Run(40);CHECK(f.fired==0);f.Arm();f.Pose(0);f.Run(9);CHECK(f.fired==1);
}
TEST(watch_intent_short_neutral_does_not_rearm){
 WatchFixture f;f.Pose(0);f.Run(12);f.Neutral();f.Sample(false);f.Run(3);
 f.Pose(0);f.Run(20);CHECK(f.fired==0);f.Arm();f.Pose(0);f.Run(9);CHECK(f.fired==1);
}
TEST(watch_intent_different_hand_holds_do_not_accumulate){
 WatchFixture f;f.Arm();f.Pose(0);f.Run(6);f.Neutral(0);f.Pose(1);f.Run(5);CHECK(f.fired==0);f.Run(4);CHECK(f.fired==1&&f.lastHand==1);
}
TEST(watch_intent_tracking_or_orientation_loss_requires_fresh_neutral){
 for(int kind=0;kind<3;++kind){WatchFixture f;f.Arm();f.Pose(0);f.Run(6);
  if(kind==0)f.in.hand[0].positionTracked=false;if(kind==1)f.in.hand[0].orientationTracked=false;if(kind==2)f.in.hand[0].palmNormal={};
  f.Sample(false);f.in.hand[0].positionTracked=f.in.hand[0].orientationTracked=true;f.Pose(0);f.Run(20);CHECK(f.fired==0);
  f.Arm();f.Pose(0);f.Run(9);CHECK(f.fired==1);
 }
 WatchFixture healthy;healthy.Arm();healthy.in.hand[0].positionTracked=false;healthy.Pose(1);healthy.Run(9);CHECK(healthy.fired==1&&healthy.lastHand==1);
}
TEST(watch_intent_context_cancellation_does_not_reopen_held_pose){
 for(int kind=0;kind<3;++kind){WatchFixture f;f.Arm();f.Pose(0);f.Run(6);
  if(kind==0)f.in.eligible=false;if(kind==1)f.in.focused=false;if(kind==2)f.in.headTracked=false;
  f.Sample();f.in.eligible=f.in.focused=f.in.headTracked=true;f.Run(20);CHECK(f.fired==0);
  f.Arm();f.Pose(0);f.Run(9);CHECK(f.fired==1);
 }
}
TEST(watch_intent_duplicate_time_does_not_advance_hold){
 WatchFixture f;f.Arm();f.Pose(0);f.Sample();for(int n=0;n<100;++n)f.Sample(false);CHECK(f.fired==0);f.Run(8);CHECK(f.fired==1);
}
TEST(watch_intent_generation_gap_and_time_backward_cancel){
 for(int kind=0;kind<3;++kind){WatchFixture f;f.Arm();f.Pose(0);f.Run(6);
  if(kind==0)++f.in.generation;if(kind==1)f.in.time+=.25;if(kind==2)f.in.time-=.125;
  f.Sample(false);f.Run(20);CHECK(f.fired==0);f.Arm();f.Pose(0);f.Run(9);CHECK(f.fired==1);
 }
}
TEST(watch_intent_palm_gaze_height_and_distance_are_required){
 for(int kind=0;kind<8;++kind){WatchFixture f;f.Arm();f.Pose(0);
  if(kind==0)f.in.hand[0].palmNormal={0,-1,-2};if(kind==1)f.in.hand[0].position={0,1.625f,.25f};
  if(kind==2)f.in.hand[0].position={0,1.75f,-1};if(kind==3)f.in.hand[0].position={0,1.35f,-.3f};if(kind==4)f.in.hand[0].position=f.in.headPosition;
  if(kind==5)f.in.hand[0].position={0,2,-.3f};if(kind==6)f.in.hand[0].position={0,1.75f,-.1f};if(kind==7)f.in.hand[0].position={.4f,1.75f,-.1f};
  if(kind!=0&&kind!=4){const auto p=f.in.hand[0].position,h=f.in.headPosition;f.in.hand[0].palmNormal={h.x-p.x,h.y-p.y,h.z-p.z};}
  f.Run(25);CHECK(f.fired==0);
 }
}
TEST(watch_intent_invalid_numbers_or_config_never_request){
 for(int kind=0;kind<6;++kind){WatchFixture f;f.Arm();f.Pose(0);
  if(kind==0)f.in.time=NAN;if(kind==1)f.in.headPosition.x=INFINITY;if(kind==2)f.in.headForward={};
  if(kind==3)f.in.hand[0].position.y=NAN;if(kind==4)f.in.hand[0].palmNormal.z=INFINITY;if(kind==5)f.in.time=-1;
  f.Run(20);CHECK(f.fired==0);
 }
 for(int kind=0;kind<7;++kind){WatchIntentConfig c;if(kind==0)c.holdSeconds=NAN;if(kind==1)c.holdSeconds=0;if(kind==2)c.rearmSeconds=-1;
  if(kind==3)c.maxDistance=c.minDistance-.1;if(kind==4)c.palmCos=1.1;if(kind==5)c.maxGapSeconds=0;if(kind==6)c.minHeight=c.maxHeight+1;
  WatchFixture f(c);f.Arm();f.Pose(0);f.Run(20);CHECK(f.fired==0);
 }
}
TEST(watch_intent_translation_and_yaw_preserve_decision){
 WatchFixture original,moved;
 auto transform=[&]{moved.in=original.in;auto point=[](Vec3 p){return Vec3{10-p.z,p.y+2,5+p.x};};auto direction=[](Vec3 p){return Vec3{-p.z,p.y,p.x};};
  moved.in.headPosition=point(original.in.headPosition);moved.in.headForward=direction(original.in.headForward);
  for(int h=0;h<2;++h){moved.in.hand[h].position=point(original.in.hand[h].position);moved.in.hand[h].palmNormal=direction(original.in.hand[h].palmNormal);}};
 // Reset both baselines before the transformed sequence; the constructor's neutral sample is not reused.
 original.gate.Reset();moved.gate.Reset();original.in.time=0;
 for(int n=0;n<16;++n){if(n==5)original.Pose(0);original.in.time+=.0625;transform();const auto a=original.gate.Update(original.in),b=moved.gate.Update(moved.in);CHECK(a.request==b.request&&a.hand==b.hand);if(a.request)++original.fired;}
 CHECK(original.fired==1);
}
TEST(watch_intent_reset_and_large_direction_scale_keep_contract){
 WatchFixture f;f.Arm();f.Pose(0);f.in.headForward={0,0,-1e30f};f.in.hand[0].palmNormal={0,1e30f,2e30f};f.Run(9);CHECK(f.fired==1);
 f.gate.Reset();f.Run(20);CHECK(f.fired==1);f.Arm();f.Pose(0);f.Run(9);CHECK(f.fired==2);
}
