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
}
// 30.10: указательный на спуске — ИК кончика, а не скаляр сгиба.
TEST(finger_ik_solver_reaches_reachable_point_on_planar_finger) {
    auto fk=[](float a,float b){const float t0=a*1.2f,t1=t0+b*1.4f,t2=t1+b*1.2f;return V3{4*std::cos(t0)+3*std::cos(t1)+2*std::cos(t2),4*std::sin(t0)+3*std::sin(t1)+2*std::sin(t2),0};};
    const V3 want=fk(0.4f,0.55f);float a=0,b=0;
    const float miss=mevr::fingerik::Solve(fk,want,&a,&b,true);
    CHECK(miss<0.06f);
}
TEST(finger_ik_untouched_is_straight_open_finger) {
    for(int h=0;h<2;++h){auto p=Hand(h);IndexIk st;IndexIkCfg c;c.off[0]=c.off[1]=c.off[2]=0;c.tiltDeg=0;c.travel=1.2f;
        CHECK(SetIndexIk(p.data(),h,false,0.f,c,st,1.0/72));
        auto q=Hand(h);const float u5[5]={0,0,0,0,0},js[4]={-1.f,0.f,0.f,0.f};SetFingersChains(q.data(),h,u5,1.f,8,js);
        const int o=h?29:0;for(int id=33+o;id<=36+o;++id)CHECK(Len(p[id].t-q[id].t)<1e-3f);
    }
}
TEST(finger_ik_trigger_pull_moves_tip_backwards_along_weapon_axis) {
    for(int h=0;h<2;++h){
        const int o=h?29:0;IndexIkCfg c;c.off[0]=c.off[1]=c.off[2]=0;c.tiltDeg=0;c.travel=1.2f;c.rate=1000.f;
        auto base=Hand(h);
        const V3 knuckle=base[34+o].t;const PadModel pm=MakePadModel(base.data(),h);CHECK(pm.ok);
        auto fk=[&](float a,float b){return IndexPadFk(base.data(),h,a,b,pm);};
        const auto fr=mevr::fingerik::MakeFrame(fk(0,0),fk(1,1),knuckle);CHECK(fr.ok);
        V3 tip[2];
        for(int k=0;k<2;++k){auto p=Hand(h);IndexIk st;float dbg[12]={};
            for(int i=0;i<30;++i)SetIndexIk(p.data(),h,true,k?1.f:0.f,c,st,1.0/72,dbg);
            {const PadModel pk=MakePadModel(p.data(),h);tip[k]=IndexPadFk(p.data(),h,st.a,st.b,pk);}CHECK(dbg[2]<0.6f);}   // на игрушечной кисти плоскость сгиба не обязана содержать цель точно
        const V3 d=tip[1]-tip[0];
        CHECK(Dot(d,fr.fwd)<-0.8f*c.travel&&Dot(d,fr.fwd)>-1.3f*c.travel);   // ход назад вдоль оружия
        CHECK(Len(d)<1.6f*c.travel);                                           // и почти только вдоль
    }
}
TEST(finger_ik_keeps_bone_lengths) {
    auto p=Hand(1);const auto old=p;IndexIk st;IndexIkCfg c;c.off[0]=c.off[1]=c.off[2]=0;c.tiltDeg=0;c.travel=1.2f;
    for(int i=0;i<10;++i)SetIndexIk(p.data(),1,true,0.6f,c,st,1.0/72);
    for(int id=34+29;id<=36+29;++id)CHECK_NEAR(Len(p[id].t-p[id-1].t),Len(old[id].t-old[id-1].t),1e-3);
}
TEST(finger_ik_pad_point_lies_on_distal_phalanx_middle) {
    // подушечка — на оси дистальной кости, на 0.4 длины средней фаланги от сустава DIP, в сторону конца пальца
    for(int h=0;h<2;++h){auto p=Hand(h);const int o=h?29:0;const PadModel pm=MakePadModel(p.data(),h);CHECK(pm.ok);
        Bone t[74];IndexFkBones(p.data(),h,0.f,0.f,t);
        const V3 pad=IndexPadFk(p.data(),h,0.f,0.f,pm);const V3 along=Norm(t[36+o].t-t[35+o].t);
        CHECK_NEAR(Len(pad-t[36+o].t),pm.half,1e-3);CHECK_NEAR(Dot(Norm(pad-t[36+o].t),along),1.f,1e-3);
        CHECK_NEAR(pm.half,0.4f*Len(t[36+o].t-t[35+o].t),1e-3);}
}
TEST(finger_ik_trigger_pressed_counts_as_touch_even_if_sensor_blind) {
    CHECK(IndexOnTrigger(true,0.f));          // сенсор видит палец, триггер не тронут
    CHECK(IndexOnTrigger(false,0.2f));        // сенсор слеп, курок нажат — палец на курке
    CHECK(IndexOnTrigger(false,1.f));
    CHECK(!IndexOnTrigger(false,0.f));        // ни касания, ни нажатия — палец на скобе
}
TEST(finger_native_deviation_is_zero_for_baked_open_hand_and_large_for_fist) {
    for(int h=0;h<2;++h){auto p=Hand(h);SetFingers(p.data(),h,0.f,1.f);int w=-1;CHECK(FingerNativeDeviation(p.data(),h,&w)<0.5f);
        SetFingers(p.data(),h,1.f,1.f);CHECK(FingerNativeDeviation(p.data(),h,&w)>30.f&&w>=0);}
}
