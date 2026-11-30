#pragma once
// A single near-vertical dominant wall defines a rotated coordinate frame.
// All inputs/outputs are already Traversal world metres (C4 runs first).
// Reframing is explicit and transactional; hidden Traversal state is owned by its adapter.
#include "ue_to_trav.hpp"
#include <cstddef>

namespace mevr::local {
using coord::Vec;
struct Frame {
    Vec origin{};
    Vec x{1,0,0}; // wall outward normal, projected onto horizontal plane
    Vec z{0,0,1}; // x cross up; preserves gravity and handedness
    bool Valid() const {
        return coord::Finite(origin)&&coord::Finite(x)&&coord::Finite(z)&&
            std::fabs(x.y)<1e-10&&std::fabs(z.y)<1e-10&&
            std::fabs(coord::Dot(x,x)-1)<1e-9&&std::fabs(coord::Dot(z,z)-1)<1e-9&&
            std::fabs(coord::Dot(x,z))<1e-9&&std::fabs(z.x+x.z)<1e-9&&std::fabs(z.z-x.x)<1e-9;
    }
    Vec ToLocalVector(Vec world) const { return {coord::Dot(world,x),world.y,coord::Dot(world,z)}; }
    Vec ToWorldVector(Vec local) const { return {x.x*local.x+z.x*local.z,local.y,x.z*local.x+z.z*local.z}; }
    Vec ToLocalPoint(Vec world) const { return ToLocalVector(coord::Sub(world,origin)); }
    Vec ToWorldPoint(Vec local) const { return coord::Add(ToWorldVector(local),origin); }
};
inline bool WallNormal(Vec n,Vec& out,double maxVertical=.25) {
    Vec unit;
    if(!std::isfinite(maxVertical)||maxVertical<0||maxVertical>=1||!coord::Unit(n,unit)||
       std::fabs(unit.y)>maxVertical) return false;
    return coord::Unit(Vec{unit.x,0,unit.z},out);
}
inline bool Make(Vec origin,Vec normal,Frame& out,double maxVertical=.25) {
    Vec x;
    if(!coord::Finite(origin)||!WallNormal(normal,x,maxVertical)) return false;
    Frame f{origin,x,{-x.z,0,x.x}};
    if(!f.Valid()) return false;
    out=f; return true;
}
struct WallSample { Vec normal; double weight=1; };
// Bounded support voting; opposite-facing walls form different groups. Earliest wins an exact tie.
// clusterCos=cos(15deg) by default; this is a sensor parameter, not a movement/comfort setting.
inline bool Dominant(const WallSample* samples,std::size_t count,Vec& out,
                     double clusterCos=.9659258262890683,double maxVertical=.25) {
    if(!samples||count==0||count>32||!std::isfinite(clusterCos)||clusterCos<=0||clusterCos>1) return false;
    Vec normals[32]{}; bool valid[32]{};
    double maxWeight=0;
    for(std::size_t i=0;i<count;++i) {
        valid[i]=std::isfinite(samples[i].weight)&&samples[i].weight>0&&WallNormal(samples[i].normal,normals[i],maxVertical);
        if(valid[i]&&samples[i].weight>maxWeight) maxWeight=samples[i].weight;
    }
    if(maxWeight==0) return false;
    double best=-1; Vec selected{};
    for(std::size_t i=0;i<count;++i) {
        if(!valid[i]) continue;
        double score=0; Vec sum{};
        for(std::size_t j=0;j<count;++j) if(valid[j]&&coord::Dot(normals[i],normals[j])>=clusterCos) {
            const double w=samples[j].weight/maxWeight; // avoids overflow of finite huge weights
            score+=w; sum=coord::Add(sum,coord::Scale(normals[j],w));
        }
        if(score>best) { Vec unit; if(coord::Unit(sum,unit)) { best=score; selected=unit; } }
    }
    if(best<0) return false;
    out=selected; return true;
}
// Caller translates Traversal::mode(), climbing, holding and rope state to this gate.
// Mode::Free alone is insufficient: a rope/grab may still retain world-space anchors.
struct Gate { bool freeMode=false, climbing=false, holding=false, ropeActive=false, hookCaptured=false; };
struct BodyState { Vec centre,velocity; }; // y is centre (body.c), NOT baseY/renderRig offset
enum class SwitchResult { Applied, Unchanged, Busy, Invalid };
inline SwitchResult Reframe(Frame& current,const Frame& next,BodyState& state,const Gate& gate) {
    if(!gate.freeMode||gate.climbing||gate.holding||gate.ropeActive||gate.hookCaptured) return SwitchResult::Busy;
    if(!current.Valid()||!next.Valid()||!coord::Finite(state.centre)||!coord::Finite(state.velocity)) return SwitchResult::Invalid;
    const Vec worldP=current.ToWorldPoint(state.centre),worldV=current.ToWorldVector(state.velocity);
    const BodyState rebased{next.ToLocalPoint(worldP),next.ToLocalVector(worldV)};
    if(!coord::Finite(worldP)||!coord::Finite(worldV)||!coord::Finite(rebased.centre)||!coord::Finite(rebased.velocity)) return SwitchResult::Invalid;
    // Exact identity only; angular hysteresis belongs to the sensor owner, no hidden reset of timers.
    const bool same=current.origin.x==next.origin.x&&current.origin.y==next.origin.y&&current.origin.z==next.origin.z&&
                    current.x.x==next.x.x&&current.x.z==next.x.z;
    if(same) return SwitchResult::Unchanged;
    current=next; state=rebased; return SwitchResult::Applied;
}
inline SwitchResult SwitchWall(Frame& current,Vec origin,Vec dominantNormal,BodyState& state,const Gate& gate) {
    if(!gate.freeMode||gate.climbing||gate.holding||gate.ropeActive||gate.hookCaptured) return SwitchResult::Busy;
    Frame next;
    if(!Make(origin,dominantNormal,next)) return SwitchResult::Invalid;
    return Reframe(current,next,state,gate);
}
} // namespace mevr::local
