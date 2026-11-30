#include "harness.hpp"
#include "../core/haptic_sender.hpp"
using namespace mevr;
namespace {HapticEvent E(uint32_t seq,uint64_t context=1,uint64_t epoch=8){return {epoch,100,{seq,3,.5f,100},context};}}
TEST(haptic_context_sender_cancels_pending_keeps_ordinal_and_filters_old_queue){
 HapticSender<8>s;s.Begin(8);s.SetContext({true,false,1});s.Enqueue(E(1));auto old=s.Poll(100);CHECK(old.command.seq==1);
 s.Enqueue(E(2));s.Enqueue(E(3,2));s.SetContext({true,true,2});auto next=s.Poll(101);CHECK(next.command.seq==3&&next.ordinal>old.ordinal);
 CHECK(s.DiscardedContextEvents()==1);CHECK(s.Poll(102,{old.epoch,old.ordinal}).ordinal==next.ordinal);
}
TEST(haptic_context_sender_late_old_producer_capture_cannot_enter_new_context){
 HapticSender<8>s;s.Begin(8);auto late=E(1,1);s.SetContext({true,false,2});CHECK(s.Enqueue(late));CHECK(s.Enqueue(E(2,2)));
 CHECK(s.Poll(101).command.seq==2);CHECK(s.DiscardedContextEvents()==1);
}
TEST(haptic_context_sender_disabled_gate_retires_old_lease_and_never_replays){
 HapticSender<8>s;HapticContextGate gate;s.Begin(8);gate.Begin(8);s.SetContext(gate.Update({1,100,true},100));s.Enqueue(E(1));CHECK(s.Poll(100).ordinal!=0);
 s.SetContext(gate.Update({1,101,false},101));s.Enqueue(E(2));CHECK(!s.Poll(101).ordinal);CHECK(s.DiscardedContextEvents()==1);
 s.SetContext(gate.Update({1,102,true},102));s.Enqueue(E(3));CHECK(!s.Poll(102).ordinal);
 s.SetContext(gate.Update({2,103,true},103));s.Enqueue(E(4,2));CHECK(s.Poll(103).command.seq==4);CHECK(s.DiscardedContextEvents()==2);
}
TEST(haptic_context_sender_unknown_generation_and_invalid_allowed_zero_fail_closed){
 HapticSender<8>s;s.Begin(8);s.SetContext({true,false,1});s.Enqueue(E(1,0));s.Enqueue(E(2,1));CHECK(s.Poll(100).command.seq==2);CHECK(s.DiscardedContextEvents()==1);
 s.SetContext({true,false,0});s.Enqueue(E(3,0));CHECK(!s.Poll(101).ordinal);CHECK(s.DiscardedContextEvents()==2);
}
TEST(haptic_context_sender_same_epoch_preserves_filter_new_epoch_disarms_it){
 HapticSender<8>s;s.Begin(8);s.SetContext({true,false,1});s.Begin(8);s.Enqueue(E(1,0));s.Enqueue(E(2,1));CHECK(s.Poll(100).command.seq==2);
 s.Begin(9);s.Enqueue(E(3,1,9));CHECK(!s.Poll(101).ordinal);s.SetContext({true,false,1});s.Enqueue(E(4,1,9));CHECK(s.Poll(102).command.seq==4);
}
TEST(haptic_context_sender_full_old_queue_bounded_drain_preserves_attempt_counter){
 HapticSender<4>s;s.Begin(8);s.SetContext({true,false,1});for(int i=0;i<4;++i)CHECK(s.Enqueue(E(i+1)));
 CHECK(!s.Enqueue(E(9,2)));s.SetContext({true,true,2});CHECK(!s.Poll(101).ordinal);CHECK(s.DiscardedContextEvents()==4);CHECK(s.QueueRejectedPushAttempts()==1);
 CHECK(s.Enqueue(E(10,2)));CHECK(s.Poll(102).command.seq==10);CHECK(s.QueueRejectedPushAttempts()==1);
}
TEST(haptic_context_sender_default_legacy_mode_retains_untagged_events){
 HapticSender<4>s;s.Begin(8);CHECK(s.Enqueue({8,100,{1,3,.5f,100}}));CHECK(s.Poll(100).command.seq==1);CHECK(s.DiscardedContextEvents()==0);
}
TEST(haptic_context_sender_wrong_epoch_and_context_have_distinct_diagnostics){
 HapticSender<8>s;s.Begin(8);s.SetContext({true,false,2});s.Enqueue(E(1,2,7));s.Enqueue(E(2,1));s.Enqueue(E(3,2));CHECK(s.Poll(100).command.seq==3);
 CHECK(s.DiscardedEpochEvents()==1);CHECK(s.DiscardedContextEvents()==1);CHECK(s.DiscardedInvalidEvents()==0);
}
