#pragma once
#include "pose_sample_clock.hpp"
namespace mevr {
// Prediction timestamps can advance by nanoseconds while a fresh pose arrives a
// display frame later. Admit derivative samples only when prediction time has
// advanced enough; still pass every frame to GestureBridge for cancellation.
// This clock belongs only to gestures, never to body/reference/crouch timing.
class GestureSampleClock {
public:
    PoseSampleStep Step(uint64_t arrivalMs,PoseSampleTime sample) {
        const double raw=PoseSampleSeconds(arrivalMs,sample);
        const bool rollback=have_&&kind_==sample.known&&
            (sample.known ? sample.ns<lastRawNs_ : raw<lastRaw_);
        const bool stale=have_&&arrivalMs>=acceptedArrival_&&arrivalMs-acceptedArrival_>100;
        const bool reset=!have_||kind_!=sample.known||rollback||raw-accepted_>.1||stale;
        lastRaw_=raw;lastRawNs_=sample.ns;
        if(reset){have_=true;kind_=sample.known;accepted_=raw;acceptedArrival_=arrivalMs;return {raw,0,true};}
        if(sample.known&&raw-accepted_<.0001)return {accepted_,0,false};
        const double dt=raw-accepted_;accepted_=raw;acceptedArrival_=arrivalMs;return {raw,dt,false};
    }
    void Reset(){have_=false;}
private:
    bool have_=false,kind_=false;
    double accepted_=0,lastRaw_=0;int64_t lastRawNs_=0;uint64_t acceptedArrival_=0;
};
}
