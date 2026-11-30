#include "harness.hpp"
#include "../tools/trace_frame_codec.hpp"
#include <cstring>
#include <limits>
using namespace mevr;
namespace {
template<class F> bool CodecRejects(F f) { try { f(); } catch(const std::exception&) { return true; } return false; }
TraceFrame CodecFrame() {
 TraceFrame f;f.frame_id=UINT64_MAX;f.calls=1;f.complete=true;
 f.samples.push_back({{-.0,1.25,-2.5},{3.75,-4.125,5.5},{.1,.2,.3},{true,{.125,-.25,.5},{0,1,0}}});return f;
}
void Bytes64(std::vector<uint8_t>& b,size_t off,uint64_t bits) { for(int i=0;i<8;++i)b[off+i]=uint8_t(bits>>(8*i)); }
void RepairCrc(std::vector<uint8_t>& b) {
 uint32_t c=0xffffffffu;for(size_t n=0;n+4<b.size();++n){c^=b[n];for(int k=0;k<8;++k)c=(c>>1)^((c&1)?0xedb88320u:0);}
 c^=0xffffffffu;for(int i=0;i<4;++i)b[b.size()-4+i]=uint8_t(c>>(8*i));
}
}
TEST(trace_codec_empty_has_portable_golden_bytes) {
 TraceFrame f;f.frame_id=UINT64_MAX;f.complete=true;const auto b=EncodeTraceFrame(f);
 const uint8_t expected[]={0x4d,0x45,0x56,0x52,0x54,0x51,0x30,0x31,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0,0,0,0,0x36,0x72,0x43,0xbf};
 CHECK(b.size()==sizeof(expected));
 if(b.size()==sizeof(expected)) {CHECK(std::equal(b.begin(),b.end(),expected));}
 try {const auto out=DecodeTraceFrame(b);CHECK(out.frame_id==UINT64_MAX&&out.complete&&out.samples.empty()&&out.calls==0);PlaybackTrace p(out);p.VerifyConsumed();}catch(const std::exception&){CHECK(false);}
}
TEST(trace_codec_double_bits_and_frame_identity_roundtrip) {
 auto f=CodecFrame();f.samples[0].start.y=(std::numeric_limits<double>::denorm_min)();f.samples[0].end.z=(std::numeric_limits<double>::max)();
 const auto b=EncodeTraceFrame(f);CHECK(b.size()==145);
 try {const auto out=DecodeTraceFrame(b);CHECK(out.frame_id==UINT64_MAX&&out.calls==1&&out.samples.size()==1);const auto& s=out.samples.at(0);
 CHECK(std::signbit(s.start.x));CHECK(s.start.y==f.samples[0].start.y&&s.end.z==f.samples[0].end.z);
 CHECK(EncodeTraceFrame(out)==b);PlaybackTrace p(out);const auto h=p.Trace(s.start,s.end,s.half);CHECK(h.hit&&h.loc.y==-.25&&h.n.y==1);p.VerifyConsumed();
 }catch(const std::exception&){CHECK(false);}
}
TEST(trace_codec_recording_provider_is_not_repeated_on_playback) {
 struct Provider:TraceIf {mutable int calls=0;TraceHit Trace(const trav::V3&,const trav::V3&,const trav::V3&)const override{++calls;return {true,{0,.2,0},{0,1,0}};}} provider;
 RecordingTrace recording(provider,1);recording.BeginFrame(19);recording.Trace({0,1,0},{0,-1,0},{.1,.2,.1});CHECK(recording.EndFrame());
 try {PlaybackTrace p(DecodeTraceFrame(EncodeTraceFrame(recording.frame())));const auto h=p.Trace({0,1,0},{0,-1,0},{.1,.2,.1});CHECK(h.hit&&h.loc.y==.2);p.VerifyConsumed();CHECK(provider.calls==1);}catch(const std::exception&){CHECK(false);}
 recording.BeginFrame(20);recording.Trace({0,1,0},{0,-1,0},{.1,.2,.1});CHECK(!recording.EndFrame(false));
 CHECK(CodecRejects([&]{EncodeTraceFrame(recording.frame());}));
}
TEST(trace_codec_every_truncation_and_single_bit_flip_is_rejected) {
 const auto b=EncodeTraceFrame(CodecFrame());CHECK(b.size()==145);
 for(size_t n=0;n<b.size();++n){auto truncated=std::vector<uint8_t>(b.begin(),b.begin()+n);CHECK(CodecRejects([&]{DecodeTraceFrame(truncated);}));}
 for(size_t n=0;n<b.size();++n)for(unsigned bit=0;bit<8;++bit){auto bad=b;bad[n]^=uint8_t(1u<<bit);CHECK(CodecRejects([&]{DecodeTraceFrame(bad);}));}
 auto extra=b;extra.push_back(0);CHECK(CodecRejects([&]{DecodeTraceFrame(extra);}));
}
TEST(trace_codec_checked_crc_does_not_bypass_semantic_validation) {
 const auto good=EncodeTraceFrame(CodecFrame());CHECK(good.size()==145);if(good.size()!=145)return;
 for(int kind=0;kind<5;++kind){auto b=good;
  if(kind==0)Bytes64(b,20,0x7ff0000000000000ull);
  if(kind==1)Bytes64(b,68,0xbff0000000000000ull);
  if(kind==2)b[92]=2;
  if(kind==3)b[92]=0; // nonzero location cannot be a canonical miss
  if(kind==4){b[16]=1;b[17]=0;b[18]=1;b[19]=0;}
  RepairCrc(b);CHECK(CodecRejects([&]{DecodeTraceFrame(b);}));
 }
}
TEST(trace_codec_writer_rejects_incomplete_invalid_and_oversized_frames) {
 for(int kind=0;kind<7;++kind){auto f=CodecFrame();
  if(kind==0)f.complete=false;if(kind==1)f.error=TraceRecordError::Provider;if(kind==2)f.calls=2;
  if(kind==3)f.samples[0].half.x=-1;if(kind==4)f.samples[0].result.n.x=std::numeric_limits<double>::quiet_NaN();
  if(kind==5)f.samples[0].end.x=std::numeric_limits<double>::infinity();
  if(kind==6){f.samples.resize(65537);f.calls=f.samples.size();}
  CHECK(CodecRejects([&]{EncodeTraceFrame(f);}));
 }
}
TEST(trace_codec_miss_payload_is_canonical_and_max_capacity_is_exact) {
 auto f=CodecFrame();f.samples[0].result={false,{std::numeric_limits<double>::quiet_NaN(),-1,2},{3,4,5}};
 try {auto out=DecodeTraceFrame(EncodeTraceFrame(f));const auto& h=out.samples.at(0).result;CHECK(!h.hit&&h.loc.x==0&&h.loc.y==0&&h.n.z==0);}catch(const std::exception&){CHECK(false);}
 f=CodecFrame();f.samples.resize(65536,f.samples[0]);f.calls=f.samples.size();const auto bytes=EncodeTraceFrame(f);CHECK(bytes.size()==24+121*65536);
 try {const auto out=DecodeTraceFrame(bytes);CHECK(out.calls==65536&&out.samples.size()==65536);CHECK(EncodeTraceFrame(out)==bytes);}catch(const std::exception&){CHECK(false);}
}
