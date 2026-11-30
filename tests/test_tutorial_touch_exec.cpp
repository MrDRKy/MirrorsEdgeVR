#define NOMINMAX
#include "harness.hpp"
#include "../game/tutorial_touch.hpp"
namespace mevr_game {
struct TutorialTouchTestAccess {
    struct Bridge {
        using Lease=mevr::TutorialMoveLease;
        static inline Bridge* owner_=nullptr;static inline uintptr_t originals_[2]={};
        DWORD thread_=GetCurrentThreadId();unsigned nesting_=0;uint8_t state=1;
        int calls=0;bool raise=false,nested=false,change=false;
        static Lease SafeBegin(Bridge* o,uint32_t){return mevr::BeginTutorialMove(o->nesting_?0:16,[&](uint8_t& v){v=o->state;return true;},[&](uint8_t v){o->state=v;return true;});}
        static void SafeEnd(Bridge* o,const Lease& l){mevr::EndTutorialMove(l,true,[&](uint8_t& v){v=o->state;return true;},[&](uint8_t v){o->state=v;return true;});}
    };
    static void __fastcall Original(void* self,void* edx,void* frame,void* result){
        auto* b=Bridge::owner_;++b->calls;CHECK(self==(void*)0x1234&&edx==(void*)0x5678&&frame==(void*)0xABCD);
        CHECK(b->state==16);CHECK(b->nesting_==(b->calls==1?1:2));
        if(b->nested&&b->calls==1)TutorialTouch::Thunk<0,Bridge>(self,edx,frame,result);
        if(b->change)b->state=3;
        if(b->raise)RaiseException(0xE0000ABE,0,0,nullptr);
        *static_cast<int*>(result)=42;
    }
    static void Invoke(int* result){TutorialTouch::Thunk<0,Bridge>((void*)0x1234,(void*)0x5678,(void*)0xABCD,result);}
    static bool Catch(int* result){__try{Invoke(result);return false;}__except(GetExceptionCode()==0xE0000ABE?EXCEPTION_EXECUTE_HANDLER:EXCEPTION_CONTINUE_SEARCH){return true;}}
    static void Run(int mode){Bridge b;Bridge::owner_=&b;Bridge::originals_[0]=uintptr_t(&Original);b.raise=mode==1;b.nested=mode==2;b.change=mode==3;
        int result=0;if(b.raise)CHECK(Catch(&result));else{Invoke(&result);CHECK(result==42);}
        CHECK(b.calls==(b.nested?2:1));CHECK(b.nesting_==0);CHECK(b.state==(b.change?3:1));Bridge::owner_=nullptr;
    }
};
}
TEST(tutorial_touch_actual_dispatch_original_once_exception_nested_and_native_change){
    for(int mode=0;mode<4;++mode)mevr_game::TutorialTouchTestAccess::Run(mode);
}
