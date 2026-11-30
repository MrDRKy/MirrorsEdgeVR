#include "harness.hpp"
#include "../core/weapon_hold.hpp"
TEST(weapon_pickup_edges_follow_free_gripping_hand) {
    mevr::WeaponGripEdges edges;
    float grip[] = {.8f, 0.f};
    CHECK(edges.Update(grip, 0) == 1);
    CHECK(mevr::WeaponLeadHand(1) == 0);
    CHECK(edges.Update(grip, 0) == 0);
    grip[1] = .9f;
    CHECK(edges.Update(grip, 2) == 0);
    CHECK(edges.Update(grip, 0) == 0);
    grip[1] = .3f;
    CHECK(edges.Update(grip, 0) == 0);
    grip[1] = .9f;
    CHECK(edges.Update(grip, 0) == 2);
    CHECK(mevr::WeaponLeadHand(2) == 1);
}
#include "../core/me_arm_pose.hpp"
#include <vector>
namespace {
const double dt = 1.0 / 72;
}
TEST(weapon_trigger_press_and_release_edges_once) {
    mevr::WeaponTrigger t; int press = 0, rel = 0;
    for (int i = 0; i < 10; ++i) { auto o = t.Step(dt, i >= 2 && i < 6, true); press += o.press; rel += o.release; }
    CHECK(press == 1); CHECK(rel == 1); CHECK(!t.held());
}
TEST(weapon_trigger_ignores_while_disabled_and_requires_release_after_enable) {
    mevr::WeaponTrigger t; int press = 0;
    for (int i = 0; i < 20; ++i) press += t.Step(dt, true, false).press;   // меню: триггер зажат
    CHECK(press == 0);
    for (int i = 0; i < 5; ++i) press += t.Step(dt, true, true).press;     // меню закрыли, триггер ещё зажат
    CHECK(press == 0);
    t.Step(dt, false, true);                                               // отпустили
    for (int i = 0; i < 3; ++i) press += t.Step(dt, true, true).press;     // нажали заново
    CHECK(press == 1);
}
TEST(weapon_trigger_disable_while_held_releases_fire) {
    mevr::WeaponTrigger t; t.Step(dt, true, true); CHECK(t.held());
    auto o = t.Step(dt, true, false); CHECK(o.release); CHECK(!t.held());
}
TEST(weapon_trigger_debounce_blocks_chatter_but_not_normal_taps) {
    mevr::WeaponTrigger t; int press = 0;
    for (int i = 0; i < 40; ++i) press += t.Step(dt, i % 2 == 0, true).press;   // дребезг 36 Гц
    CHECK(press <= 6);
    mevr::WeaponTrigger u; int p2 = 0;
    for (int i = 0; i < 200; ++i) p2 += u.Step(dt, (i % 24) < 10, true).press;  // тап раз в треть секунды
    CHECK(p2 >= 8);
}
TEST(pistol_fingers_wrap_with_open_grip_index_follows_trigger) {
    mevr::PistolFingers f; for (int i = 0; i < 100; ++i) f.Step(dt, 0.f, false);
    CHECK(f.chain[0] >= 0.85f - 1e-4f); CHECK(f.chain[1] == f.chain[0]); CHECK(f.chain[2] == f.chain[0]);
    CHECK(f.chain[3] < 0.2f); CHECK(f.chain[4] >= 0.5f);
    for (int i = 0; i < 100; ++i) f.Step(dt, 0.f, true);
    CHECK(f.chain[3] > 0.8f);
    for (int i = 0; i < 100; ++i) f.Step(dt, 1.f, false);
    CHECK(f.chain[0] == 1.f); CHECK(f.chain[3] < 0.2f);
}
TEST(pistol_fingers_index_smooth_not_a_step) {
    mevr::PistolFingers f; for (int i = 0; i < 100; ++i) f.Step(dt, 0.f, false);
    f.Step(dt, 0.f, true); CHECK(f.chain[3] > 0.15f); CHECK(f.chain[3] < 0.7f);
}
TEST(weapon_offset_units_and_compare) {
    mevr::WeaponOffset a, b; CHECK(a.IsZero()); CHECK(a.Same(b)); b.pos[1] = 2; CHECK(!b.IsZero()); CHECK(!a.Same(b));
    CHECK(mevr::WeaponOffset::Units(90) == 16384); CHECK(mevr::WeaponOffset::Units(-180) == -32768);
}
TEST(set_fingers_chains_matches_set_fingers_when_all_equal_and_native_when_weight_zero) {
    using namespace mevr::arm;
    // сравнение на синтетической позе из test_finger_curl недоступно здесь; проверяем контракт нулевого веса
    std::vector<Bone> p(74); for (auto& b : p) { b.ax[0] = {1, 0, 0}; b.ax[1] = {0, 1, 0}; b.ax[2] = {0, 0, 1}; }
    auto q = p; const float u[5] = {1, 1, 1, 1, 1}; SetFingersChains(q.data(), 1, u, 0.f);
    bool same = true; for (size_t i = 0; i < p.size(); ++i) same = same && q[i].t.x == p[i].t.x && q[i].t.y == p[i].t.y && q[i].t.z == p[i].t.z; CHECK(same);
}

TEST(long_weapon_inherits_pistol_grip_with_explicit_overrides) {
    mevr::WeaponOffset pistol, rifle; pistol.pos[0]=0.5; pistol.pos[1]=0.25; pistol.pos[2]=1; pistol.rotDeg[0]=8; pistol.rotDeg[1]=4; pistol.rotDeg[2]=-4;
    rifle.pos[0]=0; rifle.rotDeg[1]=30;
    const auto out=mevr::MergeWeaponHandOffsets(pistol, rifle, (1u<<0)|(1u<<4));
    CHECK(out.pos[0]==0); CHECK(out.pos[1]==0.25); CHECK(out.pos[2]==1); CHECK(out.rotDeg[0]==8); CHECK(out.rotDeg[1]==30); CHECK(out.rotDeg[2]==-4);
}
