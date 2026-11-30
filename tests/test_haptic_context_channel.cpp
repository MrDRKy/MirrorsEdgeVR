#include "harness.hpp"
#include "../core/haptic_context_channel.hpp"
#include <atomic>
#include <limits>
#include <thread>
using namespace mevr;
namespace {bool Equal(HapticContextObservation a,HapticContextObservation b){return a.session==b.session&&a.lease.generation==b.lease.generation&&a.lease.observedMs==b.lease.observedMs&&a.lease.eligible==b.lease.eligible;}}
TEST(haptic_channel_unwritten_does_not_change_output){
 HapticContextChannel c;HapticContextObservation out{7,{8,9,true}},before=out;CHECK(!c.Read(&out));CHECK(Equal(out,before));CHECK(!c.Read(nullptr));
}
TEST(haptic_channel_roundtrip_pairs_all_context_fields){
 HapticContextChannel c;HapticContextObservation input{8,{123,456,true}},out;CHECK(c.Publish(input));CHECK(c.Read(&out));CHECK(Equal(input,out));
}
TEST(haptic_channel_explicit_zero_snapshot_is_published_invalidation){
 HapticContextChannel c;CHECK(c.Publish({8,{1,100,true}}));CHECK(c.Publish({}));HapticContextObservation out{9,{2,200,true}};CHECK(c.Read(&out));CHECK(!out.session&&!out.lease.generation&&!out.lease.observedMs&&!out.lease.eligible);
}
TEST(haptic_channel_latest_snapshot_repeats_without_consuming){
 HapticContextChannel c;c.Publish({8,{1,100,true}});HapticContextObservation latest{9,{2,101,false}};CHECK(c.Publish(latest));
 for(int i=0;i<10;++i){HapticContextObservation out;CHECK(c.Read(&out));CHECK(Equal(out,latest));}
}
TEST(haptic_channel_preserves_full_width_payload_without_interpreting_it){
 const uint64_t max=(std::numeric_limits<uint64_t>::max)();HapticContextChannel c;HapticContextObservation input{max,{max-1,max-2,true}},out;CHECK(c.Publish(input));CHECK(c.Read(&out));CHECK(Equal(out,input));
}
TEST(haptic_channel_captures_tracker_session_and_generation_together){
 HapticContextTracker tracker;HapticContextChannel c;HapticContextKey key{100,10,200,300,30,400};auto first=tracker.Observe(8,0,key,true,100);CHECK(c.Publish(first));
 auto next=tracker.Observe(9,0,key,true,101);CHECK(c.Publish(next));HapticContextObservation out;CHECK(c.Read(&out));CHECK(out.session==9&&out.lease.generation==1&&out.lease.observedMs==101);
}
TEST(haptic_channel_concurrent_linked_records_have_no_mixed_fields){
 constexpr uint64_t count=20000,magic=0x5a1234567890ULL;HapticContextChannel c;std::atomic<uint32_t> failedWrites{0};std::atomic<bool> ready{false},go{false};
 std::thread producer([&]{if(!c.Publish({1+magic,{1,1^magic,true}}))failedWrites.fetch_add(1);ready.store(true);while(!go.load())std::this_thread::yield();for(uint64_t n=2;n<=count;++n)if(!c.Publish({n+magic,{n,n^magic,(n&1)!=0}}))failedWrites.fetch_add(1);});
 uint64_t accepted=0,mixed=0,last=0;
 while(!ready.load())std::this_thread::yield();HapticContextObservation first;if(c.Read(&first)){++accepted;CHECK(first.session==1+magic&&first.lease.generation==1&&first.lease.observedMs==(1^magic)&&first.lease.eligible);}go.store(true);
 for(int attempt=0;attempt<200000&&last<count;++attempt){HapticContextObservation out;if(c.Read(&out)){++accepted;last=out.lease.generation;if(out.session!=last+magic||out.lease.observedMs!=(last^magic)||out.lease.eligible!=((last&1)!=0))++mixed;}if((attempt&63)==0)std::this_thread::yield();}
 producer.join();HapticContextObservation final;CHECK(c.Read(&final));CHECK(final.lease.generation==count);CHECK(accepted>0);CHECK(mixed==0);CHECK(failedWrites.load()==0);
}
