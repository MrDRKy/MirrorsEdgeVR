#include "harness.hpp"
#include "../core/valve_turn.hpp"
#include <cmath>

namespace {
constexpr double kPi = 3.14159265358979323846;
// Реальный вентиль Stormdrain_p: центр меша, ось вдоль Y, радиус ~40 uu
mevr::ValveGeom Geom() { return {{576, -43184, -1680}, {0, 1, 0}, 40}; }
// Точка на ободе под углом a (рад) в плоскости XZ колеса, со смещением dr от обода
mevr::ValveVec Rim(double a, double dr = 0) { return {576 + (40 + dr) * std::cos(a), -43184, -1680 + (40 + dr) * std::sin(a)}; }
struct Rig {
    mevr::ValveTurn v;
    mevr::ValveHandIn h[2] = {};
    explicit Rig(mevr::ValveTurnParams p = {}) { v.Reset(Geom(), p); }
    mevr::ValveTurnOut Step() { return v.Update(h); }
    // рука hand держит грип и проходит дугу от a0 до a1 мелкими шагами
    mevr::ValveTurnOut Arc(int hand, double a0, double a1, int steps = 60) {
        mevr::ValveTurnOut o{};
        for (int i = 0; i <= steps; ++i) { h[hand] = {true, true, Rim(a0 + (a1 - a0) * i / steps)}; o = Step(); }
        return o;
    }
    void Grab(int hand, double a) { h[hand] = {true, false, Rim(a)}; Step(); h[hand].grip = true; Step(); }
    void Release(int hand) { h[hand].grip = false; Step(); }
};
bool Near(double a, double b, double eps = 0.02) { return std::fabs(a - b) < eps; }
}  // namespace

TEST(grab_requires_grip_edge_near_rim) {
    Rig r;
    r.h[0] = {true, true, Rim(0)};          // грип зажат заранее — не хват
    CHECK(!r.Step().held[0]);
    r.h[0].grip = false; r.Step();
    r.h[0].grip = true;
    CHECK(r.Step().held[0]);                // фронт грипа у обода — хват
    Rig far;
    far.h[0] = {true, false, Rim(0, 30)}; far.Step();
    far.h[0].grip = true;
    CHECK(!far.Step().held[0]);             // далеко от обода — нет
    Rig axial;
    axial.h[0] = {true, false, {576 + 40, -43184 + 30, -1680}}; axial.Step();
    axial.h[0].grip = true;
    CHECK(!axial.Step().held[0]);           // далеко вдоль оси — нет
}

TEST(full_circle_counts_one_rev) {
    Rig r; r.Grab(0, 0);
    const auto o = r.Arc(0, 0, 2 * kPi, 120);
    CHECK(Near(std::fabs(o.angle), 2 * kPi));
    CHECK(o.rev == 1);
    CHECK(!o.done);
}

TEST(regrip_keeps_progress) {
    Rig r; r.Grab(0, 0);
    r.Arc(0, 0, 2.0);
    r.Release(0);
    r.h[0] = {true, false, Rim(0)}; r.Step();    // рука вернулась назад без грипа — колесо стоит
    r.h[0].grip = true; r.Step();
    const auto o = r.Arc(0, 0, 2.0);
    CHECK(Near(o.angle, 4.0));
}

TEST(ratchet_after_lock) {
    Rig r; r.Grab(0, 0);
    r.Arc(0, 0, 0.7);                       // 40° — направление закреплено
    const auto o = r.Arc(0, 0.7, 0.0);      // назад — колесо не идёт
    CHECK(Near(o.angle, 0.7));
    CHECK(r.v.dir() == 1);
    const auto o2 = r.Arc(0, 0.0, 0.5);     // снова вперёд с нового места — прибавляет
    CHECK(Near(o2.angle, 1.2));
}

TEST(either_direction_can_be_chosen) {
    Rig r; r.Grab(0, 0);
    r.Arc(0, 0, -0.3);                      // до 30° можно передумать
    r.Arc(0, -0.3, 0.0);
    const auto o = r.Arc(0, 0.0, -1.0);
    CHECK(r.v.dir() == -1);
    CHECK(Near(o.angle, -1.0));
}

