#include "harness.hpp"
#include "../core/me_arm_pose.hpp"
#include <array>
using namespace mevr::arm;
namespace {
Bone B(V3 p){Bone b{};b.t=p;b.ax[0]={1,0,0};b.ax[1]={0,1,0};b.ax[2]={0,0,1};return b;}
std::array<Bone,74> Hand(int h) {
    std::array<Bone,74> p;for(auto& b:p)b=B({0,0,0});
    p[MeWrist(h)]=B({0,0,0});
    const int o=h?29:0;float x=2;
    for(int id=21;id<=39;++id){p[id+o]=B({x,(id%4)*.1f,0});x+=1.5f;}
    return p;
}
fingerdetail::Mat3 Local(const std::array<Bone,74>& p,int h,int k){
    using namespace fingerdetail;const int o=h?29:0,id=21+k+o,cf=k<16?(k/4)*4:16,par=(k==cf)?MeWrist(h):id-1;
    Mat3 c{},q{};Basis(p[id],&c);Basis(p[par],&q);return Mul(c,Tr(q));
}
}
TEST(finger_zero_weight_changes_nothing) {
    for(int h=0;h<2;++h){auto p=Hand(h);const auto old=p;SetFingers(p.data(),h,1,0);CHECK(std::memcmp(p.data(),old.data(),sizeof(p))==0);}
}
TEST(finger_full_fist_and_open_reproduce_baked_local_rotations_independent_of_native) {
    for(int h=0;h<2;++h)for(int e=0;e<2;++e){
        auto p=Hand(h);
        // arbitrary native pose: rotate bone 22 about z
        const int o=h?29:0;const float c=std::cos(.5f),s=std::sin(.5f);p[22+o].ax[0]={c,s,0};p[22+o].ax[1]={-s,c,0};
        SetFingers(p.data(),h,e?1.f:0.f,1.f);
        const auto& ref=e?mevr::fingers::kBakedFist[h]:mevr::fingers::kBakedOpenHand[h];
        for(int k=0;k<mevr::fingers::kJointsPerHand;++k){
            const auto L=Local(p,h,k);
            for(int i=0;i<3;++i)for(int j=0;j<3;++j)CHECK_NEAR(L.m[i][j],ref[k].m[i][j],2e-3);
        }
    }
}
TEST(finger_pose_keeps_bone_distances_and_leaves_wrist_and_palm_alone) {
    for(int h=0;h<2;++h){auto p=Hand(h);const auto old=p;SetFingers(p.data(),h,1,1);const int o=h?29:0;
        for(int id=22;id<=24;++id)CHECK_NEAR(Len(p[id+o].t-p[id-1+o].t),Len(old[id+o].t-old[id-1+o].t),1e-3);
        CHECK(std::memcmp(&p[MeWrist(h)],&old[MeWrist(h)],sizeof(Bone))==0);
        CHECK(std::memcmp(&p[20+o],&old[20+o],sizeof(Bone))==0);
    }
}

TEST(rifle_native_pose_preserved_only_while_attached) {
    using namespace mevr::arm; auto p=Hand(0); const auto native=p;
    SetFingers(p.data(),0,1.f,NativeFingerEditWeight(1.f,1.f)); CHECK(std::memcmp(p.data(),native.data(),sizeof(p))==0);
    SetFingers(p.data(),0,1.f,NativeFingerEditWeight(1.f,0.f)); CHECK(std::memcmp(p.data(),native.data(),sizeof(p))!=0);
    CHECK_NEAR(NativeFingerEditWeight(0.8f,0.5f),0.4f,1e-6);
}
