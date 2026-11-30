#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <cmath>
#include "../src/shared/gestures/traversal.hpp"
namespace mevr {
struct TutorialNotice { int move = 0, event = 0; };
struct TutorialNotices { std::array<TutorialNotice,8> values{}; size_t count = 0; };
struct TutorialMapInput {
    trav::Events events;
    uint64_t generation = 0;
    bool enabled = false, grounded = false, sliding = false, wallRight = false;
    bool slideRepTrack = true;   // активна задача, где подкат надо повторять (SlideOne/Two, CoilJump, SoftLanding)
    bool walkTrack = false;   // активна задача, чей следующий чекпоинт ждёт MOVE_Walking (ButtonTest: прыжок→присед→ходьба; SoftLanding)
    bool crouchRepTrack = false, tuckedGround = false;   // активна задача приседа (ButtonTest/SlideOne/Two) и пешка присела на земле
};
class TutorialMap {
public:
    TutorialNotices Step(const TutorialMapInput& i,double dt) {
        TutorialNotices out;
        if(!i.enabled || !std::isfinite(dt) || dt<=0 || dt>.1) { Reset(); return out; }
        if(worldKnown_ && generation_!=i.generation) { generation_=i.generation;slideRepeat_=crouchRepeat_=0;return out; }
        generation_=i.generation;worldKnown_=true;
        auto emit=[&](int move,int event=0) {
            for(size_t n=0;n<out.count;++n)if(out.values[n].move==move && out.values[n].event==event)return;
            if(out.count<out.values.size())out.values[out.count++]={move,event};
        };
        const auto& e=i.events;
        if(e.jumped)emit(e.hangJumped ? 13 : e.wallKicked ? 23 : e.wallJumped ? 12 : 11,11);
        if(e.slideBegan && !e.rolled) { emit(16);slideRepeat_=.25; }
        else if(i.sliding && i.slideRepTrack && slideRepeat_>0 && (slideRepeat_-=dt)<=0) { emit(16);slideRepeat_=.25; }
        // присед удержан: чекпоинт принимает ход, только пока пешка в его объёме, поэтому повторяем 15/событие 12
        if(i.crouchRepTrack && i.tuckedGround && !i.sliding && (crouchRepeat_-=dt)<=0) { emit(15,12);crouchRepeat_=.5; }
        if(!i.tuckedGround)crouchRepeat_=0;
        if(!i.sliding)slideRepeat_=0;
        if(e.rolled)emit(91,1);
        if(i.walkTrack && i.grounded && !e.slideBegan && !e.jumped && (e.tuckEnded || e.landed))emit(1);   // встал/приземлился: родная игра переходит в Walking
        if((e.crouchBegan || (e.tuckBegan && !e.jumped && i.grounded && !e.slideBegan)) && !e.slideBegan)emit(15,12);
        if(e.grabbed[0] || e.grabbed[1])emit(3);
        if(e.wallRunBegan)emit(i.wallRight ? 4 : 5);
        if(e.bounced)emit(7);
        return out;
    }
    void Reset() { slideRepeat_=0;crouchRepeat_=0;worldKnown_=false;generation_=0; }
private:
    double slideRepeat_=0,crouchRepeat_=0;
    uint64_t generation_=0;
    bool worldKnown_=false;
};
}
