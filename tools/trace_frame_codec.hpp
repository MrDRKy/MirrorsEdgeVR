#pragma once
#include "../core/trace_record.hpp"
#include <cstring>
#include <limits>
#include <vector>
namespace mevr {
// Offline serialization only. The caller owns file/transport lifetime and frame provenance.
// CRC detects accidental corruption; it does not authenticate the writer.
namespace trace_codec_detail {
static_assert(sizeof(double)==8 && std::numeric_limits<double>::is_iec559,"binary64 required");
constexpr uint8_t Magic[8]={'M','E','V','R','T','Q','0','1'};
constexpr size_t SampleBytes=121, FixedBytes=24;
inline uint32_t Crc(const uint8_t* bytes,size_t size) {
 uint32_t crc=0xffffffffu;
 for(size_t n=0;n<size;++n){crc^=bytes[n];for(int bit=0;bit<8;++bit)crc=(crc>>1)^((crc&1)?0xedb88320u:0);}
 return crc^0xffffffffu;
}
inline void Put(std::vector<uint8_t>& bytes,uint64_t value,unsigned width) {
 for(unsigned n=0;n<width;++n)bytes.push_back(uint8_t(value>>(8*n)));
}
inline uint64_t Get(const std::vector<uint8_t>& bytes,size_t& at,unsigned width) {
 uint64_t value=0;for(unsigned n=0;n<width;++n)value|=uint64_t(bytes[at++])<<(8*n);return value;
}
inline void PutVector(std::vector<uint8_t>& bytes,const trav::V3& v) {
 for(double component:{v.x,v.y,v.z}){uint64_t bits=0;std::memcpy(&bits,&component,8);Put(bytes,bits,8);}
}
inline trav::V3 GetVector(const std::vector<uint8_t>& bytes,size_t& at) {
 trav::V3 v;for(double* component:{&v.x,&v.y,&v.z}){const uint64_t bits=Get(bytes,at,8);std::memcpy(component,&bits,8);}return v;
}
inline bool CanonicalZero(const trav::V3& v) {
 return v.x==0 && v.y==0 && v.z==0 && !std::signbit(v.x) && !std::signbit(v.y) && !std::signbit(v.z);
}
[[noreturn]] inline void Fail(const char* reason){throw TraceReplayError(std::string("trace codec: ")+reason);}
}
inline std::vector<uint8_t> EncodeTraceFrame(const TraceFrame& frame) {
 using namespace trace_codec_detail;
 if(!frame.complete || frame.error!=TraceRecordError::None || frame.calls!=frame.samples.size() || frame.samples.size()>trace_record_detail::kMaxQueries)
  throw std::invalid_argument("trace codec: incomplete or oversized frame");
 for(const auto& sample:frame.samples)if(!trace_record_detail::Valid(sample))throw std::invalid_argument("trace codec: invalid sample");
 std::vector<uint8_t> bytes;bytes.reserve(FixedBytes+SampleBytes*frame.samples.size());
 bytes.insert(bytes.end(),Magic,Magic+8);Put(bytes,frame.frame_id,8);Put(bytes,frame.samples.size(),4);
 for(const auto& sample:frame.samples){
  PutVector(bytes,sample.start);PutVector(bytes,sample.end);PutVector(bytes,sample.half);bytes.push_back(sample.result.hit?1:0);
  PutVector(bytes,sample.result.hit?sample.result.loc:trav::V3{});PutVector(bytes,sample.result.hit?sample.result.n:trav::V3{});
 }
 Put(bytes,Crc(bytes.data(),bytes.size()),4);return bytes;
}
inline TraceFrame DecodeTraceFrame(const std::vector<uint8_t>& bytes) {
 using namespace trace_codec_detail;
 if(bytes.size()<FixedBytes || !std::equal(Magic,Magic+8,bytes.begin()))Fail("unsupported header");
 size_t at=8;const uint64_t id=Get(bytes,at,8);const size_t count=size_t(Get(bytes,at,4));
 if(count>trace_record_detail::kMaxQueries || bytes.size()!=FixedBytes+SampleBytes*count)Fail("invalid count or size");
 size_t checksumAt=bytes.size()-4;const auto checksum=uint32_t(Get(bytes,checksumAt,4));
 if(Crc(bytes.data(),bytes.size()-4)!=checksum)Fail("checksum mismatch");
 TraceFrame frame;frame.frame_id=id;frame.samples.reserve(count);
 for(size_t n=0;n<count;++n){
  TraceSample sample;sample.start=GetVector(bytes,at);sample.end=GetVector(bytes,at);sample.half=GetVector(bytes,at);
  const auto hit=bytes[at++];if(hit>1)Fail("invalid hit flag");sample.result.hit=hit!=0;
  sample.result.loc=GetVector(bytes,at);sample.result.n=GetVector(bytes,at);
  if(!trace_record_detail::Valid(sample))Fail("invalid sample");
  if(!hit && (!CanonicalZero(sample.result.loc)||!CanonicalZero(sample.result.n)))Fail("noncanonical miss");
  frame.samples.push_back(sample);
 }
 frame.calls=count;frame.complete=true;return frame;
}
}
