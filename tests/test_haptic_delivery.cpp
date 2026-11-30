#include "harness.hpp"
#include "../core/haptic_delivery.hpp"
#include <limits>
#include <type_traits>
using namespace mevr;
namespace {HapticCmd Pulse(uint32_t seq=1){return {seq,3,.5f,90};}}
TEST(haptic_delivery_repeats_packet_and_ack_without_duplicate_play){
 HapticPublisher p;HapticReceiver r;p.Begin(10);r.Begin(10);CHECK(p.Submit(Pulse(),100)==HapticSubmit::Accepted);
 auto packet=p.Poll(101);auto out=r.Consume(packet,101);CHECK(out.decision==HapticDecision::Play);CHECK(out.command.seq==1);
 auto again=r.Consume(p.Poll(102),102);CHECK(again.decision==HapticDecision::Ignored);CHECK(again.ack.ordinal==packet.ordinal);
 CHECK(p.Poll(103,again.ack).ordinal==0);
}
TEST(haptic_delivery_survives_skipped_latest_frames){
 HapticPublisher p;HapticReceiver r;p.Begin(1);r.Begin(1);CHECK(p.Submit(Pulse(),100)==HapticSubmit::Accepted);
 auto skipped=p.Poll(100);CHECK(skipped.ordinal!=0);p.Poll(110);p.Poll(120);
 auto out=r.Consume(p.Poll(130),130);CHECK(out.decision==HapticDecision::Play);CHECK(out.command.mask==3);CHECK(p.Poll(140,out.ack).ordinal==0);
}
TEST(haptic_delivery_busy_preserves_first_then_next_ordinal){
 HapticPublisher p;HapticReceiver r;p.Begin(1);r.Begin(1);CHECK(p.Submit(Pulse(7),100)==HapticSubmit::Accepted);CHECK(p.Submit(Pulse(8),100)==HapticSubmit::Busy);
 auto first=r.Consume(p.Poll(101),101);CHECK(first.command.seq==7);p.Poll(102,first.ack);CHECK(p.Submit(Pulse(8),102)==HapticSubmit::Accepted);
 auto second=r.Consume(p.Poll(103),103);CHECK(second.decision==HapticDecision::Play&&second.command.seq==8);CHECK(second.ack.ordinal>first.ack.ordinal);
}
TEST(haptic_delivery_wrong_or_unpublished_ack_cannot_retire){
 HapticPublisher p;p.Begin(4);CHECK(p.Submit(Pulse(),10)==HapticSubmit::Accepted);
 auto packet=p.Poll(10,{4,1});CHECK(packet.ordinal==1);CHECK(p.Poll(11,{5,1}).ordinal==1);CHECK(p.Poll(12,{4,2}).ordinal==1);
 CHECK(p.Poll(13,{4,1}).ordinal==0);
}
TEST(haptic_delivery_expiry_bounds_and_future_timestamp){
 HapticPublisher p(100);p.Begin(1);CHECK(p.Submit(Pulse(),100)==HapticSubmit::Accepted);CHECK(p.Poll(200).ordinal!=0);CHECK(p.Poll(201).ordinal==0);CHECK(p.ExpiredEvents()==1);
 CHECK(p.Submit(Pulse(),300)==HapticSubmit::Accepted);CHECK(p.Poll(299).ordinal==0);CHECK(p.ExpiredEvents()==2);
}
TEST(haptic_delivery_receiver_acks_expired_and_future_packets){
 HapticReceiver r(100);r.Begin(3);HapticPacket packet{3,1,100,Pulse()};auto out=r.Consume(packet,201);CHECK(out.decision==HapticDecision::Expired&&out.ack.ordinal==1);
 packet.ordinal=2;out=r.Consume(packet,99);CHECK(out.decision==HapticDecision::Expired&&out.ack.ordinal==2);
}
TEST(haptic_delivery_focus_and_disabled_consume_without_late_replay){
 for(int kind=0;kind<2;++kind){HapticReceiver r;r.Begin(1);HapticPacket packet{1,1,100,Pulse()};auto out=r.Consume(packet,101,kind!=0,kind!=1);
 CHECK(out.decision==HapticDecision::Disabled&&out.ack.ordinal==1);CHECK(r.Consume(packet,102).decision==HapticDecision::Ignored);}
}
TEST(haptic_delivery_epoch_cancels_old_and_same_epoch_preserves_dedup){
 HapticPublisher p;HapticReceiver r;p.Begin(7);r.Begin(7);CHECK(p.Submit(Pulse(),10)==HapticSubmit::Accepted);auto old=p.Poll(10);CHECK(r.Consume(old,10).decision==HapticDecision::Play);
 p.Begin(7);r.Begin(7);CHECK(r.Consume(old,11).decision==HapticDecision::Ignored);CHECK(p.Poll(11).ordinal==old.ordinal);
 p.Begin(8);r.Begin(8);CHECK(p.Poll(12,{7,1}).ordinal==0);CHECK(r.Consume(old,12).decision==HapticDecision::Ignored);
 CHECK(p.Submit(Pulse(2),12)==HapticSubmit::Accepted);auto fresh=p.Poll(12);CHECK(fresh.epoch==8&&fresh.ordinal==1);CHECK(r.Consume(fresh,12).decision==HapticDecision::Play);
}
TEST(haptic_delivery_invalid_payload_is_not_a_play_request){
 for(int kind=0;kind<5;++kind){HapticPublisher p;HapticReceiver r;p.Begin(1);r.Begin(1);auto command=Pulse();if(kind==0)command.amp=NAN;if(kind==1)command.ms=INFINITY;if(kind==2)command.ms=0;if(kind==3)command.mask=0;if(kind==4)command.amp=-1;
 CHECK(p.Submit(command,10)==HapticSubmit::Invalid);CHECK(r.Consume({1,1,10,command},11).decision==HapticDecision::Invalid);}
}
TEST(haptic_delivery_requires_session_and_valid_ttl){
 HapticPublisher p;HapticReceiver r;CHECK(p.Submit(Pulse(),0)==HapticSubmit::NoSession);CHECK(r.Consume({1,1,0,Pulse()},0).decision==HapticDecision::Ignored);
 p.Begin(1);p.Submit(Pulse(),1);p.Begin(0);CHECK(p.Poll(1).ordinal==0);CHECK(p.Submit(Pulse(),1)==HapticSubmit::NoSession);
 for(uint64_t ttl:{0ull,5001ull}){HapticPublisher bad(ttl);HapticReceiver receiver(ttl);bad.Begin(1);receiver.Begin(1);CHECK(bad.Submit(Pulse(),0)==HapticSubmit::Invalid);CHECK(receiver.Consume({1,1,0,Pulse()},0).decision==HapticDecision::Ignored);}
}
TEST(haptic_delivery_transport_ordinal_is_independent_of_command_seq_wrap){
 HapticPublisher p;HapticReceiver r;p.Begin(1);r.Begin(1);p.Submit(Pulse(UINT32_MAX),1);auto first=r.Consume(p.Poll(1),1);CHECK(first.decision==HapticDecision::Play);
 p.Poll(2,first.ack);CHECK(p.Submit(Pulse(0),2)==HapticSubmit::Accepted);auto second=r.Consume(p.Poll(2),2);CHECK(second.decision==HapticDecision::Play&&second.command.seq==0);CHECK(second.ack.ordinal==first.ack.ordinal+1);
}
TEST(haptic_delivery_focus_barrier_drops_unseen_events_from_blocked_interval){
 for(int kind=0;kind<2;++kind)for(int during=0;during<2;++during){
  HapticPublisher p;HapticReceiver r;p.Begin(1);r.Begin(1);
  if(!during){p.Submit(Pulse(),100);p.Poll(100);} // This published snapshot is lost.
  r.Consume({},110,kind!=0,kind!=1);
  if(during)p.Submit(Pulse(),115); // Submitted while the receiver was blocked.
  auto out=r.Consume(p.Poll(120),120);CHECK(out.decision==HapticDecision::Disabled);
  CHECK(p.Poll(121,out.ack).ordinal==0);CHECK(p.Submit(Pulse(2),121)==HapticSubmit::Accepted);
  CHECK(r.Consume(p.Poll(121),121).decision==HapticDecision::Play);
 }
 HapticReceiver r;r.Begin(1);r.Consume({},100,false);r.Begin(2);
 CHECK(r.Consume({2,1,105,Pulse()},110).decision==HapticDecision::Disabled);
 CHECK(r.Consume({2,2,110,Pulse()},110).decision==HapticDecision::Disabled); // Same millisecond is conservatively dropped.
 CHECK(r.Consume({2,3,111,Pulse()},111).decision==HapticDecision::Play);
}
TEST(haptic_delivery_endpoints_cannot_clone_session_state){
 CHECK(!std::is_copy_constructible<HapticPublisher>::value&&!std::is_move_constructible<HapticPublisher>::value);
 CHECK(!std::is_copy_constructible<HapticReceiver>::value&&!std::is_move_constructible<HapticReceiver>::value);
}
