#include "harness.hpp"
#include "../core/me_arm_pose.hpp"
#include <array>
using namespace mevr::arm;
namespace {
Bone B(V3 p){Bone b{};b.t=p;b.ax[0]={1,0,0};b.ax[1]={0,1,0};b.ax[2]={0,0,1};return b;}
std::array<Bone,74> Pose(int h) {
    std::array<Bone,74> p;for(auto& b:p)b=B({100,100,100});
    p[MeShoulder(h)]=B({0,0,0});p[MeForearm(h)]=B({24.57f,0,0});p[MeWrist(h)]=B({50.38f,0,0});
    // Actual74 forearm-roll parent is ForeArm, at the midpoint (~12.9026 cm from wrist).
    p[h?71:41]=B({37.4774f,0,0});p[MeWrist(h)+1]=B({52,1,0});p[h?69:40]=B({50.38f,0,0});return p;
}
ArmOut Bent(const std::array<Bone,74>& p,int h) {
    ArmIn in;in.shoulder=p[MeShoulder(h)];in.elbow=p[MeForearm(h)];in.wrist=p[MeWrist(h)];
    in.target={25,0,25};in.pole={0,1,0};in.handFromController=true;in.fingers={1,0,0};in.palm={0,0,1};return Solve(in);
}
V3 ParentPoint(V3 local,const Bone& b){return b.t+b.ax[0]*local.x+b.ax[1]*local.y+b.ax[2]*local.z;}
}
TEST(me_arm_forearm_roll_follows_forearm_in_both_hands) {
    for(int h=0;h<2;++h){auto p=Pose(h);const auto old=p;const auto out=Bent(p,h);CHECK(out.ok);
        CHECK(ApplyMeArmPose(p.data(),p.size(),h,out,1));
        const auto expected=ParentPoint({12.9074f,0,0},out.elbow);
        CHECK_NEAR(Len(p[h?71:41].t-expected),0,.001);
        CHECK_NEAR(Dot(p[h?71:41].ax[0],out.elbow.ax[0]),1,1e-5);
    }
}
TEST(me_arm_hand_size_does_not_scale_forearm_roll_or_nonowned_bones) {
    for(int h=0;h<2;++h){auto a=Pose(h),b=a;const auto out=Bent(a,h);
        CHECK(ApplyMeArmPose(a.data(),a.size(),h,out,1));CHECK(ApplyMeArmPose(b.data(),b.size(),h,out,1.5f));
        CHECK(std::memcmp(&a[h?71:41],&b[h?71:41],sizeof(Bone))==0);
        CHECK_NEAR(Len(b[MeWrist(h)].ax[0]),1.5,1e-5);
    }
}
TEST(me_arm_service_bones_close_to_hand_remain_byte_identical) {
    for(int h=0;h<2;++h){auto p=Pose(h);for(int id:{42,43,70,72,73})p[id]=B({50,0,0});
        const auto before=p;const auto out=Bent(p,h);CHECK(ApplyMeArmPose(p.data(),p.size(),h,out,1.4f));
        for(int id=0;id<74;++id)if(!MeArmOwned(h,id))CHECK(std::memcmp(&before[id],&p[id],sizeof(Bone))==0);
    }
}
TEST(me_arm_unknown_rig_is_rejected_before_writing) {
    auto p=Pose(0);const auto old=p;const auto out=Bent(p,0);
    CHECK(!ApplyMeArmPose(p.data(),73,0,out,1));CHECK(std::memcmp(p.data(),old.data(),sizeof(p))==0);
    CHECK(!ApplyMeArmPose(p.data(),74,2,out,1));
}
TEST(me_arm_rig_identity_rejects_service_parent_or_name_mismatch) {
    CHECK(MatchMeRigBone(74,41,"LeftForeArmRoll",18));
    CHECK(!MatchMeRigBone(74,41,"LeftForeArmRoll",19));
    CHECK(!MatchMeRigBone(74,70,"RightWristRoll",48));
    CHECK(!MatchMeRigBone(73,19,"LeftHand",18));
}
TEST(me_arm_history_prevents_scale_accumulation_and_survives_inactive_hand) {
    auto p=Pose(0);const auto original=p;ArmPoseHistory history;const bool yes[2]={true,false},none[2]={false,false};
    for(int tick=0;tick<5;++tick) {
        history.Prepare(p.data(),7);const auto out=Bent(p,0);CHECK(ApplyMeArmPose(p.data(),74,0,out,1.5f));history.Commit(p.data(),yes);
        CHECK_NEAR(Len(p[19].ax[0]),1.5,1e-5);
        if(tick==2){history.Prepare(p.data(),7);history.Commit(p.data(),none);}
    }
    p=original;history.Prepare(p.data(),8);CHECK_NEAR(Len(p[19].ax[0]),1,1e-5);
}
TEST(me_arm_lease_cancels_and_rejects_stale_or_different_owner) {
    ArmPoseLease lease;lease.Begin(10,20,1000);const auto epoch=lease.epoch();
    CHECK(lease.Allows(10,20,1000));CHECK(!lease.Allows(11,20,1000));CHECK(!lease.Allows(10,21,1000));
    CHECK(!lease.Allows(10,20,999));CHECK(!lease.Allows(10,20,1251));lease.Cancel();CHECK(!lease.Allows(10,20,1000));
    lease.Begin(10,20,1300);CHECK(lease.epoch()!=epoch);CHECK(lease.Allows(10,20,1300));
}
TEST(me_arm_controller_helpers_ignore_unrelated_native_roll_animation) {
    for(int h=0;h<2;++h){auto a=Pose(h),b=a;const auto out=Bent(a,h);
        for(int id:{h?71:41,h?69:40}){const auto r=Arc({0,1,0},{0,0,1});b[id]=RotateAxes(b[id],r);}
        CHECK(ApplyMeArmPose(a.data(),74,h,out,1));CHECK(ApplyMeArmPose(b.data(),74,h,out,1));
        for(int id:{h?71:41,h?69:40})for(int axis=0;axis<3;++axis)CHECK_NEAR(Len(a[id].ax[axis]-b[id].ax[axis]),0,1e-5);
    }
}
TEST(me_arm_layout_reader_requires_all_names_and_parents_without_fixed_stride) {
    for(uint32_t stride:{48u,92u}) {
        const uint32_t base=0x10000,offset=stride-4;std::vector<uint32_t> words(74*stride/4,0xdeadbeef);
        for(uint32_t id=0;id<74;++id){words[id*stride/4]=id;words[id*stride/4+1]=0;words[(id*stride+offset)/4]=(uint32_t)kMeRig74[id].parent;}
        unsigned reads=0;auto reader=[&](uint32_t address,uint32_t* value){++reads;if(address<base||(address-base)%4||(address-base)/4>=words.size())return false;*value=words[(address-base)/4];return true;};
        auto name=[](uint32_t index){return index<74?kMeRig74[index].name:"";};
        const auto found=DiscoverMeRig74(base,74,reader,name);CHECK(found.valid);CHECK(found.stride==stride&&found.parentOffset==offset);CHECK(reads<=20000);
        words[(41*stride+offset)/4]=19;CHECK(!DiscoverMeRig74(base,74,reader,name).valid);
    }
}
