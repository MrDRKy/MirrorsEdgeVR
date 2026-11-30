#pragma once
#include "engine.hpp"
#include <intrin.h>
namespace mevr_game {
// ME2008 mesh slot0x1C4: new L2W exists before render-pose copy. Known caller only.
class ArmTransformHook {
    using Original=uint64_t(__fastcall*)(void*,void*);
    static inline Original original_=nullptr;
public:
    using Post=void(*)(uint32_t);
    static inline Post post=nullptr;
    static inline uintptr_t expectedCaller=0;
    static inline bool installed=false;
    static inline unsigned faults=0;
    static void CppPost(uint32_t self)noexcept{try{if(post)post(self);}catch(...){++faults;}}
    static void SafePost(uint32_t self)noexcept{__try{CppPost(self);}__except(EXCEPTION_EXECUTE_HANDLER){++faults;}}
    static uint64_t __fastcall Thunk(void* self,void* edx){const auto caller=uintptr_t(_ReturnAddress());const auto result=original_(self,edx);if(!expectedCaller||caller==expectedCaller)SafePost(uint32_t(uintptr_t(self)));return result;}
    static bool InstallBodyAt(uint8_t* target,Post fn,uintptr_t caller=0){
#if defined(_M_IX86)
        if(installed)return post==fn&&expectedCaller==caller;const uint8_t expected[]={0x55,0x8B,0xEC,0x83,0xE4,0xF0};
        uint8_t actual[6];InProcMem mem;if(!mem.Read(uint32_t(uintptr_t(target)),actual,6)||std::memcmp(actual,expected,6))return false;
        auto* tr=(uint8_t*)VirtualAlloc(nullptr,32,MEM_COMMIT|MEM_RESERVE,PAGE_EXECUTE_READWRITE);if(!tr)return false;
        std::memcpy(tr,expected,6);tr[6]=0xE9;*(int32_t*)(tr+7)=int32_t((target+6)-(tr+11));
        FlushInstructionCache(GetCurrentProcess(),tr,32);
        DWORD old=0;if(!VirtualProtect(target,6,PAGE_EXECUTE_READWRITE,&old)){VirtualFree(tr,0,MEM_RELEASE);return false;}
        original_=reinterpret_cast<Original>(tr);post=fn;expectedCaller=caller;
        target[0]=0xE9;*(int32_t*)(target+1)=int32_t((uint8_t*)&Thunk-(target+5));target[5]=0x90;
        VirtualProtect(target,6,old,&old);FlushInstructionCache(GetCurrentProcess(),target,6);installed=true;return true;
#else
        return false;
#endif
    }
    static bool Install(uint32_t mesh,Post fn){
        if(installed)return true;InProcMem mem;uint32_t vt=0,slot=0;
        const auto target=uintptr_t(GetModuleHandleW(nullptr))+(0xD19B10-0x400000);
        if(!mem.Read(mesh,&vt,4)||!mem.Read(vt+0x1c4,&slot,4)||slot!=target)return false;
        return InstallBodyAt((uint8_t*)target,fn,uintptr_t(GetModuleHandleW(nullptr))+(0xD31445-0x400000));
    }
};
}
