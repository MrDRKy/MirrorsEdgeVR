#pragma once
#include <cmath>
#include <cstdint>
namespace mevr {
struct AutoplayRouteObs {uint64_t seq=0,stampMs=0,pawn=0;double x=0,feet=0,z=0,vx=0,vy=0,vz=0,centerZ=0,halfH=0,headingX=0,headingZ=-1;uint8_t phys=0,move=0;bool valid=false,gameplay=false,puppet=false,headingValid=true;};
struct AutoplayRouteOut {enum class State{WaitBaseline,Walk,StopBeforeJump,Jump,Landing,StopAfterJump,Passed,Failed}state=State::WaitBaseline;enum class Failure{None,Invalid,Stale,NoProgress,Timeout,PawnChanged,Corridor,Support,Observation};double forward=0;bool rawJump=false,neutral=true;Failure failure=Failure::None;};
struct AutoplayRouteBaseline {bool valid=false;double x=0,z=0,centerZ=0,halfH=0,feet=0;uint8_t phys=0,move=0;};
inline const char* AutoplayRouteFailureName(AutoplayRouteOut::Failure f){using F=AutoplayRouteOut::Failure;switch(f){case F::Invalid:return "invalid";case F::Stale:return "stale";case F::NoProgress:return "obs-no-progress";case F::Timeout:return "timeout";case F::PawnChanged:return "pawn-change";case F::Corridor:return "corridor";case F::Support:return "support";case F::Observation:return "observation";default:return "none";}}
class AutoplayRoute {public:
 using State=AutoplayRouteOut::State;
 AutoplayRouteBaseline Baseline()const{return {baselineValid_,baseX_,baseZ_,baseCenter_,baseHalfH_,baseFeet_,basePhys_,baseMove_};}
 AutoplayRouteOut Step(const AutoplayRouteObs&o,uint64_t now,double hx,double hz){
  if(terminal_)return Output();
  if(now<o.stampMs||now-o.stampMs>100)return Fail(AutoplayRouteOut::Failure::Stale);
  if(!o.valid||!o.gameplay||!o.puppet||!o.pawn||!Finite(o))return Fail(AutoplayRouteOut::Failure::Invalid);
  if(!started_){started_=true;startMs_=phaseMs_=now;pawn_=o.pawn;}
  if(o.pawn!=pawn_)return Fail(AutoplayRouteOut::Failure::PawnChanged);
  if(now-startMs_>15000||now-phaseMs_>5000)return Fail(AutoplayRouteOut::Failure::Timeout);
  if(o.seq<=lastSeq_){if(now-lastUniqueMs_>100)return Fail(AutoplayRouteOut::Failure::NoProgress);return Output();}
  if(lastSeq_&&now-lastUniqueMs_>100)return Fail(AutoplayRouteOut::Failure::NoProgress);
  lastSeq_=o.seq;lastUniqueMs_=now;
  const double speed=std::sqrt(o.vx*o.vx+o.vy*o.vy+o.vz*o.vz);
  bool pulse=false;
  if(state_!=State::WaitBaseline){
   const double dx=o.x-baseX_,dz=o.z-baseZ_,along=dx*fx_+dz*fz_,side=std::fabs(dx*fz_-dz*fx_);
   if(side>.25||along>.90||along<-.10)return Fail(AutoplayRouteOut::Failure::Corridor);
   if(state_!=State::Landing&&(std::fabs(o.feet-baseFeet_)>.06||std::fabs(o.halfH-(state_==State::StopAfterJump?landHalfH_:baseHalfH_))>.01||(state_!=State::StopAfterJump&&std::fabs(o.centerZ-baseCenter_)>.06)||o.phys!=basePhys_||o.move!=baseMove_))return Fail(AutoplayRouteOut::Failure::Support);
  }
  switch(state_){
  case State::WaitBaseline:
   if(speed>=.15){baseCount_=0;return Output();}
   if(baseCount_&&(std::fabs(o.centerZ-baseCenter_)>.03||std::fabs(o.halfH-baseHalfH_)>.01||o.phys!=basePhys_||o.move!=baseMove_)){baseCount_=0;return Output();}
   if(!baseCount_){baseX_=o.x;baseZ_=o.z;baseCenter_=o.centerZ;baseHalfH_=o.halfH;baseFeet_=o.feet;basePhys_=o.phys;baseMove_=o.move;}
   if(++baseCount_>=3){fx_=hx;fz_=hz;double n=std::hypot(fx_,fz_);if(!o.headingValid||!std::isfinite(fx_)||!std::isfinite(fz_)||!(n>.5&&n<1.5))return Fail(AutoplayRouteOut::Failure::Invalid);fx_/=n;fz_/=n;baselineValid_=true;Transition(State::Walk,now);}break;
  case State::Walk:{double along=(o.x-baseX_)*fx_+(o.z-baseZ_)*fz_;if(along>=.75){Transition(State::StopBeforeJump,now);stoppedCount_=speed<.15?1:0;}break;}
  case State::StopBeforeJump:
   if(speed<.15)++stoppedCount_;else stoppedCount_=0;
   if(stoppedCount_>=3){Transition(State::Landing,now);pulse=true;}break;
  case State::Landing:
   if(o.vy>.15)sawUpVelocity_=true;
   if(o.centerZ-baseCenter_>=.05){sawCenterRise_=true;if(o.centerZ>peakCenter_)peakCenter_=o.centerZ;}
   if(sawUpVelocity_&&sawCenterRise_&&(o.vy<-.15||o.centerZ<=peakCenter_-.03))sawDescent_=true;
   if(sawUpVelocity_&&sawCenterRise_&&sawDescent_&&std::fabs(o.feet-baseFeet_)<=.06&&std::fabs(o.vy)<.15&&o.phys==basePhys_&&o.move==baseMove_){if(landCount_&&(std::fabs(o.feet-lastLandFeet_)>.015||std::fabs(o.halfH-landHalfH_)>.01))landCount_=0;lastLandFeet_=o.feet;landHalfH_=o.halfH;++landCount_;}else landCount_=0;
   if(landCount_>=3)Transition(State::StopAfterJump,now);break;
  case State::StopAfterJump:
   if(speed<.15)++stoppedCount_;else stoppedCount_=0;
   if(stoppedCount_>=3){Transition(State::Passed,now);terminal_=true;}break;
  default:break;
  }
  return Output(pulse);
 }
private:
 static bool Finite(const AutoplayRouteObs&o){return std::isfinite(o.x)&&std::isfinite(o.feet)&&std::isfinite(o.z)&&std::isfinite(o.vx)&&std::isfinite(o.vy)&&std::isfinite(o.vz)&&std::isfinite(o.centerZ)&&std::isfinite(o.halfH)&&o.halfH>0;}
 AutoplayRouteOut Output(bool pulse=false)const{AutoplayRouteOut r;r.state=state_;r.neutral=state_!=State::Walk;r.forward=state_==State::Walk?.35:0;r.rawJump=pulse;r.failure=failure_;return r;}
 AutoplayRouteOut Fail(AutoplayRouteOut::Failure why){terminal_=true;state_=State::Failed;failure_=why;return Output();}
 void Transition(State s,uint64_t now){state_=s;phaseMs_=now;stoppedCount_=0;}
 State state_=State::WaitBaseline;AutoplayRouteOut::Failure failure_=AutoplayRouteOut::Failure::None;bool started_=false,terminal_=false,sawUpVelocity_=false,sawCenterRise_=false,sawDescent_=false,baselineValid_=false;uint64_t startMs_=0,phaseMs_=0,lastSeq_=0,lastUniqueMs_=0,pawn_=0;unsigned baseCount_=0,stoppedCount_=0,landCount_=0;double baseX_=0,baseZ_=0,baseCenter_=0,baseHalfH_=0,baseFeet_=0,landHalfH_=0,peakCenter_=0,fx_=0,fz_=0,lastLandFeet_=0;uint8_t basePhys_=0,baseMove_=0;
};
}


