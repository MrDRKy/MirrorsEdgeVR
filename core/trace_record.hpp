#pragma once
#include "trace_world.hpp"
#include <cstdint>
#include <stdexcept>
#include <string>
namespace mevr {
struct TraceSample { trav::V3 start{},end{},half{}; TraceHit result{}; };
enum class TraceRecordError { None, Capacity, Nonfinite, Provider };
struct TraceFrame { uint64_t frame_id=0; size_t calls=0; bool complete=false; TraceRecordError error=TraceRecordError::None; std::vector<TraceSample> samples; };
class TraceReplayError : public std::runtime_error { public: using std::runtime_error::runtime_error; };
namespace trace_record_detail {
inline bool Finite(const trav::V3& v){return std::isfinite(v.x)&&std::isfinite(v.y)&&std::isfinite(v.z);}
inline bool Valid(const TraceSample& s){
 return Finite(s.start)&&Finite(s.end)&&Finite(s.half)&&s.half.x>=0&&s.half.y>=0&&s.half.z>=0&&
  (!s.result.hit||(Finite(s.result.loc)&&Finite(s.result.n)));
}
inline bool Same(const trav::V3& a,const trav::V3& b){
 return Finite(a)&&Finite(b)&&std::fabs(a.x-b.x)<=1e-9&&std::fabs(a.y-b.y)<=1e-9&&std::fabs(a.z-b.z)<=1e-9;
}
constexpr size_t kMaxQueries=65536;
}
// Game-thread adapter only: no I/O, one provider call, reserved storage reused per frame.
// Provider must outlive this noncopyable recorder. frame() is borrowed: copy after
// EndFrame and before BeginFrame to retain a snapshot (copy/serialization off the hot path).
class RecordingTrace final : public TraceIf {
 public:
 RecordingTrace(const TraceIf& source,size_t capacity):source_(source),capacity_(capacity){
  if(capacity>trace_record_detail::kMaxQueries)throw std::invalid_argument("trace capacity exceeds65536");
  frame_.samples.reserve(capacity);
 }
 RecordingTrace(const RecordingTrace&)=delete;
 RecordingTrace& operator=(const RecordingTrace&)=delete;
 RecordingTrace(RecordingTrace&&)=delete;
 RecordingTrace& operator=(RecordingTrace&&)=delete;
 bool BeginFrame(uint64_t id){
  if(active_)return false;
  frame_.frame_id=id;frame_.calls=0;frame_.complete=false;frame_.error=TraceRecordError::None;frame_.samples.clear();active_=true;return true;
 }
 bool EndFrame(bool providerHealthy=true){
  if(!active_)return false;
  // Native adapters may report faults as a miss instead of throwing. Their owner
  // must supply health explicitly; successful TraceIf return alone cannot prove it.
  if(!providerHealthy)Mark(TraceRecordError::Provider);
  active_=false;frame_.complete=frame_.error==TraceRecordError::None&&frame_.calls==frame_.samples.size();return frame_.complete;
 }
 const TraceFrame& frame()const{return frame_;}
 size_t outsideCalls()const{return outsideCalls_;}
 TraceHit Trace(const trav::V3& s,const trav::V3& e,const trav::V3& h)const override{
  if(active_)++frame_.calls;else ++outsideCalls_;
  TraceHit result;
  try{result=source_.Trace(s,e,h);}catch(...){if(active_)Mark(TraceRecordError::Provider);throw;}
  if(active_){
   TraceSample sample{s,e,h,result.hit?result:TraceHit{}};
   if(!trace_record_detail::Valid(sample))Mark(TraceRecordError::Nonfinite);
   if(frame_.samples.size()<capacity_)frame_.samples.push_back(sample);else Mark(TraceRecordError::Capacity);
  }
  return result;
 }
 private:
 void Mark(TraceRecordError e)const{if(frame_.error==TraceRecordError::None)frame_.error=e;}
 const TraceIf& source_;size_t capacity_;bool active_=false;mutable size_t outsideCalls_=0;mutable TraceFrame frame_;
};
// Offline only. A mismatching tape is an error, never an empty-world fallback.
class PlaybackTrace final : public TraceIf {
 public:explicit PlaybackTrace(const TraceFrame& f){
  frame_.frame_id=f.frame_id;
  if(!f.complete||f.error!=TraceRecordError::None||f.calls!=f.samples.size()||f.samples.size()>trace_record_detail::kMaxQueries)
   Fail("incomplete or oversized frame");
  for(const auto& s:f.samples)if(!trace_record_detail::Valid(s))Fail("invalid recorded data");
  frame_=f;
 }
 TraceHit Trace(const trav::V3& s,const trav::V3& e,const trav::V3& h)const override{
  if(failed_)Fail("previous failure");
  if(next_>=frame_.samples.size())Fail("unexpected extra query");
  const auto& expected=frame_.samples[next_];
  if(!trace_record_detail::Same(s,expected.start)||!trace_record_detail::Same(e,expected.end)||!trace_record_detail::Same(h,expected.half))Fail("query arguments differ");
  ++next_;return expected.result;
 }
 void VerifyConsumed()const{if(failed_)Fail("previous failure");if(next_!=frame_.samples.size())Fail("unconsumed queries");}
 private:
 [[noreturn]] void Fail(const char* reason)const{
  failed_=true;throw TraceReplayError("trace frame "+std::to_string(frame_.frame_id)+" query "+std::to_string(next_)+": "+reason);
 }
 TraceFrame frame_;mutable size_t next_=0;mutable bool failed_=false;
};
}
