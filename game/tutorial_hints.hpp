#pragma once
#include "engine.hpp"
#include "game_tick.hpp"
#include "../core/tutorial_hint_visibility.hpp"
#include "../core/view_roll.hpp"
void MevrGameLog(const char*,...);
namespace mevr_game {
// Visual ownership only. Never close scenes, change their timers or emit events.
class TutorialHints {
    using Rf=mevr::ue3::Reflect<InProcMem>;
    mevr::TutorialHintVisibility visibility_;
    uint64_t lastDiagnostic_=0;unsigned faults_=0;
    bool keep_=false;
    uint32_t lastScene_=0,lastAction_=0;std::string lastKey_;
    static bool Alive(Rf& rf,uint32_t object){uint32_t index=0;return object>=0x10000&&rf.U32(object+4,&index)&&index<rf.NumObjects()&&rf.Obj(index)==object;}
    static int Offset(Rf& rf,uint32_t object,const char* name,const char* type){
        const auto cls=rf.ClassOf(object),prop=rf.FindProp(cls,name);const int off=rf.PropOffset(cls,name);
        return prop&&rf.ClassName(prop)==type&&off>=0&&off<65536?off:-1;
    }
    static uint32_t Object(Rf& rf,uint32_t object,const char* name){uint32_t value=0;const int off=Offset(rf,object,name,"ObjectProperty");return off>=0&&rf.U32(object+off,&value)?value:0;}
    static bool Bool(Rf& rf,uint32_t object,const char* name,bool& value){uint32_t address=0,mask=0,bits=0;if(!rf.BoolLoc(object,rf.ClassOf(object),name,&address,&mask)||!rf.U32(address,&bits))return false;value=(bits&mask)!=0;return true;}
    static bool Text(EngineLink& eng,uint32_t action,std::string& out){
        auto& rf=eng.refl();const int off=Offset(rf,action,"TutorialMessage","StrProperty");uint32_t ptr=0,count=0,capacity=0;
        if(off<0||!rf.U32(action+off,&ptr)||!rf.U32(action+off+4,&count)||!rf.U32(action+off+8,&capacity)||ptr<65536||count<1||count>128||capacity<count||capacity>4096)return false;
        char16_t chars[128]={};if(!eng.mem().Read(ptr,chars,count*2)||chars[count-1]!=0)return false;
        out.clear();for(uint32_t n=0;n+1<count;++n){if(chars[n]==0||chars[n]>=128)return false;out.push_back(char(chars[n]));}return true;
    }
    static bool Call(uint32_t pe,uint32_t object,uint32_t function,void* args){
        using PE=void(__thiscall*)(void*,void*,void*,void*);
        __try{reinterpret_cast<PE>(uintptr_t(pe))(reinterpret_cast<void*>(uintptr_t(object)),reinterpret_cast<void*>(uintptr_t(function)),args,nullptr);return true;}
        __except(EXCEPTION_EXECUTE_HANDLER){return false;}
    }
    bool Set(EngineLink& eng,uint32_t action,const mevr::TutorialHintView& view,uint32_t widget,bool visible){
        auto& rf=eng.refl();
        // Recheck the current binding after any preceding native widget callback.
        if(!Alive(rf,action)||!Alive(rf,view.scene)||Object(rf,action,"Scene")!=view.scene||Object(rf,view.scene,"MessageText")!=view.widget[0]||Object(rf,view.scene,"ScenePanel")!=view.widget[1]||!Alive(rf,widget))return false;
        std::string currentKey;bool currentAccept=false;
        if(!Text(eng,action,currentKey)||currentKey!=view.key||!Bool(rf,action,"bRequireAccept",currentAccept)||currentAccept!=view.requireAccept)return false;
        const auto fn=rf.FindFunction(rf.ClassOf(widget),"SetVisibility");uint32_t field=0,mask=0;int off=-1,count=0;
        if(!fn||!rf.U32(fn+0x4c,&field))return false;
        for(int n=0;field&&n<8;++n){uint32_t offset=0,size=0,bit=0,next=0;
            if(rf.ClassName(field)!="BoolProperty"||rf.ObjName(field)!="bIsVisible"||!rf.U32(field+0x64,&offset)||offset>60||!rf.U32(field+0x48,&size)||size<1||size>4||!rf.U32(field+0x84,&bit)||!bit||(bit&(bit-1))||!rf.U32(field+0x40,&next))return false;
            ++count;off=int(offset);mask=bit;field=next;
        }
        if(field||count!=1||off<0)return false;
        uint32_t vt=0,pe=0;if(!rf.U32(widget,&vt)||!rf.U32(vt+61*4,&pe)||!EngineLink::IsExecutable(pe))return false;
        unsigned char args[64]={};const uint32_t bits=visible?mask:0;std::memcpy(args+off,&bits,4);
        bool hidden=false;const bool called=Call(pe,widget,fn,args),ok=called&&Bool(rf,widget,"bHidden",hidden)&&hidden!=visible;
        MevrGameLog("[tutorial-hints] key=%s widget=%08X visible=%d ok=%d scene=%08X",view.key.c_str(),widget,int(visible),int(ok),view.scene);return ok;
    }
    void CppUpdate(EngineLink& eng,const std::vector<uint32_t>& active) noexcept {try{
        // An observed gap ends ownership, even if the same addresses return.
        // Do not reveal widgets whose hidden state may now belong to the game.
        struct ActiveScope {mevr::TutorialHintVisibility& owner;bool valid=false;~ActiveScope(){if(!valid)owner.Reset();}} scope{visibility_};
        if(faults_>=3||GetCurrentThreadId()!=GameTick::tid.load())return;
        auto& rf=eng.refl();const auto sceneClass=rf.FindClass("TdUIScene_TutorialHUDMessage"),actionClass=rf.FindClass("SeqAct_TdTutorialMessage");
        if(!sceneClass||!actionClass)return;
        uint32_t selected=0;for(const auto scene:active)if(Alive(rf,scene)&&rf.IsA(rf.ClassOf(scene),sceneClass)){if(selected&&selected!=scene)return;selected=scene;}
        for(const auto scene:active){if(!Alive(rf,scene)||!rf.IsA(rf.ClassOf(scene),sceneClass))continue;
            // The game installs this delegate in OnTutorialMessageOpened. Its
            // receiver is the owning action; verify the reverse Scene reference.
            int delegate=Offset(rf,scene,"__OnSceneDeactivated__Delegate","DelegateProperty");
            if(delegate<0)delegate=Offset(rf,scene,"OnSceneDeactivated","DelegateProperty");
            uint32_t action=0;if(delegate<0||!rf.U32(scene+delegate,&action)||!Alive(rf,action)||!rf.IsA(rf.ClassOf(action),actionClass)||Object(rf,action,"Scene")!=scene){
                const auto now=GetTickCount64();if(now-lastDiagnostic_>5000){lastDiagnostic_=now;MevrGameLog("[tutorial-hints] unresolved delegate scene=%08X offset=%d receiver=%08X",scene,delegate,action);}continue;
            }
            mevr::TutorialHintView v;v.scene=scene;v.widget[0]=Object(rf,scene,"MessageText");v.widget[1]=Object(rf,scene,"ScenePanel");
            const auto labelClass=rf.FindClass("UILabel"),panelClass=rf.FindClass("UIPanel");
            if(!Alive(rf,v.widget[0])||!Alive(rf,v.widget[1])||!labelClass||!panelClass||!rf.IsA(rf.ClassOf(v.widget[0]),labelClass)||!rf.IsA(rf.ClassOf(v.widget[1]),panelClass)||!Bool(rf,action,"bRequireAccept",v.requireAccept)||!Bool(rf,v.widget[0],"bHidden",v.hidden[0])||!Bool(rf,v.widget[1],"bHidden",v.hidden[1])||!Text(eng,action,v.key))continue;
            const int duration=Offset(rf,action,"Duration","FloatProperty");if(duration<0||!eng.mem().Read(action+duration,&v.duration,4))continue;
            if(scene!=lastScene_||action!=lastAction_||v.key!=lastKey_){lastScene_=scene;lastAction_=action;lastKey_=v.key;MevrGameLog("[tutorial-hints] binding scene=%08X action=%08X key=%s duration=%.2f accept=%d keep=%d",scene,action,v.key.c_str(),v.duration,int(v.requireAccept),int(keep_));}
            v.valid=true;scope.valid=true;if(keep_&&!(v.key=="CoilJump"&&mevr::CoilAutoHide().load()))v.requireAccept=true;
            visibility_.Update(v,[&](uint32_t widget,bool show){return Set(eng,action,v,widget,show);});
        }
    }catch(...){++faults_;}}
public:
    void Invalidate(){visibility_.Reset();}
    TutorialHints(){char value[8]={};keep_=!(GetEnvironmentVariableA("MEVR_HIDE_TUTORIAL_HINTS",value,sizeof(value))&&value[0]=='1');}   // D33: подсказки обучения показываются (скрытие отклонено пользователем); MEVR_HIDE_TUTORIAL_HINTS=1 включает прежнее скрытие
    void Update(EngineLink& eng,const std::vector<uint32_t>& active) noexcept {
        __try{CppUpdate(eng,active);}__except(EXCEPTION_EXECUTE_HANDLER){visibility_.Reset();++faults_;}
    }
};
}
