#include "harness.hpp"
#include "../core/trace_record.hpp"
#include "../core/drive_core.hpp"
#include <limits>
#include <type_traits>
using namespace mevr;
namespace {
struct Plane final:TraceIf {
 mutable size_t calls=0;bool bad=false,raise=false;
 TraceHit Trace(const trav::V3& s,const trav::V3& e,const trav::V3& h)const override {
  ++calls;if(raise)throw std::runtime_error("provider failed");
  if(bad)return {true,{std::numeric_limits<double>::quiet_NaN(),0,0},{0,1,0}};
  if(s.y<h.y)return {true,s,{}};
  if(e.y>=h.y||e.y>=s.y)return {};
  const double t=(s.y-h.y)/(s.y-e.y);
  return {true,{s.x+(e.x-s.x)*t,h.y,s.z+(e.z-s.z)*t},{0,1,0}};
 }
};
template<class F> bool Rejected(F&& f){try{f();}catch(const TraceReplayError&){return true;}return false;}
TraceFrame One(){Plane p;RecordingTrace r(p,8);r.BeginFrame(42);r.Trace({0,1,0},{0,-1,0},{.1,.2,.1});r.EndFrame();return r.frame();}
}
TEST(trace_record_forwards_once_and_replays_ordered_results){
 Plane p;RecordingTrace r(p,8);CHECK(r.BeginFrame(7));
 const auto a=r.Trace({0,1,0},{0,-1,0},{.1,.2,.1});
 const auto b=r.Trace({0,3,0},{1,3,0},{.1,.2,.1});
 CHECK(a.hit&&!b.hit&&p.calls==2);CHECK(r.EndFrame());
 CHECK(r.frame().complete&&r.frame().frame_id==7&&r.frame().calls==2&&r.frame().samples.size()==2);
 PlaybackTrace replay(r.frame());auto x=replay.Trace({0,1,0},{0,-1,0},{.1,.2,.1});
 CHECK(x.hit);CHECK_NEAR(x.loc.y,.2,1e-12);
 CHECK(!replay.Trace({0,3,0},{1,3,0},{.1,.2,.1}).hit);replay.VerifyConsumed();
}
TEST(trace_record_overflow_forwards_without_claiming_complete){
 Plane p;RecordingTrace r(p,1);r.BeginFrame(1);r.Trace({0,1,0},{0,-1,0},{.1,.2,.1});
 CHECK(r.Trace({0,1,0},{0,-1,0},{.1,.2,.1}).hit);CHECK(p.calls==2);
 CHECK(!r.EndFrame());CHECK(!r.frame().complete&&r.frame().calls==2&&r.frame().samples.size()==1);
 CHECK(r.frame().error==TraceRecordError::Capacity);CHECK(Rejected([&]{PlaybackTrace bad(r.frame());}));
}
TEST(trace_record_lifecycle_and_unrecorded_calls_are_explicit){
 Plane p;RecordingTrace r(p,2);CHECK(!r.EndFrame());r.Trace({0,1,0},{0,-1,0},{.1,.2,.1});CHECK(r.outsideCalls()==1);
 CHECK(r.BeginFrame(10));CHECK(!r.BeginFrame(11));CHECK(r.frame().frame_id==10);
 r.Trace({0,1,0},{0,-1,0},{.1,.2,.1});CHECK(r.EndFrame());CHECK(!r.EndFrame());
 CHECK(r.BeginFrame(12));CHECK(r.frame().samples.empty()&&r.frame().calls==0&&!r.frame().complete);
 CHECK(r.EndFrame());PlaybackTrace empty(r.frame());empty.VerifyConsumed();
}
TEST(trace_replay_rejects_mismatch_exhaustion_missing_and_is_sticky){
 const auto f=One();PlaybackTrace mismatch(f);
 CHECK(Rejected([&]{mismatch.Trace({.001,1,0},{0,-1,0},{.1,.2,.1});}));
 CHECK(Rejected([&]{mismatch.Trace({0,1,0},{0,-1,0},{.1,.2,.1});}));
 CHECK(Rejected([&]{mismatch.VerifyConsumed();}));
 PlaybackTrace missing(f);CHECK(Rejected([&]{missing.VerifyConsumed();}));
 PlaybackTrace extra(f);extra.Trace({0,1,0},{0,-1,0},{.1,.2,.1});extra.VerifyConsumed();
 CHECK(Rejected([&]{extra.Trace({0,1,0},{0,-1,0},{.1,.2,.1});}));
 PlaybackTrace near(f);near.Trace({1e-10,1,0},{0,-1,0},{.1,.2,.1});near.VerifyConsumed();
}
TEST(trace_record_invalid_data_and_provider_exception_are_incomplete){
 for(int kind=0;kind<3;++kind){Plane p;p.bad=kind==0;RecordingTrace r(p,2);r.BeginFrame(1);
  trav::V3 start{0,1,0},half{.1,.2,.1};if(kind==1)start.x=std::numeric_limits<double>::infinity();if(kind==2)half.x=-.1;
  r.Trace(start,{0,-1,0},half);CHECK(!r.EndFrame());CHECK(r.frame().error==TraceRecordError::Nonfinite);
  CHECK(Rejected([&]{PlaybackTrace bad(r.frame());}));
 }
 Plane p;p.raise=true;RecordingTrace r(p,2);r.BeginFrame(1);bool threw=false;
 try{r.Trace({0,1,0},{0,-1,0},{.1,.2,.1});}catch(const std::runtime_error&){threw=true;}
 CHECK(threw&&p.calls==1);CHECK(!r.EndFrame());CHECK(r.frame().error==TraceRecordError::Provider);
}
TEST(trace_replay_validates_frame_even_if_complete_flag_is_forged){
 auto f=One();f.calls+=1;CHECK(Rejected([&]{PlaybackTrace bad(f);}));
 f=One();if(!f.samples.empty())f.samples[0].result.loc.x=std::numeric_limits<double>::quiet_NaN();
 CHECK(Rejected([&]{PlaybackTrace bad(f);}));
 f=One();f.error=TraceRecordError::Capacity;CHECK(Rejected([&]{PlaybackTrace bad(f);}));
}
TEST(trace_record_capacity_storage_and_unused_miss_payload){
 CHECK(!std::is_copy_constructible<RecordingTrace>::value);CHECK(!std::is_move_constructible<RecordingTrace>::value);
 Plane p;bool rejected=false;try{RecordingTrace tooLarge(p,65537);}catch(const std::invalid_argument&){rejected=true;}CHECK(rejected);
 RecordingTrace zero(p,0);zero.BeginFrame(1);CHECK(zero.Trace({0,1,0},{0,-1,0},{.1,.2,.1}).hit);CHECK(!zero.EndFrame());CHECK(zero.frame().samples.empty());
 RecordingTrace reserve(p,2);const auto* allocation=reserve.frame().samples.data();
 for(int i=0;i<4;++i){reserve.BeginFrame(i);reserve.Trace({0,1,0},{0,-1,0},{.1,.2,.1});reserve.Trace({0,3,0},{1,3,0},{.1,.2,.1});CHECK(reserve.EndFrame());CHECK(reserve.frame().samples.data()==allocation);}
 struct Miss final:TraceIf{TraceHit Trace(const trav::V3&,const trav::V3&,const trav::V3&)const override{return {false,{std::numeric_limits<double>::quiet_NaN(),0,0},{}};}} miss;
 RecordingTrace recorder(miss,1);recorder.BeginFrame(8);const auto raw=recorder.Trace({0,1,0},{0,2,0},{.1,.2,.1});
 CHECK(!raw.hit&&std::isnan(raw.loc.x));CHECK(recorder.EndFrame());CHECK(recorder.frame().samples[0].result.loc.x==0);
 PlaybackTrace playback(recorder.frame());CHECK(!playback.Trace({0,1,0},{0,2,0},{.1,.2,.1}).hit);playback.VerifyConsumed();
 auto huge=One();huge.samples.resize(65537);huge.calls=huge.samples.size();CHECK(Rejected([&]{PlaybackTrace tooLarge(huge);}));
 PlaybackTrace invalid(One());CHECK(Rejected([&]{invalid.Trace({std::numeric_limits<double>::quiet_NaN(),1,0},{0,-1,0},{.1,.2,.1});}));
}
TEST(trace_record_silent_provider_failure_invalidates_frame_without_changing_answer){
 struct SilentFailure final:TraceIf {
  mutable unsigned calls=0,fails=0;
  TraceHit Trace(const trav::V3&,const trav::V3&,const trav::V3&)const override {++calls;++fails;return {};}
 } source;
 RecordingTrace recorder(source,1);CHECK(recorder.BeginFrame(70));
 const auto answer=recorder.Trace({0,1,0},{0,-1,0},{.1,.2,.1});
 CHECK(!answer.hit&&source.calls==1&&source.fails==1);
 CHECK(!recorder.EndFrame(source.fails==0));
 CHECK(!recorder.frame().complete&&recorder.frame().error==TraceRecordError::Provider);
 CHECK(recorder.frame().calls==1&&recorder.frame().samples.size()==1);
 CHECK(Rejected([&]{PlaybackTrace p(recorder.frame());}));
 CHECK(!recorder.EndFrame(false));
 CHECK(recorder.BeginFrame(71));CHECK(recorder.EndFrame());CHECK(recorder.frame().complete&&recorder.frame().error==TraceRecordError::None);
 RecordingTrace overflow(source,0);CHECK(overflow.BeginFrame(72));overflow.Trace({0,1,0},{0,-1,0},{.1,.2,.1});
 CHECK(!overflow.EndFrame(false));CHECK(overflow.frame().error==TraceRecordError::Capacity);
}
TEST(trace_record_real_traceworld_and_drivecore_repeat_synthetic_frames){
 Plane plane;RecordingTrace record(plane,2048);TraceWorld world(&record);DriveCore live(&world);
 struct Frame{DriveIn in;DriveObs obs;DriveOut expected;TraceFrame trace;};std::vector<Frame> frames;
 DriveObs obs;obs.valid=true;obs.headingValid=true;obs.hz=-1;
 for(int i=0;i<60;++i){Frame f;f.obs=obs;f.in.head.p={0,1.7f,0};f.in.hand[0].p={-.2f,1.3f,-.3f};f.in.hand[1].p={.2f,1.3f,-.3f};f.in.stickL[1]=.8f;f.in.jump=i==18;
  CHECK(record.BeginFrame(i));f.expected=live.step(f.in,f.obs);CHECK(record.EndFrame());f.trace=record.frame();frames.push_back(f);
  obs.x=f.expected.feet.x;obs.feet=f.expected.feet.y;obs.z=f.expected.feet.z;obs.vx=f.expected.vel.x;obs.vy=f.expected.vel.y;obs.vz=f.expected.vel.z;
 }
 // A forwarding switch keeps the replay TraceWorld address stable across frames.
 struct Switch final:TraceIf{const PlaybackTrace* current=nullptr;TraceHit Trace(const trav::V3& s,const trav::V3& e,const trav::V3& h)const override{return current->Trace(s,e,h);}} adapter;
 TraceWorld replayWorld(&adapter);DriveCore replay(&replayWorld);size_t count=0;bool jumped=false;
 for(const auto& f:frames){PlaybackTrace tape(f.trace);adapter.current=&tape;const auto out=replay.step(f.in,f.obs);tape.VerifyConsumed();
  CHECK(out.active&&out.active==f.expected.active);CHECK(out.grounded==f.expected.grounded);
  CHECK_NEAR(out.feet.x,f.expected.feet.x,1e-10);CHECK_NEAR(out.feet.y,f.expected.feet.y,1e-10);CHECK_NEAR(out.feet.z,f.expected.feet.z,1e-10);
  CHECK_NEAR(out.vel.x,f.expected.vel.x,1e-10);CHECK_NEAR(out.vel.y,f.expected.vel.y,1e-10);CHECK_NEAR(out.vel.z,f.expected.vel.z,1e-10);
  CHECK_NEAR(out.yaw,f.expected.yaw,1e-10);CHECK_NEAR(out.rigOrigin.x,f.expected.rigOrigin.x,1e-10);CHECK_NEAR(out.rigOrigin.y,f.expected.rigOrigin.y,1e-10);CHECK_NEAR(out.rigOrigin.z,f.expected.rigOrigin.z,1e-10);
  CHECK_NEAR(out.cy,f.expected.cy,1e-10);CHECK_NEAR(out.hh,f.expected.hh,1e-10);CHECK_NEAR(out.r,f.expected.r,1e-10);
  CHECK_NEAR(out.turnVignette,f.expected.turnVignette,1e-10);CHECK_NEAR(out.fwdX,f.expected.fwdX,1e-10);CHECK_NEAR(out.fwdZ,f.expected.fwdZ,1e-10);
  count+=f.trace.calls;jumped|=out.vel.y>1;
 }
 CHECK(count==plane.calls&&count>60);CHECK(jumped);
}
