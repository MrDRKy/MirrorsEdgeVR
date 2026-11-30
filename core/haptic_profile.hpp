#pragma once
#include "shm_protocol.hpp"
#include <algorithm>
#include <cmath>
namespace mevr {
enum class HapticCueEvent {Grab,Land,Damage,Roll,Slide,Run};
// Base amplitudes only. Host gain, sequence/time and lifecycle belong to callers.
// Opt-in: bind a menu switch before using this experimental feel profile.
inline HapticCmd HapticCue(HapticCueEvent event,float value=0,uint32_t handMask=3,bool enabled=false){
 if(!enabled||!handMask||(handMask&~3u))return {};
 float amp=0,ms=0;
 switch(event){
 case HapticCueEvent::Grab:amp=1;ms=160;break;
 case HapticCueEvent::Land:
  if(!std::isfinite(value)||value<0)return {};
  amp=static_cast<float>(std::clamp(double(value)/8.,.5,1.));
  ms=80.f+static_cast<float>(std::clamp(double(value)*14.,0.,180.));break;
 case HapticCueEvent::Damage:
  if(!std::isfinite(value)||value<=0)return {};
  amp=static_cast<float>(std::min(1.,.6+double(value)/40.));ms=280;break;
 case HapticCueEvent::Roll:amp=.85f;ms=180;break;
 case HapticCueEvent::Slide:amp=.35f;ms=100;break;
 default:return {};
 }
 return {0,handMask,amp,ms};
}
}