TEST(two_hands_do_not_double) {
    Rig r; r.Grab(0, 0); r.Grab(1, kPi);
    mevr::ValveTurnOut o{};
    for (int i = 0; i <= 60; ++i) {
        const double a = 1.0 * i / 60;
        r.h[0] = {true, true, Rim(a)}; r.h[1] = {true, true, Rim(kPi + a)};
        o = r.Step();
    }
    CHECK(o.held[0] && o.held[1]);
    CHECK(Near(o.angle, 1.0));
}

TEST(slip_releases_hold) {
    Rig r; r.Grab(0, 0);
    r.Arc(0, 0, 1.0);
    r.h[0] = {true, true, Rim(1.0, 60)};
    auto o = r.Step();
    CHECK(!o.held[0]);
    o = r.Arc(0, 1.0, 2.0);                 // вернулся к ободу с зажатым грипом — без нового фронта не берёт
    CHECK(!o.held[0]);
    CHECK(Near(o.angle, 1.0));
    Rig c; c.Grab(0, 0);                    // кисть через центр: угол не скачет
    c.h[0] = {true, true, {576 + 5, -43184, -1680}};
    const auto oc = c.Step();
    CHECK(Near(oc.angle, 0.0));
    c.h[0] = {true, false, {}};
    CHECK(!c.Step().held[0]);
    Rig lost; lost.Grab(0, 0);              // потеря трекинга снимает хват
    lost.h[0].tracked = false;
    CHECK(!lost.Step().held[0]);
}

TEST(done_fires_once_and_clamps) {
    Rig r; r.Grab(0, 0);
    int edges = 0, revEdges = 0;
    mevr::ValveTurnOut o{};
    for (int i = 0; i <= 480; ++i) {        // 4 оборота руки при 3 нужных
        r.h[0] = {true, true, Rim(4 * 2 * kPi * i / 480)};
        o = r.Step();
        edges += o.doneEdge ? 1 : 0;
        revEdges += o.revEdge ? 1 : 0;
    }
    CHECK(o.done);
    CHECK(edges == 1);
    CHECK(revEdges == 3);
    CHECK(o.rev == 3);
    CHECK(Near(o.angle, 3 * 2 * kPi));
}

// Стартово-открытый вентиль (bValveStartOpen: CurrentRev == NumberOfRevs) закрывается тем же жестом.
TEST(plan_opens_closed_and_closes_open) {
    const auto closed = mevr::PlanValveTurn(0, 3);
    CHECK(closed.dir == 1 && closed.revs == 3);
    const auto part = mevr::PlanValveTurn(1, 3);
    CHECK(part.dir == 1 && part.revs == 2);
    const auto open = mevr::PlanValveTurn(3, 3);
    CHECK(open.dir == -1 && open.revs == 3);      // уже открыт: три оборота до 0
}

TEST(forced_dir_close_ignores_opening) {
    mevr::ValveTurnParams p; p.revs = 3; p.forcedDir = -1;
    Rig r(p); r.Grab(0, 0);
    const auto o1 = r.Arc(0, 0, 1.0);             // рука в сторону открытия
    CHECK(r.v.dir() == -1);
    CHECK(Near(o1.angle, 0.0, 1e-9));
    r.Release(0); r.Grab(0, 0);
    const auto o2 = r.Arc(0, 0, -2 * kPi, 120);   // в сторону закрытия
    CHECK(Near(o2.angle, -2 * kPi));
    CHECK(o2.rev == 1);
    CHECK(!o2.done);
}

TEST(forced_dir_close_done_clamps_at_zero) {
    mevr::ValveTurnParams p; p.revs = 3; p.forcedDir = -1;
    Rig r(p); r.Grab(0, 0);
    int edges = 0, revEdges = 0;
    mevr::ValveTurnOut o{};
    for (int i = 0; i <= 480; ++i) {              // 4 оборота руки в сторону закрытия при 3 нужных
        r.h[0] = {true, true, Rim(-4 * 2 * kPi * i / 480)};
        o = r.Step();
        edges += o.doneEdge ? 1 : 0;
        revEdges += o.revEdge ? 1 : 0;
    }
    CHECK(o.done);
    CHECK(edges == 1);
    CHECK(revEdges == 3);
    CHECK(o.rev == 3);
    CHECK(Near(o.angle, -3 * 2 * kPi));
}
