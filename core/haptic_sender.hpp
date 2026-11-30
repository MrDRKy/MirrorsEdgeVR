#pragma once
#include "haptic_delivery.hpp"
#include "haptic_queue.hpp"
#include "haptic_context.hpp"
namespace mevr {
struct HapticEvent {uint64_t epoch=0,createdMs=0;HapticCmd command{};uint64_t contextGeneration=0;};
struct HapticContextPacket {HapticPacket packet{};uint64_t generation=0;};
template<std::size_t Capacity=32> class HapticSender {
public:
 explicit HapticSender(uint64_t ttlMs=250):publisher_(ttlMs){}
 // Consumer only. Never reset a live SPSC queue: epoch travels with each event.
 void Begin(uint64_t epoch){
  if(epoch!=epoch_&&contextEnabled_){contextGeneration_=0;contextAllowed_=false;}
  epoch_=epoch;publisher_.Begin(epoch);
 }
 // Producer only. Caller captures original monotonic time and negotiated epoch.
 bool Enqueue(const HapticEvent& event){return queue_.Push(event);}
 HapticPacket Poll(uint64_t now,HapticAck ack={}){
  if(contextEnabled_&&!contextAllowed_)publisher_.CancelPending();
  auto packet=publisher_.Poll(now,ack);if(packet.ordinal)return packet;
  HapticEvent event;
  for(std::size_t n=0;n<Capacity&&queue_.Pop(event);++n){
   if(!epoch_||event.epoch!=epoch_){++discardedEpoch_;continue;}
   if(contextEnabled_&&(!contextAllowed_||event.contextGeneration!=contextGeneration_)){++discardedContext_;continue;}
   if(publisher_.Submit(event.command,event.createdMs)!=HapticSubmit::Accepted){++discardedInvalid_;continue;}
   packet=publisher_.Poll(now);if(packet.ordinal)return packet;
  }
  return {};
 }
 uint32_t QueueRejectedPushAttempts() const{return queue_.RejectedPushAttempts();}
 // Consumer only. SetContext cancels old pending before changing its generation;
 // capture the retained packet and its tag together before later gate changes.
 HapticContextPacket PollWithContext(uint64_t now,HapticAck ack={}){
  const auto packet=Poll(now,ack);
  return {packet,packet.ordinal&&contextEnabled_&&contextAllowed_?contextGeneration_:0};
 }
 // Consumer only; queued events remain queued and require their own context filter.
 bool CancelPending(){return publisher_.CancelPending();}
 // Consumer only. The producer captures its own trusted context in each event.
 void SetContext(HapticContextUpdate context){
  const bool allowed=context.allowed&&context.generation!=0;
  if(!contextEnabled_||contextGeneration_!=context.generation||!allowed||context.cancel)publisher_.CancelPending();
  contextEnabled_=true;contextAllowed_=allowed;contextGeneration_=context.generation;
 }
 uint64_t DiscardedContextEvents() const{return discardedContext_;}
 // These diagnostics, like Begin/Poll, belong to the consumer thread.
 uint64_t DiscardedEpochEvents() const{return discardedEpoch_;}
 uint64_t DiscardedInvalidEvents() const{return discardedInvalid_;}
 uint64_t ExpiredEvents() const{return publisher_.ExpiredEvents();}
private:
 HapticQueue<Capacity,HapticEvent> queue_;HapticPublisher publisher_;
 uint64_t epoch_=0,discardedEpoch_=0,discardedInvalid_=0;
 uint64_t contextGeneration_=0,discardedContext_=0;bool contextEnabled_=false,contextAllowed_=false;
};
}
