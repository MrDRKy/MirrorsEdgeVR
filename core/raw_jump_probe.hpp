#pragma once
#include <cstdint>
namespace mevr {
class RawJumpProbe {
public:
    enum class State { Idle, Active, Done, Cancelled };
    struct Sample { float handRise = 0; State state = State::Idle; };
    Sample Step(bool go, bool ready, uint64_t nowMs) {
        if(state_==State::Done || state_==State::Cancelled) {
            if(!go) state_=State::Idle;
            return {0,state_};
        }
        if(state_==State::Idle) {
            if(!go || !ready) return {};
            state_=State::Active;start_=last_=nowMs;
        }
        if(!go || !ready || nowMs<last_ || nowMs-last_>100) {
            state_=State::Cancelled;return {0,state_};
        }
        last_=nowMs;const double t=double(nowMs-start_)*.001;
        if(t>=3.) {state_=State::Done;return {0,state_};}
        float y=0;
        if(t>=.6 && t<.7625) y=float((t-.6)*4.);
        else if(t>=.7625 && t<1.2) y=.65f;
        else if(t>=1.2 && t<2.2) y=float(.65*(2.2-t));
        return {y,state_};
    }
private:
    State state_=State::Idle;
    uint64_t start_=0,last_=0;
};
}
