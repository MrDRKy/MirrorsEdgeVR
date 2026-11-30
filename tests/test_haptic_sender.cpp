#include "harness.hpp"
#include "../core/haptic_sender.hpp"
#include <atomic>
#include <chrono>
#include <thread>
#include <type_traits>
using namespace mevr;
namespace {HapticEvent Event(uint32_t seq,uint64_t time=100,uint64_t epoch=1){return {epoch,time,{seq,seq%2?1u:2u,.5f,90}};}}
TEST(haptic_sender_retains_two_events_before_present_and_lost_ack){
 HapticSender<> s;HapticReceiver r;s.Begin(1);r.Begin(1);CHECK(s.Enqueue(Event(1)));CHECK(s.Enqueue(Event(2)));
 auto first=r.Consume(s.Poll(100),100);CHECK(first.decision==HapticDecision::Play&&first.command.seq==1);
 auto repeat=r.Consume(s.Poll(110),110);CHECK(repeat.decision==HapticDecision::Ignored&&repeat.ack.ordinal==first.ack.ordinal);
 auto second=r.Consume(s.Poll(120,repeat.ack),120);CHECK(second.decision==HapticDecision::Play&&second.command.seq==2);CHECK(s.Poll(121,second.ack).ordinal==0);
}
TEST(haptic_sender_full_queue_rejects_newest_then_preserves_fifo){
 HapticSender<2> s;HapticReceiver r;s.Begin(1);r.Begin(1);CHECK(s.Enqueue(Event(1)));CHECK(s.Enqueue(Event(2)));CHECK(!s.Enqueue(Event(3)));CHECK(s.QueueRejectedPushAttempts()==1);
 auto packet=s.Poll(100);CHECK(s.Enqueue(Event(3)));HapticAck ack{};
 for(uint32_t expected=1;expected<=3;++expected){auto out=r.Consume(expected==1?packet:s.Poll(100,ack),100);CHECK(out.decision==HapticDecision::Play&&out.command.seq==expected);ack=out.ack;}
 CHECK(s.Poll(100,ack).ordinal==0);
}
TEST(haptic_sender_original_timestamp_expires_before_fresh_next){
 HapticSender<> s(100);s.Begin(1);CHECK(s.Enqueue(Event(1,100)));CHECK(s.Enqueue(Event(2,299)));
 auto packet=s.Poll(300);CHECK(packet.command.seq==2&&packet.createdMs==299);CHECK(s.ExpiredEvents()==1);
}
TEST(haptic_sender_epoch_switch_discards_queued_and_late_old_producer_events){
 HapticSender<> s;s.Begin(1);CHECK(s.Enqueue(Event(1)));s.Begin(2);CHECK(s.Enqueue(Event(2,100,1)));CHECK(s.Enqueue(Event(3,100,2)));
 auto packet=s.Poll(100);CHECK(packet.epoch==2&&packet.command.seq==3);CHECK(s.DiscardedEpochEvents()==2);
 s.Begin(0);CHECK(s.Enqueue(Event(4,100,2)));CHECK(s.Poll(100).ordinal==0);CHECK(s.DiscardedEpochEvents()==3);
}
TEST(haptic_sender_invalid_event_cannot_block_next_valid_event){
 HapticSender<> s;s.Begin(1);auto bad=Event(1);bad.command.amp=NAN;CHECK(s.Enqueue(bad));bad=Event(2);bad.command.mask=0;CHECK(s.Enqueue(bad));CHECK(s.Enqueue(Event(3)));
 CHECK(s.Poll(100).command.seq==3);CHECK(s.DiscardedInvalidEvents()==2);
}
TEST(haptic_sender_all_expired_and_future_events_leave_no_pending){
 HapticSender<4> s(100);s.Begin(1);CHECK(s.Enqueue(Event(1,1)));CHECK(s.Enqueue(Event(2,1000)));CHECK(s.Poll(300).ordinal==0);CHECK(s.ExpiredEvents()==2);
 CHECK(s.Enqueue(Event(3,300)));CHECK(s.Poll(300).command.seq==3);
}
TEST(haptic_sender_state_cannot_be_cloned){
 CHECK(!std::is_copy_constructible<HapticSender<>>::value&&!std::is_move_constructible<HapticSender<>>::value);
}
TEST(haptic_sender_spsc_transfers_twenty_thousand_with_ack){
 HapticSender<32> s;HapticReceiver r;s.Begin(1);r.Begin(1);constexpr uint32_t count=20000;
 std::atomic<bool> stop{false};std::atomic<uint32_t> produced{0};
 const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(5);
 std::thread producer([&]{for(uint32_t n=1;n<=count&&!stop.load(std::memory_order_relaxed);){if(s.Enqueue(Event(n))){produced.store(n,std::memory_order_relaxed);++n;}else std::this_thread::yield();}});
 uint32_t received=0,orderingErrors=0;HapticAck ack{};
 while(received<count&&std::chrono::steady_clock::now()<deadline){auto packet=s.Poll(100,ack);if(packet.ordinal){auto out=r.Consume(packet,100);ack=out.ack;if(out.decision==HapticDecision::Play){++received;if(out.command.seq!=received)++orderingErrors;}}else std::this_thread::yield();}
 stop.store(true,std::memory_order_relaxed);producer.join();CHECK(received==count);CHECK(produced.load()==count);CHECK(orderingErrors==0);
}
