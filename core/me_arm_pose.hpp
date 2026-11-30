#pragma once
#include "arm_solve.hpp"
#include "me_arm_rig.hpp"
#include "me_fingers_data.hpp"
#include "finger_ik.hpp"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
namespace mevr::arm {
inline int MeShoulder(int h){return h?46:17;}
inline int MeForearm(int h){return h?47:18;}
inline int MeWrist(int h){return h?48:19;}
inline bool MeArmOwned(int h,int id) {
    return h==0 ? (id>=17&&id<=41) : (h==1&&((id>=46&&id<=69)||id==71));
}
inline bool ValidFrame(const Bone& b) {
    if(!Finite(b.t))return false;
    for(int a=0;a<3;++a)if(!Finite(b.ax[a])||!(Len(b.ax[a])>1e-5f)||!std::isfinite(Len(b.ax[a])))return false;
    for(int a=0;a<3;++a)for(int c=a+1;c<3;++c)if(std::fabs(Dot(Norm(b.ax[a]),Norm(b.ax[c])))>.001f)return false;
    return true;
}
inline Bone RelativeChild(const Bone& child,const Bone& oldParent,const Bone& newParent) {
    auto move=[&](V3 v) {
        return newParent.ax[0]*(Dot(v,oldParent.ax[0])/Dot(oldParent.ax[0],oldParent.ax[0]))+
            newParent.ax[1]*(Dot(v,oldParent.ax[1])/Dot(oldParent.ax[1],oldParent.ax[1]))+
            newParent.ax[2]*(Dot(v,oldParent.ax[2])/Dot(oldParent.ax[2],oldParent.ax[2]));
    };
    Bone b=child;b.t=newParent.t+move(child.t-oldParent.t);for(int i=0;i<3;++i)b.ax[i]=move(child.ax[i]);return b;
}
// Keep the midpoint continuous across the principal-angle seam. A physical arm may
// wind at most one turn either way; further winding saturates instead of accumulating.
// Fingers: Faith's own baked open hand / fist (core/me_fingers_data.hpp, measured in the game's animations). Each joint is placed by its LOCAL rotation
// relative to the parent bone, so the pose is right under any arm pose. Final local = blend(native, blend(open, fist, u), w).
inline float gMeGripAnalog[2]={0,0};
inline float gMeTriggerAnalog[2]={0,0};
inline bool gMeTriggerTouch[2]={false,false};   // сенсор касания триггера (капацитивный), host: trigger/touch   // аналог триггера контроллеров (стадии пальца на спуске, game/weapon_probe.hpp)
namespace fingerdetail {
using mevr::fingers::Mat3;
inline Mat3 Mul(const Mat3& a,const Mat3& b){Mat3 r{};for(int i=0;i<3;++i)for(int j=0;j<3;++j)r.m[i][j]=a.m[i][0]*b.m[0][j]+a.m[i][1]*b.m[1][j]+a.m[i][2]*b.m[2][j];return r;}
inline Mat3 Tr(const Mat3& a){Mat3 r{};for(int i=0;i<3;++i)for(int j=0;j<3;++j)r.m[i][j]=a.m[j][i];return r;}
inline bool Basis(const Bone& b,Mat3* out){
    for(int r=0;r<3;++r){const float l=Len(b.ax[r]);if(!(l>1e-5f)||!std::isfinite(l))return false;const V3 v=b.ax[r]*(1.f/l);out->m[r][0]=v.x;out->m[r][1]=v.y;out->m[r][2]=v.z;}
    for(int a=0;a<3;++a)for(int c=a+1;c<3;++c){const float d=out->m[a][0]*out->m[c][0]+out->m[a][1]*out->m[c][1]+out->m[a][2]*out->m[c][2];if(!std::isfinite(d)||std::fabs(d)>0.02f)return false;}
    return true;
}
inline Mat3 AxisAngle(V3 a,float rad){
    const float c=std::cos(rad),s=std::sin(rad),C=1.f-c,x=a.x,y=a.y,z=a.z;
    const float M[3][3]={{c+x*x*C,x*y*C-z*s,x*z*C+y*s},{y*x*C+z*s,c+y*y*C,y*z*C-x*s},{z*x*C-y*s,z*y*C+x*s,c+z*z*C}};
    Mat3 R{};for(int i=0;i<3;++i)for(int j=0;j<3;++j)R.m[i][j]=M[j][i];return R;
}
inline bool ToAxisAngle(const Mat3& r,V3* axis,float* rad){
    float c=(r.m[0][0]+r.m[1][1]+r.m[2][2]-1.f)*.5f;if(!std::isfinite(c))return false;c=c>1.f?1.f:c<-1.f?-1.f:c;
    const float ang=std::acos(c);if(ang<1e-5f){*axis=V3{0,0,1};*rad=0;return true;}if(ang>3.f)return false;
    V3 a{r.m[1][2]-r.m[2][1],r.m[2][0]-r.m[0][2],r.m[0][1]-r.m[1][0]};const float l=Len(a);if(!(l>1e-8f))return false;
    *axis=a*(1.f/l);*rad=ang;return true;
}
inline Mat3 Blend(const Mat3& a,const Mat3& b,float u){
    if(u<=0.f)return a;if(u>=1.f)return b;
    V3 ax;float ang;if(!ToAxisAngle(Mul(Tr(a),b),&ax,&ang)||ang<1e-6f)return a;
    return Mul(a,AxisAngle(ax,ang*u));
}
inline V3 RowTimes(V3 v,const Mat3& R){return V3{v.x*R.m[0][0]+v.y*R.m[1][0]+v.z*R.m[2][0],v.x*R.m[0][1]+v.y*R.m[1][1]+v.z*R.m[2][1],v.x*R.m[0][2]+v.y*R.m[1][2]+v.z*R.m[2][2]};}
}
// pose: component-space bones (64-byte bone matrices as Bone). u: 0 open hand .. 1 fist. w: weight of our pose over the playing animation (0 = native untouched).
// u5: fist amount per chain (middle, ring, pinky, index, thumb); SetFingers uses one value for all of them.
// mask: биты цепочек (0 средний, 1 безымянный, 2 мизинец, 3 указательный, 4 большой), которые трогаем; остальные остаются как в анимации игры
// js4: множитель сгиба для четырёх суставов цепочки (0 — сустав у основания, 3 — кончик); nullptr — все по 1; отрицательный — сустав не трогаем
inline void SetFingersChains(Bone* pose,int h,const float* u5,float w,int mask=31,const float* js4=nullptr) {
    using namespace fingerdetail;
    if(!pose||h<0||h>1||!u5)return;
    float uc[5];for(int c=0;c<5;++c)uc[c]=u5[c]<0.f?0.f:u5[c]>1.f?1.f:u5[c];w=w<0.f?0.f:w>1.f?1.f:w;if(!(w>0.001f))return;
    const int wrist=MeWrist(h),o=h?29:0;
    // joint order: Middle0..3, Ring0..3, Pinky0..3, Index0..3, Thumb1..3; bone id = 21+k (left) with the thumb chain 37..39; parent of a chain root is the wrist
    for(int k=0;k<mevr::fingers::kJointsPerHand;++k){
        if(!((mask>>(k<16?k/4:4))&1))continue;
        const int id=21+k+o,chainFirst=k<16?(k/4)*4:16,parentId=(k==chainFirst)?wrist:id-1;
        Mat3 child{},parent{};if(!Basis(pose[id],&child)||!Basis(pose[parentId],&parent))return;
        const Mat3 nativeLocal=Mul(child,Tr(parent));
        const float js=(js4&&k<16)?js4[k-chainFirst]:1.f;
        if(js<0.f)continue;   // сустав не трогаем: остаётся как в анимации игры
        const Mat3 ours=Blend(mevr::fingers::kBakedOpenHand[h][k],mevr::fingers::kBakedFist[h][k],uc[k<16?k/4:4]*js);
        const Mat3 target=Mul(Blend(nativeLocal,ours,w),parent);
        V3 axis;float ang;if(!ToAxisAngle(Mul(Tr(child),target),&axis,&ang)||std::fabs(ang)<1e-5f)continue;
        const Mat3 R=AxisAngle(axis,ang);const int last=k<16?chainFirst+3+o+21:39+o;
        const V3 pivot=pose[id].t;
        for(int b2=id;b2<=last;++b2){Bone& bone=pose[b2];for(auto& ax:bone.ax)ax=RowTimes(ax,R);bone.t=pivot+RowTimes(bone.t-pivot,R);}
    }
}
inline void SetFingers(Bone* pose,int h,float u,float w) {const float u5[5]={u,u,u,u,u};SetFingersChains(pose,h,u5,w);}
inline float NativeFingerEditWeight(float editWeight,float nativeWeight) { return std::clamp(editWeight,0.f,1.f)*(1.f-std::clamp(nativeWeight,0.f,1.f)); }
// ИК указательного на спуске (core/finger_ik.hpp). Без касания спуска палец выпрямлен (лежит на скобе); с касанием подушечка (середина дистальной фаланги)
// встаёт в точку спуска, по триггеру идёт назад вдоль оружия. Точка спуска = подушечка при сгибе (a0, b0) + смещение off в осях пальца (fwd, palm, side; единицы костей).
// Цепочка указательного: кость 0 — пястная (почти не гнётся), 1 — основание (MCP), 2 — средний сустав (PIP), 3 — дистальная фаланга (DIP), конечной кости нет.
// a — сгиб основания, b — сгиб среднего сустава и дистальной (оба как доля запечённого кулака).
struct IndexIk { float a = 0, b = 0, ga = 0, gb = 0; bool have = false; };
struct IndexIkCfg { float off[3] = {0, -2.4f, 1.6f}, a0 = 0.4f, b0 = 0.45f, travel = 2.f, tiltDeg = 15.f, rate = 30.f; };
// Палец считается лежащим на спуске, если сенсор касания видит палец ИЛИ триггер уже сдвинут (сенсор бывает слеп, а курок нажат)
inline bool IndexOnTrigger(bool touch,float analog){return touch||analog>0.01f;}
struct PadModel { float c[3] = {1, 0, 0}, half = 0.f; bool ok = false; };   // направление выпрямленного пальца в осях дистальной кости (c) и расстояние до середины фаланги от сустава DIP
inline void IndexFkBones(const Bone* pose,int h,float a,float b,Bone* tmp) {
    const int o=h?29:0,wrist=MeWrist(h);
    tmp[wrist]=pose[wrist];for(int id=33+o;id<=36+o;++id)tmp[id]=pose[id];
    const float u5[5]={0,0,0,1,0},js4[4]={-1.f,a,b,b};   // пястную оставляем как в анимации игры (30.10: иначе костяшка указательного выбивалась из ряда)
    SetFingersChains(tmp,h,u5,1.f,8,js4);
}
inline PadModel MakePadModel(const Bone* pose,int h) {
    PadModel m;const int o=h?29:0,last=36+o;Bone tmp[74];IndexFkBones(pose,h,0.f,0.f,tmp);
    const V3 seg=tmp[last].t-tmp[last-1].t;const float L=Len(seg);if(!(L>1e-4f))return m;
    const V3 d=seg*(1.f/L);for(int i=0;i<3;++i)m.c[i]=Dot(Norm(tmp[last].ax[i]),d);
    m.half=0.4f*L;m.ok=true;return m;   // дистальная ≈ 0.8 средней; середина — 0.4 средней от сустава DIP
}
inline V3 IndexPadFk(const Bone* pose,int h,float a,float b,const PadModel& m) {
    const int o=h?29:0,last=36+o;Bone tmp[74];IndexFkBones(pose,h,a,b,tmp);
    V3 d{};for(int i=0;i<3;++i)d=d+Norm(tmp[last].ax[i])*m.c[i];return tmp[last].t+d*m.half;
}
// true — палец выставлен. touched: см. IndexOnTrigger, trig: аналог 0..1. dbg (необязательно): [0]=a [1]=b [2]=промах, [3..5] ось fwd, [6..8] palm, [9..11] точка спуска (компонент)
inline bool SetIndexIk(Bone* pose,int h,bool touched,float trig,const IndexIkCfg& c,IndexIk& st,double dt,float* dbg=nullptr) {
    if(!pose||h<0||h>1)return false;
    const int o=h?29:0;
    if(!ValidFrame(pose[MeWrist(h)]))return false;
    for(int id=33+o;id<=36+o;++id)if(!Finite(pose[id].t))return false;
    const PadModel pm=MakePadModel(pose,h);if(!pm.ok)return false;
    auto fk=[&](float a,float b){return IndexPadFk(pose,h,a,b,pm);};
    float miss=0;V3 fw{},pl{},ct{};
    if(touched){
        const V3 knuckle=pose[34+o].t;const fingerik::Frame f=fingerik::MakeFrame(fk(0,0),fk(1,1),knuckle);
        if(!f.ok)return false;
        const V3 contact=fk(c.a0,c.b0)+f.fwd*c.off[0]+f.palm*c.off[1]+f.side*c.off[2];
        const V3 target=fingerik::PullTarget(contact,f,trig,c.travel,c.tiltDeg*0.017453292f);
        miss=fingerik::Solve(fk,target,&st.ga,&st.gb,st.ga==0.f&&st.gb==0.f);
        fw=f.fwd;pl=f.palm;ct=contact;
    } else {st.ga=0.f;st.gb=0.f;}
    if(!st.have){st.a=st.ga;st.b=st.gb;st.have=true;} else fingerik::Follow(&st.a,&st.b,st.ga,st.gb,dt,c.rate);
    const float u5[5]={0,0,0,1,0},js4[4]={-1.f,st.a,st.b,st.b};
    SetFingersChains(pose,h,u5,1.f,8,js4);
    if(dbg){dbg[0]=st.a;dbg[1]=st.b;dbg[2]=miss;dbg[3]=fw.x;dbg[4]=fw.y;dbg[5]=fw.z;dbg[6]=pl.x;dbg[7]=pl.y;dbg[8]=pl.z;dbg[9]=ct.x;dbg[10]=ct.y;dbg[11]=ct.z;}
    return true;
}
// Диагностика: насколько родная поза пальцев (локальные повороты суставов) отличается от запечённой открытой кисти; max, угол в градусах; worst — номер сустава 0..18
inline float FingerNativeDeviation(const Bone* pose,int h,int* worst=nullptr) {
    using namespace fingerdetail;
    if(!pose||h<0||h>1)return 0.f;
    const int wrist=MeWrist(h),o=h?29:0;float best=0.f;if(worst)*worst=-1;
    for(int k=0;k<mevr::fingers::kJointsPerHand;++k){
        const int id=21+k+o,chainFirst=k<16?(k/4)*4:16,parentId=(k==chainFirst)?wrist:id-1;
        Mat3 child{},parent{};if(!Basis(pose[id],&child)||!Basis(pose[parentId],&parent))return -1.f;
        const Mat3 nativeLocal=Mul(child,Tr(parent));V3 ax;float ang;
        if(!ToAxisAngle(Mul(Tr(mevr::fingers::kBakedOpenHand[h][k]),nativeLocal),&ax,&ang))continue;
        const float deg=ang*57.29578f;if(deg>best){best=deg;if(worst)*worst=k;}
    }
    return best;
}
class ForearmTwistHistory {
public:
    void Reset(){known_=false;previous_=total_=0;}
    float Half(float principal) {
        constexpr double pi=3.14159265358979323846;
        if(!std::isfinite(principal)){Reset();return 0;}
        if(!known_){total_=principal;known_=true;}
        else total_+=std::remainder(double(principal)-previous_,2*pi);
        previous_=principal;return float(std::clamp(total_,-2*pi,2*pi)*.5);
    }
private:
    bool known_=false;double previous_=0,total_=0;
};
// Component-space overlay for the actual ME74 profile. Helpers follow their actual parent.
inline bool ApplyMeArmPose(Bone* pose,size_t count,int h,const ArmOut& out,float scale,bool controllerWrist=true,ForearmTwistHistory* twistHistory=nullptr,float lengthScale=1) {
    if(!pose||count!=74||h<0||h>1||!out.ok||!std::isfinite(scale)||scale<.7f||scale>2||!std::isfinite(lengthScale)||lengthScale<1||lengthScale>1.4f)return false;
    const int s=MeShoulder(h),e=MeForearm(h),w=MeWrist(h),roll=h?71:41,last=h?69:40;
    if(!ValidFrame(pose[e])||!ValidFrame(pose[w])||!ValidFrame(out.shoulder)||!ValidFrame(out.elbow)||!ValidFrame(out.wrist))return false;
    Bone next[74];std::memcpy(next,pose,sizeof(next));
    ForearmTwistHistory twistCopy=twistHistory?*twistHistory:ForearmTwistHistory{};
    Bone scaledWrist=out.wrist;for(auto& axis:scaledWrist.ax)axis=axis*scale;
    for(int id=w+1;id<=last;++id)next[id]=RelativeChild(pose[id],pose[w],id==w+1?out.wrist:scaledWrist);
    next[roll]=RelativeChild(pose[roll],pose[e],out.elbow);
    const V3 rollAxis=Norm(out.elbow.ax[0]),rollOffset=next[roll].t-out.elbow.t;
    next[roll].t=next[roll].t+rollAxis*(Dot(rollOffset,rollAxis)*(lengthScale-1));
    if(controllerWrist) {
        // Bind helper is at half the forearm length: distribute half the wrist twist.
        const V3 foreX=Norm(out.elbow.ax[0]),handX=Norm(out.wrist.ax[0]);
        const V3 swungY=Norm(Apply(Norm(out.elbow.ax[1]),Arc(foreX,handX))),handY=Norm(out.wrist.ax[1]);
        const float twist=std::atan2(Dot(handX,Cross(swungY,handY)),Dot(swungY,handY));
        const float half=out.distributed?0:(twistHistory?twistCopy.Half(twist):twist*.5f);
        for(int axis=0;axis<3;++axis)next[roll].ax[axis]=out.distributed?out.helper.ax[axis]:RollAbout(out.elbow.ax[axis],foreX,half);
        if(out.distributed)next[roll].t=out.helper.t;
        // Actual74 WristRoll bind rotation: q=(-.0129725598,0,0,-.9999158382), tiny bind translation.
        const int wristRoll=h?69:40;const float angle=2.f*std::atan2(.0129725598f,.9999158382f),c=std::cos(angle),sine=std::sin(angle);
        next[wristRoll].t=scaledWrist.t;next[wristRoll].ax[0]=scaledWrist.ax[0];
        next[wristRoll].ax[1]=scaledWrist.ax[1]*c+scaledWrist.ax[2]*sine;
        next[wristRoll].ax[2]=scaledWrist.ax[1]*-sine+scaledWrist.ax[2]*c;
    }
    next[s]=out.shoulder;next[e]=out.elbow;next[w]=scaledWrist;
    // ME74 longitudinal bind axis is local X on both sides; preserve arm thickness.
    for(int id:{s,e,roll})next[id].ax[0]=next[id].ax[0]*lengthScale;
    for(int id=0;id<74;++id)if(MeArmOwned(h,id)&&!ValidFrame(next[id]))return false;
    for(int id=0;id<74;++id)if(MeArmOwned(h,id))pose[id]=next[id];
    if(twistHistory)*twistHistory=twistCopy;
    return true;
}
class ArmPoseLease {
public:
    void Begin(uint32_t pawn,uint32_t mesh,uint64_t now) {
        if(pawn_!=pawn||mesh_!=mesh){++epoch_;pawn_=pawn;mesh_=mesh;}
        stamp_=now;active_=pawn&&mesh;++serial_;
    }
    void Cancel(){if(active_)++epoch_;active_=false;pawn_=mesh_=0;}
    bool Allows(uint32_t pawn,uint32_t mesh,uint64_t now)const {
        return active_&&pawn==pawn_&&mesh==mesh_&&now>=stamp_&&now-stamp_<=250;
    }
    uint64_t epoch()const{return epoch_;}
    uint64_t serial()const{return serial_;}
    uint32_t pawn()const{return pawn_;}
private:
    uint32_t pawn_=0,mesh_=0;uint64_t stamp_=0,epoch_=1,serial_=0;bool active_=false;
};
// Reuse the saved native baseline only where the previous overlay is still present.
// An early-return skeletal update must never multiply the prior hand size again.
class ArmPoseHistory {
public:
    void Prepare(Bone* pose,uint64_t epoch) {
        if(epoch_!=epoch){known_=false;epoch_=epoch;std::memset(written_,0,sizeof(written_));}
        for(int id=0;id<74;++id)if(known_&&written_[id]&&std::memcmp(&pose[id],&after_[id],sizeof(Bone))==0)pose[id]=before_[id];
        std::memcpy(before_,pose,sizeof(before_));
    }
    void Commit(const Bone* pose,const bool hands[2]) {
        for(int id=0;id<74;++id)if((hands[0]&&MeArmOwned(0,id))||(hands[1]&&MeArmOwned(1,id))){written_[id]=true;after_[id]=pose[id];}known_=true;
    }
    void Restore(Bone* pose,const bool hands[2],bool changed[74]) {
        for(int id=0;id<74;++id)if(written_[id]&&((hands[0]&&MeArmOwned(0,id))||(hands[1]&&MeArmOwned(1,id)))) {
            if(known_&&std::memcmp(&pose[id],&after_[id],sizeof(Bone))==0){pose[id]=before_[id];changed[id]=true;}
            written_[id]=false;
        }
    }
private:
    uint64_t epoch_=0;bool known_=false,written_[74]={};Bone before_[74]{},after_[74]{};
};
}
