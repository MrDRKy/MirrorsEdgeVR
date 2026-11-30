#pragma once
#include <cstdint>
namespace mevr {
struct PoseSampleTime { int64_t ns=0;bool known=false; };
inline double PoseSampleSeconds(uint64_t arrivalMs,PoseSampleTime sample){return sample.known ? double(sample.ns)*1e-9 : arrivalMs*.001;}
struct PoseSampleStep {double time=0,dt=0;bool reset=true;};
class PoseSampleClock {
public:
    PoseSampleStep Step(uint64_t arrivalMs,PoseSampleTime sample){
        const double now=PoseSampleSeconds(arrivalMs,sample);
        const bool reset=!have_||kind_!=sample.known||now<last_||now-last_>.1;
        PoseSampleStep out{now,reset?0:now-last_,reset};have_=true;kind_=sample.known;last_=now;return out;
    }
    void Reset(){have_=false;}
private:bool have_=false,kind_=false;double last_=0;
};
}
