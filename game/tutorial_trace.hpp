#pragma once
#include "engine.hpp"
#include "game_tick.hpp"
#include "tutorial_exec_probe.hpp"
#include "../core/tutorial_trace.hpp"
#include <sstream>
#include <iomanip>
#include <locale>
#include <memory>
#include <utility>
#include <cstdio>
void MevrGameLog(const char*,...);
namespace mevr_game {
// GT-only diagnostic. It never consumes FFrame parameters or invokes a game function.
class TutorialTrace {
    friend struct TutorialTraceTestAccess;
    using Rf=mevr::ue3::Reflect<InProcMem>;
    static inline TutorialTrace* owner_=nullptr;
    std::unique_ptr<Rf> rf_;
    const InProcMem* mem_=nullptr;
    HANDLE file_=INVALID_HANDLE_VALUE;
    uint32_t pawn_=0,layoutPawn_=0;const char* readStatus_="not_sampled";
    mevr::TutorialTraceLayout layout_;
    uint64_t poll_=0,install_=0,lastWrite_=0,bytes_=0,seq_=0,vrStamp_=0,vrTick_=0;
    bool requested_=false,capped_=false,vrActive_=false,sliding_=false,tucked_=false,grounded_=false;
    mevr::TutorialTraceSnapshot previous_{};bool havePrevious_=false;
    uint32_t functions_[32]={};std::string hookNames_[32];unsigned hooks_=0;
    void Fail()noexcept{
        TutorialExecProbe::faults.fetch_add(1);TutorialExecProbe::active=false;capped_=true;
        if(file_!=INVALID_HANDLE_VALUE){const char* line="{\"kind\":\"observer_fault\",\"disabled\":true}\n";DWORD done=0;WriteFile(file_,line,DWORD(std::strlen(line)),&done,nullptr);CloseHandle(file_);file_=INVALID_HANDLE_VALUE;}
    }
    void CppWrite(const char* reason,int value,bool force)noexcept{try{Write(reason,value,0,0,0,force);}catch(...){Fail();}}
    void SafeWrite(const char* reason,int value,bool force)noexcept{
        LARGE_INTEGER start;QueryPerformanceCounter(&start);
        __try{CppWrite(reason,value,force);}__except(EXCEPTION_EXECUTE_HANDLER){Fail();}TutorialExecProbe::Cost(start);
    }
    void CppTick(EngineLink& eng,uint32_t pawn)noexcept{try{TickImpl(eng,pawn);}catch(...){Fail();}}
    static constexpr uint64_t maxBytes_=16ull*1024*1024;
    static std::string Quote(const std::string& s){
        std::string out="\"";for(unsigned char c:s){if(c=='"'||c=='\\'){out+='\\';out+=char(c);}else if(c<32){char b[8];std::snprintf(b,sizeof b,"\\u%04x",unsigned(c));out+=b;}else out+=char(c);}return out+'"';
    }
    static std::wstring Path(const wchar_t* tail){wchar_t p[MAX_PATH]{};if(!GetEnvironmentVariableW(L"LOCALAPPDATA",p,MAX_PATH))return {};return std::wstring(p)+L"\\MeVR\\"+tail;}
    bool Alive(uint32_t o){uint32_t index=0;return o>=0x10000&&rf_->U32(o+4,&index)&&index<rf_->NumObjects()&&rf_->Obj(index)==o;}
    std::string Name(uint32_t o){if(!o||!Alive(o))return {};auto s=rf_->ObjName(o);uint32_t number=0;if(rf_->U32(o+0x30,&number)&&number)s+="_"+std::to_string(number-1);return s;}
    uint32_t State(uint32_t object){
        for(uint32_t offset:{0x18u,0x14u,0x1cu}){uint32_t frame=0,state=0;if(rf_->U32(object+offset,&frame)&&frame&&rf_->U32(frame+4,&state)&&Alive(state)&&rf_->ClassName(state)=="State")return state;}return 0;
    }
    void Line(std::string line){
        if(file_==INVALID_HANDLE_VALUE)return;line+='\n';
        if(bytes_+line.size()+128>maxBytes_){
            const char* tail="{\"kind\":\"capture_limit\",\"truncated\":true}\n";DWORD done=0;WriteFile(file_,tail,DWORD(std::strlen(tail)),&done,nullptr);
            capped_=true;TutorialExecProbe::active=false;CloseHandle(file_);file_=INVALID_HANDLE_VALUE;MevrGameLog("[tutorial-trace] capture limit, trace disabled");return;
        }
        DWORD done=0;if(!WriteFile(file_,line.data(),DWORD(line.size()),&done,nullptr)||done!=line.size()){
            TutorialExecProbe::active=false;CloseHandle(file_);file_=INVALID_HANDLE_VALUE;MevrGameLog("[tutorial-trace] write failed");return;
        }bytes_+=done;
    }
    void Start(EngineLink& eng){
        mem_=&eng.mem();rf_=std::make_unique<Rf>(*mem_);rf_->Init();layoutPawn_=0;havePrevious_=false;bytes_=seq_=0;capped_=false;
        SYSTEMTIME t;GetSystemTime(&t);static unsigned nonce=0;wchar_t name[128]{};
        for(int attempt=0;attempt<8;++attempt){swprintf_s(name,L"tutorial_trace_%04u%02u%02u_%02u%02u%02u_%03u_%lu_%u.jsonl",t.wYear,t.wMonth,t.wDay,t.wHour,t.wMinute,t.wSecond,t.wMilliseconds,GetCurrentProcessId(),++nonce);
            file_=CreateFileW(Path(name).c_str(),GENERIC_WRITE,FILE_SHARE_READ,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);if(file_!=INVALID_HANDLE_VALUE)break;}
        if(file_==INVALID_HANDLE_VALUE){MevrGameLog("[tutorial-trace] open failed error=%lu",GetLastError());return;}
        owner_=this;TutorialExecProbe::observer=&HookEvent;TutorialExecProbe::thread=GetCurrentThreadId();TutorialExecProbe::active=true;
        LARGE_INTEGER frequency;QueryPerformanceFrequency(&frequency);
        Line("{\"qpc_frequency\":"+std::to_string(frequency.QuadPart)+",\"kind\":\"header\",\"schema\":1,\"pid\":"+std::to_string(GetCurrentProcessId())+",\"tid\":"+std::to_string(GetCurrentThreadId())+",\"t_ms\":"+std::to_string(GetTickCount64())+",\"max_bytes\":"+std::to_string(maxBytes_)+",\"hook_path\":\"UFunction.Func\",\"internal_vm_coverage\":\"not_guaranteed_use_native_Touch_envelope\",\"gameplay_changes\":false}");
        MevrGameLog("[tutorial-trace] started separate JSONL pid=%lu",GetCurrentProcessId());
    }
    void Stop(){TutorialExecProbe::active=false;if(file_!=INVALID_HANDLE_VALUE){Line("{\"kind\":\"stop\",\"observer_faults\":"+std::to_string(TutorialExecProbe::faults.load())+",\"wrong_thread\":"+std::to_string(TutorialExecProbe::wrongThread.load())+"}");if(file_!=INVALID_HANDLE_VALUE)CloseHandle(file_);file_=INVALID_HANDLE_VALUE;}}
    mevr::TutorialTraceSnapshot Snapshot(){
        mevr::TutorialTraceSnapshot empty;empty.pawn=pawn_;
        readStatus_="reflection_unavailable";if(!rf_||(!rf_->Ok()&&!rf_->Init())||!rf_->Refresh())return empty;
        readStatus_="pawn_identity_invalid";if(!Alive(pawn_))return empty;
        const auto cls=rf_->ClassOf(pawn_),tutorialPawn=rf_->FindClass("TdTutorialPawn");
        readStatus_="not_tutorial_pawn";if(!tutorialPawn||!rf_->IsA(cls,tutorialPawn))return empty;
        if(layoutPawn_!=cls){layoutPawn_=cls;layout_.world=rf_->PropOffset(cls,"WorldInfo");layout_.listener=rf_->PropOffset(cls,"TutorialListener");layout_.move=rf_->PropOffset(cls,"MovementState");layout_.physics=rf_->PropOffset(cls,"Physics");layout_.location=rf_->PropOffset(cls,"Location");layout_.touching=rf_->PropOffset(cls,"Touching");
            const auto game=rf_->FindClass("TdSPTutorialGame"),cp=rf_->FindClass("TdTutorialCheckpoint");
            layout_.challenge=rf_->PropOffset(game,"ActiveMovementChallenge");layout_.next=rf_->PropOffset(game,"NextCheckPoints");layout_.last=rf_->PropOffset(game,"LastCheckPoint");layout_.touchVolume=rf_->PropOffset(cp,"TouchVolume");}
        auto s=mevr::ReadTutorialTrace([&](uint32_t a,void* d,uint32_t n){return mem_->Read(a,d,n);},pawn_,layout_);
        readStatus_="read_or_closing_validation_failed";if(!s.valid)return s;
        if(!Alive(s.world)||!Alive(s.listener)||!rf_->IsA(rf_->ClassOf(s.listener),rf_->FindClass("TdSPTutorialGame")))s.valid=false;
        for(uint32_t i=0;i<s.nextHeader.num;++i)if(!Alive(s.next[i].object)||(s.next[i].volume&&!Alive(s.next[i].volume)))s.valid=false;
        if(!Alive(pawn_))s.valid=false;
        readStatus_=s.valid?"ok":"identity_validation_failed";return s;
    }
    static bool SameShape(const mevr::TutorialTraceSnapshot& a,const mevr::TutorialTraceSnapshot& b){
        bool same=a.valid==b.valid&&a.pawn==b.pawn&&a.world==b.world&&a.listener==b.listener&&a.last==b.last&&a.move==b.move&&a.physics==b.physics&&a.challenge==b.challenge&&
            a.nextHeader.num==b.nextHeader.num&&a.touchHeader.num==b.touchHeader.num&&
            std::memcmp(a.touching.data(),b.touching.data(),sizeof a.touching)==0;
        for(size_t i=0;i<a.next.size();++i)same=same&&a.next[i].object==b.next[i].object&&a.next[i].volume==b.next[i].volume&&a.next[i].touching==b.next[i].touching;
        return same;
    }
    void Write(const char* reason,int value,uint64_t span,uint64_t parent,unsigned depth,bool force,uint32_t callbackSelf=0){
        if(file_==INVALID_HANDLE_VALUE||capped_)return;const auto s=Snapshot();const uint64_t now=GetTickCount64();
        const bool vrKnown=vrStamp_&&now>=vrStamp_&&now-vrStamp_<=100;
        if(!force&&!sliding_&&havePrevious_&&SameShape(s,previous_)&&now-lastWrite_<250)return;
        previous_=s;havePrevious_=true;lastWrite_=now;
        std::ostringstream o;o.imbue(std::locale::classic());o<<std::setprecision(9);
        o<<"{\"kind\":\"snapshot\",\"seq\":"<<++seq_<<",\"t_ms\":"<<now<<",\"tid\":"<<GetCurrentThreadId()<<",\"observer_ticks\":"<<TutorialExecProbe::observerTicks<<",\"observer_max_ticks\":"<<TutorialExecProbe::observerMaxTicks<<",\"reason\":"<<Quote(reason)<<",\"callback_self\":"<<callbackSelf<<",\"callback_self_name\":"<<Quote(Name(callbackSelf))<<",\"value\":"<<value<<",\"span\":"<<span<<",\"parent\":"<<parent<<",\"depth\":"<<depth<<",\"valid\":"<<int(s.valid)
         <<",\"read_status\":"<<Quote(readStatus_)<<",\"pawn_class\":"<<Quote(s.pawn&&rf_?Name(rf_->ClassOf(s.pawn)):"")<<",\"pawn\":"<<s.pawn<<",\"world\":"<<s.world<<",\"listener\":"<<s.listener<<",\"state\":"<<Quote(s.listener?Name(State(s.listener)):"")<<",\"native_move\":"<<unsigned(s.move)<<",\"physics\":"<<unsigned(s.physics)<<",\"challenge\":"<<unsigned(s.challenge)<<",\"last\":"<<s.last<<",\"last_name\":"<<Quote(Name(s.last))
         <<",\"location\":["<<(std::isfinite(s.location[0])?s.location[0]:0)<<','<<(std::isfinite(s.location[1])?s.location[1]:0)<<','<<(std::isfinite(s.location[2])?s.location[2]:0)<<"],\"vr_known\":"<<int(vrKnown)<<",\"vr_age_ms\":"<<(vrStamp_&&now>=vrStamp_?now-vrStamp_:0)<<",\"vr_tick\":"<<vrTick_<<",\"vr_active\":"<<int(vrActive_)<<",\"sliding\":"<<int(sliding_)<<",\"tucked\":"<<int(tucked_)<<",\"grounded\":"<<int(grounded_)<<",\"observer_faults\":"<<TutorialExecProbe::faults.load()<<",\"wrong_thread\":"<<TutorialExecProbe::wrongThread.load()<<",\"next\":[";
        for(uint32_t n=0;s.valid&&n<s.nextHeader.num;++n){const auto& cp=s.next[n];if(n)o<<',';o<<"{\"object\":"<<cp.object<<",\"name\":"<<Quote(Name(cp.object))<<",\"volume\":"<<cp.volume<<",\"volume_name\":"<<Quote(Name(cp.volume))<<",\"touching\":"<<int(cp.touching);
            float location[3]={};const int off=cp.volume?rf_->PropOffset(rf_->ClassOf(cp.volume),"Location"):-1;
            const bool known=off>=0&&mem_->Read(cp.volume+off,location,12)&&std::isfinite(location[0])&&std::isfinite(location[1])&&std::isfinite(location[2]);
            o<<",\"volume_location_known\":"<<int(known)<<",\"volume_location\":["<<(known?location[0]:0)<<','<<(known?location[1]:0)<<','<<(known?location[2]:0)<<"]}";}
        bool ownTouch=false;for(uint32_t n=0;s.valid&&n<s.touchHeader.num;++n)if(s.touching[n]==callbackSelf)ownTouch=true;
        o<<"],\"own_pawn_touching_callback_self\":"<<int(ownTouch)<<",\"touching\":[";for(uint32_t n=0;s.valid&&n<s.touchHeader.num;++n){if(n)o<<',';o<<s.touching[n];}o<<"]}";Line(o.str());
    }
    template<size_t... N> static std::array<uintptr_t,sizeof...(N)> Thunks(std::index_sequence<N...>){return {uintptr_t(&TutorialExecProbe::Thunk<unsigned(N)>)...};}
    void Patch(uint32_t fn,const std::string& name){
        if(!fn||!Alive(fn)||hooks_==32)return;for(unsigned n=0;n<hooks_;++n)if(functions_[n]==fn)return;
        const auto thunks=Thunks(std::make_index_sequence<32>{});const uint32_t old=rf_->FuncPtr(fn),replacement=uint32_t(thunks[hooks_]);
        if(!EngineLink::IsExecutable(old))return;const unsigned slot=hooks_;TutorialExecProbe::original[slot]=old;hookNames_[slot]=name;
        if(!const_cast<InProcMem*>(mem_)->Write(fn+0xac,&replacement,4))return;functions_[hooks_++]=fn;
        Line("{\"kind\":\"hook\",\"slot\":"+std::to_string(slot)+",\"function\":"+std::to_string(fn)+",\"original_exec\":"+std::to_string(old)+",\"name\":"+Quote(name)+"}");
    }
    void Install(){
        if(!rf_||!rf_->Ok())return;const uint32_t cls=rf_->FindClass("TdSPTutorialGame");if(!cls)return;
        uint32_t scopes[16]={cls};unsigned count=1;uint32_t child=0;rf_->U32(cls+0x4c,&child);
        for(unsigned n=0;child&&n<2048;++n){if(rf_->ClassName(child)=="State"&&count<16)scopes[count++]=child;uint32_t next=0;if(!rf_->U32(child+0x40,&next))break;child=next;}
        const char* names[]={"OnCheckpointCompleted","ProcessCompletedCheckpoint","ReStartMovementChallenge","OnPlayerSetMove","OnTutorialEvent","TestCheckpointCompletion","OnLastCheckpointCompleted"};
        for(unsigned scope=0;scope<count;++scope)for(const auto name:names)Patch(rf_->FindFunction(scopes[scope],name),Name(scopes[scope])+"."+name);
        for(const char* name:{"TdCheckpointVolume","TdPlaceableCheckpoint"}){const auto owner=rf_->FindClass(name),fn=owner?rf_->FindFunction(owner,"Touch"):0;
            if(fn&&rf_->Outer(fn)==owner)Patch(fn,std::string(name)+".Touch");}
    }
    static void HookEvent(unsigned slot,bool enter,uintptr_t self,uint64_t span,uint64_t parent,unsigned depth){
        auto* o=owner_;if(!o||!o->rf_||slot>=o->hooks_)return;
        const auto s=o->Snapshot();if(s.listener!=uint32_t(self)){
            if(!s.valid||!o->Alive(uint32_t(self)))return;const auto cls=o->rf_->ClassOf(uint32_t(self));
            const auto volume=o->rf_->FindClass("TdCheckpointVolume"),checkpoint=o->rf_->FindClass("TdPlaceableCheckpoint");
            if(!(volume&&o->rf_->IsA(cls,volume))&&!(checkpoint&&o->rf_->IsA(cls,checkpoint)))return;
            uint32_t world=0;const int off=o->rf_->PropOffset(cls,"WorldInfo");if(off<0||!o->rf_->U32(uint32_t(self)+off,&world)||world!=s.world)return;
        }
        const auto reason=o->hookNames_[slot]+(enter?".enter":".leave");o->Write(reason.c_str(),0,span,parent,depth,true,uint32_t(self));
    }
    void TickImpl(EngineLink& eng,uint32_t pawn){
        if(GetCurrentThreadId()!=GameTick::tid.load())return;pawn_=pawn;const auto now=GetTickCount64();
        if(now-poll_>=250){poll_=now;const bool request=GetFileAttributesW(Path(L"tutorial_trace.on").c_str())!=INVALID_FILE_ATTRIBUTES;
            if(request!=requested_){requested_=request;if(request)Start(eng);else Stop();}}
        if(file_==INVALID_HANDLE_VALUE)return;
        if(now-install_>=1000){install_=now;Install();}Write("gt_tick",0,0,0,0,false);
    }
public:
    void Tick(EngineLink& eng,uint32_t pawn)noexcept{LARGE_INTEGER start;QueryPerformanceCounter(&start);__try{CppTick(eng,pawn);}__except(EXCEPTION_EXECUTE_HANDLER){Fail();}TutorialExecProbe::Cost(start);}
    void Vr(bool active,bool sliding,bool tucked,bool grounded,uint64_t tick){vrStamp_=GetTickCount64();vrTick_=tick;vrActive_=active;sliding_=sliding;tucked_=tucked;grounded_=grounded;}
    void Notice(const char* phase,int move,int event){if(TutorialExecProbe::active.load())SafeWrite(phase,move?move:-event,true);}
    void Drive(){if(TutorialExecProbe::active.load())SafeWrite("drive_after",0,false);}
};
}
