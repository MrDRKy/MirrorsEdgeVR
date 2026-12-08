#include "harness.hpp"
#include "../core/weapon_pickup.hpp"
#include "../core/weapon_hold.hpp"

// Подбор оружия с пола (core/weapon_pickup.hpp): зона кисти, отрезок движения кисти за кадр, окно памяти грипа, ближайший ствол.
// Пользователь 07.12: «Упрощение взятия пушки с пола. Особенно хочу чтобы было попроще брать пушку в подкате».
namespace {
using mevr::PickupReach; using mevr::PickupTune; using mevr::WeaponPickup;
constexpr float kDt = 1.f / 72.f;
struct Rig {
    WeaponPickup pick; PickupTune tune; PickupReach reach, nearZone;
    float pos[2][3] = {}, prev[2][3] = {}; bool havePrev = false;
    Rig(float radius = 45.f, bool low = false, float speed = 0.f) {
        reach = mevr::PickupZone(radius, tune, low, speed); nearZone = mevr::PickupNearZone(radius, tune, low);
        for (int h = 0; h < 2; ++h) { pos[h][0] = 1000.f; pos[h][2] = 100.f; }
    }
    // Один кадр: рука 0 в точке p (рука 1 далеко), грип: press — нажатие в кадре, down — зажат
    WeaponPickup::Pick Frame(const float* weapons, int n, const float* p, bool press, bool down, bool busy = false, unsigned* nearMask = nullptr) {
        for (int k = 0; k < 3; ++k) { prev[0][k] = pos[0][k]; pos[0][k] = p[k]; }
        WeaponPickup::Hand hands[2];
        for (int h = 0; h < 2; ++h) { hands[h].ok = true; hands[h].now = pos[h]; hands[h].prev = havePrev ? prev[h] : nullptr; }
        hands[0].press = press; hands[0].down = down; hands[0].busy = busy;
        havePrev = true;
        return pick.Step(hands, weapons, n, reach, nearZone, kDt, tune, nearMask);
    }
};
}

TEST(pickup_zone_wider_on_floor_low_and_fast) {
    const PickupTune t;
    const PickupReach stand = mevr::PickupZone(45.f, t, false, 0.f);
    CHECK_NEAR(stand.vert, 45.0, 1e-3); CHECK_NEAR(stand.horiz, 67.5, 1e-3);   // по полу в 1.5 раза дальше, чем по высоте
    const PickupReach low = mevr::PickupZone(45.f, t, true, 0.f);
    CHECK_NEAR(low.vert, 67.5, 1e-3); CHECK_NEAR(low.horiz, 101.25, 1e-3);    // присед/подкат ×1.5
    const PickupReach slide = mevr::PickupZone(45.f, t, true, 800.f);        // подкат 800 uu/с: запас 96 uu по полу, 48 по высоте
    CHECK_NEAR(slide.horiz, 197.25, 1e-3); CHECK_NEAR(slide.vert, 115.5, 1e-3);
    const PickupReach crazy = mevr::PickupZone(45.f, t, false, 1e6f);         // потолок запаса
    CHECK_NEAR(crazy.horiz, 67.5 + mevr::kPickupLagMax, 1e-3);
    CHECK(mevr::PickupZone(0.f, t, true, 800.f).horiz == 0.f);               // 0 — подбор выключен
    const PickupReach nearZ = mevr::PickupNearZone(45.f, t, false);          // зона «кисть у оружия» от скорости не растёт
    CHECK_NEAR(nearZ.horiz, 67.5 * mevr::kPickupNearX, 1e-3);
}

TEST(pickup_gap_ellipsoid_point_and_segment) {
    const PickupReach r{60.f, 40.f}; const float w[3] = {0, 0, 0};
    const float side[3] = {50, 0, 0}, up[3] = {0, 0, 50}, diag[3] = {30, 0, 30};
    CHECK(mevr::PickupGap(side, side, w, r) < 1.f);    // 50 uu по полу — внутри (полуось 60)
    CHECK(mevr::PickupGap(up, up, w, r) > 1.f);        // 50 uu по высоте — снаружи (полуось 40)
    CHECK_NEAR(mevr::PickupGap(diag, diag, w, r), std::sqrt(0.25 + 0.5625), 1e-4);
    const float a[3] = {-100, 10, 20}, b[3] = {100, 10, 20};   // кисть пролетела над оружием за кадр: обе точки снаружи, отрезок внутри
    CHECK(mevr::PickupGap(a, a, w, r) > 1.f && mevr::PickupGap(b, b, w, r) > 1.f);
    CHECK(mevr::PickupGap(a, b, w, r) < 1.f);
    CHECK(mevr::PickupGap(nullptr, b, w, r) > 1e8f);
}

TEST(pickup_slide_sweep_past_weapon_with_grip_held) {
    // Подкат 800 uu/с: кисть проносится мимо оружия на 12 uu за кадр, ни в одном кадре не попадая в «стоячую» зону по точке
    Rig rig(45.f, true, 800.f); const float w[3] = {0, 0, 0};
    rig.reach = PickupReach{20.f, 20.f};   // узкая зона: на кадрах кисть снаружи, ловит только отрезок
    float p[3] = {-30.f, 5.f, 10.f}; bool got = false; int frame = 0;
    for (; frame < 6 && !got; ++frame) { const auto r = rig.Frame(w, 1, p, frame == 0, true); got = r.hand == 0 && r.weapon == 0; p[0] += 50.f; }
    CHECK(got);
}

