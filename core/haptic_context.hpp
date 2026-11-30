#pragma once
#include <cstdint>
namespace mevr {
struct HapticContextLease {uint64_t generation=0,observedMs=0;bool eligible=false;};
struct HapticContextUpdate {bool allowed=false,cancel=false;uint64_t generation=0;};
// Opt-in consumer policy. Host session and successful-producer lease are trusted inputs.
class HapticContextGate {
public:
 explicit HapticContextGate(uint64_t ttlMs=250):ttl_(ttlMs){}
 HapticContextGate(const HapticContextGate&)=delete;HapticContextGate& operator=(const HapticContextGate&)=delete;
 HapticContextGate(HapticContextGate&&)=delete;HapticContextGate& operator=(HapticContextGate&&)=delete;
 // Caller performs a returned cancel before applying any new-session command.
 bool Begin(uint64_t hostSession){
  if(hostSession==session_)return false;
  const bool cancel=allowed_;session_=hostSession;generation_=stamp_=retired_=lastNow_=0;
  allowed_=eligible_=haveNow_=false;return cancel;
 }
 // Pump every loop, including an explicitly missing/invalid producer snapshot.
 HapticContextUpdate Update(HapticContextLease lease,uint64_t now){
  const bool wasAllowed=allowed_;const uint64_t previous=generation_;
  if(!session_||ttl_<1||ttl_>5000)return Retire();
  if(haveNow_&&now<lastNow_)return Retire();
  lastNow_=now;haveNow_=true;
  if(!lease.generation)return Retire();
  // Rejected future data retires its context but must not poison accepted time.
  if(lease.generation>=generation_&&lease.observedMs>now){
   generation_=lease.generation;eligible_=false;return Retire();
  }
  if(lease.generation>generation_){
   if(generation_&&lease.observedMs<stamp_){generation_=lease.generation;eligible_=false;return Retire();}
   generation_=lease.generation;stamp_=lease.observedMs;eligible_=lease.eligible;
  }
  else if(lease.generation==generation_){
   if(lease.observedMs>stamp_){stamp_=lease.observedMs;eligible_=lease.eligible;}
   else if(lease.observedMs==stamp_)eligible_=eligible_&&lease.eligible;
  }
  // Older generation/stamp cannot refresh the accepted lease.
  const bool fresh=now>=stamp_&&now-stamp_<=ttl_;
  if(!eligible_||!fresh){if(generation_>retired_)retired_=generation_;}
  allowed_=generation_>retired_&&eligible_&&fresh;
  return {allowed_,wasAllowed&&(!allowed_||generation_!=previous),generation_};
 }
 bool Allows(uint64_t eventGeneration)const{return allowed_&&eventGeneration==generation_;}
private:
 HapticContextUpdate Retire(){
  const bool cancel=allowed_;allowed_=false;if(generation_>retired_)retired_=generation_;
  return {false,cancel,generation_};
 }
 uint64_t ttl_=250,session_=0,generation_=0,stamp_=0,retired_=0,lastNow_=0;
 bool allowed_=false,eligible_=false,haveNow_=false;
};
}
