#include "harness.hpp"
#include "../core/config.hpp"
#include <random>
namespace {
void CheckConfigFinite(const mevr::Config& c) {
    CHECK(std::isfinite(c.snap_angle_deg) && c.snap_angle_deg>=5 && c.snap_angle_deg<=90);
    CHECK(std::isfinite(c.smooth_turn_deg_s) && c.smooth_turn_deg_s>=10 && c.smooth_turn_deg_s<=360);
    CHECK(std::isfinite(c.stick_deadzone) && c.stick_deadzone>=0 && c.stick_deadzone<=0.9f);
    CHECK(std::isfinite(c.render_scale) && c.render_scale>=0.5f && c.render_scale<=2);
    CHECK(std::isfinite(c.uu_per_meter) && c.uu_per_meter>=10 && c.uu_per_meter<=500);
    CHECK(c.fps_cap>=30 && c.fps_cap<=144); CHECK(c.log_max_kb>=64 && c.log_max_kb<=65536);
}
}
TEST(fuzz_config_binary_garbage_seed_c014) {
    std::mt19937 rng(0xc014);
    for (int run=0;run<1500;++run) {
        std::string s; size_t n=rng()%1024;
        for (size_t i=0;i<n;++i) s+=static_cast<char>(rng()%256);
        auto r=mevr::ParseConfig(s); CheckConfigFinite(r.cfg); CHECK(r.warnings.size()<=50);
    }
}
TEST(fuzz_config_extreme_numbers_and_warning_cap) {
    const char* values[]={"1e9999","-1e9999","1e100","-1e100","nan","inf","-inf","99999999999999999999999999","-99999999999999999999999999","0x1p1000","1\0junk",".5junk",""};
    for (auto v:values) {
        std::string s;
        for (auto key:{"snap_angle_deg","smooth_turn_deg_s","stick_deadzone","render_scale","uu_per_meter","fps_cap","log_max_kb"}) s+=std::string(key)+"="+v+"\n";
        auto r=mevr::ParseConfig(s); CheckConfigFinite(r.cfg); CHECK(!r.warnings.empty());
    }
    std::string s; for (int i=0;i<200;++i) s+="unknown=bad\n";
    CHECK(mevr::ParseConfig(s).warnings.size()==50);
    auto r=mevr::ParseConfig(std::string("fps_cap=72\0junk\n",16)); CHECK(!r.warnings.empty());
}
