#pragma once
#include "game_tick.hpp"
#include "../core/blur_guard.hpp"
#include <map>
#include <string>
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

// TdHUD.Tick calls EffectManager.Update. Apply the guard after that call on the game thread.
struct HudBlurTick {
    static inline uint32_t original=0,function=0;
    static inline std::atomic<long> calls{0},changes{0},forcedClears{0},faults{0},missing{0},unresolved{0},seen{0};
    static inline EngineLink* engine=nullptr;
    static inline thread_local bool inside=false;
    static void __fastcall Thunk(void* self,void* edx,void* stack,void* result) {
        using Fn=void(__fastcall*)(void*,void*,void*,void*);
        reinterpret_cast<Fn>(uintptr_t(original))(self,edx,stack,result);
        if(inside || !engine || GetCurrentThreadId()!=GameTick::tid.load()) return;
        inside=true; ++calls;
        __try { Guard(uint32_t(uintptr_t(self))); } __except(EXCEPTION_EXECUTE_HANDLER) { ++faults; }
        inside=false;
    }
    static void Guard(uint32_t hud) {
        auto& rf=engine->refl(); auto& mem=engine->mem();
        auto alive=[&](uint32_t o) { uint32_t i=0; return o && rf.U32(o+4,&i) && rf.Obj(i)==o; };
        if(!alive(hud)) { ++missing; return; }
        static std::map<std::pair<uint32_t,std::string>,int> offsets;
        static std::map<std::pair<uint32_t,std::string>,std::pair<uint32_t,uint32_t>> bools;
        auto offset=[&](uint32_t cls,const char* name) { auto key=std::make_pair(cls,std::string(name)); auto it=offsets.find(key); if(it==offsets.end())it=offsets.emplace(key,rf.PropOffset(cls,name)).first; return it->second; };
        auto child=[&](uint32_t o,const char* name) { uint32_t v=0; if(!alive(o))return v; int off=offset(rf.ClassOf(o),name); if(off<0 || !rf.U32(o+off,&v) || !alive(v))return uint32_t(0); return v; };
        const uint32_t manager=child(hud,"EffectManager");
        if(!manager) { ++missing; return; }
        const uint32_t motion=child(manager,"MotionBlur"),dof=child(manager,"DOFAndBloomPP"),ui=child(manager,"UIBlurPP_UI");
        seen.fetch_or((motion?1:0)|(dof?2:0)|(ui?4:0));
        auto flag=[&](uint32_t o,const char* name) {
            uint32_t cls=rf.ClassOf(o); auto key=std::make_pair(cls,std::string(name)); auto it=bools.find(key);
            if(it==bools.end()) { uint32_t off=0,mask=0; rf.BoolLoc(0,cls,name,&off,&mask); it=bools.emplace(key,std::make_pair(off,mask)).first; }
            const auto v=it->second; uint32_t x=0; if(!v.second) { ++unresolved; return; } if(rf.U32(o+v.first,&x) && (x&v.second)) { x=mevr::ClearBlurBit(x,v.second); if(mem.Write(o+v.first,&x,4)) { ++changes; if(o==motion && std::strcmp(name,"TdMotionBlurForce")==0) ++forcedClears; } }
        };
        auto number=[&](uint32_t o,const char* name) {
            const int off=offset(rf.ClassOf(o),name); if(off<0) { ++unresolved; return; } float value=0; if(rf.ReadBytes(o+off,&value,4) && value!=0.f) { const float zero=0.f; if(mem.Write(o+off,&zero,4)) ++changes; }
        };
        mevr::SuppressBlurEffects(motion,dof,ui,flag,number);
    }
    static void Install(EngineLink& eng) {
        engine=&eng; if(!GameTick::tid.load())return;
        auto& rf=eng.refl(); const uint32_t replacement=uint32_t(uintptr_t(&Thunk));
        if(function) { uint32_t index=0; if(rf.U32(function+4,&index) && rf.Obj(index)==function && rf.FuncPtr(function)==replacement)return; function=0; }
        const uint32_t cls=rf.FindClass("TdHUD"),fn=cls?rf.FindFunction(cls,"Tick"):0;
        const uint32_t old=fn?rf.FuncPtr(fn):0; if(!old || !EngineLink::IsExecutable(old))return;
        if(old==replacement) { function=fn; return; }
        original=old;
        if(eng.mem().Write(fn+0xAC,&replacement,4))function=fn;
    }
};
}
