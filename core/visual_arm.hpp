#pragma once
#include "rig_eye.hpp"
namespace mevr {
struct VisualArmTarget { coord::Vec wrist{},shoulder{},head{};Vec3 fingers{},palm{},elbowPole{};bool valid=false; };
struct ShoulderHeading {
    Vec3 right{1,0,0};bool known=false;
    float lift[2]={0,0}; // independent, filtered scapular elevation, metres
    void Reset(){*this={};}
};
// Unit quaternion. Used only for initial acquisition or stateless callers;
// an acquired torso heading must never be overwritten by the current gaze.
inline Vec3 InitialShoulderRight(Quat q) {
    const double yawNorm=double(q.w)*q.w+double(q.y)*q.y;
    const Vec3 fallback=yawNorm>1e-10?Vec3{float((double(q.w)*q.w-double(q.y)*q.y)/yawNorm),0,float(-2.*q.w*q.y/yawNorm)}:Vec3{1,0,0};
    const Vec3 forward=Rotate(q,{0,0,-1});const double horizontal=std::hypot(forward.x,forward.z);
    if(horizontal<=.1)return fallback;
    Vec3 right{float(-forward.z/horizontal),0,float(forward.x/horizontal)};
    if(right.x*fallback.x+right.z*fallback.z<0)right=right*-1.f;
    return right;
}
inline VisualArmTarget VisualArmFromRig(const RigPose& rig,const Pose& head,const Pose& hand,Vec3 aim,int h,float shoulderHeightCm=0,float neckBackCm=10,float neckDownCm=10,ShoulderHeading* heading=nullptr) {
    VisualArmTarget out;if(!rig.valid||h<0||h>1)return out;
    const double qn=std::sqrt(double(head.q.x)*head.q.x+double(head.q.y)*head.q.y+double(head.q.z)*head.q.z+double(head.q.w)*head.q.w);
    if(!std::isfinite(qn)||qn<1e-6||!std::isfinite(neckBackCm)||!std::isfinite(neckDownCm))return out;
    const Quat q{float(head.q.x/qn),float(head.q.y/qn),float(head.q.z/qn),float(head.q.w/qn)};
    const double c=std::cos(rig.yaw),s=std::sin(rig.yaw);
    auto rotate=[&](Vec3 p){return Vec3{(float)(c*p.x-s*p.z),p.y,(float)(s*p.x+c*p.z)};};
    out.wrist=RigPointFromStage(rig,hand.p);out.head=RigPointFromStage(rig,head.p);
    out.fingers=rotate(aim);out.palm=rotate(Rotate(hand.q,{h?-1.f:1.f,0,0}));
    Vec3 stageRight=heading&&heading->known?heading->right:InitialShoulderRight(q);
    const double rn=std::hypot(stageRight.x,stageRight.z);
    if(!std::isfinite(rn)||rn<1e-6)return out;
    stageRight={float(stageRight.x/rn),0,float(stageRight.z/rn)};
    if(heading&&!heading->known){heading->right=stageRight;heading->known=true;}
    const Vec3 right=rotate(stageRight);
    const float back=neckBackCm*.01f,down=neckDownCm*.01f;
    const Vec3 neck=Rotate(q,{0,-down,back});
    // Rotate the HMD-to-neck offset, subtract its upright/yaw-only value.
    // Thus neutral shoulders keep the existing fit for every pivot calibration.
    const Vec3 shift=rotate({neck.x+stageRight.z*back,neck.y+down,neck.z-stageRight.x*back});
    const float side=h?1.f:-1.f;
    out.elbowPole={right.x*.5f*side-right.z*.35f,-1,right.z*.5f*side+right.x*.35f};
    const float lift=heading?heading->lift[h]:0;
    out.shoulder={out.head.x+shift.x+right.x*.18*side-right.z*.10,out.head.y+shift.y-.20+shoulderHeightCm*.01+lift,out.head.z+shift.z+right.z*.18*side+right.x*.10};
    if(rig.pitch!=0&&std::isfinite(rig.pitch)){   // кувырок с вращением: руки поворачиваются вместе с камерой вокруг головы (та же ось/знак, что в EyeFrameFromRig)
        const coord::Vec ax=RollAxis(rig,head),hd=out.head;
        auto pt=[&](coord::Vec p){const coord::Vec v=RollFlip(ax,rig.pitch,{p.x-hd.x,p.y-hd.y,p.z-hd.z});return coord::Vec{hd.x+v.x,hd.y+v.y,hd.z+v.z};};
        auto dir=[&](Vec3 d){const coord::Vec v=RollFlip(ax,rig.pitch,{d.x,d.y,d.z});return Vec3{(float)v.x,(float)v.y,(float)v.z};};
        out.wrist=pt(out.wrist);out.shoulder=pt(out.shoulder);
        out.fingers=dir(out.fingers);out.palm=dir(out.palm);out.elbowPole=dir(out.elbowPole);
    }
    out.valid=std::isfinite(out.wrist.x+out.wrist.y+out.wrist.z+out.shoulder.x+out.shoulder.y+out.shoulder.z+out.fingers.x+out.fingers.y+out.fingers.z+out.palm.x+out.palm.y+out.palm.z);
    return out;
}
}
