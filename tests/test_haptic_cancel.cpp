#include "harness.hpp"
#include "../core/haptic_sender.hpp"
using namespace mevr;
namespace {HapticCmd C(uint32_t seq){return {seq,3,.5f,100};}}
TEST(haptic_cancel_before_publish_consumes_ordinal_without_reusing_it){
 HapticPublisher p;p.Begin(8);CHECK(p.Submit(C(1),100)==HapticSubmit::Accepted);CHECK(p.CancelPending());CHECK(!p.Poll(100).ordinal);
 CHECK(p.Submit(C(2),101)==HapticSubmit::Accepted);auto next=p.Poll(101);CHECK(next.epoch==8&&next.ordinal==2&&next.command.seq==2);
}
TEST(haptic_cancel_published_late_ack_cannot_retire_new_packet){
 HapticPublisher p;p.Begin(8);p.Submit(C(1),100);auto old=p.Poll(100);CHECK(p.CancelPending());CHECK(!p.CancelPending());
 CHECK(p.Submit(C(2),101)==HapticSubmit::Accepted);auto next=p.Poll(101);CHECK(next.ordinal==old.ordinal+1);
 auto retained=p.Poll(102,{old.epoch,old.ordinal});CHECK(retained.ordinal==next.ordinal&&retained.command.seq==2);
 CHECK(!p.Poll(103,{next.epoch,next.ordinal}).ordinal);
}
TEST(haptic_cancel_empty_is_idempotent_and_does_not_increment_ordinal){
 HapticPublisher p;p.Begin(8);CHECK(!p.CancelPending());CHECK(!p.CancelPending());CHECK(p.Submit(C(1),100)==HapticSubmit::Accepted);CHECK(p.Poll(100).ordinal==1);
 CHECK(p.CancelPending());CHECK(!p.CancelPending());CHECK(p.ExpiredEvents()==0);
}
TEST(haptic_cancel_after_expiry_keeps_counters_and_next_ordinal){
 HapticPublisher p(10);p.Begin(8);p.Submit(C(1),100);p.Poll(100);CHECK(!p.Poll(111).ordinal);CHECK(p.ExpiredEvents()==1);CHECK(!p.CancelPending());CHECK(p.ExpiredEvents()==1);
 CHECK(p.Submit(C(2),112)==HapticSubmit::Accepted);CHECK(p.Poll(112).ordinal==2);
}
TEST(haptic_sender_cancel_preserves_queued_successor_and_old_ack_safety){
 HapticSender<4> s;s.Begin(8);CHECK(s.Enqueue({8,100,C(1)}));CHECK(s.Enqueue({8,101,C(2)}));
 auto first=s.Poll(101);CHECK(first.command.seq==1);CHECK(s.CancelPending());auto next=s.Poll(102);CHECK(next.command.seq==2&&next.ordinal==first.ordinal+1);
 CHECK(s.Poll(103,{first.epoch,first.ordinal}).ordinal==next.ordinal);CHECK(!s.Poll(104,{next.epoch,next.ordinal}).ordinal);
 CHECK(s.QueueRejectedPushAttempts()==0);CHECK(s.DiscardedEpochEvents()==0);CHECK(s.DiscardedInvalidEvents()==0);
}
TEST(haptic_sender_empty_pending_cancel_does_not_drain_live_queue){
 HapticSender<4> s;s.Begin(8);CHECK(s.Enqueue({8,100,C(1)}));CHECK(!s.CancelPending());CHECK(s.Poll(100).command.seq==1);CHECK(s.CancelPending());CHECK(!s.Poll(101).ordinal);
}
