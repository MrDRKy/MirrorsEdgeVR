#include "harness.hpp"
#include "../core/tutorial_trace.hpp"
#include <cstring>
#include <vector>
using namespace mevr;
namespace {
struct TraceHeap {
    std::vector<uint8_t> data=std::vector<uint8_t>(0x8000);int reads=0;int mutate=0;
    static constexpr uint32_t base=0x10000,pawn=base+0x100,listener=base+0x200,cp=base+0x300,volume=base+0x400;
    TutorialTraceLayout layout{0,4,8,9,12,24,0,4,16,0};
    void w(uint32_t address,uint32_t v){std::memcpy(data.data()+address-base,&v,4);}
    TraceHeap(){w(pawn,base+0x500);w(pawn+4,listener);data[pawn+8-base]=1;data[pawn+9-base]=4;
        w(pawn+24,base+0x600);w(pawn+28,1);w(pawn+32,1);w(base+0x600,volume);
        w(listener,2);w(listener+4,base+0x700);w(listener+8,1);w(listener+12,1);w(base+0x700,cp);w(cp,volume);
    }
    bool read(uint32_t a,void* out,uint32_t bytes){++reads;if(a<base||uint64_t(a)-base+bytes>data.size())return false;
        if(mutate&&a==cp){if(mutate==1)w(listener+8,2);if(mutate==2)w(pawn,base+0x504);if(mutate==3)w(base+0x600,base+0x500);}
        std::memcpy(out,data.data()+a-base,bytes);return true;}
    TutorialTraceSnapshot snapshot(){return ReadTutorialTrace([&](uint32_t a,void* d,uint32_t n){return read(a,d,n);},pawn,layout);}
};
}
TEST(tutorial_trace_reads_actual_touch_relationship_and_native_state) {
    TraceHeap h;auto s=h.snapshot();CHECK(s.valid);CHECK(s.pawn==h.pawn&&s.listener==h.listener);CHECK(s.move==1&&s.challenge==2);
    CHECK(s.nextHeader.num==1);CHECK(s.next[0].object==h.cp&&s.next[0].volume==h.volume);CHECK(s.next[0].touching);
    h.w(h.cp,0);s=h.snapshot();CHECK(s.valid);CHECK(!s.next[0].touching);h.w(h.base+0x600,h.cp);CHECK(h.snapshot().next[0].touching);
}
TEST(tutorial_trace_rejects_unreadable_oversized_and_mutating_arrays_with_bounded_reads) {
    for(int why=0;why<7;++why){TraceHeap h;
        if(why==0)h.layout.touching=-1;
        if(why==1)h.w(h.listener+8,33);
        if(why==2)h.w(h.pawn+24,0xfffffffc);
        if(why==3)h.mutate=1;
        if(why==4)h.w(h.pawn+32,0);
        if(why==5)h.mutate=2;
        if(why==6)h.mutate=3;
        CHECK(!h.snapshot().valid);CHECK(h.reads<600);
    }
}
