#pragma once
#include <string>
#include "engine.hpp"
#include "game_tick.hpp"
#include "../core/tutorial_touch.hpp"
#include "../core/tutorial_trace.hpp"
#include <memory>
void MevrGameLog(const char*,...);
namespace mevr_game {
// Narrow bridge for EMC_SlideOne / CP57. No SetMove or native physics ownership.
class TutorialTouch {
    friend struct TutorialTouchTestAccess;
    using Rf=mevr::ue3::Reflect<InProcMem>;
    using Exec=void(__fastcall*)(void*,void*,void*,void*);
    static inline TutorialTouch* owner_=nullptr;
    static inline uintptr_t originals_[2]={};
    std::unique_ptr<Rf> rf_;const InProcMem* mem_=nullptr;
    uint32_t pawn_=0,vrPawn_=0,vrWorld_=0,vrListener_=0,functions_[2]={};
    DWORD thread_=0;uint64_t poll_=0,stamp_=0;bool slide_=false,vault_=false,wall_=false,swing_=false,climb_=false,zip_=false,ledge_=false,fall_=false;uint8_t fallMove_=0;uint64_t fallRetry_=0;uint8_t wallMove_=0,swingMove_=0,climbMove_=0,zipMove_=0,grabMove_=0,coilMove_=0,ledgeMove_=0;uint64_t wallRetry_=0,swingRetry_=0,climbRetry_=0,zipRetry_=0,ledgeRetry_=0;   /* повтор поиска номера в UEnum раз в 5 с, пока он 0 */
    static bool Due(uint64_t& t){const auto n=GetTickCount64();if(n<t)return false;t=n+5000;return true;}uint64_t cp38Stamp_=0;unsigned nesting_=0;uint32_t coilVolume_=0;uint64_t coilStamp_=0;
    mevr::TutorialTraceLayout layout_;
    struct Lease {mevr::TutorialMoveLease value;uint32_t pawn=0,index=0,world=0,listener=0,address=0;int worldOffset=-1,listenerOffset=-1;};
    bool Alive(uint32_t p){uint32_t i=0;return p>=0x10000&&rf_&&rf_->U32(p+4,&i)&&i<rf_->NumObjects()&&rf_->Obj(i)==p;}
    bool Is57(uint32_t cp){uint32_t n=0;return Alive(cp)&&rf_->ObjName(cp)=="TdTutorialCheckpoint"&&rf_->U32(cp+0x30,&n)&&n==58;}
    bool Is77(uint32_t cp){uint32_t n=0;return Alive(cp)&&rf_->ObjName(cp)=="TdTutorialCheckpoint"&&rf_->U32(cp+0x30,&n)&&n==78;}
    bool IsCp(uint32_t cp,uint32_t n2){uint32_t n=0;return Alive(cp)&&rf_->ObjName(cp)=="TdTutorialCheckpoint"&&rf_->U32(cp+0x30,&n)&&n==n2;}
    // Номер MOVE_WallRunningRight читается из cooked UEnum EMovement (UEnum.Names — TArray<FName>, как в [tut]-разведке); 0 — не найден.
    uint8_t ResolveWallMove(){return ResolveMove("MOVE_WallRunningRight");}
    uint8_t ResolveMove(const char* want){
        uint32_t eo=0;for(uint32_t i=0;i<rf_->NumObjects()&&!eo;++i){const uint32_t o=rf_->Obj(i);if(o&&rf_->ObjName(o)=="EMovement"&&rf_->ClassName(o)=="Enum")eo=o;}
        if(!eo)return 0;
        for(uint32_t off=0x2C;off<=0x60;off+=4){uint32_t dat=0,num=0;if(!rf_->U32(eo+off,&dat)||!rf_->U32(eo+off+4,&num)||!dat||num<3||num>200)continue;
            uint32_t i0=0;if(!rf_->U32(dat,&i0))continue;const auto n0=rf_->Name(i0);if(n0.size()<4||n0.find('_')>4)continue;
            for(uint32_t q=0;q<num;++q){uint32_t ix=0;if(rf_->U32(dat+8*q,&ix)&&rf_->Name(ix)==want&&q<255)return uint8_t(q);}
            return 0;}
        return 0;
    }
    bool WalkThrough(uint32_t listener){
        for(uint32_t off:{0x18u,0x14u,0x1cu}){uint32_t frame=0,state=0;
            if(rf_->U32(listener+off,&frame)&&frame&&rf_->U32(frame+4,&state)&&Alive(state)&&rf_->ClassName(state)=="State")return rf_->ObjName(state)=="WalkThrough";}
        return false;
    }
    mevr::TutorialTraceSnapshot Snapshot(){
        if(!Alive(pawn_))return {};const auto cls=rf_->ClassOf(pawn_);
        const auto tutorialPawn=rf_->FindClass("TdTutorialPawn"),game=rf_->FindClass("TdSPTutorialGame"),cp=rf_->FindClass("TdTutorialCheckpoint");
        if(!tutorialPawn||!game||!cp||!rf_->IsA(cls,tutorialPawn))return {};
        layout_.world=rf_->PropOffset(cls,"WorldInfo");layout_.listener=rf_->PropOffset(cls,"TutorialListener");
        layout_.move=rf_->PropOffset(cls,"MovementState");layout_.physics=rf_->PropOffset(cls,"Physics");layout_.location=rf_->PropOffset(cls,"Location");layout_.touching=rf_->PropOffset(cls,"Touching");
        layout_.challenge=rf_->PropOffset(game,"ActiveMovementChallenge");layout_.next=rf_->PropOffset(game,"NextCheckPoints");layout_.last=rf_->PropOffset(game,"LastCheckPoint");layout_.touchVolume=rf_->PropOffset(cp,"TouchVolume");
        auto s=mevr::ReadTutorialTrace([&](uint32_t a,void* d,uint32_t n){return mem_->Read(a,d,n);},pawn_,layout_);
        if(!Alive(s.world)||!Alive(s.listener)||!rf_->IsA(rf_->ClassOf(s.listener),game))s.valid=false;
        return s;
    }
    Lease Begin(uint32_t self){
        Lease l;if(GetCurrentThreadId()==thread_&&!nesting_&&IsCp(self,39))cp38Stamp_=GetTickCount64();   // CP38 (волт): опора для зачёта ETE_SpeedVault
        if(GetCurrentThreadId()==thread_&&!nesting_&&Alive(self)){   // диагностика 31.10: этап 37 засчитывается только при касании объёма в нужный момент; пишем каждое касание, не только подмены
            const auto d=Snapshot();
            if(d.valid&&d.pawn==vrPawn_&&d.challenge==37){uint32_t n=0;rf_->U32(self+0x30,&n);bool expected=false;for(unsigned i=0;i<d.nextHeader.num;++i)if(self==d.next[i].volume||self==d.next[i].object)expected=true;
                if(expected&&d.move==61){coilVolume_=self;coilStamp_=GetTickCount64();}
                MevrGameLog("[tutorial-touch] КАСАНИЕ ch=37%s %08X имя=%u ждём=%d move=%d phys=%d vr(climb=%d)",rf_->ClassName(rf_->ClassOf(self)).c_str(),self,n,(int)expected,(int)d.move,(int)d.physics,(int)climb_);}}
        if(GetCurrentThreadId()!=thread_||nesting_||!(slide_||vault_||wall_||swing_||climb_||zip_||ledge_||fall_)||!stamp_)return l;
        const auto s=Snapshot();if(!s.valid||s.pawn!=vrPawn_||s.world!=vrWorld_||s.listener!=vrListener_||!WalkThrough(s.listener)||!Alive(self))return l;
        uint32_t world=0;const auto cls=rf_->ClassOf(self);const int wo=rf_->PropOffset(cls,"WorldInfo");
        if(wo<0||!rf_->U32(self+wo,&world)||world!=s.world)return l;
        mevr::TutorialTouchEvidence e;e.valid=true;e.sameThread=true;e.active=true;e.grounded=!(vault_||wall_||swing_||climb_||zip_||fall_);e.ledging=ledge_;e.sliding=slide_;e.vaulting=vault_;e.wallRunning=wall_;e.swinging=swing_;e.climbing=climb_;e.zipping=zip_;
        e.now=GetTickCount64();e.stamp=stamp_;e.challenge=s.challenge;e.move=s.move;e.physics=s.physics;
        for(unsigned i=0;i<s.touchHeader.num;++i)if(s.touching[i]==self)e.ownTouch=true;
        for(unsigned i=0;i<s.nextHeader.num;++i)if((ledge_?IsCp(s.next[i].object,22):zip_?(IsCp(s.next[i].object,160)||IsCp(s.next[i].object,42)||IsCp(s.next[i].object,62)||IsCp(s.next[i].object,65)||IsCp(s.next[i].object,69)||IsCp(s.next[i].object,82)||IsCp(s.next[i].object,140)):climb_?(IsCp(s.next[i].object,128)||IsCp(s.next[i].object,90)||IsCp(s.next[i].object,20)||IsCp(s.next[i].object,54)||IsCp(s.next[i].object,152)):swing_?(IsCp(s.next[i].object,135)||IsCp(s.next[i].object,136)||IsCp(s.next[i].object,139)):wall_?IsCp(s.next[i].object,64):vault_?Is77(s.next[i].object):Is57(s.next[i].object))&&(self==s.next[i].volume||self==s.next[i].object))e.expectedCheckpoint=true;
        const auto move=fall_?mevr::TutorialFallMove(e,fallMove_):ledge_?mevr::TutorialLedgeMove(e,ledgeMove_):zip_?mevr::TutorialZipMove(e,zipMove_):climb_?mevr::TutorialClimbMove(e,climbMove_,grabMove_,coilMove_):swing_?mevr::TutorialSwingMove(e,swingMove_):wall_?mevr::TutorialWallRunMove(e,wallMove_):vault_?mevr::TutorialVaultMove(e):mevr::TutorialTouchMove(e);if(!move){if(s.challenge==35||s.challenge==8||s.challenge==17||s.challenge==18||s.challenge==15||s.challenge==37||s.challenge==23){static uint64_t lg=0;if(e.now-lg>300||s.challenge==37||s.challenge==23){lg=e.now;char nb[160]="";{int w=0;for(unsigned i=0;i<s.nextHeader.num&&i<6;++i){uint32_t n=0;const uint32_t ob=s.next[i].object;if(Alive(ob)&&rf_->U32(ob+0x30,&n))w+=_snprintf_s(nb+w,sizeof nb-w,_TRUNCATE,"%u%s ",n,(self==s.next[i].volume||self==s.next[i].object)?"*":"");}}MevrGameLog("[tutorial-touch] ждут CP: %s",nb);MevrGameLog("[tutorial-touch] касание без подмены: ch=%d move=%d phys=%d vr(swing=%d wall=%d) own=%d ждём=%d stamp_age=%d",(int)s.challenge,(int)s.move,(int)s.physics,(int)swing_,(int)wall_,(int)e.ownTouch,(int)e.expectedCheckpoint,(int)(e.stamp?e.now-e.stamp:-1));}}return l;}
        l.pawn=pawn_;l.world=s.world;l.listener=s.listener;l.address=pawn_+layout_.move;
        l.worldOffset=layout_.world;l.listenerOffset=layout_.listener;
        if(!rf_->U32(pawn_+4,&l.index))return {};
        MevrGameLog("[tutorial-touch] request pawn=%08X target=%08X move=1->%u",l.pawn,self,unsigned(move));
        l.value=mevr::BeginTutorialMove(move,[&](uint8_t& v){return mem_->Read(l.address,&v,1);},[&](uint8_t v){return mem_->Write(l.address,&v,1);});
        return l;
    }
    void End(const Lease& l){
        if(!l.value.written)return;uint32_t index=0,world=0,listener=0;
        const bool identity=Alive(l.pawn)&&rf_->U32(l.pawn+4,&index)&&index==l.index&&
            rf_->U32(l.pawn+l.worldOffset,&world)&&world==l.world&&rf_->U32(l.pawn+l.listenerOffset,&listener)&&listener==l.listener;
        mevr::EndTutorialMove(l.value,identity,[&](uint8_t& v){return mem_->Read(l.address,&v,1);},[&](uint8_t v){return mem_->Write(l.address,&v,1);});
        uint8_t after=0;mem_->Read(l.address,&after,1);MevrGameLog("[tutorial-touch] end pawn=%08X identity=%d move=%u",l.pawn,int(identity),unsigned(after));
    }
    static Lease CppBegin(TutorialTouch* o,uint32_t self)noexcept{
        try{return o->Begin(self);}catch(...){return {};}
    }
    static Lease SafeBegin(TutorialTouch* o,uint32_t self)noexcept{
        __try{return CppBegin(o,self);}__except(EXCEPTION_EXECUTE_HANDLER){return {};}
    }
    static void CppEnd(TutorialTouch* o,const Lease& l)noexcept{try{o->End(l);}catch(...){}}
    static void SafeEnd(TutorialTouch* o,const Lease& l)noexcept{
        __try{CppEnd(o,l);}__except(EXCEPTION_EXECUTE_HANDLER){}
    }
    template<unsigned N,class Bridge=TutorialTouch>static void __fastcall Thunk(void* self,void* edx,void* frame,void* result){
        auto* o=Bridge::owner_;typename Bridge::Lease l;const bool gt=o&&GetCurrentThreadId()==o->thread_;
        if(gt){l=Bridge::SafeBegin(o,uint32_t(uintptr_t(self)));++o->nesting_;}
        __try{reinterpret_cast<Exec>(Bridge::originals_[N])(self,edx,frame,result);}
        __finally{if(gt){Bridge::SafeEnd(o,l);--o->nesting_;}}
    }
    // EMC_Swing: CP135/CP138 (поля 136/139) — зоны «промаха»: ShouldResetPlayer у CP138 без ResetCriteria сбрасывает игрока при ЛЮБОМ касании, у CP135 — по Walking/Landing/Grabbing/Crouch.
    // Наше висение/полёт задевает эти объёмы (лог 12:50: сброс через 16 мс после касания). Гасим bResetPlayerIfFailed у записей трека 35 этих двух чекпоинтов (данные, не код; CP89 остаётся обязательным).
    void NeutralizeSwingResets(){
        uint32_t st=0;for(uint32_t i=0;i<rf_->NumObjects();++i){const uint32_t o=rf_->Obj(i);if(o&&rf_->ObjName(o)=="CheckPointTrackIndex"&&rf_->ClassName(o)=="ScriptStruct"){st=o;break;}}
        const uint32_t cpCls=rf_->FindClass("TdTutorialCheckpoint");const int oB=cpCls?rf_->PropOffset(cpCls,"BelongToTracks"):-1;
        const auto mem=st?rf_->Members(st):std::vector<Rf::Member>();
        int oTr=-1;uint32_t elem=0,bOff=0,bMask=0;
        for(const auto& m:mem){MevrGameLog("[tutorial-touch]   поле структуры %s (%s) off=%u size=%u mask=%08X",m.name.c_str(),m.cls.c_str(),m.off,m.size,m.mask);
            if(m.name=="TrackIndex")oTr=(int)m.off;if(m.name=="bResetPlayerIfFailed"){bOff=m.off;bMask=m.mask;}elem=(std::max)(elem,m.off+m.size);}
        elem=(elem+3)&~3u;
        if(!st||oB<0||oTr<0||!bMask||elem==0||elem>128){MevrGameLog("[tutorial-touch] сброс перекладины: структура не найдена st=%08X oB=%d oTr=%d mask=%08X elem=%u",st,oB,oTr,bMask,elem);return;}
        int fixed=0,seen=0;
        for(uint32_t i=0;i<rf_->NumObjects();++i){const uint32_t o=rf_->Obj(i);if(!o||rf_->ObjName(o)!="TdTutorialCheckpoint"||rf_->ClassOf(o)!=cpCls)continue;
            uint32_t n=0,data=0,num=0;if(!rf_->U32(o+0x30,&n)||(n!=136&&n!=139)||!rf_->U32(o+oB,&data)||!rf_->U32(o+oB+4,&num)||!data||num>16)continue;
            for(uint32_t k=0;k<num;++k){const uint32_t el=data+k*elem;uint8_t tr=0;if(!mem_->Read(el+oTr,&tr,1)||tr!=35)continue;++seen;
                uint32_t v=0;if(!rf_->U32(el+bOff,&v))continue;
                if(v&bMask){v&=~bMask;if(mem_->Write(el+bOff,&v,4)){++fixed;MevrGameLog("[tutorial-touch] CP поле %u: сброс игрока при провале трека 35 отключён",n);}}}}
        MevrGameLog("[tutorial-touch] сброс перекладины: записей трека 35 найдено %d, отключено %d (элемент %u байт)",seen,fixed,elem);
    }
    uint32_t neutListener_=0;int neutTries_=0;
    void TickImpl(EngineLink& eng,uint32_t pawn){
        if(GetCurrentThreadId()!=GameTick::tid.load())return;
        stamp_=0;slide_=vault_=wall_=swing_=climb_=zip_=ledge_=fall_=false;pawn_=pawn;thread_=GetCurrentThreadId();
        const auto now=GetTickCount64();if(now-poll_<1000)return;poll_=now;
        if(!rf_){mem_=&eng.mem();rf_=std::make_unique<Rf>(*mem_);rf_->Init();}
        if(!rf_->Ok()||!rf_->Refresh())return;
        const char* names[]={"TdCheckpointVolume","TdPlaceableCheckpoint"};
        for(unsigned n=0;n<2;++n){if(functions_[n])continue;auto cls=rf_->FindClass(names[n]),fn=cls?rf_->FindFunction(cls,"Touch"):0;
            if(!fn||rf_->Outer(fn)!=cls)continue;const auto old=rf_->FuncPtr(fn);if(!EngineLink::IsExecutable(old))continue;
            const uint32_t replacement=n?uint32_t(uintptr_t(&Thunk<1>)):uint32_t(uintptr_t(&Thunk<0>));
            originals_[n]=old;owner_=this;if(mem_->Write(fn+0xac,&replacement,4)){functions_[n]=fn;MevrGameLog("[tutorial-touch] installed %s.Touch original=%08X",names[n],old);}}
        {const auto sn=Snapshot();if(sn.valid){   // диагностика «застрял после поджатия»: какие CP ждёт игра, где их объёмы, где пешка
            char nb[200]="";int w=0;for(unsigned i=0;i<sn.nextHeader.num&&i<6;++i){uint32_t n=0;const uint32_t ob=sn.next[i].object,vo=sn.next[i].volume;float loc[3]={};
                if(Alive(ob)&&rf_->U32(ob+0x30,&n)){const uint32_t t=Alive(vo)?vo:ob;const int lo=rf_->PropOffset(rf_->ClassOf(t),"Location");if(lo>=0)rf_->ReadBytes(t+lo,loc,12);
                    w+=_snprintf_s(nb+w,sizeof nb-w,_TRUNCATE,"%u@(%.0f,%.0f,%.0f) ",n,loc[0],loc[1],loc[2]);}}
            float pl[3]={};const int po=rf_->PropOffset(rf_->ClassOf(pawn),"Location");if(po>=0)rf_->ReadBytes(pawn+po,pl,12);
            static std::string lastNb;static uint64_t lastT=0;const std::string cur=std::to_string((int)sn.challenge)+nb;const auto nowT=GetTickCount64();
            if(cur!=lastNb||nowT-lastT>5000){lastNb=cur;lastT=nowT;MevrGameLog("[tutorial-touch] этап %d ждёт CP: %s| пешка (%.0f,%.0f,%.0f) move=%d",(int)sn.challenge,nb,pl[0],pl[1],pl[2],(int)sn.move);}}}
        {const auto sn=Snapshot();if(sn.valid&&sn.challenge==35&&sn.listener!=neutListener_&&neutTries_<4){++neutTries_;NeutralizeSwingResets();neutListener_=sn.listener;}else if(sn.listener!=neutListener_&&sn.valid)neutTries_=0;}
    }
public:
    // Касался ли пешка триггера CP38 за последние window мс (только игровой поток); флаг сбрасывается.
    // Coil-зачёт (этап 37): объём касается один раз при входе в воздухе, а завершение ждёт повторного касания при Walking — запоминаем объём, чтобы после приземления коснуться его снова
    bool TakeCoilVolume(uint64_t window,uint32_t& volume)noexcept{const auto now=GetTickCount64();const bool hit=coilVolume_&&now>=coilStamp_&&now-coilStamp_<=window;volume=coilVolume_;if(hit)coilVolume_=0;return hit;}
    // Труба в EMC_Swing (CP90): завершение требует, чтобы объём CP был в Pawn.Touching (IsTouchingCheckpoint), а хват часто происходит выше/ниже объёма (пользователь 31.10: зачлось, только когда спустился по трубе).
    // Временно дописываем объём CP с номером cpName в конец Touching (если есть место) — вызывающий шлёт MOVE_Climb и тут же возвращает длину. 0 — ничего не менялось.
    struct ForcedTouch{uint32_t headerNum=0,oldNum=0;bool on=false;};
    ForcedTouch BeginForcedTouch(unsigned cpName)noexcept{ForcedTouch t;try{
        const auto s=Snapshot();if(!s.valid||s.pawn!=vrPawn_||s.listener!=vrListener_||s.touchHeader.num>=s.touchHeader.capacity||s.touchHeader.num>=s.touching.size())return t;
        for(unsigned i=0;i<s.nextHeader.num;++i){uint32_t n=0;const auto& cp=s.next[i];if(!cp.volume||!Alive(cp.object)||!rf_->U32(cp.object+0x30,&n)||n!=cpName)continue;
            for(unsigned k=0;k<s.touchHeader.num;++k)if(s.touching[k]==cp.volume)return t;   // уже касается — штатный путь работает
            const uint32_t slot=s.touchHeader.data+s.touchHeader.num*4,header=pawn_+uint32_t(layout_.touching),num=s.touchHeader.num+1;
            if(!mem_->Write(slot,&cp.volume,4)||!mem_->Write(header+4,&num,4))return t;
            t.on=true;t.oldNum=s.touchHeader.num;t.headerNum=header;MevrGameLog("[tutorial-pipe] CP%u: объём %08X временно добавлен в Touching (было %u)",cpName,cp.volume,s.touchHeader.num);return t;}
        }catch(...){}return t;}
    void EndForcedTouch(const ForcedTouch& t)noexcept{if(t.on)mem_->Write(t.headerNum+4,&t.oldNum,4);}
    bool ConsumeCp38Touch(uint64_t window)noexcept{const auto now=GetTickCount64();const bool hit=cp38Stamp_&&now>=cp38Stamp_&&now-cp38Stamp_<=window;cp38Stamp_=0;return hit;}
    void CppTick(EngineLink& eng,uint32_t pawn)noexcept{try{TickImpl(eng,pawn);}catch(...){stamp_=0;slide_=vault_=wall_=false;}}
    void Tick(EngineLink& eng,uint32_t pawn)noexcept{
        __try{CppTick(eng,pawn);}__except(EXCEPTION_EXECUTE_HANDLER){stamp_=0;slide_=vault_=wall_=false;}
    }
    void CppVr(bool active,bool sliding,bool grounded,bool vaulting,bool wallRun,bool swingNow,bool climbNow,bool zipNow,bool ledgeNow,bool fallNow=false)noexcept{try{
        stamp_=0;slide_=vault_=wall_=swing_=climb_=zip_=ledge_=fall_=false;const bool slide=active&&sliding&&grounded,ledge=active&&ledgeNow&&grounded&&!slide,zip=active&&zipNow&&!grounded,climb=active&&climbNow&&!grounded&&!slide&&!swingNow&&!zip,swing=active&&swingNow&&!grounded&&!slide&&!zip,wall=active&&wallRun&&!grounded&&!slide&&!swing&&!climb&&!zip,vault=active&&vaulting&&!grounded&&!wall&&!swing&&!climb&&!zip,fall=active&&fallNow&&!grounded&&!slide&&!wall&&!swing&&!climb&&!zip;   // не исключаем vault: в вызове vaulting = climbing||tucked, а прыжок сразу поджимает ноги (цилиндр r=18 h=35) — fall не включался весь полёт (лог 13:5x: MOVE_Falling не разрешён)
        
        if(!(slide||vault||wall||swing||climb||zip||ledge||fall)||!rf_)return;if(fall&&!fallMove_&&Due(fallRetry_)){fallMove_=ResolveMove("MOVE_Falling");MevrGameLog("[tutorial-touch] EMovement.MOVE_Falling=%u",unsigned(fallMove_));}if(ledge&&!ledgeMove_&&Due(ledgeRetry_)){ledgeMove_=ResolveMove("MOVE_LedgeWalk");MevrGameLog("[tutorial-touch] EMovement.MOVE_LedgeWalk=%u",unsigned(ledgeMove_));}if(zip&&!zipMove_&&Due(zipRetry_)){zipMove_=ResolveMove("MOVE_ZipLine");MevrGameLog("[tutorial-touch] EMovement.MOVE_ZipLine=%u",unsigned(zipMove_));}if(climb&&!climbMove_&&Due(climbRetry_)){climbMove_=ResolveMove("MOVE_Climb");grabMove_=ResolveMove("MOVE_Grabbing");coilMove_=ResolveMove("MOVE_Coil");MevrGameLog("[tutorial-touch] EMovement.MOVE_Climb=%u MOVE_Grabbing=%u MOVE_Coil=%u",unsigned(climbMove_),unsigned(grabMove_),unsigned(coilMove_));}if(swing&&!swingMove_&&Due(swingRetry_)){swingMove_=ResolveMove("MOVE_Swing");MevrGameLog("[tutorial-touch] EMovement.MOVE_Swing=%u",unsigned(swingMove_));}if(wall&&!wallMove_&&Due(wallRetry_)){wallMove_=ResolveWallMove();MevrGameLog("[tutorial-touch] EMovement.MOVE_WallRunningRight=%u",unsigned(wallMove_));}
        const auto s=Snapshot();if(!s.valid)return;vrPawn_=s.pawn;vrWorld_=s.world;vrListener_=s.listener;stamp_=GetTickCount64();slide_=slide;vault_=vault&&!slide;wall_=wall&&wallMove_;swing_=swing&&swingMove_;climb_=climb&&climbMove_;zip_=zip&&zipMove_;ledge_=ledge&&ledgeMove_&&!slide_;fall_=fall&&fallMove_;vault_=vault_&&!fall_;
        }catch(...){stamp_=0;slide_=vault_=wall_=swing_=climb_=zip_=ledge_=fall_=false;}
    }
    void Vr(bool active,bool sliding,bool grounded,bool vaulting,bool wallRun,bool swingNow=false,bool climbNow=false,bool zipNow=false,bool ledgeNow=false,bool fallNow=false)noexcept{
        __try{CppVr(active,sliding,grounded,vaulting,wallRun,swingNow,climbNow,zipNow,ledgeNow,fallNow);}__except(EXCEPTION_EXECUTE_HANDLER){stamp_=0;slide_=vault_=wall_=swing_=climb_=zip_=ledge_=fall_=false;}
    }
};
}
