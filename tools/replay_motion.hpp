#pragma once
#include "../core/session_record.hpp"
namespace mevr {
struct ReplayMotionOut { bool valid[3] = {}; Vec3 velocity[3]; float speed[3] = {}; };
class ReplayMotion {
public:
    ReplayMotionOut Step(const SessionRow& r) {
        ReplayMotionOut out;
        const double now=PoseSampleSeconds(r.t_ms,r.pose_time);
        const bool duplicate=known_&&!r.reset&&generation_==r.input.origin_gen&&kind_==r.pose_time.known&&now==time_;
        const bool continuous = known_ && !r.reset && generation_ == r.input.origin_gen
            && kind_ == r.pose_time.known && now > time_ && now-time_ <= .1;
        const double dt = continuous ? now-time_ : 0;
        const Vec3 points[3] = {r.input.head.p,r.input.hand[0].p,r.input.hand[1].p};
        const bool tracked[3] = {r.input.head_tracked,
            r.hand_tracking_known ? r.hand_tracked[0] : r.input.hands_tracked,
            r.hand_tracking_known ? r.hand_tracked[1] : r.input.hands_tracked};
        for(int n=0;n<3;++n) {
            const auto p=points[n];
            const bool good=tracked[n] && std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z);
            if(duplicate){if(!good)valid_[n]=false;continue;}
            if(continuous && good && valid_[n]) {
                const double x=(double(p.x)-previous_[n].x)/dt, y=(double(p.y)-previous_[n].y)/dt, z=(double(p.z)-previous_[n].z)/dt;
                const double speed=std::hypot(x,y,z);
                if(std::isfinite(speed) && speed<=std::numeric_limits<float>::max()) {
                    out.valid[n]=true;out.velocity[n]={float(x),float(y),float(z)};out.speed[n]=float(speed);
                }
            }
            previous_[n]=p;valid_[n]=good;
        }
        known_=true;time_=now;kind_=r.pose_time.known;generation_=r.input.origin_gen;
        return out;
    }
private:
    Vec3 previous_[3];bool valid_[3]={};bool known_=false;bool kind_=false;double time_=0;uint64_t generation_=0;
};
}
