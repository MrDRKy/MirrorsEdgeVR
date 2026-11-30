#define NOMINMAX
#include "harness.hpp"
#include "../game/tutorial_exec_probe.hpp"
using P=mevr_game::TutorialExecProbe;
namespace {
int order=0,originalCalls=0,observed=0;void* wantedFrame=nullptr;void* wantedEdx=nullptr;bool throwObserver=false;
void __fastcall Original(void* self,void* edx,void* frame,void* result){
    ++originalCalls;CHECK(self==(void*)0x1234);CHECK(frame==wantedFrame&&edx==wantedEdx);++order;*static_cast<int*>(result)=42;
}
void Observer(unsigned slot,bool enter,uintptr_t self,uint64_t span,uint64_t parent,unsigned depth){
    ++observed;CHECK(slot==0&&self==0x1234&&span!=0&&parent==0&&depth==1);
    CHECK(order==(enter?0:2));++order;if(throwObserver)RaiseException(0xE0000ABC,0,0,nullptr);
}
void Setup(){order=originalCalls=observed=0;wantedFrame=(void*)0xDEADBEEF;wantedEdx=(void*)0x5678;throwObserver=false;
    P::original[0]=uintptr_t(&Original);P::observer=&Observer;P::thread=GetCurrentThreadId();P::active=true;P::faults=0;P::wrongThread=0;P::depth=0;P::current=0;}
}
TEST(tutorial_exec_observer_preserves_original_order_result_and_opaque_frame) {
    Setup();int result=0;P::Thunk<0>((void*)0x1234,wantedEdx,wantedFrame,&result);
    CHECK(result==42);CHECK(originalCalls==1);CHECK(observed==2&&order==3);P::active=false;
}
TEST(tutorial_exec_disabled_wrong_thread_and_observer_fault_never_skip_original) {
    for(int why=0;why<3;++why){Setup();if(why==0)P::active=false;if(why==1)P::thread=GetCurrentThreadId()+1;if(why==2)throwObserver=true;
        int result=0;P::Thunk<0>((void*)0x1234,wantedEdx,wantedFrame,&result);CHECK(result==42&&originalCalls==1);
        CHECK(observed==(why==2?1:0));if(why==2)CHECK(P::faults==1&&!P::active.load());P::active=false;
    }
}
namespace {
void __fastcall RaisingOriginal(void*,void*,void*,void*){++originalCalls;RaiseException(0xE0000ABD,0,0,nullptr);}
void FaultObserver(unsigned,bool,uintptr_t,uint64_t,uint64_t,unsigned){throw 123;}
}
TEST(tutorial_exec_original_exception_propagates_but_span_is_cleaned) {
    Setup();P::original[0]=uintptr_t(&RaisingOriginal);bool caught=false;int result=0;
    __try{P::Thunk<0>((void*)0x1234,wantedEdx,wantedFrame,&result);}__except(GetExceptionCode()==0xE0000ABD?EXCEPTION_EXECUTE_HANDLER:EXCEPTION_CONTINUE_SEARCH){caught=true;}
    CHECK(caught&&originalCalls==1);CHECK(P::depth==0&&P::current==0);P::active=false;
}
TEST(tutorial_exec_cpp_observer_exception_is_isolated) {
    Setup();P::observer=&FaultObserver;int result=0;P::Thunk<0>((void*)0x1234,wantedEdx,wantedFrame,&result);
    CHECK(originalCalls==1&&result==42);CHECK(P::faults==1&&!P::active.load());P::active=false;
}
