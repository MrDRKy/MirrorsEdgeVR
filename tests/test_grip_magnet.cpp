#include "harness.hpp"
#include "../src/shared/gestures/traversal.hpp"
using namespace trav;

// 07.12, слова пользователя: «Надо попроще сделать хватание за заборы, часто люди не могут никак схватить или пролетают мимо».
// Магнит хвата (Params::gripMagnetR): при сжатом грипе, если обычный поиск и память не нашли опору, кромка в пределах R от пути кисти за кадр берётся.
// Тонкий забор: x 1.00..1.03 (3 см), верх y=0.2. Игрок у x=0, кисть смотрит +x.
namespace {
struct FenceCase {
    World w; BoxWorld bw{&w}; Params p; Traversal t;
    bool magnetAtGrab = false;
    static Params Make(double r) { Params q; q.gripMagnetR = r; q.gripMemory = 0; return q; }   // память выключена — проверяем только магнит
    explicit FenceCase(double r, bool floor = false) : p(Make(r)), t(p, &w) {
        w.boxes.push_back({{1.0, -1.0, -1.0}, {1.03, 0.2, 1.0}});
        if (floor) w.boxes.push_back({{-3.0, -1.0, -1.0}, {0.9, 0.0, 1.0}});
        t.useQuery(&bw);
    }
    // один тик 72 Гц с кистью в (hx, hy); true — вошли в лазание
    bool Tick(double hx, double hy, bool grip = true) {
        Input in; in.dt = 1. / 72;
        in.hand[1].pos = {hx, hy, 0}; in.hand[1].grip = grip; in.hand[1].dir = {1, 0, 0};
        const bool was = t.body.climbing;
        t.step(in);
        if (t.body.climbing && !was) magnetAtGrab = t.events.gripMagnet[1];
        return t.body.climbing;
    }
    bool Hold(int n, double hx, double hy) { for (int k = 0; k < n; ++k) if (Tick(hx, hy)) return true; return false; }
};
}

TEST(grip_magnet_default_025) { Params p; CHECK(p.gripMagnetR > 0.249 && p.gripMagnetR < 0.251); }

// «пролетают мимо»: кисть за кадр перелетает над тонким верхом забора на 18 см выше него — обычный свип вдоль ладони верх не задевает
TEST(grip_magnet_catches_hand_flying_over_thin_fence) {
    FenceCase off(0.0);
    CHECK(!off.Hold(3, 0.6, 0.38));
    CHECK(!off.Tick(1.4, 0.38));   // без магнита — промах (прежнее поведение)
    FenceCase on(0.25);
    CHECK(!on.Hold(3, 0.6, 0.38));
    CHECK(on.Tick(1.4, 0.38));
    CHECK(on.magnetAtGrab);
    CHECK(on.t.gripKindOf(1) == Traversal::GripEdge);
}

// кисть остановилась над забором, перегнувшись за него (кромка позади кисти, 22 см) — магнит берёт ближнюю кромку
TEST(grip_magnet_takes_edge_behind_resting_hand) {
    FenceCase off(0.0);
    CHECK(!off.Hold(10, 1.1, 0.40));
    FenceCase on(0.25);
    CHECK(on.Hold(10, 1.1, 0.40));
    CHECK(on.magnetAtGrab);
    CHECK(on.t.gripKindOf(1) == Traversal::GripEdge);
    CHECK(on.t.gripNormalOf(1).x < -0.9);   // грань смотрит на игрока
}

// дальше R (29 см) — хвата нет
TEST(grip_magnet_respects_radius) {
    FenceCase on(0.25);
    CHECK(!on.Hold(10, 1.15, 0.45));
}

// кисть ещё приближается к кромке — магнит ждёт, хват берёт обычный поиск ближе (без рывка тела, откат 26.11)
TEST(grip_magnet_waits_while_hand_approaches) {
    FenceCase on(0.25);
    bool got = false;
    for (int k = 0; k <= 30 && !got; ++k) got = on.Tick(0.62 + 0.01 * k, 0.30);
    CHECK(got);
    CHECK(!on.magnetAtGrab);
}

// пол под кистью — не кромка: магнит берёт только кромки (стена + верх), не плоскость
TEST(grip_magnet_ignores_floor) {
    FenceCase on(0.25, true);
    CHECK(!on.Hold(10, 0.4, 0.15));
}