TEST(pickup_point_only_misses_fast_sweep_without_prev) {
    // Тот же пролёт без прошлой позиции (havePrev сбрасываем каждый кадр) — подбора нет: проверяет, что ловит именно отрезок
    Rig rig; rig.reach = PickupReach{20.f, 20.f}; const float w[3] = {0, 0, 0};
    float p[3] = {-30.f, 5.f, 10.f}; bool got = false;
    for (int f = 0; f < 6; ++f) { rig.havePrev = false; got |= rig.Frame(w, 1, p, f == 0, true).hand >= 0; p[0] += 50.f; }
    CHECK(!got);
}

TEST(pickup_memory_window_grip_after_pass) {
    const float w[3] = {0, 0, 0}, at[3] = {10, 0, 10}, away[3] = {90, 0, 10};
    for (int late : {7, 22}) {   // грип через 0.1 с после касания — берёт; через 0.3 с — нет (окно 0.2 с)
        Rig rig; rig.tune.hold = false; bool got = false;
        got |= rig.Frame(w, 1, at, false, false).hand >= 0;
        for (int f = 1; f < late; ++f) got |= rig.Frame(w, 1, away, false, false).hand >= 0;
        got |= rig.Frame(w, 1, away, true, true).hand >= 0;
        CHECK(got == (late == 7));
    }
}

TEST(pickup_memory_window_grip_before_reach) {
    const float w[3] = {0, 0, 0}, at[3] = {10, 0, 10}, far[3] = {300, 0, 100};
    for (int late : {7, 22}) {   // короткое нажатие грипа (уже отпущен), кисть дошла через 0.1 с — берёт; через 0.3 с — нет
        Rig rig; rig.tune.hold = false; bool got = false;
        got |= rig.Frame(w, 1, far, true, true).hand >= 0;
        for (int f = 1; f < late; ++f) got |= rig.Frame(w, 1, far, false, false).hand >= 0;
        got |= rig.Frame(w, 1, at, false, false).hand >= 0;
        CHECK(got == (late == 7));
    }
}

TEST(pickup_hold_grip_fires_once) {
    Rig rig; const float w[3] = {0, 0, 0}, far[3] = {300, 0, 100}, at[3] = {10, 0, 10};
    CHECK(rig.Frame(w, 1, far, true, true).hand < 0);
    for (int f = 0; f < 72; ++f) CHECK(rig.Frame(w, 1, far, false, true).hand < 0);   // зажат 1 с вдали
    CHECK(rig.Frame(w, 1, at, false, true).hand == 0);                                 // дошёл — берёт
    for (int f = 0; f < 20; ++f) CHECK(rig.Frame(w, 1, at, false, true).hand < 0);     // одно срабатывание на совпадение
    Rig noHold; noHold.tune.hold = false;                                               // без hold зажатый заранее грип не берёт
    noHold.Frame(w, 1, far, true, true);
    for (int f = 0; f < 72; ++f) noHold.Frame(w, 1, far, false, true);
    CHECK(noHold.Frame(w, 1, at, false, true).hand < 0);
}

TEST(pickup_nearest_of_two_weapons) {
    Rig rig; const float ws[6] = {40, 0, 0, -10, 0, 0}, at[3] = {0, 0, 10};
    const auto r = rig.Frame(ws, 2, at, true, true);
    CHECK(r.hand == 0 && r.weapon == 1);
    Rig rig2; const float ws2[6] = {-10, 0, 0, 40, 0, 0}, at2[3] = {30, 0, 10};
    CHECK(rig2.Frame(ws2, 2, at2, true, true).weapon == 1);
}

TEST(pickup_busy_hand_and_release_latch) {
    const float w[3] = {0, 0, 0}, at[3] = {10, 0, 10}, far[3] = {300, 0, 100};
    { Rig rig; unsigned nm = 7; CHECK(rig.Frame(w, 1, at, true, true, true, &nm).hand < 0); CHECK((nm & 1u) == 0); }   // кисть на опоре не берёт и не помечается
    { Rig rig; unsigned nm = 0; rig.Frame(w, 1, at, false, false, false, &nm); CHECK((nm & 1u) != 0); }               // свободная кисть у оружия — грип за опоры подавлен
    Rig rig; rig.pick.RequireRelease(1);   // только что бросил оружие, грип ещё зажат
    for (int f = 0; f < 10; ++f) CHECK(rig.Frame(w, 1, at, f == 0, true).hand < 0);
    rig.Frame(w, 1, far, false, false);    // отпустил
    CHECK(rig.Frame(w, 1, at, true, true).hand == 0);
}

TEST(weapon_grip_edges_smooth_press_through_band) {
    // Плавный захват 0.45 -> 0.55 -> 0.65: прежнее условие «было < 0.5, стало > 0.6» нажатие теряло
    mevr::WeaponGripEdges e; float g[2] = {.45f, 0.f};
    CHECK(e.Update(g, 0) == 0); g[0] = .55f; CHECK(e.Update(g, 0) == 0); g[0] = .65f; CHECK(e.Update(g, 0) == 1);
    CHECK(e.held[0]); g[0] = .55f; CHECK(e.Update(g, 0) == 0); CHECK(e.held[0]);   // гистерезис: до 0.5 ещё зажат
    g[0] = .4f; e.Update(g, 0); CHECK(!e.held[0]);
}
