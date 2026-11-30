#pragma once
#include "shm_protocol.hpp"
#include <cmath>
#include <limits>
namespace mevr {
enum class HapticSubmit {Accepted,Busy,Invalid,NoSession,Exhausted};
enum class HapticDecision {Ignored,Play,Expired,Disabled,Invalid,ContextBlocked};
struct HapticReceive {HapticDecision decision=HapticDecision::Ignored;HapticCmd command{};HapticAck ack{};};
namespace haptic_delivery_detail {
inline bool ValidTtl(uint64_t ttl){return ttl>=1&&ttl<=5000;}
inline bool Fresh(uint64_t created,uint64_t now,uint64_t ttl){return now>=created&&now-created<=ttl;}
inline bool Valid(const HapticCmd& command){return (command.mask&3u)!=0&&std::isfinite(command.amp)&&command.amp>0&&std::isfinite(command.ms)&&command.ms>0;}
}
// One owner per endpoint. Wire/clock/session negotiation is the adapter's job.
// A retained slot gives backpressure; upstream bounded FIFO is separate.
class HapticPublisher {
public:
 explicit HapticPublisher(uint64_t ttlMs=250):ttl_(ttlMs){}
 HapticPublisher(const HapticPublisher&)=delete;HapticPublisher& operator=(const HapticPublisher&)=delete;
 HapticPublisher(HapticPublisher&&)=delete;HapticPublisher& operator=(HapticPublisher&&)=delete;
 void Begin(uint64_t epoch){if(epoch==epoch_)return;epoch_=epoch;lastOrdinal_=0;pending_={};published_=false;}
 HapticSubmit Submit(const HapticCmd& command,uint64_t createdMs){
  if(!epoch_)return HapticSubmit::NoSession;
  if(!haptic_delivery_detail::ValidTtl(ttl_)||!haptic_delivery_detail::Valid(command))return HapticSubmit::Invalid;
  if(pending_.ordinal)return HapticSubmit::Busy;
  if(lastOrdinal_==(std::numeric_limits<uint64_t>::max)())return HapticSubmit::Exhausted;
  pending_={epoch_,++lastOrdinal_,createdMs,command};published_=false;return HapticSubmit::Accepted;
 }
 HapticPacket Poll(uint64_t now,HapticAck ack={}){
  if(pending_.ordinal&&published_&&ack.epoch==epoch_&&ack.ordinal==pending_.ordinal){pending_={};published_=false;}
  if(pending_.ordinal&&!haptic_delivery_detail::Fresh(pending_.createdMs,now,ttl_)){pending_={};published_=false;++expired_;}
  if(pending_.ordinal)published_=true;
  return pending_;
 }
 uint64_t ExpiredEvents() const{return expired_;}
 // Consumer only. Preserve epoch/ordinal: a late old ack must not match its successor.
 bool CancelPending(){const bool had=pending_.ordinal!=0;pending_={};published_=false;return had;}
private:
 uint64_t ttl_=250,epoch_=0,lastOrdinal_=0,expired_=0;HapticPacket pending_{};bool published_=false;
};
class HapticReceiver {
public:
 explicit HapticReceiver(uint64_t ttlMs=250):ttl_(ttlMs){}
 HapticReceiver(const HapticReceiver&)=delete;HapticReceiver& operator=(const HapticReceiver&)=delete;
 HapticReceiver(HapticReceiver&&)=delete;HapticReceiver& operator=(HapticReceiver&&)=delete;
 void Begin(uint64_t epoch){if(epoch==epoch_)return;epoch_=epoch;lastOrdinal_=0;haveBarrier_=false;}
 // Ack means a decision was consumed, not hardware completion. Disabled/stale
 // events are acknowledged to prevent replay when focus/settings return.
 // Context is caller-validated independently. Rejection must not pretend XR
 // focus was lost, or the recovery barrier would drop fresh-context events.
 HapticReceive Consume(const HapticPacket& packet,uint64_t now,bool focused=true,bool enabled=true,bool contextAllowed=true){
  HapticReceive out;out.ack={epoch_,lastOrdinal_};
  const bool allowed=focused&&enabled;
  if(!allowed)blocked_=true;
  else if(blocked_){barrier_=now;haveBarrier_=true;blocked_=false;}
  if(!epoch_||!haptic_delivery_detail::ValidTtl(ttl_)||packet.epoch!=epoch_||!packet.ordinal||packet.ordinal<=lastOrdinal_)return out;
  lastOrdinal_=packet.ordinal;out.ack.ordinal=lastOrdinal_;
  if(!haptic_delivery_detail::Fresh(packet.createdMs,now,ttl_))out.decision=HapticDecision::Expired;
  else if(!haptic_delivery_detail::Valid(packet.command))out.decision=HapticDecision::Invalid;
  else if(!allowed||(haveBarrier_&&packet.createdMs<=barrier_))out.decision=HapticDecision::Disabled;
  else if(!contextAllowed)out.decision=HapticDecision::ContextBlocked;
  else {out.decision=HapticDecision::Play;out.command=packet.command;}
  return out;
 }
private:
 uint64_t ttl_=250,epoch_=0,lastOrdinal_=0,barrier_=0;bool blocked_=false,haveBarrier_=false;
};
}
