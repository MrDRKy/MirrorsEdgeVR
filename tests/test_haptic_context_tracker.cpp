#include "harness.hpp"
#include "../core/haptic_context_tracker.hpp"
#include "../core/haptic_sender.hpp"
#include <limits>
using namespace mevr;
namespace {HapticContextKey Key(){return {100,10,200,300,30,400};}}
TEST(haptic_tracker_first_observation_pairs_session_and_stable_generation){
 HapticContextTracker t;auto none=t.Observe(0,0,Key(),true,100);CHECK(!none.session&&!none.lease.generation&&!none.lease.eligible);
 auto first=t.Observe(8,0,Key(),true,100);CHECK(first.session==8&&first.lease.generation==1&&first.lease.eligible);
 auto next=t.Observe(8,0,Key(),true,110);CHECK(next.lease.generation==1&&next.lease.observedMs==110);CHECK(t.Current().session==8&&t.Current().lease.generation==1);
}
TEST(haptic_tracker_all_observed_identity_fields_change_generation){
 for(int field=0;field<6;++field){HapticContextTracker t;auto key=Key();t.Observe(8,0,key,true,100);
  switch(field){case 0:++key.pawn;break;case 1:++key.pawnIndex;break;case 2:++key.pawnClass;break;case 3:++key.world;break;case 4:++key.worldIndex;break;default:++key.worldClass;break;}
  auto next=t.Observe(8,0,key,true,101);CHECK(next.lease.generation==2&&next.lease.eligible);
 }
}
TEST(haptic_tracker_eligibility_and_invalid_identity_rearm_with_new_generation){
 HapticContextTracker t;t.Observe(8,0,Key(),true,100);auto off=t.Observe(8,0,Key(),false,101);CHECK(!off.lease.eligible&&off.lease.generation==2);
 CHECK(t.Observe(8,0,Key(),false,102).lease.generation==2);auto on=t.Observe(8,0,Key(),true,103);CHECK(on.lease.eligible&&on.lease.generation==3);
 auto bad=Key();bad.world=0;CHECK(!t.Observe(8,0,bad,true,104).lease.eligible);CHECK(t.Observe(8,0,Key(),true,105).lease.generation==5);
}
TEST(haptic_tracker_heartbeat_gap_inclusive_boundary){
 HapticContextTracker t;t.Observe(8,0,Key(),true,100);CHECK(t.Observe(8,0,Key(),true,350).lease.generation==1);
 CHECK(t.Observe(8,0,Key(),true,601).lease.generation==2);
}
TEST(haptic_tracker_transport_stall_floor_recovers_gate_and_sender){
 HapticContextTracker t;HapticContextGate g;HapticSender<8>s;g.Begin(8);s.Begin(8);auto first=t.Observe(8,0,Key(),true,100);
 s.SetContext(g.Update(first.lease,100));s.Enqueue({8,100,{1,3,.5f,100},first.lease.generation});auto old=s.Poll(100);CHECK(old.command.seq==1);
 t.Observe(8,0,Key(),true,200);t.Observe(8,0,Key(),true,300);auto unseen=t.Observe(8,0,Key(),true,340);CHECK(unseen.lease.generation==first.lease.generation);
 auto expired=g.Update(first.lease,351);CHECK(!expired.allowed&&expired.cancel);s.SetContext(expired);CHECK(!g.Update(unseen.lease,351).allowed);
 auto fresh=t.Observe(8,expired.generation,Key(),true,352);CHECK(fresh.lease.generation>expired.generation);auto recovered=g.Update(fresh.lease,352);CHECK(recovered.allowed);s.SetContext(recovered);
 s.Enqueue({8,340,{2,3,.5f,100},unseen.lease.generation});s.Enqueue({8,352,{3,3,.5f,100},fresh.lease.generation});auto next=s.Poll(352);CHECK(next.command.seq==3&&next.ordinal>old.ordinal);CHECK(s.DiscardedContextEvents()==1);
}
TEST(haptic_tracker_zero_session_does_not_reuse_last_nonce_generation){
 HapticContextTracker t;CHECK(t.Observe(8,0,Key(),true,100).lease.generation==1);auto off=t.Observe(0,0,Key(),true,101);CHECK(!off.session&&!off.lease.eligible);
 CHECK(t.Observe(8,0,Key(),true,102).lease.generation==2);CHECK(t.Observe(9,0,Key(),true,103).lease.generation==1);
}
TEST(haptic_tracker_floor_is_lower_bound_not_reset_or_session_source){
 HapticContextTracker t;auto first=t.Observe(8,100,Key(),true,100);CHECK(first.session==8&&first.lease.generation==101);
 CHECK(t.Observe(8,50,Key(),true,101).lease.generation==101);CHECK(t.Observe(8,101,Key(),true,102).lease.generation==102);CHECK(t.Observe(9,0,Key(),true,103).lease.generation==1);
}
TEST(haptic_tracker_exhaustion_never_wraps_or_revives_same_session){
 const uint64_t max=(std::numeric_limits<uint64_t>::max)();HapticContextTracker t;auto last=t.Observe(8,max-1,Key(),true,100);CHECK(last.lease.generation==max&&last.lease.eligible);
 auto key=Key();++key.pawn;auto exhausted=t.Observe(8,0,key,true,101);CHECK(exhausted.lease.generation==max&&!exhausted.lease.eligible);CHECK(!t.Observe(8,0,Key(),true,102).lease.eligible);CHECK(t.Observe(9,0,Key(),true,103).lease.eligible);
 HapticContextTracker initial;CHECK(!initial.Observe(8,max,Key(),true,100).lease.eligible);CHECK(!initial.Observe(8,0,Key(),true,101).lease.eligible);
}
TEST(haptic_tracker_clock_regression_blocks_until_time_recovers){
 HapticContextTracker t;t.Observe(8,0,Key(),true,100);auto back=t.Observe(8,0,Key(),true,90);CHECK(!back.lease.eligible&&back.lease.generation==2);
 CHECK(!t.Observe(8,0,Key(),true,91).lease.eligible);auto fresh=t.Observe(8,0,Key(),true,101);CHECK(fresh.lease.eligible&&fresh.lease.generation==3);
}
TEST(haptic_tracker_invalid_ttl_and_missing_identity_fail_closed){
 for(uint64_t ttl:{uint64_t(0),uint64_t(5001),(std::numeric_limits<uint64_t>::max)()}){HapticContextTracker t(ttl);CHECK(!t.Observe(8,0,Key(),true,100).lease.eligible);}
 HapticContextTracker t;CHECK(!t.Observe(8,0,{},true,100).lease.eligible);
}
