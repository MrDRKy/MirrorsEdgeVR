#pragma once
#include "haptic_context.hpp"
#include <algorithm>
#include <limits>
namespace mevr {
struct HapticContextKey {uint32_t pawn=0,pawnIndex=0,pawnClass=0,world=0,worldIndex=0,worldClass=0;};
struct HapticContextObservation {uint64_t session=0;HapticContextLease lease{};};
// Producer only. Key is an observed tuple, never an invented engine serial.
class HapticContextTracker {
public:
 explicit HapticContextTracker(uint64_t ttlMs=250):ttl_(ttlMs){}
 HapticContextTracker(const HapticContextTracker&)=delete;HapticContextTracker& operator=(const HapticContextTracker&)=delete;
 HapticContextTracker(HapticContextTracker&&)=delete;HapticContextTracker& operator=(HapticContextTracker&&)=delete;
 HapticContextObservation Observe(uint64_t session,uint64_t floor,HapticContextKey key,bool requested,uint64_t now){
  if(!session){
   seen_=eligible_=false;AdvanceTime(now);current_={0,{0,now,false}};return current_;
  }
  if(session!=session_){
   session_=session;generation_=lastMs_=0;key_={};seen_=eligible_=exhausted_=haveTime_=false;
  }
  const bool validTtl=ttl_>=1&&ttl_<=5000;
  const bool validTime=!haveTime_||now>=lastMs_;
  const bool gap=haveTime_&&validTime&&validTtl&&now-lastMs_>ttl_;
  bool allowed=requested&&key.pawn&&key.pawnClass&&key.world&&key.worldClass&&validTtl&&validTime&&!exhausted_;
  if(!exhausted_&&(!seen_||!Same(key,key_)||allowed!=eligible_||gap||floor>=generation_)){
   const uint64_t previous=(std::max)(generation_,floor);
   if(previous==(std::numeric_limits<uint64_t>::max)()){generation_=previous;exhausted_=true;allowed=false;}
   else generation_=previous+1;
  }
  if(exhausted_)allowed=false;
  key_=key;eligible_=allowed;seen_=true;AdvanceTime(now);
  current_={session_,{generation_,now,allowed}};return current_;
 }
 HapticContextObservation Current()const{return current_;}
private:
 static bool Same(HapticContextKey a,HapticContextKey b){
  return a.pawn==b.pawn&&a.pawnIndex==b.pawnIndex&&a.pawnClass==b.pawnClass&&a.world==b.world&&a.worldIndex==b.worldIndex&&a.worldClass==b.worldClass;
 }
 void AdvanceTime(uint64_t now){if(!haveTime_||now>lastMs_)lastMs_=now;haveTime_=true;}
 uint64_t ttl_=250,session_=0,generation_=0,lastMs_=0;HapticContextKey key_{};HapticContextObservation current_{};
 bool seen_=false,eligible_=false,exhausted_=false,haveTime_=false;
};
}
