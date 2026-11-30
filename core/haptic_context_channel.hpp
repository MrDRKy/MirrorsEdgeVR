#pragma once
#include "haptic_context_tracker.hpp"
#include <atomic>
#include <limits>
namespace mevr {
class HapticContextChannel {
public:
 static_assert(std::atomic<uint64_t>::is_always_lock_free,"Context channel requires lock-free uint64 atomics");
 HapticContextChannel()=default;
 HapticContextChannel(const HapticContextChannel&)=delete;HapticContextChannel& operator=(const HapticContextChannel&)=delete;
 HapticContextChannel(HapticContextChannel&&)=delete;HapticContextChannel& operator=(HapticContextChannel&&)=delete;
 // One writer. All fields are SC atomics: no concurrent plain-payload memcpy.
 bool Publish(HapticContextObservation observation){
  const uint64_t sequence=sequence_.load();
  if((sequence&1)||sequence>(std::numeric_limits<uint64_t>::max)()-2)return false;
  sequence_.store(sequence+1);
  session_.store(observation.session);generation_.store(observation.lease.generation);
  observed_.store(observation.lease.observedMs);eligible_.store(observation.lease.eligible?1u:0u);
  sequence_.store(sequence+2);return true;
 }
 // False leaves output unchanged. Caller retains the last coherent lease's TTL.
 bool Read(HapticContextObservation* out)const{
  if(!out)return false;
  for(int attempt=0;attempt<8;++attempt){
   const uint64_t before=sequence_.load();if(!before)return false;if(before&1)continue;
   HapticContextObservation value;
   value.session=session_.load();value.lease.generation=generation_.load();
   value.lease.observedMs=observed_.load();value.lease.eligible=eligible_.load()!=0;
   if(sequence_.load()==before){*out=value;return true;}
  }
  return false;
 }
private:
 std::atomic<uint64_t> sequence_{0},session_{0},generation_{0},observed_{0};std::atomic<uint32_t> eligible_{0};
};
}
