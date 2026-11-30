#pragma once
#include <windows.h>
#include <atomic>
#include <cstdint>
namespace mevr_game {
struct TutorialExecProbe {
    using Original=void(__fastcall*)(void*,void*,void*,void*);
    using Observer=void(*)(unsigned,bool,uintptr_t,uint64_t,uint64_t,unsigned);
    static inline uintptr_t original[32]={};
    static inline Observer observer=nullptr;
    static inline std::atomic<DWORD> thread{0};
    static inline std::atomic<bool> active{false};
    static inline std::atomic<unsigned> faults{0},wrongThread{0};
    static inline thread_local uint64_t serial=0,current=0;
    static inline thread_local unsigned depth=0;
    static inline uint64_t observerTicks=0,observerMaxTicks=0;
    static void Cost(LARGE_INTEGER start){LARGE_INTEGER end;QueryPerformanceCounter(&end);const auto ticks=uint64_t(end.QuadPart-start.QuadPart);observerTicks+=ticks;if(ticks>observerMaxTicks)observerMaxTicks=ticks;}
    static void Cpp(unsigned slot,bool enter,uintptr_t self,uint64_t span,uint64_t parent,unsigned level)noexcept{
        try{if(observer)observer(slot,enter,self,span,parent,level);}catch(...){faults.fetch_add(1);active=false;}
    }
    static void Safe(unsigned slot,bool enter,uintptr_t self,uint64_t span,uint64_t parent,unsigned level){
        LARGE_INTEGER start;QueryPerformanceCounter(&start);
        __try{Cpp(slot,enter,self,span,parent,level);}
        __except(EXCEPTION_EXECUTE_HANDLER){faults.fetch_add(1);active=false;}
        Cost(start);
    }
    template<unsigned N> static void __fastcall Thunk(void* self,void* edx,void* frame,void* result){
        const bool sameThread=GetCurrentThreadId()==thread.load();
        if(!sameThread)wrongThread.fetch_add(1);
        const bool observe=sameThread&&active.load();
        const uint64_t parent=current,span=observe?++serial:0;
        if(observe){current=span;++depth;Safe(N,true,uintptr_t(self),span,parent,depth);}
        __try{reinterpret_cast<Original>(original[N])(self,edx,frame,result);}
        __finally{if(observe){if(!AbnormalTermination()&&active.load())Safe(N,false,uintptr_t(self),span,parent,depth);--depth;current=parent;}}
    }
};
}
