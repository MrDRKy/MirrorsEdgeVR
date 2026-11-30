#include "harness.hpp"
#include "../core/haptic_context.hpp"
#include <limits>
using namespace mevr;
TEST(haptic_context_requires_host_session_and_nonzero_lease){
 HapticContextGate g;CHECK(!g.Update({1,100,true},100).allowed);CHECK(!g.Begin(5));
 CHECK(!g.Update({},100).allowed);CHECK(g.Update({1,100,true},100).allowed);CHECK(g.Allows(1));CHECK(!g.Allows(0));CHECK(!g.Allows(2));
}
TEST(haptic_context_expiry_inclusive_then_sticky_retirement){
 HapticContextGate g;g.Begin(5);CHECK(g.Update({1,100,true},350).allowed);
 auto expired=g.Update({1,100,true},351);CHECK(!expired.allowed&&expired.cancel);CHECK(!g.Update({1,100,true},352).cancel);
 CHECK(!g.Update({1,352,true},352).allowed);CHECK(g.Update({2,353,true},353).allowed);
}
TEST(haptic_context_active_switch_cancels_old_before_new_play){
 HapticContextGate g;g.Begin(5);g.Update({1,100,true},100);auto next=g.Update({2,101,true},101);
 CHECK(next.allowed&&next.cancel&&next.generation==2);CHECK(!g.Allows(1));CHECK(g.Allows(2));CHECK(!g.Update({2,102,true},102).cancel);
}
TEST(haptic_context_inactive_generation_cannot_rearm_itself){
 HapticContextGate g;g.Begin(5);g.Update({1,100,true},100);auto off=g.Update({1,101,false},101);CHECK(!off.allowed&&off.cancel);
 CHECK(!g.Update({1,102,true},102).allowed);CHECK(g.Update({2,103,true},103).allowed);
}
TEST(haptic_context_missing_snapshot_retires_current){
 HapticContextGate g;g.Begin(5);g.Update({1,100,true},100);auto lost=g.Update({},101);CHECK(!lost.allowed&&lost.cancel);
 CHECK(!g.Update({1,102,true},102).allowed);CHECK(g.Update({2,102,true},102).allowed);
}
TEST(haptic_context_old_snapshot_neither_replaces_nor_refreshes_current){
 HapticContextGate g;g.Begin(5);g.Update({2,100,true},100);auto old=g.Update({1,200,true},200);
 CHECK(old.allowed&&!old.cancel&&old.generation==2);CHECK(!g.Allows(1));CHECK(g.Allows(2));CHECK(!g.Update({1,350,true},351).allowed);
}
TEST(haptic_context_older_stamp_ignored_same_stamp_false_wins){
 HapticContextGate g;g.Begin(5);g.Update({1,200,true},200);CHECK(g.Update({1,100,false},201).allowed);
 auto conflict=g.Update({1,200,false},202);CHECK(!conflict.allowed&&conflict.cancel);CHECK(!g.Update({1,203,true},203).allowed);
}
TEST(haptic_context_future_stamp_rejected_without_same_generation_revival){
 HapticContextGate g;g.Begin(5);CHECK(!g.Update({1,101,true},100).allowed);CHECK(!g.Update({1,101,true},101).allowed);CHECK(g.Update({2,102,true},102).allowed);
}
TEST(haptic_context_clock_regression_retires_until_new_generation){
 HapticContextGate g;g.Begin(5);g.Update({1,100,true},100);g.Update({1,101,true},101);
 auto back=g.Update({1,100,true},100);CHECK(!back.allowed&&back.cancel);CHECK(!g.Update({1,102,true},102).allowed);CHECK(g.Update({2,103,true},103).allowed);
}
TEST(haptic_context_same_session_idempotent_new_session_resets){
 HapticContextGate g;g.Begin(5);g.Update({1,100,true},100);CHECK(!g.Begin(5));CHECK(g.Allows(1));CHECK(g.Begin(6));CHECK(!g.Allows(1));CHECK(g.Update({1,101,true},101).allowed);CHECK(g.Begin(0));CHECK(!g.Update({2,102,true},102).allowed);
}
TEST(haptic_context_same_session_cannot_clear_retirement){
 HapticContextGate g;g.Begin(5);g.Update({1,100,true},100);g.Update({1,101,false},101);CHECK(!g.Begin(5));CHECK(!g.Update({1,102,true},102).allowed);
}
TEST(haptic_context_invalid_ttl_fails_closed){
 for(uint64_t ttl:{uint64_t(0),uint64_t(5001),(std::numeric_limits<uint64_t>::max)()}){HapticContextGate g(ttl);g.Begin(5);CHECK(!g.Update({1,100,true},100).allowed);CHECK(!g.Allows(1));}
 for(uint64_t ttl:{uint64_t(1),uint64_t(5000)}){HapticContextGate g(ttl);g.Begin(5);CHECK(g.Update({1,100,true},100+ttl).allowed);CHECK(!g.Update({1,100,true},101+ttl).allowed);}
}
TEST(haptic_context_new_generation_with_regressed_stamp_fails_closed){
 HapticContextGate g;g.Begin(5);g.Update({1,100,true},100);
 auto stale=g.Update({2,99,true},101);CHECK(!stale.allowed&&stale.cancel&&stale.generation==2);
 CHECK(!g.Update({2,102,true},102).allowed);CHECK(g.Update({3,103,true},103).allowed);
}
TEST(haptic_context_rejected_future_cannot_poison_accepted_stamp_highwater){
 for(bool sameGeneration:{false,true}){
  HapticContextGate g;g.Begin(5);g.Update({1,100,true},100);
  const uint64_t badGeneration=sameGeneration?1:2;
  auto bad=g.Update({badGeneration,(std::numeric_limits<uint64_t>::max)(),true},101);CHECK(!bad.allowed&&bad.cancel);
  CHECK(!g.Update({badGeneration,102,true},102).allowed);
  CHECK(g.Update({badGeneration+1,103,true},103).allowed);
 }
}
