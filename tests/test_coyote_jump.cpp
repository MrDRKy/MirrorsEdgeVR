#include "harness.hpp"
#include "../core/drive_core.hpp"
using namespace mevr;

namespace {
// Платформа top y=3.5 (x -3..3, z -2..2), курс по умолчанию -z: медленный ход (0.5 стика ≈ 1.9 м/с < bounceXYMin 4 —
// спрингборд по пролёту не срабатывает) уводит с края на z=-2, дальше падение ~0.74 с на неявный пол y=0
struct Sim {
    trav::World w; trav::BoxWorld bw{&w}; DriveCore core{&bw}; DriveObs obs; DriveOut out;
    Sim() {
        w.boxes.push_back({{-3, -0.5, -2}, {3, 3.5, 2}});
        obs.valid = true; obs.x = 0; obs.feet = 3.5; obs.z = 0;
    }
    DriveIn Walk() {
        DriveIn in; in.head.p = {0, 1.7f, 0}; in.head.q = {0, 0, 0, 1};
        in.hand[0].p = {-0.25f, 1.2f, -0.3f}; in.hand[1].p = {0.25f, 1.2f, -0.3f};
        in.hand[0].q = in.hand[1].q = {0, 0, 0, 1};
        in.stickL[1] = 0.5f;
        return in;
    }
    DriveIn Idle() { DriveIn in = Walk(); in.stickL[1] = 0; return in; }
    void Run(const DriveIn& in, int n) { for (int i = 0; i < n; ++i) { out = core.step(in, obs); obs.valid = true; obs.x = out.feet.x; obs.feet = out.feet.y; obs.z = out.feet.z; obs.vx = out.vel.x; obs.vy = out.vel.y; obs.vz = out.vel.z; } }
    int WalkOff() {   // идём до схода с края; возврат: тик схода (сим стоит на этом тике), -1 если не сошёл
        DriveIn in = Walk();
        for (int n = 0; n < 400; ++n) { Run(in, 1); if (!out.grounded) return n; }
        return -1;
    }
};
}

namespace { void Coyote(Sim& s, double t) { trav::Params p = s.core.trv().params(); p.coyoteTime = t; s.core.trv().setParams(p); } }

// Откат 26.11 (HMD-жалоба): по умолчанию окно 0.2 с, как до 23.11 — через 0.35 с после схода прыжка нет.
TEST(coyote_default_is_pre_23_11_window) {
    Sim s; int off = s.WalkOff();
    CHECK(off >= 0);
    s.Run(s.Walk(), 25);
    DriveIn in = s.Walk(); in.jump = true;
    s.Run(in, 1);
    CHECK(!s.core.events.jumped);
}

TEST(coyote_jump_fires_within_window_after_edge) {   // включено флагом coyoteTime=0.45: 0.35 с после схода — внутри окна (Burst-референс)
    Sim s; Coyote(s, 0.45); int off = s.WalkOff();
    CHECK(off >= 0);
    s.Run(s.Walk(), 25);
    CHECK(!s.out.grounded);
    DriveIn in = s.Walk();
    in.jump = true;
    s.Run(in, 1);
    CHECK(s.core.events.jumped);
    CHECK(!s.core.events.bounced);   // это койот-прыжок, не спрингборд
    CHECK(s.out.vel.y > 3.5);
}

TEST(coyote_no_jump_after_window) {   // coyoteTime=0.45: 0.49 с после схода — окно истекло, падение продолжается
    Sim s; Coyote(s, 0.45); int off = s.WalkOff();
    CHECK(off >= 0);
    s.Run(s.Walk(), 35);
    CHECK(!s.out.grounded);
    DriveIn in = s.Walk();
    in.jump = true;
    s.Run(in, 1);
    CHECK(!s.core.events.jumped);
    CHECK(!s.out.grounded);
}

TEST(coyote_not_after_jump_from_ground) {   // после прыжка с земли койот-ветка не даёт ОБЫЧНОГО второго прыжка:
    Sim s; s.Run(s.Idle(), 15);             // повторное нажатие у опоры идёт через штатный «отпрыг» (bounce), не через canJump
    CHECK(s.out.grounded);
    DriveIn in = s.Idle();
    in.jump = true;
    s.Run(in, 1);
    CHECK(s.core.events.jumped);
    in.jump = false;
    s.Run(in, 10);   // ~0.14 с в воздухе на месте, опора под ногами в bounceReach
    in.jump = true;
    s.Run(in, 1);
    if (s.core.events.jumped) CHECK(s.core.events.bounced);   // второй прыжок возможен только как отпрыг
}

TEST(me_profile_coyote_window_is_200ms) {   // откат 26.11: профиль ME и база — 0.2 с, как до 23.11 (sync-тест меню↔Params); 0.45 — только через params_live
    CHECK_NEAR(DriveCore::MeParams().coyoteTime, 0.2, 1e-9);
    trav::Params q; CHECK_NEAR(q.coyoteTime, 0.2, 1e-9);
}

namespace {   // сила прыжка от взмаха: абсолютная скорость lerp(forceMin, forceMax, swing); тик 1/72 сносит vy на ~0.14
const double kG1 = 0.25;
void ForceCase(double swing, double target) {
    trav::World w; trav::Params p; p.jumpForceMin = 3.0; p.jumpForceMax = 5.0; trav::Traversal t{p, &w}; t.teleport(0, 0, 0);
    trav::Input i; i.dt = 1. / 72;
    for (int n = 0; n < 20; ++n) t.step(i);
    CHECK(t.body.grounded);
    i.jump = true; i.jumpSwing = swing;
    t.step(i);
    CHECK(t.events.jumped);
    CHECK(t.body.vy >= target - kG1 && t.body.vy <= target + 0.01);
}
}

TEST(jump_force_by_swing_lerp) {
    ForceCase(0.0, 3.0);    // слабый взмах → нижняя сила
    ForceCase(1.0, 5.0);    // полный взмах → верхняя
    ForceCase(-1.0, 4.5);   // взмах неизвестен → базовая сила
}

TEST(jump_force_disabled_by_default) {   // дефолт min=max=-1: сила не зависит от взмаха, прежняя
    trav::World w; trav::Params p; trav::Traversal t{p, &w}; t.teleport(0, 0, 0);
    trav::Input i; i.dt = 1. / 72;
    for (int n = 0; n < 20; ++n) t.step(i);
    i.jump = true; i.jumpSwing = 0.0;
    t.step(i);
    CHECK(t.events.jumped);
    CHECK(t.body.vy >= p.jumpSpeed - kG1 && t.body.vy <= p.jumpSpeed + 0.01);
    CHECK_NEAR(p.jumpForceMin, -1.0, 1e-9);
    CHECK_NEAR(p.jumpForceMax, -1.0, 1e-9);
}
