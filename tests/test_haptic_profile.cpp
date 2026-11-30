#include "harness.hpp"
#include "../core/haptic_profile.hpp"
#include <limits>
using namespace mevr;
static bool EmptyCue(HapticCmd c){return !c.seq&&!c.mask&&c.amp==0&&c.ms==0;}
TEST(haptic_profile_disabled_by_default_and_run_always_silent){
 for(auto e:{HapticCueEvent::Grab,HapticCueEvent::Land,HapticCueEvent::Damage,HapticCueEvent::Roll,HapticCueEvent::Slide,HapticCueEvent::Run}){CHECK(EmptyCue(HapticCue(e,5)));CHECK(EmptyCue(HapticCue(e,5,3,false)));}
 CHECK(EmptyCue(HapticCue(HapticCueEvent::Run,5,3,true)));
}
TEST(haptic_profile_fixed_cues_use_base_gain_and_no_sequence){
 struct Expected{HapticCueEvent e;float amp,ms;};
 for(auto v:{Expected{HapticCueEvent::Grab,1,160},Expected{HapticCueEvent::Roll,.85f,180},Expected{HapticCueEvent::Slide,.35f,100}}){auto c=HapticCue(v.e,0,3,true);CHECK(c.mask==3&&c.seq==0);CHECK_NEAR(c.amp,v.amp,1e-6);CHECK_NEAR(c.ms,v.ms,1e-6);}
}
TEST(haptic_profile_hand_masks_are_explicit_and_invalid_masks_fail_closed){
 for(unsigned mask:{1u,2u,3u}){auto c=HapticCue(HapticCueEvent::Grab,0,mask,true);CHECK(c.mask==mask&&c.amp==1);}
 for(unsigned mask:{0u,4u,5u,UINT32_MAX})CHECK(EmptyCue(HapticCue(HapticCueEvent::Grab,0,mask,true)));
 CHECK(EmptyCue(HapticCue(static_cast<HapticCueEvent>(99),1,3,true)));
}
TEST(haptic_profile_landing_curve_is_bounded_and_monotonic){
 float lastA=0,lastMs=0;
 for(float speed:{0.f,2.f,4.f,6.f,8.f,20.f,(std::numeric_limits<float>::max)()}){auto c=HapticCue(HapticCueEvent::Land,speed,3,true);CHECK(c.mask==3&&c.seq==0);CHECK(c.amp>=lastA&&c.amp<=1);CHECK(c.ms>=lastMs&&c.ms<=260);CHECK(std::isfinite(c.ms));lastA=c.amp;lastMs=c.ms;}
 auto zero=HapticCue(HapticCueEvent::Land,0,3,true),six=HapticCue(HapticCueEvent::Land,6,3,true);CHECK_NEAR(zero.amp,.5,1e-6);CHECK_NEAR(zero.ms,80,1e-6);CHECK_NEAR(six.amp,.75,1e-6);CHECK_NEAR(six.ms,164,1e-6);
}
TEST(haptic_profile_damage_curve_requires_real_positive_loss){
 for(float hp:{1.f,8.f,16.f,100.f,(std::numeric_limits<float>::max)()}){auto c=HapticCue(HapticCueEvent::Damage,hp,3,true);CHECK(c.mask==3&&c.seq==0&&c.ms==280);CHECK(c.amp>=.6f&&c.amp<=1);}
 CHECK_NEAR(HapticCue(HapticCueEvent::Damage,8,3,true).amp,.8,1e-6);CHECK(EmptyCue(HapticCue(HapticCueEvent::Damage,0,3,true)));
}
TEST(haptic_profile_invalid_dynamic_measurements_are_silent){
 for(auto e:{HapticCueEvent::Land,HapticCueEvent::Damage})for(float v:{-1.f,NAN,INFINITY,-INFINITY})CHECK(EmptyCue(HapticCue(e,v,3,true)));
}
