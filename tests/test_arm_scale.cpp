#include "harness.hpp"
#include "../core/arm_scale.hpp"
#include <limits>
namespace arm_scale_tests {
using namespace mevr::arm;
Bone B(V3 p){Bone b{};b.t=p;b.ax[0]={1,0,0};b.ax[1]={0,1,0};b.ax[2]={0,0,1};return b;}
ArmIn Fresh(){ArmIn i{};i.shoulder=B({0,0,0});i.elbow=B({24.57f,0,0});i.wrist=B({50.38f,0,0});i.pole={0,1,0};i.target={50,10,0};return i;}
bool Near(V3 a,V3 b){return Len(a-b)<1e-4f;}
bool SameBone(const Bone&a,const Bone&b){return Near(a.t,b.t)&&Near(a.ax[0],b.ax[0])&&Near(a.ax[1],b.ax[1])&&Near(a.ax[2],b.ax[2]);}
bool Same(const ArmOut&a,const ArmOut&b){if(a.ok!=b.ok||a.clamped!=b.clamped||a.reach!=b.reach||!Near(a.wristOld,b.wristOld))return false;for(int k=0;k<9;++k)if(a.handDelta.m[k]!=b.handDelta.m[k])return false;return SameBone(a.shoulder,b.shoulder)&&SameBone(a.elbow,b.elbow)&&SameBone(a.wrist,b.wrist);}
void Lengths(const ArmOut&o){CHECK_NEAR(Len(o.elbow.t-o.shoulder.t),30.7125,1e-3);CHECK_NEAR(Len(o.wrist.t-o.elbow.t),32.2625,1e-3);}
TEST(arm_scale_off_is_exact_legacy_including_pin_slack){for(float slack:{1.f,1.02f}){auto i=Fresh();i.slack=slack;i.pinMax=15;i.target={80,15,0};CHECK(Same(Solve(i),SolveScaledArm(i)));}}
TEST(arm_scale_lengths_and_reachable_target){auto i=Fresh();auto o=SolveScaledArm(i,1.25f);CHECK(o.ok&&!o.clamped);Lengths(o);CHECK(Near(o.wrist.t,i.target));}
TEST(arm_scale_unreachable_clamps_without_stretch){auto i=Fresh();i.target={100,0,0};auto o=SolveScaledArm(i,1.25f);CHECK(o.ok&&o.clamped);Lengths(o);CHECK(Len(o.wrist.t-o.shoulder.t)<62.975f);}
TEST(arm_scale_mirrored_controller_axes_keep_handedness){auto i=Fresh();i.handFromController=true;i.wrist.ax[0]={-1,0,0};i.fingers={0,0,1};i.palm={1,0,0};i.fingersAxisSign={-1,0,0};i.palmAxisSign={0,-1,0};auto o=SolveScaledArm(i,1.25f);CHECK(o.ok);Lengths(o);CHECK(Near(o.wrist.ax[0]*-1,i.fingers));CHECK(Near(o.wrist.ax[1]*-1,i.palm));CHECK(Dot(Cross(o.wrist.ax[0],o.wrist.ax[1]),o.wrist.ax[2])<0);}
TEST(arm_scale_preserves_original_pivot_and_finger_size){auto i=Fresh();auto o=SolveScaledArm(i,1.25f);CHECK(Near(o.wristOld,i.wrist.t));Bone finger=B(i.wrist.t+V3{5,2,1});auto moved=ApplyRigid(finger,o);CHECK_NEAR(Len(moved.t-o.wrist.t),std::sqrt(30.f),1e-3);Bone atWrist=B(i.wrist.t);CHECK(Near(ApplyRigid(atWrist,o).t,o.wrist.t));}
TEST(arm_scale_service_bones_stay_outside_original_hand_classification){auto i=Fresh();auto o=SolveScaledArm(i,1.25f);CHECK(Near(o.wristOld,i.wrist.t));for(float dist:{53.f,59.f,70.f}){auto service=B(i.wrist.t+V3{0,dist,0});CHECK(!CarriesWithHand(service.t,o.wristOld));}CHECK(CarriesWithHand(i.wrist.t+V3{10,0,0},o.wristOld));}
TEST(arm_scale_translation_covariance_and_no_accumulation_on_fresh){auto i=Fresh();auto a=SolveScaledArm(i,1.25f);CHECK(Same(a,SolveScaledArm(i,1.25f)));V3 shift{0,94,20};i.shoulder.t=i.shoulder.t+shift;i.elbow.t=i.elbow.t+shift;i.wrist.t=i.wrist.t+shift;i.target=i.target+shift;auto b=SolveScaledArm(i,1.25f);CHECK(b.ok);CHECK(Near(b.shoulder.t,a.shoulder.t+shift));CHECK(Near(b.elbow.t,a.elbow.t+shift));CHECK(Near(b.wrist.t,a.wrist.t+shift));CHECK(Near(b.wristOld,a.wristOld+shift));Lengths(b);}
TEST(arm_scale_rejects_invalid_scale_and_accepts_upper_boundary){auto i=Fresh();for(float s:{0.f,.99f,1.4001f,NAN,INFINITY,-INFINITY}){auto o=SolveScaledArm(i,s);CHECK(!o.ok);CHECK(SameBone(o.shoulder,i.shoulder)&&SameBone(o.elbow,i.elbow)&&SameBone(o.wrist,i.wrist));}CHECK(SolveScaledArm(i,1.4f).ok);}
TEST(arm_scale_rejects_slack_stretch_conflict){auto i=Fresh();i.slack=1.02f;i.target={66,0,0};CHECK(!SolveScaledArm(i,1.3f).ok);}
TEST(arm_scale_rejects_bad_geometry_and_nonfinite_controls){for(int kind=0;kind<8;++kind){auto i=Fresh();if(kind==0)i.elbow=i.shoulder;if(kind==1)i.target.x=INFINITY;if(kind==2)i.shoulder.ax[0].x=NAN;if(kind==3)i.pole.y=NAN;if(kind==4)i.pinMax=INFINITY;if(kind==5)i.pinMax=-1;if(kind==6)i.wrist.t.x=(std::numeric_limits<float>::max)();if(kind==7){i.handFromController=true;i.fingers.x=NAN;}auto o=SolveScaledArm(i,1.25f);CHECK(!o.ok);}}
TEST(arm_scale_review_finite_target_distance_overflow_fails_closed){for(float pin:{0.f,15.f}){auto i=Fresh();i.target={1e30f,0,0};i.pinMax=pin;auto o=SolveScaledArm(i,1.25f);CHECK(!o.ok);CHECK(SameBone(o.shoulder,i.shoulder)&&SameBone(o.elbow,i.elbow)&&SameBone(o.wrist,i.wrist));}}
TEST(arm_scale_review_large_translation_must_not_change_requested_lengths){auto i=Fresh();i.shoulder.t={1e8f,1e8f,0};i.elbow.t={1e8f+24.f,1e8f,0};i.wrist.t={1e8f+48.f,1e8f,0};i.target={1e8f+64.f,1e8f,0};auto o=SolveScaledArm(i,1.25f);CHECK(!o.ok);CHECK(SameBone(o.shoulder,i.shoulder)&&SameBone(o.elbow,i.elbow)&&SameBone(o.wrist,i.wrist));}
TEST(arm_scale_review_controller_overflow_cannot_squash_fingers){auto i=Fresh();i.handFromController=true;i.fingers={1e30f,0,0};i.palm={0,1,0};i.fingersAxisSign={1,0,0};i.palmAxisSign={0,1,0};auto o=SolveScaledArm(i,1.25f);CHECK(!o.ok);CHECK(SameBone(o.wrist,i.wrist));}
}
