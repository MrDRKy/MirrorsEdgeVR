#pragma once
#include "mevr_math.hpp"
#include <cstdint>
#include <cmath>
#include <array>
namespace mevr {
struct WatchIntentConfig {
 double holdSeconds=.5,rearmSeconds=.2,minDistance=.15,maxDistance=.65;
 double minHeight=-.35,maxHeight=.2,palmCos=.7071067811865476,gazeCos=.5,maxGapSeconds=.1;
};
struct WatchIntentHand {Vec3 position{},palmNormal{};bool positionTracked=false,orientationTracked=false;};
struct WatchIntentIn {
 double time=0;uint64_t generation=0;bool eligible=false,focused=false,headTracked=false;
 Vec3 headPosition{},headForward{0,0,-1};WatchIntentHand hand[2];
};
struct WatchIntentOut {bool request=false;int hand=-1;};
class WatchIntent {
public:
 explicit WatchIntent(WatchIntentConfig config={}):config_(config){}
 void Reset() {known_=false;time_=0;generation_=0;ClearStates();}
 // Opt-in pure policy. No controller-axis inference, UI calls or tutorial notifications.
 WatchIntentOut Update(const WatchIntentIn& in) {
  WatchIntentOut out;
  if(!ValidConfig() || !std::isfinite(in.time) || in.time<0){Reset();return out;}
  if(!known_ || in.generation!=generation_ || in.time<time_ || in.time-time_>config_.maxGapSeconds)ClearStates();
  known_=true;time_=in.time;generation_=in.generation;
  Direction forward;
  if(!in.eligible || !in.focused || !in.headTracked || !Finite(in.headPosition) || !Unit(in.headForward,forward)){ClearStates();return out;}
  for(int h=0;h<2;++h){
   auto& state=state_[h];const auto& hand=in.hand[h];Direction palm;
   if(!hand.positionTracked || !hand.orientationTracked || !Finite(hand.position) || !Unit(hand.palmNormal,palm)){state=State{};continue;}
   const double dx=double(hand.position.x)-in.headPosition.x,dy=double(hand.position.y)-in.headPosition.y,dz=double(hand.position.z)-in.headPosition.z;
   const double distance=std::hypot(dx,dy,dz);
   const bool geometry=distance>0 && distance>=config_.minDistance && distance<=config_.maxDistance && dy>=config_.minHeight && dy<=config_.maxHeight;
   const bool pose=geometry && (forward.x*dx+forward.y*dy+forward.z*dz)/distance>=config_.gazeCos
     && -(palm.x*dx+palm.y*dy+palm.z*dz)/distance>=config_.palmCos;
   if(!pose){
    state.holding=false;
    if(!state.neutral){state.neutral=true;state.neutralSince=in.time;}
    if(in.time-state.neutralSince>=config_.rearmSeconds)state.armed=true;
    continue;
   }
   state.neutral=false;
   if(!state.armed){state.holding=false;continue;}
   if(!state.holding){state.holding=true;state.holdSince=in.time;}
   if(in.time-state.holdSince>=config_.holdSeconds && !out.request){out.request=true;out.hand=h;}
  }
  if(out.request)ClearStates();
  return out;
 }
private:
 struct State {bool armed=false,holding=false,neutral=false;double holdSince=0,neutralSince=0;};
 struct Direction {double x=0,y=0,z=0;};
 static bool Finite(const Vec3& v){return std::isfinite(v.x)&&std::isfinite(v.y)&&std::isfinite(v.z);}
 static bool Unit(const Vec3& v,Direction& out){
  if(!Finite(v))return false;const double length=std::hypot(double(v.x),double(v.y),double(v.z));
  if(!(length>1e-9))return false;out={v.x/length,v.y/length,v.z/length};return true;
 }
 bool ValidConfig() const {
  const auto& c=config_;
  for(double value:{c.holdSeconds,c.rearmSeconds,c.minDistance,c.maxDistance,c.minHeight,c.maxHeight,c.palmCos,c.gazeCos,c.maxGapSeconds})if(!std::isfinite(value))return false;
  return c.holdSeconds>0 && c.rearmSeconds>=0 && c.minDistance>=0 && c.maxDistance>c.minDistance && c.maxHeight>=c.minHeight
    && c.palmCos>=-1 && c.palmCos<=1 && c.gazeCos>=-1 && c.gazeCos<=1 && c.maxGapSeconds>0;
 }
 void ClearStates(){for(auto& state:state_)state=State{};}
 WatchIntentConfig config_;std::array<State,2> state_{};bool known_=false;double time_=0;uint64_t generation_=0;
};
}
