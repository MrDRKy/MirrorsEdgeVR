#pragma once
#include "me_arm_pose.hpp"
#include "arm_scale.hpp"
#include "arm_soft_reach.hpp"
namespace mevr::arm {
// Изгиб руки от скорости кисти (перенос из TRS ProtoArmIK). pct — запас длины при быстром горизонтальном движении, % (0 — выключено);
// lag — насколько локоть отодвигается против движения кисти (рука ведёт, предплечье отстаёт); low/high — горизонтальная скорость кисти
// относительно плеча (см/с), где изгиб начинается и где полный; up — мировая вертикаль (движение вверх/вниз не изгибает).
struct ArmBend { float pct=0,lag=1,low=120,high=300;V3 up{0,0,1}; };
struct ControllerArmHistory {
    bool known=false;V3 pole{};uint64_t stamp=0;ForearmTwistHistory twist;float lastResidual=0,chainTwist=0;bool twistReady=false;
    bool bendKnown=false;V3 bendPrev{},bendDir{};uint64_t bendStamp=0;float bendT=0;   // скорость кисти относительно плеча: тело не в счёт
    void Reset(){*this=ControllerArmHistory{};}
};
inline ArmOut SolveControllerArm(const ArmIn& in,int hand,float scale,uint64_t stamp,ControllerArmHistory& history,float response=1,float softReachPct=0,float elbowFollow=1,const ArmBend& bend={}) {
    if(!ValidFrame(in.shoulder)||!ValidFrame(in.elbow)||!ValidFrame(in.wrist)||!Finite(in.fingers)||!Finite(in.palm))return {};
    const float segments=Len(in.elbow.t-in.shoulder.t)+Len(in.wrist.t-in.elbow.t);
    // Кисть дальше двух длин руки — сбой трекинга (спавн, телепорт), а не досягаемость: решение отклоняется, плечо за ней не тянем.
    if(std::isfinite(scale)&&scale>0.f&&std::isfinite(segments)&&Finite(in.target)&&Len(in.target-in.shoulder.t)>segments*std::max(scale,1.f)*2.f){history.bendKnown=false;history.bendT=0;history.bendDir={};return {};}
    ArmIn exact=in;exact.slack=1;
    float solveScale=scale;
    float bendT=0;V3 bendDir{};
    if(bend.pct>0.f&&std::isfinite(bend.pct)&&Finite(in.target)){
        const V3 rel=in.target-in.shoulder.t;bendT=history.bendT;bendDir=history.bendDir;
        const bool fresh=history.bendKnown&&stamp>=history.bendStamp&&stamp-history.bendStamp<=100;
        if(fresh){
            const float dt=float(stamp-history.bendStamp)*.001f;
            if(dt>=.004f){   // два кадра в один тик: скорость не считаем и опорную точку не двигаем
                V3 v=(rel-history.bendPrev)*(1.f/dt);v=v-bend.up*Dot(v,bend.up);const float hs=Len(v);
                const float hi=std::max(bend.high,bend.low+1.f),t=std::clamp((hs-bend.low)/(hi-bend.low),0.f,1.f),goal=t*t*(3.f-2.f*t);
                bendT+=(goal-bendT)*(1.f-std::exp(-dt/(goal>bendT?.05f:.2f)));
                if(hs>bend.low*.5f&&hs>1e-4f){const V3 unit=v*(1.f/hs);bendDir=Len(bendDir)<1e-6f?unit:Norm(bendDir+(unit-bendDir)*(1.f-std::exp(-dt/.05f)),unit);}
                history.bendPrev=rel;history.bendStamp=stamp;
            }
        } else {bendT=0;bendDir={};history.bendPrev=rel;history.bendStamp=stamp;history.bendKnown=true;}
        history.bendT=bendT=std::isfinite(bendT)?std::clamp(bendT,0.f,1.f):0.f;history.bendDir=bendDir;
    } else {history.bendKnown=false;history.bendT=0;history.bendDir={};}
    if(softReachPct>0&&std::isfinite(scale)&&scale>=1.f){
        const float reach=(Len(in.elbow.t-in.shoulder.t)+Len(in.wrist.t-in.elbow.t))*scale;
        solveScale=std::min(1.4f,scale*SoftReachScale(Len(in.target-in.shoulder.t),reach,softReachPct));
    }
    if(bendT>1e-4f&&std::isfinite(scale)&&scale>=1.f){   // запас длины при быстром движении: рука чуть согнута, неподвижная остаётся прямой
        const float reach=segments*solveScale,slack=bend.pct*.01f*bendT;
        if(reach>1.f)solveScale=std::min(1.4f,solveScale*std::clamp(Len(in.target-in.shoulder.t)*(1.f+slack)/reach,1.f,1.f+slack));
    }
    ArmOut out=SolveScaledArm(exact,solveScale);
    out.scaleUsed=solveScale;
    if(!out.ok||!in.handFromController||hand<0||hand>1)return out;
    response=std::isfinite(response)?std::clamp(response,.25f,3.f):1.f;
    // 0: локоть только по статичному полюсу корпуса; 1: прежнее поведение; >1: контроллер влияет сильнее и шире.
    elbowFollow=std::isfinite(elbowFollow)?std::clamp(elbowFollow,0.f,2.f):1.f;
    const float side=hand?-1.f:1.f;
    const V3 S=out.shoulder.t,W=out.wrist.t,u=Norm(W-S);
    auto project=[&](V3 p){return p-u*Dot(p,u);};
    V3 base=project(bendT>1e-4f&&Finite(bendDir)?in.pole-bendDir*(bend.lag*bendT):in.pole);   // быстрая кисть отталкивает локоть назад по движению
    if(Len(base)<.05f){
        base=history.known?project(history.pole):V3{};
        if(Len(base)<1e-4f)base=project(std::fabs(u.y)<.9f?V3{0,1,0}:V3{0,0,1});
    }
    base=Norm(base);
    const float x=Dot(out.elbow.t-S,u),height=Len(project(out.elbow.t-S));
    auto frame=[&](V3 dir,V3 p,V3 t,float trim){
        Bone b;b.t=t;b.ax[0]=Norm(dir)*side;b.ax[1]=Norm(Cross(u,p));b.ax[2]=Norm(Cross(b.ax[0],b.ax[1]));
        for(int k=1;k<3;++k)b.ax[k]=RollAbout(b.ax[k],b.ax[0],trim);return b;
    };
    auto residual=[&](const Bone& fore){
        const V3 handX=Norm(out.wrist.ax[0]);
        const V3 y=Norm(Apply(fore.ax[1],Arc(fore.ax[0],handX)));
        return std::atan2(Dot(handX,Cross(y,Norm(out.wrist.ax[1]))),Dot(y,Norm(out.wrist.ax[1])));
    };
    auto cost=[&](float beta){
        const V3 p=RollAbout(base,u,beta),E=S+u*x+p*height,fd=Norm(W-E),F=Norm(in.fingers);
        const float swing=std::atan2(Len(Cross(fd,F)),Dot(fd,F));
        const Bone fore=frame(W-E,p,E,0);const float twist=residual(fore);
        // Twist becomes undefined when the forearm and hand local X are antiparallel.
        const float reliable=std::clamp((Dot(fore.ax[0],Norm(out.wrist.ax[0]))+1.f)*2.f,0.f,1.f);
        return swing*swing+.5f*reliable*twist*twist+(elbowFollow>0?.35f/(elbowFollow*elbowFollow):0.f)*beta*beta;
    };
    constexpr float rad=.0174532925199433f;const float limit=60*rad*std::min(elbowFollow,1.5f);
    float best=0,bestCost=cost(0);
    for(int k=-12;k<=12;++k){const float b=std::clamp(k*5*rad,-limit,limit),c=cost(b);if(c<bestCost){best=b;bestCost=c;}}
    const float coarse=best;
    for(int k=-4;k<=4;++k){const float b=std::clamp(coarse+k*rad,-limit,limit),c=cost(b);if(c<bestCost){best=b;bestCost=c;}}
    const bool forward=history.known&&stamp>=history.stamp;
    if(forward){
        V3 previous=project(history.pole);
        if(Len(previous)>1e-4f){previous=Norm(previous);const float old=std::atan2(Dot(u,Cross(base,previous)),Dot(base,previous));
            const float dt=float(std::min<uint64_t>(stamp-history.stamp,100))*.001f;
            const float step=std::clamp(std::remainder(best-old,6.28318530718f)*(1-std::exp(-dt*response/.08f)),-150*rad*dt*response,150*rad*dt*response);
            // Bound the desired anatomical swivel, never snap a transported previous
            // plane to that bound when its reference changes across a singularity.
            best=old+step;
        }
    }
    if(!forward||stamp-history.stamp>100){history.twist.Reset();history.lastResidual=0;}
    const V3 p=RollAbout(base,u,best),E=S+u*x+p*height;
    out.shoulder=frame(E-S,p,S,3.437f*rad);out.elbow=frame(W-E,p,E,0);
    const float principal=Dot(out.elbow.ax[0],Norm(out.wrist.ax[0]))<-.95f?history.lastResidual:residual(out.elbow);
    history.lastResidual=principal;
    // Кратчайший путь без памяти витков: эквивалентный угол ближе всего к текущей цепочке, затем мягкий анатомический предел.
    // Раньше unwrap+clamp ±pi держал цепочку на -180 при остатке +110..+168 и раскручивал через 290 градусов на потолке скорости (видео 21:17, 9:05-9:14).
    // Ориентацию кисти это не меняет: она задаётся контроллером; предел только распределяет скрутку по предплечью.
    constexpr float pi=3.14159265358979323846f,twistLimit=110*rad;
    float wantedTwist=principal;
    if(history.twistReady&&std::isfinite(history.chainTwist))wantedTwist=history.chainTwist+std::remainder(principal-history.chainTwist,2*pi);
    wantedTwist=std::clamp(wantedTwist,-twistLimit,twistLimit);
    if(!history.twistReady){history.chainTwist=wantedTwist;history.twistReady=true;}
    else {
        const float dt=stamp>=history.stamp?float(std::min<uint64_t>(stamp-history.stamp,100))*.001f:0.f;
        const float maxStep=360*rad*dt;
        history.chainTwist+=std::clamp(wantedTwist-history.chainTwist,-maxStep,maxStep);
    }
    const float twist=history.chainTwist;
    out.helper=out.elbow;out.helper.t=E+(W-E)*.5f;
    for(int k=1;k<3;++k){
        out.shoulder.ax[k]=RollAbout(out.shoulder.ax[k],out.shoulder.ax[0],.20f*twist);
        out.helper.ax[k]=RollAbout(out.elbow.ax[k],out.elbow.ax[0],.825f*twist);
        out.elbow.ax[k]=RollAbout(out.elbow.ax[k],out.elbow.ax[0],.65f*twist);
    }
    out.distributed=true;history.known=true;history.pole=p;history.stamp=stamp;return out;
}
// Component units and origin, world-oriented axes: preserve existing length/pin
// thresholds while removing component yaw from pole, fallback and pole history.
// History passed to this entry point is world-oriented; never rebase it on L2W.
inline ArmOut SolveControllerArmWorldAxes(const ArmIn& component,int hand,float scale,uint64_t stamp,ControllerArmHistory& history,const V3 axes[3],float response=1,float softReachPct=0,float elbowFollow=1,const ArmBend& bend={}) {
    V3 basis[3];
    for(int k=0;k<3;++k){const float n=Len(axes[k]);if(!Finite(axes[k])||!std::isfinite(n)||n<1e-4f)return {};basis[k]=axes[k]*(1/n);}
    const float unit=Len(axes[0]);for(int k=1;k<3;++k)if(std::fabs(Len(axes[k])-unit)>unit*.001f)return {};
    if(std::fabs(Dot(basis[0],basis[1]))>.001f||std::fabs(Dot(basis[0],basis[2]))>.001f||std::fabs(Dot(basis[1],basis[2]))>.001f||Dot(Cross(basis[0],basis[1]),basis[2])<.999f)return {};
    auto world=[&](V3 v){return basis[0]*v.x+basis[1]*v.y+basis[2]*v.z;};
    auto local=[&](V3 v){return V3{Dot(v,basis[0]),Dot(v,basis[1]),Dot(v,basis[2])};};
    auto toWorld=[&](Bone b){b.t=world(b.t);for(auto& axis:b.ax)axis=world(axis);return b;};
    auto toLocal=[&](Bone b){b.t=local(b.t);for(auto& axis:b.ax)axis=local(axis);return b;};
    ArmIn in=component;in.shoulder=toWorld(in.shoulder);in.elbow=toWorld(in.elbow);in.wrist=toWorld(in.wrist);
    in.target=world(in.target);in.pole=world(in.pole);in.fingers=world(in.fingers);in.palm=world(in.palm);
    auto next=history;auto out=SolveControllerArm(in,hand,scale,stamp,next,response,softReachPct,elbowFollow,bend);if(!out.ok)return out;
    out.shoulder=toLocal(out.shoulder);out.elbow=toLocal(out.elbow);out.wrist=toLocal(out.wrist);out.helper=toLocal(out.helper);out.wristOld=component.wrist.t;
    R3 oldFrame,newFrame;for(int k=0;k<3;++k){const auto a=component.wrist.ax[k],b=out.wrist.ax[k];oldFrame.m[k*3]=a.x;oldFrame.m[k*3+1]=a.y;oldFrame.m[k*3+2]=a.z;newFrame.m[k*3]=b.x;newFrame.m[k*3+1]=b.y;newFrame.m[k*3+2]=b.z;}
    out.handDelta=Mul(Transpose(oldFrame),newFrame);history=next;return out;
}
}
