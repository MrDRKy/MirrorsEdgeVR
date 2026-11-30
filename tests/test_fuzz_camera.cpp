#include "harness.hpp"
#include "../core/camera_state.hpp"
#include <random>
namespace {
bool FinitePose(const mevr::Pose& p) {
    return std::isfinite(p.p.x)&&std::isfinite(p.p.y)&&std::isfinite(p.p.z)&&std::isfinite(p.q.x)&&std::isfinite(p.q.y)&&std::isfinite(p.q.z)&&std::isfinite(p.q.w);
}
}
TEST(fuzz_camera_random_events_always_return_gameplay_seed_ca014) {
    std::mt19937 rng(0xca014);
    for (bool translate:{false,true}) for (int run=0;run<100;++run) {
        int debounce=1+rng()%8; mevr::CameraState camera(translate,debounce); mevr::CamFrameIn in{};
        for (int step=0;step<300;++step) {
            in.level_loading=(rng()%5)==0; in.game_camera_scripted=(rng()%2)==0;
            auto number=[&] { return (static_cast<int>(rng()%20001)-10000)*0.1f; };
            in.game_cam.p={number(),number(),number()}; in.head_local.p={number()*0.01f,number()*0.01f,number()*0.01f};
            in.game_cam.q=mevr::QuatYawZ(number()); in.head_local.q=mevr::FromAxisAngle({1,0,0},number());
            auto o=camera.Update(in); CHECK(FinitePose(o.view));
            CHECK_NEAR(o.view.q.x*o.view.q.x+o.view.q.y*o.view.q.y+o.view.q.z*o.view.q.z+o.view.q.w*o.view.q.w,1,1e-4);
            if (in.level_loading) CHECK(o.mode==mevr::CamMode::Loading);
        }
        in={}; mevr::CamFrameOut out;
        for (int i=0;i<debounce;++i) out=camera.Update(in);
        CHECK(out.mode==mevr::CamMode::Gameplay); CHECK(FinitePose(out.view));
        CHECK_NEAR(out.view.p.x,0,1e-4); CHECK_NEAR(out.view.p.y,0,1e-4);
    }
}
