#include "harness.hpp"
#include "../core/haptic_queue.hpp"
#include <thread>
#include <chrono>
#include <type_traits>
using namespace mevr;
namespace {
HapticCmd Tagged(uint32_t seq) {return {seq,(seq%3)+1,float((seq%100)+1)/100.f,float((seq%500)+1)};}
bool SamePulse(const HapticCmd& a,const HapticCmd& b){return a.seq==b.seq&&a.mask==b.mask&&a.amp==b.amp&&a.ms==b.ms;}
}
TEST(haptic_queue_fifo_preserves_both_hands_and_empty_output){
 HapticQueue<4> q;HapticCmd out{77,3,.4f,90};CHECK(!q.Pop(out));CHECK(out.seq==77&&out.amp==.4f);
 const HapticCmd left{1,1,.8f,90},right{2,2,.5f,120};CHECK(q.Push(left));CHECK(q.Push(right));
 CHECK(q.Pop(out));CHECK(SamePulse(out,left));CHECK(q.Pop(out));CHECK(SamePulse(out,right));
 CHECK(!q.Pop(out));CHECK(SamePulse(out,right));CHECK(q.RejectedPushAttempts()==0);
}
TEST(haptic_queue_full_rejects_newest_without_overwriting_accepted_commands){
 HapticQueue<4> q;for(uint32_t i=1;i<=4;++i)CHECK(q.Push(Tagged(i)));
 CHECK(!q.Push(Tagged(5)));CHECK(!q.Push(Tagged(6)));CHECK(q.RejectedPushAttempts()==2);
 HapticCmd out;for(uint32_t i=1;i<=4;++i){CHECK(q.Pop(out));CHECK(SamePulse(out,Tagged(i)));}
 CHECK(!q.Pop(out));CHECK(q.Push(Tagged(7)));CHECK(q.Pop(out));CHECK(SamePulse(out,Tagged(7)));
}
TEST(haptic_queue_reuses_slots_and_preserves_raw_command_sequence_wrap){
 HapticQueue<8> q;HapticCmd out;for(uint32_t round=0;round<1000;++round){
  for(uint32_t i=0;i<8;++i)CHECK(q.Push(Tagged(round*8+i)));
  for(uint32_t i=0;i<8;++i){CHECK(q.Pop(out));CHECK(SamePulse(out,Tagged(round*8+i)));}
 }
 for(uint32_t seq:{UINT32_MAX-1,UINT32_MAX,0u,1u}){CHECK(q.Push(Tagged(seq)));CHECK(q.Pop(out));CHECK(SamePulse(out,Tagged(seq)));}
 CHECK(!std::is_copy_constructible<HapticQueue<>>::value);CHECK(!std::is_move_constructible<HapticQueue<>>::value);
}
TEST(haptic_queue_two_threads_transfer_complete_tagged_commands){
 HapticQueue<32> q;const auto probe=Tagged(99);HapticCmd initial;
 if(!q.Push(probe)||!q.Pop(initial)){CHECK(false);return;}
 constexpr uint32_t count=20000;std::atomic<bool> done{false},cancel{false};uint32_t received=0;bool valid=true;
 const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(10);
 std::thread writer([&]{for(uint32_t n=1;n<=count&&!cancel.load();++n){const auto cmd=Tagged(n);while(!q.Push(cmd)){
  if(cancel.load()||std::chrono::steady_clock::now()>deadline){cancel.store(true);break;}std::this_thread::yield();
 }}done.store(true,std::memory_order_release);});
 while(received<count&&!cancel.load()){
  HapticCmd out;if(q.Pop(out)){++received;if(!SamePulse(out,Tagged(received))){valid=false;cancel.store(true);}}
  else {if(done.load(std::memory_order_acquire)){if(!q.Pop(out))break;++received;if(!SamePulse(out,Tagged(received)))valid=false;}
   if(std::chrono::steady_clock::now()>deadline){cancel.store(true);break;}std::this_thread::yield();}
 }
 cancel.store(true);writer.join();CHECK(valid);CHECK(received==count);
}
