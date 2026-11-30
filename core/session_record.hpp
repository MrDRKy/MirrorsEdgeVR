#pragma once
#include "gesture_bridge.hpp"
#include "pose_sample_clock.hpp"
#include "gesture_sample_clock.hpp"
#include <string>
#include <vector>
#include <sstream>
#include <locale>
#include <iomanip>
#include <limits>
#include <charconv>
#include <type_traits>
namespace mevr {
struct SessionRow {
    PoseSampleTime pose_time;
    uint64_t t_ms=0, frame_id=0;
    GestureBridgeIn input;
    GestureBridgeOut output;
    float stick_r[2]={}, trigger[2]={}, grip[2]={};
    uint32_t buttons=0, jump_seq=0, mode=0, scripted=0;
    float game_yaw=0;
    bool game_yaw_valid=false, gestures=true, reset=false, swing_run=true;
    bool hand_tracking_known=false, hand_tracked[2]={false,false};
};
inline std::string SessionHeaderV1(){return "schema,t_ms,origin_gen,head_tracked,hands_tracked,gameplay,cutscene,menu,gestures,reset,swing_run,buttons,jump_seq,run_intensity,jump,armed,swing,blocked,frame_id,mode,scripted,game_yaw,game_yaw_valid,body_available,hx,hy,hz,hqx,hqy,hqz,hqw,lx,ly,lz,lqx,lqy,lqz,lqw,rx,ry,rz,rqx,rqy,rqz,rqw,stick_lx,stick_ly,stick_rx,stick_ry,trigger_l,trigger_r,grip_l,grip_r";}
inline std::string SessionHeaderV2(){return SessionHeaderV1()+",hand_tracking_known,left_hand_tracked,right_hand_tracked";}
inline std::string SessionHeader(){return SessionHeaderV2()+",pose_time_known,pose_time_ns";}
inline unsigned SessionSchemaFromHeader(const std::string& h){return h==SessionHeader()?3u:h==SessionHeaderV2()?2u:h==SessionHeaderV1()?1u:0u;}
inline std::string EncodeSessionRow(const SessionRow& r){
    std::ostringstream o;o.imbue(std::locale::classic());o<<std::setprecision(std::numeric_limits<float>::max_digits10)<<3;
    auto put=[&](auto v){o<<','<<v;};
    put(r.t_ms);put(r.input.origin_gen);put(r.input.head_tracked);put(r.input.hands_tracked);put(r.input.gameplay);put(r.input.cutscene);put(r.input.menu);put(r.gestures);put(r.reset);put(r.swing_run);
    put(r.buttons);put(r.jump_seq);put(r.output.run_intensity);put(r.output.jump);put(r.output.jump_armed);put(r.output.swing_speed);put(r.output.blocked);put(r.frame_id);put(r.mode);put(r.scripted);put(r.game_yaw);put(r.game_yaw_valid);put(0);
    for(const Pose* p:{&r.input.head,&r.input.hand[0],&r.input.hand[1]}){put(p->p.x);put(p->p.y);put(p->p.z);put(p->q.x);put(p->q.y);put(p->q.z);put(p->q.w);}
    for(float v:r.input.stick)put(v);for(float v:r.stick_r)put(v);for(float v:r.trigger)put(v);for(float v:r.grip)put(v);
    put(r.hand_tracking_known);put(r.hand_tracked[0]);put(r.hand_tracked[1]);put(r.pose_time.known);put(r.pose_time.ns);
    return o.str();
}
inline bool DecodeSessionRow(const std::string& line,SessionRow& out,unsigned expectedSchema=0){
    std::vector<std::string> tokens;size_t start=0;
    for(;;){auto end=line.find(',',start);tokens.push_back(line.substr(start,end==std::string::npos?end:end-start));if(end==std::string::npos)break;start=end+1;}
    SessionRow r;size_t n=0;bool ok=true;
    auto get=[&](auto& value){using T=std::remove_reference_t<decltype(value)>;
        if(n>=tokens.size()){ok=false;return;}const auto& s=tokens[n++];
        if constexpr(std::is_same_v<T,bool>){unsigned v=2;auto p=std::from_chars(s.data(),s.data()+s.size(),v);if(p.ec!=std::errc{}||p.ptr!=s.data()+s.size()||v>1)ok=false;else value=v!=0;}
        else {T v{};auto p=std::from_chars(s.data(),s.data()+s.size(),v);if(p.ec!=std::errc{}||p.ptr!=s.data()+s.size())ok=false;else value=v;}
    };
    unsigned schema=0,bodyAvailable=1;get(schema);get(r.t_ms);get(r.input.origin_gen);get(r.input.head_tracked);get(r.input.hands_tracked);get(r.input.gameplay);get(r.input.cutscene);get(r.input.menu);get(r.gestures);get(r.reset);get(r.swing_run);
    get(r.buttons);get(r.jump_seq);get(r.output.run_intensity);get(r.output.jump);get(r.output.jump_armed);get(r.output.swing_speed);get(r.output.blocked);get(r.frame_id);get(r.mode);get(r.scripted);get(r.game_yaw);get(r.game_yaw_valid);get(bodyAvailable);
    for(Pose* p:{&r.input.head,&r.input.hand[0],&r.input.hand[1]}){get(p->p.x);get(p->p.y);get(p->p.z);get(p->q.x);get(p->q.y);get(p->q.z);get(p->q.w);}
    for(float& v:r.input.stick)get(v);for(float& v:r.stick_r)get(v);for(float& v:r.trigger)get(v);for(float& v:r.grip)get(v);
    if(schema>=2){get(r.hand_tracking_known);get(r.hand_tracked[0]);get(r.hand_tracked[1]);}
    if(schema==3){get(r.pose_time.known);get(r.pose_time.ns);}
    if(!r.pose_time.known && r.pose_time.ns!=0)return false;
    if(!ok||n!=tokens.size()||(schema!=1&&schema!=2&&schema!=3)||bodyAvailable!=0||(expectedSchema&&schema!=expectedSchema))return false;
    if(r.hand_tracking_known){if(r.input.hands_tracked!=(r.hand_tracked[0]&&r.hand_tracked[1]))return false;}
    else if(r.hand_tracked[0]||r.hand_tracked[1])return false;
    r.input.time=PoseSampleSeconds(r.t_ms,r.pose_time);out=r;return true;
}
class SessionReplay {
    GestureBridge bridge_;
    GestureSampleClock clock_;
public:
    GestureBridgeOut Apply(const SessionRow& r){
        if(r.reset)clock_.Reset();const auto timing=clock_.Step(r.t_ms,r.pose_time);
        if(r.reset||timing.reset)bridge_.Reset();
        auto input=r.input;input.time=timing.time;bridge_.swing_run=r.swing_run;
        // Same per-sample threshold as the recording host (airborne bit 16).
        bridge_.SetJumpScale((r.scripted&16u)?0.8f:1.1f);
        return r.gestures?bridge_.Update(input):GestureBridgeOut{};
    }
};
}
