#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <atomic>
#include <algorithm>
#include <cmath>
#include "../core/haptic_sender.hpp"
namespace mevr_game {
// Private v5 proposal. Exactly one Fire producer and one Present consumer.
class HapticOut {
public:
 static bool FireAt(uint32_t mask,float amp,float ms,uint64_t createdMs){
  const uint64_t epoch=epoch_.load(std::memory_order_acquire);
  mask&=3u;if(!epoch||!mask||!std::isfinite(amp)||!std::isfinite(ms)||amp<=0||ms<=0)return false;
  Claim(producerThread_,wrongProducer_);
  const mevr::HapticCmd command{seq_.fetch_add(1,std::memory_order_relaxed)+1,mask,std::clamp(amp,0.f,1.f),ms};
  return sender_.Enqueue({epoch,createdMs,command});
 }
 static void Fire(uint32_t mask,float amp,float ms){(void)FireAt(mask,amp,ms,GetTickCount64());}
 static mevr::HapticPacket Read(uint64_t epoch,mevr::HapticAck ack,uint64_t now){
  Claim(consumerThread_,wrongConsumer_);
  sender_.Begin(epoch);epoch_.store(epoch,std::memory_order_release);return sender_.Poll(now,ack);
 }
 static uint32_t RejectedPushAttempts(){return sender_.QueueRejectedPushAttempts();}
 static uint32_t WrongProducerAttempts(){return wrongProducer_.load(std::memory_order_relaxed);}
 static uint32_t WrongConsumerAttempts(){return wrongConsumer_.load(std::memory_order_relaxed);}
private:
 // В ME поток Present/Tick меняется при смене уровня и выходе в меню (поток отрисовки пересоздаётся): смену потока принимаем и только считаем,
 // иначе после первой смены все команды вибрации отбрасываются навсегда (так было в первом внедрении wire v5). Вызовы одного вида не параллельны:
 // Present и игровой тик сериализуются устройством/движком.
 static void Claim(std::atomic<DWORD>& owner,std::atomic<uint32_t>& migrations){
  const DWORD here=GetCurrentThreadId(),cur=owner.load(std::memory_order_relaxed);
  if(cur!=here){if(cur)migrations.fetch_add(1,std::memory_order_relaxed);owner.store(here,std::memory_order_relaxed);}
 }
 static inline std::atomic<DWORD> producerThread_{0},consumerThread_{0};
 static inline std::atomic<uint32_t> wrongProducer_{0},wrongConsumer_{0};
 static inline mevr::HapticSender<32> sender_;
 static inline std::atomic<uint64_t> epoch_{0};static inline std::atomic<uint32_t> seq_{0};
};
}
