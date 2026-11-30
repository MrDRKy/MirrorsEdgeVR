#pragma once
#include <algorithm>
#include <cstdint>
#include "visual_arm.hpp"
namespace mevr {
struct TorsoHeadingHistory {
    ShoulderHeading heading;
    uint64_t stamp_ms=0,source_frame=0;bool sampled=false;
    void Reset(){*this={};}
};
// Visual torso estimate: a 15-degree head-relative play operator. Controller
// swing cannot rotate it. Hands only drive independent scapular elevation.
inline void UpdateTorsoHeading(TorsoHeadingHistory& history,const Pose& head,const Pose hands[2],const bool handOk[2],uint64_t sourceFrame,uint64_t now,float neckBackCm=10,float neckDownCm=10,float yawFreeDeg=15,float raiseCm=8,float recenterSec=0) {
    const double qn=std::sqrt(double(head.q.x)*head.q.x+double(head.q.y)*head.q.y+double(head.q.z)*head.q.z+double(head.q.w)*head.q.w);
    if(!std::isfinite(qn)||qn<1e-6||!std::isfinite(head.p.x)||!std::isfinite(head.p.y)||!std::isfinite(head.p.z)||!std::isfinite(neckBackCm)||!std::isfinite(neckDownCm))return;
    if(history.sampled&&(now<history.stamp_ms||now-history.stamp_ms>250||
       (sourceFrame&&history.source_frame&&sourceFrame<history.source_frame)))history.Reset();
    if(history.sampled&&sourceFrame&&sourceFrame==history.source_frame)return;
    const Quat q{float(head.q.x/qn),float(head.q.y/qn),float(head.q.z/qn),float(head.q.w/qn)};
    const double dt=history.sampled?std::min(.05,double(now-history.stamp_ms)*.001):0;
    history.stamp_ms=now;history.source_frame=sourceFrame;history.sampled=true;
    const Vec3 forward=Rotate(q,{0,0,-1}),up=Rotate(q,{0,1,0});
    const double horizontal=std::hypot(forward.x,forward.z);
    const bool reliable=horizontal>=.2&&up.y>.1f;
    const Vec3 target=reliable?Vec3{float(-forward.z/horizontal),0,float(forward.x/horizontal)}:InitialShoulderRight(q);
    if(!history.heading.known){history.heading.right=target;history.heading.known=true;}
    else if(reliable){
        const Vec3 old=history.heading.right;
        const double delta=std::atan2(double(old.x)*target.z-double(old.z)*target.x,double(old.x)*target.x+double(old.z)*target.z);
        const double cone=(std::isfinite(yawFreeDeg)?std::clamp(yawFreeDeg,0.f,60.f):15.f)*3.14159265358979/180;
        const double step=delta-std::clamp(delta,-cone,cone);
        const double c=std::cos(step),s=std::sin(step);
        history.heading.right={float(c*old.x-s*old.z),0,float(s*old.x+c*old.z)};
        // Медленный возврат линии плеч к голове внутри свободной зоны: иначе перекос до yawFree остаётся навсегда (замер видео 21:17: >8° в 81% времени).
        if(dt>0&&std::isfinite(recenterSec)&&recenterSec>0){
            const Vec3 cur=history.heading.right;
            const double rest=std::atan2(double(cur.x)*target.z-double(cur.z)*target.x,double(cur.x)*target.x+double(cur.z)*target.z);
            const double k=rest*(1-std::exp(-dt/std::min(double(recenterSec),60.)));
            const double c2=std::cos(k),s2=std::sin(k);
            history.heading.right={float(c2*cur.x-s2*cur.z),0,float(s2*cur.x+c2*cur.z)};
        }
    }
    const Vec3 neck=head.p+Rotate(q,{0,-neckDownCm*.01f,neckBackCm*.01f});
    for(int h=0;h<2;++h){
        float goal=0;
        if(handOk[h]&&std::isfinite(hands[h].p.x)&&std::isfinite(hands[h].p.y)&&std::isfinite(hands[h].p.z)){
            const float t=std::clamp((hands[h].p.y-neck.y+.10f)/.35f,0.f,1.f);
            goal=(std::isfinite(raiseCm)?std::clamp(raiseCm,0.f,15.f):8.f)*.01f*t*t*(3-2*t);
        }
        history.heading.lift[h]+=float((goal-history.heading.lift[h])*(1-std::exp(-dt/.12)));
    }
}
}
