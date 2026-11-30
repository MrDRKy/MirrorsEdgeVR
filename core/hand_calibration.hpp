#pragma once
#include "arm_solve.hpp"
#include <string>
#include <sstream>
#include <cstdlib>
namespace mevr {
struct HandCalibration { float value[7] = {0,0,0,0,0,0,100}; };
struct HandCalibrationProfile { HandCalibration hand[2];float armLengthScale=1,shoulderHeightCm=0,ikSpeedScale=1,neckBackCm=10,neckDownCm=10,yawFreeDeg=15,raiseCm=8,armPinCm=15,softReachPct=6,recenterSec=4,elbowFollow=1,bendPct=5,bendLag=1; };
inline const char* SharedHandCalibrationKey(int field) {
    static const char* keys[7]={"hands.offF_cm","hands.offN_cm","hands.offS_cm","hands.pitch_deg","hands.yaw_deg","hands.roll_deg","hands.scale_pct"};
    return keys[field];
}
inline const char* HandCalibrationKey(int h,int field) {
    static const char* keys[2][7]={{"handL.offF_cm","handL.offN_cm","handL.offS_cm","handL.pitch_deg","handL.yaw_deg","handL.roll_deg","handL.scale_pct"},
        {"handR.offF_cm","handR.offN_cm","handR.offS_cm","handR.pitch_deg","handR.yaw_deg","handR.roll_deg","handR.scale_pct"}};
    return keys[h][field];
}
inline HandCalibrationProfile ParseHandCalibration(const std::string& text) {
    HandCalibrationProfile result;
    // Left is the migration source. Explicit shared zero wins independent of file order.
    for(int pass=0;pass<3;++pass) {
        std::istringstream stream(text);std::string line;
        while(std::getline(stream,line)) {
            line=line.substr(0,line.find('#'));const auto eq=line.find('=');if(eq==std::string::npos||eq==0)continue;
            const auto first=line.find_first_not_of(" \t\r");const auto end=line.find_last_not_of(" \t\r",eq-1);
            if(first==std::string::npos||end==std::string::npos||first>end)continue;
            const std::string key=line.substr(first,end-first+1);
            const char* start=line.c_str()+eq+1;char* tail=nullptr;const double v=std::strtod(start,&tail);
            if(start==tail||!std::isfinite(v))continue;
            while(*tail==' '||*tail=='\t'||*tail=='\r')++tail;if(*tail)continue;
            if(key=="arms.length_pct")result.armLengthScale=float(std::clamp(v,100.,140.)*.01);
            if(key=="arms.shoulderHeight_cm")result.shoulderHeightCm=float(std::clamp(v,-15.,15.));
            if(key=="arms.neckBack_cm")result.neckBackCm=float(std::clamp(v,0.,20.));
            if(key=="arms.neckDown_cm")result.neckDownCm=float(std::clamp(v,0.,20.));
            if(key=="arms.ikSpeed_pct")result.ikSpeedScale=float(std::clamp(v,25.,300.)*.01);
            if(key=="arms.yawFree_deg")result.yawFreeDeg=float(std::clamp(v,0.,60.));
            if(key=="arms.raise_cm")result.raiseCm=float(std::clamp(v,0.,15.));
            if(key=="arms.recenter_s")result.recenterSec=float(std::clamp(v,0.,20.));
            if(key=="arms.reachSoft_pct")result.softReachPct=float(std::clamp(v,0.,12.));
            if(key=="arms.elbowFollow_pct")result.elbowFollow=float(std::clamp(v,0.,200.)*.01);
            if(key=="arms.bend_pct")result.bendPct=float(std::clamp(v,0.,15.));
            if(key=="arms.bendLag_pct")result.bendLag=float(std::clamp(v,-300.,300.)*.01);
            if(key=="armPin_cm")result.armPinCm=float(std::clamp(v,0.,40.));
            auto assign=[&](int h,int field) {
                const double lo=field==6?70:field<3?-20:-180,hi=field==6?200:field<3?20:180;
                result.hand[h].value[field]=(float)std::clamp(v,lo,hi);
            };
            if(pass==0) {
                const char* old[7]={"handOffF_cm","handOffN_cm","handOffS_cm","","","armRoll_deg","handScale_pct"};
                for(int field=0;field<7;++field)if(key==old[field]&&!key.empty()){assign(0,field);assign(1,field);}
            } else for(int field=0;field<7;++field)
                if(key==(pass==1?HandCalibrationKey(0,field):SharedHandCalibrationKey(field)))assign(0,field);
        }
    }
    result.hand[1]=result.hand[0];return result;
}
// Пивот кисти на контроллере (фидбек 26.11): масштаб тела растит кисть вокруг кости запястья, поэтому сдвиг
// запястья от контроллера (см, заданы при масштабе тела 1) масштабируется так же — точка кисти на контроллере
// остаётся на месте. Повороты и hands.scale_pct не трогаем: при масштабе 1 калибровка пользователя прежняя.
inline HandCalibration ScaleHandOffsets(HandCalibration p,float bodyScale) {
    if(!std::isfinite(bodyScale)||bodyScale<.5f||bodyScale>2.f)return p;
    for(int k=0;k<3;++k)p.value[k]*=bodyScale;return p;
}
// Offsets use the original controller basis; intrinsic pitch(side), yaw(palm), roll(fingers).
inline bool CalibrateHand(const HandCalibration& p,arm::V3& wrist,arm::V3& fingers,arm::V3& palm,int hand=0) {
    using namespace arm;
    if(hand<0||hand>1||!Finite(wrist)||!Finite(fingers)||!Finite(palm)||!std::isfinite(Len(fingers))||!std::isfinite(Len(palm))||Len(fingers)<1e-5f)return false;
    for(float v:p.value)if(!std::isfinite(v))return false;
    V3 f=Norm(fingers),n=palm-f*Dot(palm,f);if(Len(n)<1e-5f)return false;
    n=Norm(n);V3 side=Norm(Cross(f,n));
    const float mirror=hand?-1.f:1.f;
    const V3 w=wrist+f*p.value[0]+n*p.value[1]+side*(p.value[2]*mirror);
    constexpr float rad=0.0174532925199433f;
    f=RollAbout(f,side,p.value[3]*rad);n=RollAbout(n,side,p.value[3]*rad);
    f=RollAbout(f,n,p.value[4]*rad*mirror);n=RollAbout(n,f,p.value[5]*rad*mirror);
    if(!Finite(w)||!Finite(f)||!Finite(n))return false;
    wrist=w;fingers=Norm(f);palm=Norm(n);return true;
}
}
