#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include "mevr_math.hpp"
namespace mevr {
// Experimental parameters: not tuned/accepted in a headset and not connected to game.
struct ArmswingParams {
    float stick_deadzone=0.15f, window_s=0.4f, smoothing_s=0.08f;
    float min_amplitude_m=0.06f, activation_speed_m_s=0.25f;
    float run_gain=2.f, max_run_m_s=6.f;
    float jump_speed_m_s=1.5f, jump_travel_m=0.08f, jump_up_m_s=3.f;
    float rearm_speed_m_s=0.3f, jump_cooldown_s=0.35f, run_suppress_s=0.25f;
    float max_hand_speed_m_s=8.f;
};
struct ArmswingIn {
    // OpenXR metres relative to the head/body anchor: +Y is physically UP.
    // Do not pass TRS's stored velocity: it uses (previous-current)/dt.
    Vec3 hand_relative_m[2]; Vec2 stick; float dt_s=1.f/72;
    bool tracked=true, grounded=true, grabbing=false;
};
struct ArmswingOut { float run_speed_m_s=0; bool jump=false; float jump_up_m_s=0; };
class Armswing {
public:
    explicit Armswing(ArmswingParams p={}) : p_(Sanitize(p)) {}
    void Reset() { initialized_=false; count_=0; cursor_=0; time_=0; filtered_=0; cooldown_=0; suppress_=0; armed_=true; }
    ArmswingOut Update(const ArmswingIn& in) {
        ArmswingOut out;
        if (!in.tracked || in.grabbing || !Finite(in.hand_relative_m[0]) || !Finite(in.hand_relative_m[1]) ||
            !std::isfinite(in.dt_s) || in.dt_s<0.0001f || in.dt_s>0.1f || !std::isfinite(in.stick.x) || !std::isfinite(in.stick.y)) { Reset(); return out; }
        const float dt=in.dt_s; time_+=dt; cooldown_=std::max(0.f,cooldown_-dt); suppress_=std::max(0.f,suppress_-dt);
        if (!initialized_) { previous_[0]=in.hand_relative_m[0]; previous_[1]=in.hand_relative_m[1]; initialized_=true; Add(in); return out; }
        Vec3 velocity[2];
        for (int h=0;h<2;++h) {
            velocity[h]=(in.hand_relative_m[h]-previous_[h])*(1.f/dt);
            previous_[h]=in.hand_relative_m[h];
            float length=std::sqrt(velocity[h].x*velocity[h].x+velocity[h].y*velocity[h].y+velocity[h].z*velocity[h].z);
            if (!std::isfinite(length)||length>p_.max_hand_speed_m_s) { Reset(); return out; }
        }
        Add(in);
        float range[2]{}, travel[2]{};
        for (int h=0;h<2;++h) {
            float min_y=in.hand_relative_m[h].y, max_y=min_y, min_z=in.hand_relative_m[h].z, max_z=min_z;
            for (size_t i=0;i<count_;++i) if (time_-history_[i].time<=p_.window_s) {
                min_y=std::min(min_y,history_[i].hand[h].y); max_y=std::max(max_y,history_[i].hand[h].y);
                min_z=std::min(min_z,history_[i].hand[h].z); max_z=std::max(max_z,history_[i].hand[h].z);
            }
            range[h]=std::hypot(max_y-min_y,max_z-min_z); travel[h]=in.hand_relative_m[h].y-min_y;
        }
        if (!in.grounded) armed_=false;
        if (in.grounded && cooldown_==0 && velocity[0].y<p_.rearm_speed_m_s && velocity[1].y<p_.rearm_speed_m_s) armed_=true;
        if (in.grounded && armed_ && cooldown_==0 && velocity[0].y>=p_.jump_speed_m_s && velocity[1].y>=p_.jump_speed_m_s && travel[0]>=p_.jump_travel_m && travel[1]>=p_.jump_travel_m) {
            out.jump=true; out.jump_up_m_s=p_.jump_up_m_s; armed_=false; cooldown_=p_.jump_cooldown_s; suppress_=p_.run_suppress_s;
        }
        const bool stick_active=std::hypot(in.stick.x,in.stick.y)>p_.stick_deadzone;
        if (!stick_active || suppress_>0) { filtered_=0; return out; }
        const float amplitude=(range[0]+range[1])*0.5f;
        const float speed=(std::hypot(velocity[0].y,velocity[0].z)+std::hypot(velocity[1].y,velocity[1].z))*0.5f;
        const float target=amplitude>=p_.min_amplitude_m ? std::clamp((speed-p_.activation_speed_m_s)*p_.run_gain,0.f,p_.max_run_m_s) : 0.f;
        filtered_+=(target-filtered_)*(1.f-std::exp(-dt/p_.smoothing_s));
        out.run_speed_m_s=filtered_; return out;
    }
private:
    struct Sample { float time=0; Vec3 hand[2]; };
    static bool Finite(Vec3 v) { return std::isfinite(v.x)&&std::isfinite(v.y)&&std::isfinite(v.z)&&std::fabs(v.x)<5&&std::fabs(v.y)<5&&std::fabs(v.z)<5; }
    static float Limit(float v,float fallback,float lo,float hi) { return std::isfinite(v)?std::clamp(v,lo,hi):fallback; }
    static ArmswingParams Sanitize(ArmswingParams p) {
        ArmswingParams d;
        p.stick_deadzone=Limit(p.stick_deadzone,d.stick_deadzone,0,0.9f); p.window_s=Limit(p.window_s,d.window_s,0.05f,1);
        p.smoothing_s=Limit(p.smoothing_s,d.smoothing_s,0.01f,1); p.min_amplitude_m=Limit(p.min_amplitude_m,d.min_amplitude_m,0.01f,1);
        p.activation_speed_m_s=Limit(p.activation_speed_m_s,d.activation_speed_m_s,0,5); p.run_gain=Limit(p.run_gain,d.run_gain,0,10);
        p.max_run_m_s=Limit(p.max_run_m_s,d.max_run_m_s,0,15); p.jump_speed_m_s=Limit(p.jump_speed_m_s,d.jump_speed_m_s,0.1f,10);
        p.jump_travel_m=Limit(p.jump_travel_m,d.jump_travel_m,0.01f,1); p.jump_up_m_s=Limit(p.jump_up_m_s,d.jump_up_m_s,0.1f,15);
        p.rearm_speed_m_s=Limit(p.rearm_speed_m_s,d.rearm_speed_m_s,0,1); p.jump_cooldown_s=Limit(p.jump_cooldown_s,d.jump_cooldown_s,0.1f,2);
        p.run_suppress_s=Limit(p.run_suppress_s,d.run_suppress_s,0,1); p.max_hand_speed_m_s=Limit(p.max_hand_speed_m_s,d.max_hand_speed_m_s,1,20);
        return p;
    }
    void Add(const ArmswingIn& in) {
        history_[cursor_]={time_,{in.hand_relative_m[0],in.hand_relative_m[1]}};
        cursor_=(cursor_+1)%history_.size(); count_=std::min(count_+1,history_.size());
    }
    ArmswingParams p_; std::array<Sample,128> history_{}; size_t count_=0,cursor_=0;
    Vec3 previous_[2]; float time_=0,filtered_=0,cooldown_=0,suppress_=0; bool initialized_=false,armed_=true;
};
} // namespace mevr
