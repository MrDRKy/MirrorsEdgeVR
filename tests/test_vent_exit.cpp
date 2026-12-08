#include "harness.hpp"
#include "../src/shared/gestures/traversal.hpp"
// 08.12 (3), лог 13:10 (вентиляция 163-176 с): у входа капсула выросла (unfold) до потолка входа 1.44 м и в лаз ~0.9 м
// уже не проходила — стик 1.0, скорость 0, тело снесло вбок и оно выпало. Пользователь стоит физически (голова 1.7 м),
// присед держит игра. Плюс после выпадения из вентиляции на 1.2 м кувырка не было: порог rollMinFall 2 м.
namespace {
struct VentRun { double z = 0, maxTop = 0; bool rolled = false, landed = false; };
VentRun Crawl(trav::World& w, double base, bool ceilingOverPlatform, double seconds, double rollMode) {
    trav::Params p; p.rollMode = rollMode; p.diveEnabled = false;
    trav::Traversal t(p, &w); t.teleport(0, base, 0);
    VentRun r;
    auto tick = [&](bool crouch, double stick) {
        trav::Input i; i.dt = 1. / 90; i.crouch = crouch; i.stickY = stick; i.head = {0, 1.7, 0};
        if (stick > 0 && t.body.grounded) t.body.vz = -1.5 * stick;   // скорость от стика задаёт DriveCore — здесь напрямую (как в test_roll_landing_boundary)
        t.step(i); r.rolled |= t.events.rolled; r.landed |= t.events.landed;
        r.maxTop = std::max(r.maxTop, t.body.c + t.body.hh);
    };
    for (int n = 0; n < 20; ++n) tick(false, 0);
    for (int n = 0; n < 30; ++n) tick(true, 0);      // присед (кнопкой) — капсула сжалась
    for (int n = 0; n < 60; ++n) tick(false, 0);     // отпустили: под потолком входа капсула растёт до потолка
    r.maxTop = 0;
    for (int n = 0; n < int(seconds * 90); ++n) tick(false, 1);
    r.z = t.body.z;
    (void)ceilingOverPlatform;
    return r;
}
}
TEST(vent_mouth_unfolded_capsule_ducks_into_lower_vent) {
    trav::World w;
    w.boxes.push_back({{-3, -1, -12}, {3, 0, 3}});        // пол
    w.boxes.push_back({{-3, 1.42, -3}, {3, 3, 3}});       // потолок у входа 1.42 м
    w.boxes.push_back({{-3, 0.95, -12}, {3, 3, -3}});     // лаз: потолок 0.95 м
    const VentRun r = Crawl(w, 0, true, 6, 0);
    std::printf("VENT_MOUTH z=%.2f maxTopInVent=%.2f\n", r.z, r.maxTop);
    CHECK(r.z < -5.0);                                     // пролезли в лаз стиком, без физического приседа
}
TEST(vent_exit_fall_rolls_with_auto_roll) {
    trav::World w;
    w.boxes.push_back({{-3, -1, -20}, {3, 0, 3}});        // земля
    w.boxes.push_back({{-3, 0, -6}, {3, 1.2, 3}});        // платформа вентиляции 1.2 м, край z=-6
    w.boxes.push_back({{-3, 2.15, -6}, {3, 4, 3}});       // потолок вентиляции 0.95 м над платформой
    const VentRun r = Crawl(w, 1.2, true, 6, 1);
    std::printf("VENT_EXIT z=%.2f landed=%d rolled=%d\n", r.z, (int)r.landed, (int)r.rolled);
    CHECK(r.z < -6.5 && r.landed);
    CHECK(r.rolled);                                       // выпали из вентиляции на 1.2 м — кувырок (roll.mode 1)
}
TEST(plain_ledge_fall_below_roll_height_does_not_roll) {
    trav::World w;
    w.boxes.push_back({{-3, -1, -20}, {3, 0, 3}});
    w.boxes.push_back({{-3, 0, -6}, {3, 1.2, 3}});        // та же платформа без потолка
    const VentRun r = Crawl(w, 1.2, false, 6, 1);
    CHECK(r.z < -6.5 && r.landed);
    CHECK(!r.rolled);                                      // обычный спуск 1.2 м — без кувырка, как раньше
}
