#define NOMINMAX
#pragma comment(lib,"user32.lib")
#include "harness.hpp"
#include "../game/drive_service.hpp"
#include "../game/stereo.hpp"
#include "../core/vr_menu.hpp"
#include <filesystem>
#include <fstream>
// Fixed world geometry must not swivel with its component representation.
void MevrGameLog(const char*,...) {}
namespace mevr_game {
struct DriveServiceArmTestAccess {
    static void Prepare(DriveService& service,uint32_t pawn,uint32_t mesh,uint64_t now) {
        service.driving_=false;service.sPoseLease_.Begin(pawn,mesh,now);
        service.sMesh1p_=mesh;service.sArm_[0].on=service.sArm_[1].on=true;
    }
    static void ReleaseInactive(DriveService& service,EngineLink& eng,uint32_t pawn) {
        const float loc[3]{};service.Release(eng,pawn,1,loc,"test inactive release");
    }
    static void TickNativeMove(DriveService& service, EngineLink& eng, uint32_t pawn) {
        service.enabled = true;
        service.ready_ = true;
        service.driving_ = true;
        service.lastPawn_ = pawn;
        service.lastMove_ = 1;
        service.lastGrounded_ = true;
        eng.o_loc_ = 0;
        eng.o_vel_ = 12;
        eng.o_phys_ = 24;
        eng.o_move_ = 25;
        mevr::RigMail rig;
        rig.active = true;
        service.rigMail.Write(rig);
        service.Tick(eng, pawn);
    }
    static bool Allowed(uint32_t pawn,uint32_t mesh,uint64_t now){return DriveService::sPoseLease_.Allows(pawn,mesh,now);}
    static bool Pending(){return DriveService::sMesh1p_||DriveService::sArm_[0].on||DriveService::sArm_[1].on;}
    static void SyntheticPose(uint32_t mesh,uint64_t now) {
        using namespace mevr::arm;
        auto& lease=DriveService::sPoseLease_;lease.Begin(123,mesh,now);
        DriveService::sMesh1p_=mesh;DriveService::sOffSB_=0;DriveService::sOffL2W_=32;
        DriveService::sArmOn_=true;DriveService::sArmPin_=false;DriveService::sArmRot_=true;
        DriveService::sHandCalibration_=mevr::ParseHandCalibration("handL.scale_pct=150\nhandL.offN_cm=1\n");
        const uint32_t data=mesh+128;std::memcpy((void*)(uintptr_t)mesh,&data,4);const uint32_t count=74;std::memcpy((void*)(uintptr_t)(mesh+4),&count,4);
        float matrix[16]={1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};std::memcpy((void*)(uintptr_t)(mesh+32),matrix,64);
        for(int id=0;id<74;++id){Bone b{};b.ax[0]={1,0,0};b.ax[1]={0,1,0};b.ax[2]={0,0,1};b.t={100,100,100};
            if(id==17)b.t={0,0,0};if(id==18)b.t={24.57f,0,0};if(id==19)b.t={50.38f,0,0};if(id==41)b.t={37.4774f,0,0};
            DriveService::WriteBone(data,id,b);
        }
        mevr::ArmRenderMail render;render.active=true;render.pawn=123;render.epoch=lease.epoch();render.stamp_ms=now;render.source_frame=100;
        render.rig.valid=true;render.in.head.p={0,1.7f,0};render.in.hand[0].p={.1f,.2f,-.2f};render.in.hand[0].q={0,0,0,1};render.in.handOk[1]=false;
        DriveService::armRenderMail.Write(render);
    }
    static void Pose(uint32_t mesh){DriveService::OnPose(mesh);}
    static void Late(uint32_t mesh){DriveService::AfterNativeTransform(mesh);}
    static void ExpireLate(){DriveService::sLatePose_.witness.render.stamp_ms-=251;}
    static mevr::arm::V3 Pole(int h){return DriveService::sControllerHistory_[h].pole;}
    static DWORD WINAPI LateThread(void* p){Late(uint32_t(uintptr_t(p)));return 0;}
    static void Matrix(uint32_t mesh,float angle,float scale,mevr::arm::V3 t){
        const float c=std::cos(angle)*scale,s=std::sin(angle)*scale;
        float m[16]={c,s,0,0,-s,c,0,0,0,0,scale,0,t.x,t.y,t.z,1};std::memcpy((void*)(uintptr_t)(mesh+32),m,64);
    }
    static mevr::arm::Bone World(uint32_t mesh,int id){using namespace mevr::arm;auto b=Read(mesh,id);float m[16];std::memcpy(m,(void*)(uintptr_t)(mesh+32),64);
        const V3 x{m[0],m[1],m[2]},y{m[4],m[5],m[6]},z{m[8],m[9],m[10]},t{m[12],m[13],m[14]};
        auto v=[&](V3 p){return x*p.x+y*p.y+z*p.z;};b.t=t+v(b.t);for(auto& a:b.ax)a=v(a);return b;}
    static mevr::arm::Bone Read(uint32_t mesh,int id){return DriveService::ReadBone(mesh+128,id);}
    static void Cancel(){DriveService::CancelArmPose();}
    static void Rotation(bool on){DriveService::sArmRot_=on;}
    static void FreshController(){for(auto& h:DriveService::sControllerHistory_)h.Reset();}
    static void Pin(bool enabled){DriveService::sArmPin_=enabled;DriveService::sArmPinCm_=15;}
    static void EquivalentWorldSource(uint32_t mesh,float angle,float scale,const mevr::arm::Bone source[74]){
        using namespace mevr::arm;Matrix(mesh,angle,scale,{});const float c=std::cos(angle),s=std::sin(angle);
        auto inv=[&](V3 v){return V3{c*v.x+s*v.y,-s*v.x+c*v.y,v.z};};
        for(int id=0;id<74;++id){auto b=source[id];b.t=inv(b.t)*(1/scale);for(auto& ax:b.ax)ax=inv(ax);DriveService::WriteBone(mesh+128,id,b);}
        mevr::ArmRenderMail m;DriveService::armRenderMail.Read(&m);m.stamp_ms=GetTickCount64();++m.source_frame;DriveService::armRenderMail.Write(m);
    }
    static void Calibration(const std::string& text){DriveService::LoadArmCalibration(text);}
    static float PinValue(){return DriveService::sArmPinCm_;}
    // C2 спеки ME_HAND_POSE_FRESHNESS: свежая ViewsPayload в OnPose поверх латча прошлого Present.
    static inline mevr::SeqBlock<mevr::ViewsPayload> sViewsBlock_;
    static void FreshViews(const mevr::ViewsPayload& v, uint64_t now) {
        for (auto& e : DriveService::sHandExtrap_) e.Reset();
        mevr::Init(&sViewsBlock_);
        mevr::Write(&sViewsBlock_, v, now);
        DriveService::sViews_ = &sViewsBlock_;
    }
    static void FeedViews(const mevr::ViewsPayload& v, uint64_t now) {   // следующий сэмпл без сброса историй
        mevr::Write(&sViewsBlock_, v, now);
    }
    static void ClearViews() { DriveService::sViews_ = nullptr; for (auto& e : DriveService::sHandExtrap_) e.Reset(); }
    static void Extrap(bool on) { DriveService::sHandExtrapOn_ = on; }
    static void PrepareLive(DriveService& s){s.core_=std::make_unique<mevr::DriveCore>(nullptr);}
    static void PollLive(DriveService& s){Sleep(110);s.PollLiveParams();}
    static bool Hanging(DriveService& s){return s.hangBody_;}
    static void Both(uint32_t mesh){const uint32_t data=mesh+128;using namespace mevr::arm;
        for(int id:{46,47,48,71}){Bone b=DriveService::ReadBone(data,id);b.ax[0]={1,0,0};b.ax[1]={0,-1,0};b.ax[2]={0,0,-1};
            b.t={id==46?0:id==47?-24.57f:id==48?-50.38f:-37.4774f,0,0};DriveService::WriteBone(data,id,b);}
        mevr::ArmRenderMail m;DriveService::armRenderMail.Read(&m);m.in.handOk[1]=true;m.in.hand[1]=m.in.hand[0];m.in.hand[1].p.x=-m.in.hand[0].p.x;DriveService::armRenderMail.Write(m);
    }
    static void CorruptElbow(uint32_t mesh){auto b=Read(mesh,18);b.ax[1]=b.ax[0];DriveService::WriteBone(mesh+128,18,b);}
    static void Resume(uint32_t mesh,uint64_t now){DriveService::sMesh1p_=mesh;DriveService::sPoseLease_.Begin(123,mesh,now);
        mevr::ArmRenderMail m;DriveService::armRenderMail.Read(&m);m.stamp_ms=now;m.epoch=DriveService::sPoseLease_.epoch();DriveService::armRenderMail.Write(m);}
    static uint32_t ReferencePawn(uint32_t mesh){const uint32_t pawn=mesh+6000;std::memcpy((void*)(uintptr_t)pawn,&mesh,4);
        DriveService::sPawnMeshOffset_=0;DriveService::sPoseLease_.Begin(pawn,mesh,GetTickCount64());return pawn;}
};
}
TEST(drive_handoff_to_native_cutscene_preserves_pawn_motion) {
    wchar_t previousLocal[2048];
    const DWORD previousSize = GetEnvironmentVariableW(L"LOCALAPPDATA", previousLocal, 2048);
    CHECK(previousSize < 2048);
    if (previousSize >= 2048) return;
    const auto local = std::filesystem::temp_directory_path() /
        ("mevr-elevator-test-" + std::to_string(GetCurrentProcessId()) + "-" + std::to_string(GetTickCount64()));
    auto* data = static_cast<unsigned char*>(VirtualAlloc(reinterpret_cast<void*>(0x61000000),
        4096, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
    CHECK(data);
    if (!data) return;

    const float location[3] = {5924, 5687, 12379};
    const float velocity[3] = {-365, 43, 0};
    std::memcpy(data, location, sizeof location);
    std::memcpy(data + 12, velocity, sizeof velocity);
    data[24] = 4;  // PHYS_Flying
    data[25] = 93; // MOVE_Cutscene

    mevr_game::DriveService service;
    mevr_game::EngineLink engine;
    const auto pawn = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(data));
    const bool isolated = SetEnvironmentVariableW(L"LOCALAPPDATA", local.c_str()) != 0;
    CHECK(isolated);
    if (isolated) {
        mevr_game::DriveServiceArmTestAccess::TickNativeMove(service, engine, pawn);
        service.Tick(engine, pawn);
        CHECK(SetEnvironmentVariableW(L"LOCALAPPDATA", previousSize ? previousLocal : nullptr));
    }

    CHECK(std::memcmp(data, location, sizeof location) == 0);
    CHECK(std::memcmp(data + 12, velocity, sizeof velocity) == 0);
    CHECK(data[24] == 4);
    mevr::RigMail rig;
    CHECK(service.rigMail.Read(&rig) && !rig.active);
    CHECK(service.releases == 1);
    VirtualFree(data, 0, MEM_RELEASE);
}
TEST(arm_actual_postpose_is_idempotent_and_stale_input_does_not_write) {
    void* memory=nullptr;
    for(uintptr_t address=0x20000000;!memory&&address<0x30000000;address+=0x1000000)
        memory=VirtualAlloc((void*)address,8192,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE);
    CHECK(memory!=nullptr);if(!memory)return;
    const uint32_t mesh=(uint32_t)(uintptr_t)memory;using A=mevr_game::DriveServiceArmTestAccess;
    A::SyntheticPose(mesh,GetTickCount64());A::Pose(mesh);
    const auto first=A::Read(mesh,19);CHECK_NEAR(first.t.x,20,.001);CHECK_NEAR(first.t.y,11,.001);CHECK_NEAR(first.t.z,20,.001);
    CHECK_NEAR(mevr::arm::Len(first.ax[0]),1.5,1e-5);
    A::Pose(mesh);const auto second=A::Read(mesh,19);CHECK(std::memcmp(&first,&second,sizeof(first))==0);
    A::Rotation(false);A::Cancel();A::Resume(mesh,GetTickCount64());A::Pose(mesh);const auto reacquired=A::Read(mesh,19);
    CHECK_NEAR(mevr::arm::Len(reacquired.ax[0]),1.5,1e-5);A::Rotation(true);
    mevr::ArmRenderMail expired;CHECK(mevr_game::DriveService::armRenderMail.Read(&expired));expired.stamp_ms-=251;
    mevr_game::DriveService::armRenderMail.Write(expired);A::Pose(mesh);const auto stale=A::Read(mesh,19);CHECK_NEAR(stale.t.x,50.38,.001);CHECK_NEAR(mevr::arm::Len(stale.ax[0]),1,1e-5);
    A::Resume(mesh,GetTickCount64());A::Pose(mesh);CHECK_NEAR(mevr::arm::Len(A::Read(mesh,19).ax[0]),1.5,1e-5);
    const uint32_t pawn=A::ReferencePawn(mesh);mevr_game::DriveService service;mevr_game::EngineLink eng;A::ReleaseInactive(service,eng,pawn);
    const auto canceled=A::Read(mesh,19);CHECK_NEAR(canceled.t.x,50.38,.001);CHECK_NEAR(mevr::arm::Len(canceled.ax[0]),1,1e-5);
    VirtualFree(memory,0,MEM_RELEASE);
}
TEST(arm_actual_stereo_latch_keeps_same_rig_and_raw_sample_as_eyes) {
    mevr_game::Stereo stereo;mevr::Mailbox<mevr::DriveInMail> input;mevr::Mailbox<mevr::RigMail> rigs;mevr::Mailbox<mevr::ArmRenderMail> hands;
    stereo.inMail=&input;stereo.rigMail=&rigs;stereo.armRenderMail=&hands;
    mevr::RigMail r;r.active=true;r.rig.valid=true;r.rig.ox=3;r.rig.oy=2;r.rig.yaw=.4;r.tick=70;r.source_frame=90;r.arm_epoch=5;r.pawn=123;r.stamp_ms=GetTickCount64();rigs.Write(r);
    mevr::ViewsPayload v;v.host_time_ms=GetTickCount64();v.frame_id=101;v.session_state=5;v.head.p={0,1.7f,0};v.head.q={0,0,0,1};v.hand[0].p={.2f,1,-.3f};v.hand[0].q={0,0,0,1};v.aim_valid=3;v.aim_dir[0]={0,0,-1};
    mevr::SetViewsTracking(v,true,true,true);stereo.LatchPoses(v);
    mevr::ArmRenderMail latched;CHECK(hands.Read(&latched));CHECK(latched.active);CHECK(latched.source_frame==101&&latched.rig_source_frame==90&&latched.rig_tick==70);
    CHECK_NEAR(latched.rig.ox,stereo.rig.ox,1e-9);CHECK_NEAR(latched.in.hand[0].p.x,stereo.hand[0].p.x,1e-9);
    r.rig.ox=4;r.tick=71;rigs.Write(r);CHECK(hands.Read(&latched));CHECK_NEAR(latched.rig.ox,3,1e-9);
    stereo.LatchPoses(v);CHECK(hands.Read(&latched));CHECK_NEAR(latched.rig.ox,4,1e-9);CHECK(latched.rig_tick==71);
    v.session_state=4;stereo.LatchPoses(v);CHECK(hands.Read(&latched));CHECK(!latched.active);
}
TEST(arm_actual_adapter_release_cancels_postpose_even_when_not_driving) {
    mevr_game::DriveService service;mevr_game::EngineLink eng;const auto now=GetTickCount64();
    using Access=mevr_game::DriveServiceArmTestAccess;
    Access::Prepare(service,123,456,now);CHECK(Access::Allowed(123,456,now));
    Access::ReleaseInactive(service,eng,123);CHECK(!Access::Allowed(123,456,now));CHECK(!Access::Pending());
}
TEST(arm_actual_length_changes_both_hands_without_accumulation_and_restores_on_failure) {
    void* memory=nullptr;for(uintptr_t address=0x31000000;!memory&&address<0x40000000;address+=0x1000000)
        memory=VirtualAlloc((void*)address,8192,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE);
    CHECK(memory);if(!memory)return;const uint32_t mesh=(uint32_t)(uintptr_t)memory;
    using A=mevr_game::DriveServiceArmTestAccess;using namespace mevr::arm;
    A::SyntheticPose(mesh,GetTickCount64());A::Both(mesh);
    for(float scale:{1.3f,1.3f,1.f,1.4f,1.4f}){
        A::Calibration(std::string("hands.scale_pct=120\narms.length_pct=")+std::to_string(scale*100));A::Pose(mesh);
        for(int h=0;h<2;++h){const auto s=A::Read(mesh,MeShoulder(h)),e=A::Read(mesh,MeForearm(h)),w=A::Read(mesh,MeWrist(h));
            CHECK_NEAR(Len(e.t-s.t),24.57*scale,.002);CHECK_NEAR(Len(w.t-e.t),25.81*scale,.002);
            CHECK_NEAR(Len(e.ax[0]),scale,1e-5);CHECK_NEAR(Len(w.ax[0]),1.2,1e-5);
        }
    }
    A::CorruptElbow(mesh);A::Pose(mesh);
    CHECK_NEAR(A::Read(mesh,19).t.x,50.38,.001);CHECK_NEAR(Len(A::Read(mesh,19).ax[0]),1,1e-5);
    auto witness=mevr::ArmPoseWitness{};CHECK(mevr_game::DriveService::armPoseMail.Read(&witness));CHECK(!witness.solved[0]);CHECK(witness.solved[1]);
    A::Cancel();VirtualFree(memory,0,MEM_RELEASE);
}
TEST(arm_actual_late_transform_preserves_entire_world_overlay_and_native_history) {
    void* memory=nullptr;for(uintptr_t a=0x41000000;!memory&&a<0x50000000;a+=0x1000000)memory=VirtualAlloc((void*)a,8192,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE);
    CHECK(memory);if(!memory)return;uint32_t mesh=uint32_t(uintptr_t(memory));using A=mevr_game::DriveServiceArmTestAccess;using namespace mevr::arm;
    A::SyntheticPose(mesh,GetTickCount64());A::Both(mesh);A::Calibration("hands.scale_pct=120\narms.length_pct=130\n");
    Bone native[74],world[74];for(int i=0;i<74;++i)native[i]=A::Read(mesh,i);A::Pose(mesh);const V3 pole[2]={A::Pole(0),A::Pole(1)};for(int i=0;i<74;++i)world[i]=A::World(mesh,i);
    for(int k=0;k<6;++k){A::Matrix(mesh,k*.15f,1.f+k*.1f,{float(k+4),-3,2});A::Late(mesh);A::Late(mesh);
        for(int i=0;i<74;++i)if(MeArmOwned(0,i)||MeArmOwned(1,i)){auto b=A::World(mesh,i);CHECK_NEAR(Len(b.t-world[i].t),0,.002);for(int j=0;j<3;++j)CHECK_NEAR(Len(b.ax[j]-world[i].ax[j]),0,.0001);}
        for(int h=0;h<2;++h){auto p=A::Pole(h);CHECK_NEAR(Len(Norm(p)-Norm(pole[h])),0,.0001); /* history now owns world orientation */}}
    A::Matrix(mesh,.1f,1,{4,-3,2});A::Late(mesh);A::Pose(mesh);
    for(int h=0;h<2;++h){const auto w=A::World(mesh,MeWrist(h));CHECK_NEAR(Len(w.ax[0]),1.2,.0001);CHECK_NEAR(Len(w.t-world[MeWrist(h)].t),0,.003);}
    A::Matrix(mesh,0,1,{});A::Late(mesh);A::Pose(mesh);
    for(int h=0;h<2;++h){auto w=A::Read(mesh,MeWrist(h));CHECK_NEAR(Len(w.ax[0]),1.2,.0001);CHECK_NEAR(Len(w.t-A::Read(mesh,MeForearm(h)).t),25.81*1.3,.003);}
    A::Cancel();A::Resume(mesh,GetTickCount64());mevr::ArmRenderMail expired;CHECK(mevr_game::DriveService::armRenderMail.Read(&expired));expired.active=false;mevr_game::DriveService::armRenderMail.Write(expired);A::Pose(mesh);
    for(int i=0;i<74;++i)if(MeArmOwned(0,i)||MeArmOwned(1,i)){auto b=A::Read(mesh,i);CHECK_NEAR(Len(b.t-native[i].t),0,.001);}
    A::Cancel();VirtualFree(memory,0,MEM_RELEASE);
}
TEST(arm_actual_late_transform_never_writes_foreign_or_cancelled_pose) {
    void* memory=nullptr;for(uintptr_t a=0x51000000;!memory&&a<0x60000000;a+=0x1000000)memory=VirtualAlloc((void*)a,8192,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE);
    CHECK(memory);if(!memory)return;uint32_t mesh=uint32_t(uintptr_t(memory));using A=mevr_game::DriveServiceArmTestAccess;
    for(int why=0;why<12;++why){A::SyntheticPose(mesh,GetTickCount64());A::Pose(mesh);A::Matrix(mesh,0,1,{4,0,0});
        if(why==0)A::CorruptElbow(mesh);if(why==1)A::Cancel();
        if(why==2){mevr::ArmRenderMail m;mevr_game::DriveService::armRenderMail.Read(&m);m.active=false;mevr_game::DriveService::armRenderMail.Write(m);}
        if(why==3){uint32_t n=73;std::memcpy((void*)(uintptr_t)(mesh+4),&n,4);}
        if(why==4){mevr::ArmRenderMail m;mevr_game::DriveService::armRenderMail.Read(&m);++m.epoch;mevr_game::DriveService::armRenderMail.Write(m);}
        if(why==5){A::Pose(mesh);A::CorruptElbow(mesh);}
        if(why==6)A::ExpireLate();
        if(why==7){uint32_t other=mesh+192;std::memcpy((void*)(uintptr_t)mesh,&other,4);}
        if(why==9){float nan=std::numeric_limits<float>::quiet_NaN();std::memcpy((void*)(uintptr_t)(mesh+32),&nan,4);}
        if(why==10){float shear=2;std::memcpy((void*)(uintptr_t)(mesh+32),&shear,4);}
        if(why==11){mevr::ArmRenderMail m;mevr_game::DriveService::armRenderMail.Read(&m);m.in.handOk[0]=false;mevr_game::DriveService::armRenderMail.Write(m);}
        unsigned char before[74*64];std::memcpy(before,(void*)(uintptr_t)(mesh+128),sizeof before);
        if(why==8){HANDLE thread=CreateThread(nullptr,0,&A::LateThread,(void*)(uintptr_t)mesh,0,nullptr);CHECK(thread);if(thread){CHECK(WaitForSingleObject(thread,1000)==WAIT_OBJECT_0);CloseHandle(thread);}}
        else A::Late(mesh);
        CHECK(std::memcmp(before,(void*)(uintptr_t)(mesh+128),sizeof before)==0);
    }A::Cancel();VirtualFree(memory,0,MEM_RELEASE);
}
TEST(arm_actual_component_yaw_cannot_move_fixed_world_elbow_or_wrist) {
    using namespace mevr::arm;using A=mevr_game::DriveServiceArmTestAccess;
    void* memory=nullptr;for(uintptr_t a=0x41000000;!memory&&a<0x50000000;a+=0x1000000)memory=VirtualAlloc((void*)a,8192,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE);
    CHECK(memory);if(!memory)return;auto mesh=uint32_t(uintptr_t(memory));
    for(bool pin:{false,true})for(bool fresh:{false,true}){
        A::Cancel();A::SyntheticPose(mesh,GetTickCount64());A::Both(mesh);A::Pin(pin);A::Calibration("arms.length_pct=115\n");
        Bone source[74];for(int id=0;id<74;++id)source[id]=A::Read(mesh,id);
        A::Pose(mesh);Bone expected[2][3];for(int h=0;h<2;++h)for(int k=0;k<3;++k)expected[h][k]=A::World(mesh,(h?46:17)+k);
        for(float scale:{.97f,1.f,1.2f})for(float angle:{.26f,-.26f,1.57f,-1.57f,3.14f,0.f}){
            // Preserve component-unit reach pin cap; do not assert physical invariance when changing scale under a saturated pin.
            if(pin&&scale!=1)continue;
            A::EquivalentWorldSource(mesh,angle,scale,source);if(fresh)A::FreshController();A::Pose(mesh);
            for(int h=0;h<2;++h)for(int k=0;k<3;++k){auto actual=A::World(mesh,(h?46:17)+k);const auto ref=expected[h][k];
                CHECK_NEAR(Len(actual.t-ref.t),0,.001);for(int j=0;j<3;++j)CHECK_NEAR(Len(Norm(actual.ax[j])-Norm(ref.ax[j])),0,.0001);
            }
        }
    }
    A::Cancel();VirtualFree(memory,0,MEM_RELEASE);
}
TEST(arm_actual_profile_returns_pin_to_default_when_menu_omits_key){
    using A=mevr_game::DriveServiceArmTestAccess;auto menu=mevr::VrMenu::Default();
    menu.Find("armPin_cm")->value=25;A::Calibration(menu.SerializeParams());CHECK_NEAR(A::PinValue(),25,1e-6);
    menu.Find("armPin_cm")->value=15;const auto defaults=menu.SerializeParams();CHECK(defaults.find("armPin_cm")==std::string::npos);
    A::Calibration(defaults);CHECK_NEAR(A::PinValue(),15,1e-6);A::Calibration("armPin_cm=40\n");A::Calibration("");CHECK_NEAR(A::PinValue(),15,1e-6);
}
TEST(body_hang_live_profile_reenables_default_after_menu_omission_or_file_removal){
    namespace fs=std::filesystem;using A=mevr_game::DriveServiceArmTestAccess;
    struct Environment {
        std::wstring previous;fs::path root;bool had=false,changed=false;
        ~Environment(){if(changed)SetEnvironmentVariableW(L"LOCALAPPDATA",had?previous.c_str():nullptr);std::error_code ec;if(!root.empty())fs::remove_all(root,ec);}
    } env;
    wchar_t old[2048];const DWORD size=GetEnvironmentVariableW(L"LOCALAPPDATA",old,2048);CHECK(size<2048);if(size>=2048)return;env.had=size>0;if(size)env.previous.assign(old,size);
    env.root=fs::temp_directory_path()/("mevr-hang-test-"+std::to_string(GetCurrentProcessId())+"-"+std::to_string(GetTickCount64()));fs::create_directories(env.root/"MeVR");
    env.changed=SetEnvironmentVariableW(L"LOCALAPPDATA",env.root.c_str())!=0;CHECK(env.changed);if(!env.changed)return;
    const auto profile=env.root/"MeVR"/"params_live.txt";mevr_game::DriveService service;A::PrepareLive(service);auto menu=mevr::VrMenu::Default();auto* toggle=menu.Find("hangBody");CHECK(toggle);if(!toggle)return;
    auto save=[&](){std::ofstream file(profile,std::ios::binary|std::ios::trunc);file<<menu.SerializeParams();file.close();A::PollLive(service);};
    toggle->value=0;save();CHECK(!A::Hanging(service));
    toggle->value=1;CHECK(menu.SerializeParams().find("hangBody")==std::string::npos);save();CHECK(A::Hanging(service));
    toggle->value=0;save();CHECK(!A::Hanging(service));fs::remove(profile);A::PollLive(service);CHECK(A::Hanging(service));
}


// Фидбек 26.11 (видео 04:32-05:10): «положение кисти относительно контроллера (пивот) должно быть идентичным,
// даже когда рука меньше; калибровка роста ломает руки». Масштаб тела (L2W меша = рост/1.65) растит кисть вокруг
// кости запястья, а сдвиг запястья от контроллера (hands.off*_cm) оставался в мировых см -> точка кисти,
// приходившаяся на контроллер, уезжала. Инвариант: координата точки контроллера в системе кости кисти
// (с её масштабом) не зависит от масштаба тела; при масштабе 1 калибровка пользователя прежняя.
TEST(arm_hand_pivot_stays_on_controller_when_body_scale_changes) {
    void* memory=nullptr;for(uintptr_t a=0x41000000;!memory&&a<0x50000000;a+=0x1000000)memory=VirtualAlloc((void*)a,8192,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE);
    CHECK(memory);if(!memory)return;const uint32_t mesh=uint32_t(uintptr_t(memory));using A=mevr_game::DriveServiceArmTestAccess;using namespace mevr::arm;
    A::ClearViews();A::Extrap(false);A::Cancel();A::SyntheticPose(mesh,GetTickCount64());A::Pin(false);
    Bone source[74];for(int id=0;id<74;++id)source[id]=A::Read(mesh,id);
    const std::string user="hands.offF_cm=-6.5\nhands.offN_cm=-4.5\nhands.offS_cm=0.5\nhands.pitch_deg=-5\nhands.yaw_deg=10\nhands.roll_deg=-10\nhands.scale_pct=110\narms.length_pct=115\n";
    auto wristAt=[&](float scale,const std::string& profile){A::Calibration(profile);A::EquivalentWorldSource(mesh,0,scale,source);A::FreshController();A::Pose(mesh);return A::World(mesh,19);};
    auto local=[](const Bone& w,V3 p){const V3 d=p-w.t;return V3{Dot(d,w.ax[0])/Dot(w.ax[0],w.ax[0]),Dot(d,w.ax[1])/Dot(w.ax[1],w.ax[1]),Dot(d,w.ax[2])/Dot(w.ax[2],w.ax[2])};};
    // Точка контроллера (grip) в мире: та же поза без сдвигов калибровки.
    const V3 grip=wristAt(1.f,"hands.scale_pct=110\narms.length_pct=115\n").t;
    const Bone base=wristAt(1.f,user);const V3 pivot=local(base,grip);
    CHECK_NEAR(Len(base.t-grip),std::sqrt(6.5*6.5+4.5*4.5+.5*.5),.01);   // масштаб тела 1: калибровка пользователя не меняется
    for(float scale:{.9f,1.045f,1.09f,1.2f}){
        const Bone w=wristAt(scale,user);
        CHECK_NEAR(Len(w.ax[0]),1.1f*scale,1e-4);                          // кисть растёт с телом (не трогаем)
        CHECK_NEAR(Len(local(w,grip)-pivot),0,.02);                         // ...но вокруг пивота на контроллере
        CHECK_NEAR(Len(w.t-grip),std::sqrt(6.5*6.5+4.5*4.5+.5*.5)*scale,.02);
    }
    A::Cancel();A::Extrap(true);VirtualFree(memory,0,MEM_RELEASE);
}

// ===== C2 спеки ME_HAND_POSE_FRESHNESS_2026_11_21: свежая ViewsPayload в OnPose =====

namespace {
uint32_t FreshArmMesh() {
    void* memory=nullptr;
    for(uintptr_t address=0x40000000;!memory&&address<0x50000000;address+=0x1000000)
        memory=VirtualAlloc((void*)address,8192,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE);
    if(!memory)return 0;
    const uint32_t mesh=(uint32_t)(uintptr_t)memory;
    mevr_game::DriveServiceArmTestAccess::SyntheticPose(mesh,GetTickCount64());
    return mesh;
}
mevr::ViewsPayload FreshPayload(uint64_t hostMs,uint64_t frame,float handX) {
    mevr::ViewsPayload v;
    v.frame_id=frame;v.host_time_ms=hostMs;v.session_state=5;
    v.head.p={0,1.7f,0};v.hand[0].p={handX,.2f,-.2f};v.hand[1]=v.hand[0];v.hand[1].p.x=-handX;
    v.aim_valid=3;v.aim_dir[0]={0,0,-1};v.aim_dir[1]={0,0,-1};
    mevr::SetViewsTracking(v,true,true,true);
    return v;
}
}  // namespace

TEST(arm_fresh_views_pose_wins_over_stale_mail) {
    const uint32_t mesh=FreshArmMesh();CHECK(mesh);if(!mesh)return;using A=mevr_game::DriveServiceArmTestAccess;
    A::ClearViews();A::Extrap(false);
    A::Pose(mesh);const auto base=A::Read(mesh,19);   // mail: hand[0].p.x=0.1
    const uint64_t now=GetTickCount64();
    A::FreshViews(FreshPayload(now+5,200,.4f),now+5); // свежее mail: кисть по X +0.3 м
    A::Pose(mesh);
    const auto moved=A::Read(mesh,19);
    CHECK(moved.t.y-base.t.y>25.f);                    // STAGE +X -> UE +Y: кисть ушла за свежей позой
    A::ClearViews();A::Extrap(true);
    VirtualFree((void*)(uintptr_t)mesh,0,MEM_RELEASE);
}

TEST(arm_stale_views_keeps_mail_pose) {
    const uint32_t mesh=FreshArmMesh();CHECK(mesh);if(!mesh)return;using A=mevr_game::DriveServiceArmTestAccess;
    A::ClearViews();A::Extrap(false);
    A::Pose(mesh);const auto base=A::Read(mesh,19);
    const uint64_t now=GetTickCount64();
    mevr::ViewsPayload stale=FreshPayload(now-500,300,.9f);   // публикация старше латча -> mail рулит
    A::FreshViews(stale,now);   // write_time_ms=now: блок не Stale по возрасту блока, но host_time_ms старше mail
    A::Pose(mesh);
    const auto kept=A::Read(mesh,19);
    CHECK(std::fabs(kept.t.x-base.t.x)<1e-3f&&std::fabs(kept.t.y-base.t.y)<1e-3f&&std::fabs(kept.t.z-base.t.z)<1e-3f);
    A::ClearViews();A::Extrap(true);
    VirtualFree((void*)(uintptr_t)mesh,0,MEM_RELEASE);
}

TEST(arm_no_views_block_keeps_mail_pose) {
    const uint32_t mesh=FreshArmMesh();CHECK(mesh);if(!mesh)return;using A=mevr_game::DriveServiceArmTestAccess;
    A::ClearViews();A::Extrap(false);
    A::Pose(mesh);const auto base=A::Read(mesh,19);
    A::Pose(mesh);const auto again=A::Read(mesh,19);
    CHECK(std::memcmp(&base,&again,sizeof(base))==0);
    A::Extrap(true);
    VirtualFree((void*)(uintptr_t)mesh,0,MEM_RELEASE);
}

TEST(arm_hand_extrapolation_extends_wrist_towards_motion) {
    const uint32_t mesh=FreshArmMesh();CHECK(mesh);if(!mesh)return;using A=mevr_game::DriveServiceArmTestAccess;
    A::ClearViews();A::Extrap(false);
    const uint64_t t0=GetTickCount64();
    A::FreshViews(FreshPayload(t0,10,.1f),t0);            // сэмпл 1
    A::Pose(mesh);                                        // feed + apply (скорости ещё нет)
    Sleep(16);                                            // реальный зазор между публикациями хоста
    const uint64_t t1=GetTickCount64();
    A::FeedViews(FreshPayload(t1,11,.1f+.0037f*float(t1-t0)),t1);   // +3.7 м/с за фактический зазор
    A::Pose(mesh);
    const auto plain=A::Read(mesh,19);                    // без доводки: кисть на сэмпле 2
    A::Extrap(true);A::Pose(mesh);                        // тот же frame_id (дубль) + доводка ~ bias 13 мс
    const auto extrap=A::Read(mesh,19);
    const float gain=extrap.t.y-plain.t.y;                // STAGE +X -> UE +Y
    CHECK(gain>2.5f);                                     // 3.7 м/с * >=13 мс >= 4.8 см (запас на тайминги теста)
    CHECK(gain<12.f);                                     // и не дальше капов
    A::ClearViews();A::Extrap(true);
    VirtualFree((void*)(uintptr_t)mesh,0,MEM_RELEASE);
}
