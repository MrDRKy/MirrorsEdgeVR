#include "harness.hpp"
#include "../core/xr_resolution.hpp"
TEST(xr_extent_uses_runtime_maximum_up_to_largest_game_eye) {
    const auto a=mevr::XrRenderExtent({1232,1360},{2464,2720});
    CHECK(a.width==2464 && a.height==2720);
    const auto b=mevr::XrRenderExtent({1600,1800},{8192,8192});
    CHECK(b.width==2560 && b.height==2880);
    const auto c=mevr::XrRenderExtent({3000,3200},{4096,4096});
    CHECK(c.width==3000 && c.height==3200);
    const auto d=mevr::XrRenderExtent({1232,1360},{0,0});
    CHECK(d.width==1232 && d.height==1360);
}
TEST(xr_extent_falls_back_atomically_if_second_eye_fails) {
    int calls=0, destroys=0; mevr::XrExtent actual{};
    auto create=[&](int eye,mevr::XrExtent size) { ++calls; return !(eye==1 && size.width==2464); };
    auto destroy=[&](int eye) { if(eye==0) ++destroys; };
    CHECK(mevr::CreateXrEyePair({2464,2720},{1232,1360},create,destroy,actual));
    CHECK(calls==4 && destroys==1 && actual.width==1232 && actual.height==1360);
}
TEST(xr_extent_does_not_leave_an_eye_after_failed_fallback) {
    int calls=0, destroys=0; mevr::XrExtent actual{7,8};
    auto create=[&](int eye,mevr::XrExtent) { ++calls; return eye==0; };
    auto destroy=[&](int eye) { if(eye==0) ++destroys; };
    CHECK(!mevr::CreateXrEyePair({2464,2720},{1232,1360},create,destroy,actual));
    CHECK(calls==4 && destroys==2 && actual.width==7 && actual.height==8);
}
TEST(xr_extent_does_not_repeat_identical_failed_request) {
    int calls=0; mevr::XrExtent actual{};
    auto create=[&](int,mevr::XrExtent) { ++calls; return false; };
    auto destroy=[&](int) {};
    CHECK(!mevr::CreateXrEyePair({1232,1360},{1232,1360},create,destroy,actual));
    CHECK(calls==1);
}
