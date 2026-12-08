#include "harness.hpp"
#include "../core/blur_guard.hpp"
#include <map>
#include <string>
#include <utility>
TEST(blur_guard_clears_effects_without_touching_bloom_or_unrelated_flags) {
    using Key=std::pair<uint32_t,std::string>;
    std::map<Key,bool> flags={{{1,"bShowInGame"},true},{{1,"TdMotionBlurEnabled"},true},{{1,"TdMotionBlurForce"},true},{{2,"bAutofocus"},true},{{2,"bShowInGame"},true},{{3,"bShowInGame"},true}};
    std::map<Key,float> values={{{1,"TdMotionBlurAmount"},.5f},{{1,"TdMotionBlurForcedAmount"},.7f},{{2,"MaxNearBlurAmount"},.8f},{{2,"MaxFarBlurAmount"},.9f},{{2,"BloomScale"},2.f},{{3,"BlurAmount"},1.f}};
    auto flag=[&](uint32_t o,const char* n){ auto i=flags.find({o,n}); if(i!=flags.end())i->second=false; };
    auto number=[&](uint32_t o,const char* n){ auto i=values.find({o,n}); if(i!=values.end())i->second=0.f; };
    mevr::SuppressBlurEffects(1,2,3,flag,number);
    CHECK(!flags.at(Key(1,"bShowInGame")) && !flags.at(Key(1,"TdMotionBlurEnabled")) && !flags.at(Key(1,"TdMotionBlurForce")));
    CHECK(!flags.at(Key(2,"bAutofocus")) && flags.at(Key(2,"bShowInGame")) && !flags.at(Key(3,"bShowInGame")));
    CHECK(values.at(Key(1,"TdMotionBlurAmount"))==0.f && values.at(Key(1,"TdMotionBlurForcedAmount"))==0.f);
    CHECK(values.at(Key(2,"MaxNearBlurAmount"))==0.f && values.at(Key(2,"MaxFarBlurAmount"))==0.f && values.at(Key(2,"BloomScale"))==2.f && values.at(Key(3,"BlurAmount"))==0.f);
}
TEST(blur_guard_preserves_other_bits_and_ignores_missing_effects) {
    CHECK(mevr::ClearBlurBit(0xDBu,0x10u)==0xCBu);
    int touches=0;
    auto flag=[&](uint32_t,const char*){ ++touches; };
    auto number=[&](uint32_t,const char*){ ++touches; };
    mevr::SuppressBlurEffects(0,0,0,flag,number);
    CHECK(touches==0);
}
TEST(blur_guard_clears_effect_again_when_game_reenables_it) {
    bool forced=true; float amount=1.f;
    auto flag=[&](uint32_t,const char* n){ if(std::string(n)=="TdMotionBlurForce") forced=false; };
    auto number=[&](uint32_t,const char* n){ if(std::string(n)=="TdMotionBlurForcedAmount") amount=0.f; };
    mevr::SuppressBlurEffects(1,0,0,flag,number);
    CHECK(!forced && amount==0.f);
    forced=true; amount=.75f;
    mevr::SuppressBlurEffects(1,0,0,flag,number);
    CHECK(!forced && amount==0.f);
}
