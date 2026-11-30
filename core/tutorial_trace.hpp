#pragma once
#include <cstdint>
#include <array>
#include <cstring>
#include <cmath>
namespace mevr {
struct TutorialTraceLayout {
    int world=-1,listener=-1,move=-1,physics=-1,location=-1,touching=-1;
    int challenge=-1,next=-1,last=-1,touchVolume=-1;
};
struct TutorialTraceArray {uint32_t data=0,num=0,capacity=0;};
static_assert(sizeof(TutorialTraceArray)==12);
struct TutorialTraceCheckpoint {uint32_t object=0,volume=0;bool touching=false;};
struct TutorialTraceSnapshot {
    bool valid=false;uint32_t pawn=0,world=0,listener=0,last=0;
    uint8_t move=0,physics=0,challenge=0;float location[3]={};
    TutorialTraceArray nextHeader,touchHeader;
    std::array<TutorialTraceCheckpoint,32> next{};
    std::array<uint32_t,128> touching{};
};
template<class Read>
TutorialTraceSnapshot ReadTutorialTrace(Read read,uint32_t pawn,const TutorialTraceLayout& l){
    TutorialTraceSnapshot s;s.pawn=pawn;unsigned budget=600;
    auto at=[&](uint32_t object,int offset,void* out,uint32_t bytes){
        if(object<0x10000||offset<0||offset>0x10000||uint64_t(object)+offset+bytes>0x100000000ull||!budget)return false;
        --budget;return read(object+uint32_t(offset),out,bytes);
    };
    if(!at(pawn,l.world,&s.world,4)||!at(pawn,l.listener,&s.listener,4)||s.world<0x10000||s.listener<0x10000)return s;
    if(!at(pawn,l.move,&s.move,1)||!at(pawn,l.physics,&s.physics,1)||!at(pawn,l.location,s.location,12)||
       !at(s.listener,l.challenge,&s.challenge,1)||!at(s.listener,l.last,&s.last,4))return s;
    for(float v:s.location)if(!std::isfinite(v))return s;
    auto header=[&](uint32_t object,int offset,TutorialTraceArray& h,uint32_t max){
        return at(object,offset,&h,12)&&h.num<=max&&h.num<=h.capacity&&h.capacity<=1048576&&
            (!h.num||(h.data>=0x10000&&uint64_t(h.data)+uint64_t(h.num)*4<=0x100000000ull));
    };
    if(!header(s.listener,l.next,s.nextHeader,32)||!header(pawn,l.touching,s.touchHeader,128))return s;
    for(uint32_t i=0;i<s.touchHeader.num;++i)if(!at(s.touchHeader.data,int(i*4),&s.touching[i],4))return s;
    for(uint32_t i=0;i<s.nextHeader.num;++i){auto& cp=s.next[i];
        if(!at(s.nextHeader.data,int(i*4),&cp.object,4)||!at(cp.object,l.touchVolume,&cp.volume,4))return s;
        const auto target=cp.volume?cp.volume:cp.object;
        for(uint32_t k=0;k<s.touchHeader.num;++k)if(s.touching[k]==target)cp.touching=true;
    }
    TutorialTraceArray a,b;uint32_t listener=0,world=0;
    if(!at(s.listener,l.next,&a,12)||!at(pawn,l.touching,&b,12)||
       !at(pawn,l.listener,&listener,4)||!at(pawn,l.world,&world,4)||listener!=s.listener||world!=s.world||
       std::memcmp(&a,&s.nextHeader,12)||std::memcmp(&b,&s.touchHeader,12))return s;
    // Stable headers alone do not establish stable membership inside the arrays.
    for(uint32_t i=0;i<s.touchHeader.num;++i){uint32_t value=0;if(!at(s.touchHeader.data,int(i*4),&value,4)||value!=s.touching[i])return s;}
    for(uint32_t i=0;i<s.nextHeader.num;++i){uint32_t object=0,volume=0;
        if(!at(s.nextHeader.data,int(i*4),&object,4)||object!=s.next[i].object||!at(object,l.touchVolume,&volume,4)||volume!=s.next[i].volume)return s;
    }
    s.valid=true;return s;
}
}
