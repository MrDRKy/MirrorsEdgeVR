#pragma once
#include "shm_protocol.hpp"
#include <atomic>
#include <array>
#include <cstddef>
#include <type_traits>
namespace mevr {
// Exactly one producer and one consumer. A slot is owned by the writer until
// release publication, and by the reader until release retirement. No live reset.
template<std::size_t Capacity=32,class Command=HapticCmd> class HapticQueue {
 static_assert(Capacity>=2 && Capacity<=(1u<<20) && (Capacity&(Capacity-1))==0,"power-of-two capacity required");
 static_assert(std::atomic<uint32_t>::is_always_lock_free,"lock-free 32-bit counters required");
 static_assert(std::is_trivially_copyable<Command>::value&&std::is_trivially_copy_assignable<Command>::value,"trivial payload copy required");
public:
 HapticQueue()=default;
 HapticQueue(const HapticQueue&)=delete;HapticQueue& operator=(const HapticQueue&)=delete;
 HapticQueue(HapticQueue&&)=delete;HapticQueue& operator=(HapticQueue&&)=delete;
 bool Push(const Command& command) {
  const uint32_t write=write_.load(std::memory_order_relaxed);
  if(uint32_t(write-read_.load(std::memory_order_acquire))==Capacity){rejected_.fetch_add(1,std::memory_order_relaxed);return false;}
  slots_[write&(Capacity-1)]=command;
  write_.store(write+1,std::memory_order_release);return true;
 }
 bool Pop(Command& out) {
  const uint32_t read=read_.load(std::memory_order_relaxed);
  if(read==write_.load(std::memory_order_acquire))return false;
  out=slots_[read&(Capacity-1)];read_.store(read+1,std::memory_order_release);return true;
 }
 uint32_t RejectedPushAttempts() const {return rejected_.load(std::memory_order_relaxed);}
private:
 std::array<Command,Capacity> slots_{};
 alignas(64) std::atomic<uint32_t> write_{0};
 alignas(64) std::atomic<uint32_t> read_{0};
 std::atomic<uint32_t> rejected_{0};
};
}
