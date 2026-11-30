#include "harness.hpp"
#include "../core/haptic_delivery.hpp"
#include "../core/haptic_sender.hpp"
using namespace mevr;
namespace haptic_context_receiver_tests {
HapticPacket P(uint64_t ordinal=1,uint64_t created=100,uint64_t epoch=1){return {epoch,ordinal,created,{unsigned(ordinal),3,.5f,90}};}
TEST(haptic_context_receiver_rejects_and_acknowledges_current_packet){HapticReceiver r;r.Begin(1);auto x=r.Consume(P(),110,true,true,false);CHECK(x.decision==HapticDecision::ContextBlocked);CHECK(x.ack.epoch==1&&x.ack.ordinal==1);CHECK(x.command.mask==0&&x.command.amp==0);}
TEST(haptic_context_receiver_rejected_event_does_not_replay_after_recovery){HapticReceiver r;r.Begin(1);CHECK(r.Consume(P(),110,true,true,false).decision==HapticDecision::ContextBlocked);auto x=r.Consume(P(),120);CHECK(x.decision==HapticDecision::Ignored&&x.ack.ordinal==1);}
TEST(haptic_context_receiver_empty_context_loss_does_not_create_focus_time_barrier){HapticReceiver r;r.Begin(1);r.Consume({},110,true,true,false);auto x=r.Consume(P(1,105),120);CHECK(x.decision==HapticDecision::Play&&x.command.seq==1);}
TEST(haptic_context_receiver_new_context_event_may_predate_lease_delivery){HapticReceiver r;r.Begin(1);r.Consume(P(1,100),105,true,true,false);auto x=r.Consume(P(2,106),120);CHECK(x.decision==HapticDecision::Play&&x.ack.ordinal==2);}
TEST(haptic_context_receiver_physical_focus_or_settings_barrier_is_preserved){for(int kind=0;kind<2;++kind){HapticReceiver r;r.Begin(1);r.Consume({},100,kind!=0,kind!=1,false);r.Consume({},110,true,true,false);CHECK(r.Consume(P(1,110),120).decision==HapticDecision::Disabled);CHECK(r.Consume(P(2,111),120).decision==HapticDecision::Play);}}
TEST(haptic_context_receiver_focus_wins_when_both_reject){HapticReceiver r;r.Begin(1);auto x=r.Consume(P(),100,false,true,false);CHECK(x.decision==HapticDecision::Disabled&&x.ack.ordinal==1);r.Consume({},110,true,true,false);CHECK(r.Consume(P(2,109),120).decision==HapticDecision::Disabled);CHECK(r.Consume(P(3,111),120,true,true,false).decision==HapticDecision::ContextBlocked);CHECK(r.Consume(P(4,112),121).decision==HapticDecision::Play);}
TEST(haptic_context_receiver_invalid_and_expired_keep_priority_and_no_command){HapticReceiver r;r.Begin(1);auto old=P(1,100);CHECK(r.Consume(old,351,true,true,false).decision==HapticDecision::Expired);auto invalid=P(2,350);invalid.command.amp=NAN;auto x=r.Consume(invalid,351,true,true,false);CHECK(x.decision==HapticDecision::Invalid&&x.command.mask==0&&x.ack.ordinal==2);}
TEST(haptic_context_receiver_wrong_epoch_or_ordinal_is_ignored){HapticReceiver r;r.Begin(1);auto x=r.Consume(P(99,100,2),110,true,true,false);CHECK(x.decision==HapticDecision::Ignored&&x.ack.ordinal==0);CHECK(r.Consume(P(1),110,true,true,false).ack.ordinal==1);CHECK(r.Consume(P(0),111,true,true,false).ack.ordinal==1);r.Begin(2);CHECK(r.Consume(P(1,112,2),112).decision==HapticDecision::Play);}
TEST(haptic_context_receiver_fake_focus_is_negative_recovery_control){HapticReceiver correct,wrong;correct.Begin(1);wrong.Begin(1);correct.Consume({},100,true,true,false);wrong.Consume({},100,false,true);CHECK(correct.Consume(P(1,105),110).decision==HapticDecision::Play);CHECK(wrong.Consume(P(1,105),110).decision==HapticDecision::Disabled);}
TEST(haptic_context_receiver_composed_switch_rejects_old_and_keeps_fresh_packet){
 HapticContextGate gate;HapticSender<8> sender;HapticReceiver receiver;gate.Begin(1);sender.Begin(1);receiver.Begin(1);
 sender.SetContext(gate.Update({1,100,true},105));CHECK(sender.Enqueue({1,104,{1,3,.5f,90},1}));auto old=sender.Poll(105);CHECK(old.ordinal==1);
 auto switched=gate.Update({2,110,true},120);CHECK(switched.allowed&&switched.cancel);sender.SetContext(switched);
 CHECK(sender.Enqueue({1,111,{2,3,.5f,90},1}));CHECK(sender.Enqueue({1,112,{3,3,.5f,90},2}));
 auto rejected=receiver.Consume(old,120,true,true,gate.Allows(1));CHECK(rejected.decision==HapticDecision::ContextBlocked&&rejected.ack.ordinal==1);
 auto fresh=sender.Poll(120,rejected.ack);CHECK(fresh.ordinal==2&&fresh.command.seq==3&&sender.DiscardedContextEvents()==1);
 CHECK(sender.Poll(121,rejected.ack).ordinal==fresh.ordinal);auto played=receiver.Consume(fresh,121,true,true,gate.Allows(2));CHECK(played.decision==HapticDecision::Play&&played.ack.ordinal==2);
 CHECK(sender.Poll(122,played.ack).ordinal==0);
}
}
