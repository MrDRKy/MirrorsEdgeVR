#pragma once
#include "autoplay_route.hpp"
#include <algorithm>
namespace mevr {
struct AutoplayWalkToCp106Out {
 enum class State { WaitBaseline, Walk, Settling, Arrived, Failed };
 enum class Failure { None, Invalid, Stale, NoProgress, Timeout, PawnChanged, Corridor, Support, Overshoot, Stall, Cancel };
 State state=State::WaitBaseline; Failure failure=Failure::None; double stickX=0,stickY=0; bool neutral=true;
};
inline const char* AutoplayWalkToCp106FailureName(AutoplayWalkToCp106Out::Failure f){using F=AutoplayWalkToCp106Out::Failure;switch(f){case F::Invalid:return "invalid";case F::Stale:return "stale";case F::NoProgress:return "obs-no-progress";case F::Timeout:return "timeout";case F::PawnChanged:return "pawn-change";case F::Corridor:return "corridor";case F::Support:return "support";case F::Overshoot:return "overshoot";case F::Stall:return "stall";case F::Cancel:return "cancel";default:return "none";}}
class AutoplayWalkToCp106 {
public:
 using Out=AutoplayWalkToCp106Out;using State=Out::State;using Failure=Out::Failure;
 struct Baseline { bool valid=false;double x=0,z=0,feet=0,centerZ=0,halfH=0;uint8_t phys=0,move=0; };
 Baseline GetBaseline()const{return {baseline_,baseX_,baseZ_,baseFeet_,baseCenter_,baseHalfH_,basePhys_,baseMove_};}
 Out Step(const AutoplayRouteObs&o,uint64_t now,bool goHeld,bool ready,double hx,double hz){
  if(terminal_)return Output();
  if(!goHeld)return Fail(Failure::Cancel);
  if(now<o.stampMs||now-o.stampMs>100)return Fail(Failure::Stale);
  if(!ready||!o.valid||!o.gameplay||!o.puppet||!o.pawn||!Finite(o))return Fail(Failure::Invalid);
  if(!started_){started_=true;startMs_=lastProgressMs_=phaseMs_=now;pawn_=o.pawn;}
  if(o.pawn!=pawn_)return Fail(Failure::PawnChanged);
  if(now-startMs_>25000)return Fail(Failure::Timeout);
  if(!o.headingValid||!std::isfinite(hx)||!std::isfinite(hz))return Fail(Failure::Invalid);
  double hn=std::hypot(hx,hz);if(!(hn>.8&&hn<1.2))return Fail(Failure::Invalid);hx/=hn;hz/=hn;
  if(o.seq<=lastSeq_){if(now-lastUniqueMs_>100)return Fail(Failure::NoProgress);return Output();}
  if(lastSeq_&&now-lastUniqueMs_>100)return Fail(Failure::NoProgress);
  lastSeq_=o.seq;lastUniqueMs_=now;
  const double hs=std::hypot(o.vx,o.vz), speed=std::hypot(hs,o.vy);
  if(state_==State::WaitBaseline){
   if(speed>=.15){baseCount_=0;return Output();}
   if(baseCount_&&(std::fabs(o.x-baseX_)>.03||std::fabs(o.z-baseZ_)>.03||std::fabs(o.feet-baseFeet_)>.03||std::fabs(o.centerZ-baseCenter_)>.03||std::fabs(o.halfH-baseHalfH_)>.01||o.phys!=basePhys_||o.move!=baseMove_)){baseCount_=0;return Output();}
   if(!baseCount_){baseX_=o.x;baseZ_=o.z;baseFeet_=o.feet;baseCenter_=o.centerZ;baseHalfH_=o.halfH;basePhys_=o.phys;baseMove_=o.move;}
   if(++baseCount_>=3){baseline_=true;Transition(State::Walk,now);targetDx_=kTargetX-baseX_;targetDz_=kTargetZ-baseZ_;targetDistance_=std::hypot(targetDx_,targetDz_);if(!(targetDistance_>2.5&&targetDistance_<100))return Fail(Failure::Invalid);dirX_=targetDx_/targetDistance_;dirZ_=targetDz_/targetDistance_;bestDistance_=targetDistance_;}
   return Output();
  }
  if(std::fabs(o.feet-baseFeet_)>.06||std::fabs(o.centerZ-baseCenter_)>.06||std::fabs(o.halfH-baseHalfH_)>.01||o.phys!=basePhys_||o.move!=baseMove_||std::fabs(o.vy)>.15)return Fail(Failure::Support);
  const double dx=o.x-baseX_,dz=o.z-baseZ_,along=dx*dirX_+dz*dirZ_,side=std::fabs(dx*dirZ_-dz*dirX_);
  if(side>1.5||along<-.5)return Fail(Failure::Corridor);
  if(along>targetDistance_+2.5)return Fail(Failure::Overshoot);
  const double tx=kTargetX-o.x,tz=kTargetZ-o.z,dist=std::hypot(tx,tz);
  if(dist<bestDistance_-.10){bestDistance_=dist;lastProgressMs_=now;}
  if(state_==State::Walk&&now-lastProgressMs_>=2000)return Fail(Failure::Stall);
  if(state_==State::Walk&&dist<=2.5){Transition(State::Settling,now);settleCount_=0;stickX_=stickY_=0;}
  if(state_==State::Settling){if(now-phaseMs_>5000)return Fail(Failure::Timeout);if(dist>2.5)return Fail(Failure::Corridor);if(hs<.15&&std::fabs(o.vy)<.15)++settleCount_;else settleCount_=0;if(settleCount_>=3){Transition(State::Arrived,now);terminal_=true;}return Output();}
  if(state_==State::Walk){
   double ux=tx/dist,uz=tz/dist;const double rightX=-hz,rightZ=hx;
   const double desiredY=ux*hx+uz*hz,desiredX=ux*rightX+uz*rightZ;
   const double mag=std::min(.65,std::max(.08,dist*.28));double dxs=desiredX*mag-stickX_,dys=desiredY*mag-stickY_;double change=std::hypot(dxs,dys);if(change>.08){dxs*=.08/change;dys*=.08/change;}stickX_+=dxs;stickY_+=dys;const double outMag=std::hypot(stickX_,stickY_);if(outMag>.65){stickX_*=.65/outMag;stickY_*=.65/outMag;}
  }
  return Output();
 }
private:
 // UE actor (-2834,-7969,5910) uu -> Traversal (UE.y/100,-UE.x/100).
 static constexpr double kTargetX=-79.69,kTargetZ=28.34;
 static bool Finite(const AutoplayRouteObs&o){return std::isfinite(o.x)&&std::isfinite(o.feet)&&std::isfinite(o.z)&&std::isfinite(o.vx)&&std::isfinite(o.vy)&&std::isfinite(o.vz)&&std::isfinite(o.centerZ)&&std::isfinite(o.halfH)&&o.halfH>0;}
 Out Output()const{Out r;r.state=state_;r.failure=failure_;r.neutral=state_!=State::Walk;if(state_==State::Walk){r.stickX=stickX_;r.stickY=stickY_;}return r;}
 Out Fail(Failure f){terminal_=true;state_=State::Failed;failure_=f;stickX_=stickY_=0;return Output();}
 void Transition(State s,uint64_t now){state_=s;phaseMs_=now;}
 State state_=State::WaitBaseline;Failure failure_=Failure::None;bool started_=false,terminal_=false,baseline_=false;uint64_t startMs_=0,phaseMs_=0,lastSeq_=0,lastUniqueMs_=0,lastProgressMs_=0,pawn_=0;unsigned baseCount_=0,settleCount_=0;double baseX_=0,baseZ_=0,baseFeet_=0,baseCenter_=0,baseHalfH_=0,targetDx_=0,targetDz_=0,targetDistance_=0,dirX_=0,dirZ_=0,bestDistance_=0,stickX_=0,stickY_=0;uint8_t basePhys_=0,baseMove_=0;
};
}
