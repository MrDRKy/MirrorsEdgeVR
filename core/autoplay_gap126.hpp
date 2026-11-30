#pragma once
#include "autoplay_route.hpp"
#include <algorithm>

namespace mevr {
class AutoplayGap126 {
public:
    enum class Phase { Approach, Cue, Flight, Roof, Stopped, Failed };
    struct Output { Phase phase; float x = 0, y = 0; bool cue = false; const char* reason = ""; };

    Output Step(const AutoplayRouteObs& o, uint64_t now, bool go, bool ready, bool grounded) {
        if (phase_ == Phase::Failed || phase_ == Phase::Stopped) return last_;
        if (!go) return End(Phase::Stopped, "cancel");
        if (!ready || !o.valid || !o.gameplay || !o.puppet || !o.headingValid || !o.pawn
            || now - o.stampMs > 100) return End(Phase::Failed, "observation");
        for (double v : {o.x, o.z, o.feet, o.centerZ, o.vx, o.vy, o.vz, o.headingX, o.headingZ})
            if (!std::isfinite(v)) return End(Phase::Failed, "nonfinite");
        if (!pawn_) {
            if (!grounded || o.z < 28 || o.z > 33 || std::hypot(o.vx, o.vz) > .15
                || o.feet < 57.5 || o.feet > 58.6) return End(Phase::Failed, "start");
            pawn_ = o.pawn;
            begin_ = fresh_ = now;
        }
        if (o.pawn != pawn_ || now - begin_ > 12000 || now - fresh_ > 100)
            return End(Phase::Failed, "pawn/deadline");
        if (o.seq <= seq_) return last_;
        seq_ = o.seq;
        fresh_ = now;
        if (std::abs(o.x - kLane) > .75 || o.z < .6 || o.z > 33.2 || o.feet < 57.4)
            return End(Phase::Failed, "corridor/support");

        if (phase_ == Phase::Approach || phase_ == Phase::Cue) {
            // A surveyed 15 cm curb at z=30 leads onto the approach roof.
            const bool curbDescent = phase_ == Phase::Approach && o.z >= 29.3 && o.z <= 30.3 &&
                o.feet >= 57.55 && o.feet <= 57.80 && o.vy < 0;
            if (o.feet > 58.65 || (!grounded && !curbDescent) || o.z < 9.15)
                return End(Phase::Failed, "no supported takeoff");
            if (phase_ == Phase::Approach && o.z + o.vz * .389 <= 9.47) {
                if (std::abs(o.x - kLane) > .24 || -o.vz < 6.8 || std::abs(o.vx) > .35)
                    return End(Phase::Failed, "takeoff alignment/speed");
                phase_ = Phase::Cue;
            }
        } else if (phase_ == Phase::Flight) {
            if (o.vy > .3 && o.centerZ > launchCenter_ + .08) rose_ = true;
            if (rose_ && o.vy < -.3) fell_ = true;
            if (fell_ && grounded && o.z <= 3.85 && std::abs(o.vy) < .2 && std::abs(o.feet - 58.01) < .2)
                phase_ = Phase::Roof;
        }
        if (phase_ == Phase::Roof && o.z <= 2.25) return End(Phase::Stopped, "roof");

        const double lateral = std::clamp((kLane - o.x) * .7, -.18, .18);
        const double forward = phase_ == Phase::Roof ? .28 : .92;
        last_ = {phase_, float(-o.headingZ*lateral - o.headingX*forward),
                 float(o.headingX*lateral - o.headingZ*forward), phase_ == Phase::Cue, ""};
        return last_;
    }

    void ObserveJump(double center) {
        if (phase_ == Phase::Cue) {
            launchCenter_ = center;
            phase_ = Phase::Flight;
        }
    }

private:
    Output End(Phase phase, const char* reason) {
        phase_ = phase;
        return last_ = {phase, 0, 0, false, reason};
    }
    static constexpr double kLane = -79.45;
    Phase phase_ = Phase::Approach;
    Output last_{Phase::Approach};
    uint64_t pawn_ = 0, begin_ = 0, fresh_ = 0, seq_ = 0;
    double launchCenter_ = 0;
    bool rose_ = false, fell_ = false;
};
}
