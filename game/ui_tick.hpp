#pragma once
#include "game_tick.hpp"
namespace mevr_game {
// ME3716 ProcessEvent (0114AD67..0114AD70) dispatches Func@AC for script events too.
// Observe after the original UI event; never execute UE commands from Present.
struct UiTick {
    using Handler=void(*)(uint32_t);
    static inline Handler handler=nullptr;
    static inline uint32_t original[7]={},function[7]={};
    static inline std::atomic<long> calls{0},wrongThread{0},faults{0};
    static inline thread_local int depth=0;
    template<int N> static void __fastcall Thunk(void* self,void* edx,void* stack,void* result){
        using Fn=void(__fastcall*)(void*,void*,void*,void*);
        ++depth;reinterpret_cast<Fn>(uintptr_t(original[N]))(self,edx,stack,result);--depth;
        if(depth)return;
        if(GetCurrentThreadId()!=GameTick::tid.load()){wrongThread.fetch_add(1);return;}
        calls.fetch_add(1);
        if(handler&&faults.load()<3){++depth;__try{handler(uint32_t(uintptr_t(self)));}__except(EXCEPTION_EXECUTE_HANDLER){faults.fetch_add(1);}--depth;}
    }
    static void Install(EngineLink& eng,Handler h){
        handler=h;if(!GameTick::tid.load())return;
        const char* classes[]={"TdUIScene","TdUIScene_Pause","TdUIScene_SplashHint","TdUIScene_MessageBox","TdUIScene_TdCredits","TdUIScene_Unlocks","TdUIScene_ChallengeObjectives"};
        const uintptr_t hooks[]={uintptr_t(&Thunk<0>),uintptr_t(&Thunk<1>),uintptr_t(&Thunk<2>),uintptr_t(&Thunk<3>),uintptr_t(&Thunk<4>),uintptr_t(&Thunk<5>),uintptr_t(&Thunk<6>)};
        auto& rf=eng.refl();
        for(int n=0;n<7;++n){if(function[n])continue;const uint32_t cls=rf.FindClass(classes[n]),fn=cls?rf.FindFunction(cls,"OnPostTick"):0;
            bool duplicate=false;for(int k=0;k<7;++k)if(function[k]&&function[k]==fn)duplicate=true;
            if(!fn||duplicate)continue;const uint32_t old=rf.FuncPtr(fn),replacement=uint32_t(hooks[n]);
            if(!old||!EngineLink::IsExecutable(old))continue;
            original[n]=old;
            if(eng.mem().Write(fn+0xAC,&replacement,4))function[n]=fn;
        }
    }
};
}
