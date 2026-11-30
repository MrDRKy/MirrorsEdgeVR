#define NOMINMAX
#include "harness.hpp"
#include "../game/stereo.hpp"
TEST(native_panel_world_center_survives_head_motion_and_reanchors_for_new_owner) {
    using namespace mevr_game;g_menuMap=false;g_nativeModal=123;g_nativeModalStamp=GetTickCount64();
    Stereo st;st.rigActive=true;auto look=[&](mevr::Vec3 p,mevr::Quat q){st.head.p=p;st.head.q=q;for(int e=0;e<2;++e){st.cur[e].pose.p=p;st.cur[e].pose.q=q;}};   // плашка якорится по средней позе глаз
    look({0,1.7f,0},{0,0,0,1});CHECK(st.WorldUi()==1);
    const auto first=st.uiA;look({1,1.9f,.5f},{0,.70710678f,0,.70710678f});CHECK(st.WorldUi()==1);
    auto distance=[](mevr::Vec3 v){return std::hypot(v.x,v.y,v.z);};
    CHECK_NEAR(distance(st.uiA-first),0,1e-6);
    g_nativeModal=456;CHECK(st.WorldUi()==1);CHECK(distance(st.uiA-first)>.5f);
    g_nativeModalStamp=GetTickCount64()-501;CHECK(st.WorldUi()==0);CHECK(!st.uiAnchorOk);
    g_nativeModal=0;g_nativeModalStamp=0;
}

TEST(native_panel_anchors_immediately_without_rig_in_front_of_eyes) {
    using namespace mevr_game;g_menuMap=false;g_nativeModal=777;g_nativeModalStamp=GetTickCount64();
    Stereo st;st.rigActive=false;   // риг не поднят: раньше плашка ждала 2.5 с и ставилась по позе в конце ожидания
    for(int e=0;e<2;++e){st.cur[e].pose.p={0.03f*(e?1:-1),1.7f,0};st.cur[e].pose.q={0,.70710678f,0,.70710678f};}   // взгляд повёрнут на 90° влево
    CHECK(st.WorldUi()==1);CHECK(st.uiAnchorOk);
    const float yw=mevr::HeadYawXr(st.cur[0].pose.q);
    CHECK_NEAR(st.uiYaw,yw,1e-5);
    CHECK_NEAR(st.uiA.x,-std::sin(yw)*st.menu_depth_m,1e-3);
    CHECK_NEAR(st.uiA.y,1.7f-.05f,1e-3);
    g_nativeModal=0;g_nativeModalStamp=0;
}
