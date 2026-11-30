#include "harness.hpp"
#include "../core/autoplay_route_protocol.hpp"
#include <cstddef>
using namespace mevr;
static_assert(kVersion==5,"route channel must not change existing protocol version");
static_assert(sizeof(AutoplayRouteObservation)==72,"route observation layout changed");
static_assert(offsetof(AutoplayRouteObservation,obs_seq)==0,"obs_seq ABI offset");
static_assert(offsetof(AutoplayRouteObservation,pawn)==16,"pawn ABI offset");
static_assert(offsetof(AutoplayRouteObservation,centerZ)==44,"native center ABI offset");
static_assert(offsetof(AutoplayRouteObservation,phys)==60,"native phys ABI offset");
TEST(autoplay_route_observation_seqblock_roundtrips_and_marks_stale){SeqBlock<AutoplayRouteObservation>b{};Init(&b);AutoplayRouteObservation in;in.obs_seq=19;in.game_tick=77;in.pawn=0x1234;in.centerZ=1.25f;in.halfH=.9f;in.gameplay=in.puppet=in.valid=1;Write(&b,in,500);AutoplayRouteObservation out;CHECK(Read(&b,&out,550,100)==ReadStatus::Ok);CHECK(out.obs_seq==19);CHECK(out.game_tick==77);CHECK(out.pawn==0x1234);CHECK_NEAR(out.centerZ,1.25,.0001);CHECK_NEAR(out.halfH,.9,.0001);CHECK(Read(&b,&out,601,100)==ReadStatus::Stale);CHECK(out.obs_seq==19);}
