#include "harness.hpp"
#include "../core/run_guard.hpp"
#include <cmath>
namespace {
mevr::RunGuardIn Stalled() {   // стоим на 1.6 м/с при цели 7, курс +z, скорость по курсу
    mevr::RunGuardIn in; in.dt = 0.0138; in.grounded = true; in.freeMode = true; in.stick = 1.0; in.target = 7.0;
    in.vx = 0.0; in.vz = 1.6; in.fx = 0.0; in.fz = 1.0; in.eyeH = 1.7; in.roomToStand = true;
    in.locoSpeed = 1.6; in.bodyPreSpeed = 1.6; in.prevOutSpeed = 1.6; in.locoGrounded = true;
    return in;
}
mevr::RunGuardOut Run(mevr::RunGuard& g, const mevr::RunGuardIn& in, double sec) {
    mevr::RunGuardOut o; for (double t = 0; t < sec; t += in.dt) o = g.Step(in); return o;
}
bool FiresWithin(mevr::RunGuardIn in, double sec) {
    mevr::RunGuard g; for (double t = 0; t < sec; t += in.dt) { const auto o = g.Step(in); if (o.fired || o.boost || o.release) return true; } return false;
}
}
TEST(run_guard_waits_04s_then_fires_and_boosts_along_course) {
    mevr::RunGuard g; auto in = Stalled();
    auto o = Run(g, in, 0.35); CHECK(!o.boost); CHECK(!o.fired);
    bool fired = false; for (int i = 0; i < 10; ++i) { o = g.Step(in); fired = fired || o.fired; }
    CHECK(fired); CHECK(o.boost);
    CHECK(std::hypot(o.vx, o.vz) > 1.6); CHECK(o.vz > 0.0); CHECK(std::fabs(o.vx) < 1e-6);
}
TEST(run_guard_boost_is_limited_by_accel_and_target) {
    mevr::RunGuard g; auto in = Stalled(); auto o = Run(g, in, 0.5);
    CHECK(o.boost); CHECK(std::hypot(o.vx, o.vz) <= 1.6 + 12.0 * in.dt + 1e-6);
    in.target = 2.6; in.vz = 1.2; mevr::RunGuard g2; o = Run(g2, in, 0.5); CHECK(std::hypot(o.vx, o.vz) <= 2.6 + 1e-6);
}
TEST(run_guard_turns_velocity_to_course) {
    mevr::RunGuard g; auto in = Stalled(); in.vx = 1.0; in.vz = 1.2; in.fx = 0.0; in.fz = 1.0;   // 40° от курса
    const auto o = Run(g, in, 0.5); CHECK(o.boost); CHECK(std::fabs(o.vx) < 1e-6); CHECK(o.vz > 1.5);
}
TEST(run_guard_quiet_when_speed_is_fine_or_input_weak) {
    auto a = Stalled(); a.vz = 3.6; CHECK(!FiresWithin(a, 1.0));
    auto b = Stalled(); b.stick = 0.8; CHECK(!FiresWithin(b, 1.0));
    auto c = Stalled(); c.target = 2.0; CHECK(!FiresWithin(c, 1.0));
}
TEST(run_guard_quiet_in_special_states) {
    auto a = Stalled(); a.grounded = false; CHECK(!FiresWithin(a, 1.0));
    auto b = Stalled(); b.freeMode = false; CHECK(!FiresWithin(b, 1.0));
    auto c = Stalled(); c.climbing = true; CHECK(!FiresWithin(c, 1.0));
    auto d = Stalled(); d.sliding = true; CHECK(!FiresWithin(d, 1.0));
    auto e = Stalled(); e.owns = true; CHECK(!FiresWithin(e, 1.0));
    auto f = Stalled(); f.special = true; CHECK(!FiresWithin(f, 1.0));
    auto h = Stalled(); h.landKeep = 0.2; CHECK(!FiresWithin(h, 1.0));
    auto k = Stalled(); k.timeScale = 0.5; CHECK(!FiresWithin(k, 1.0));
}
TEST(run_guard_quiet_on_reversal) {
    auto a = Stalled(); a.vz = -1.6; CHECK(!FiresWithin(a, 1.0));
}
TEST(run_guard_quiet_on_fresh_wall_ahead_but_not_side_or_old_wall) {
    auto a = Stalled(); a.wallBlocked = true; a.blockNx = 0; a.blockNz = -1; CHECK(!FiresWithin(a, 1.0));
    auto b = Stalled(); b.sinceBlock = 0.1; b.blockNx = 0; b.blockNz = -1; CHECK(!FiresWithin(b, 1.0));
    auto c = Stalled(); c.sinceBlock = 0.1; c.blockNx = -1; c.blockNz = 0; CHECK(FiresWithin(c, 1.0));   // боковая стена — не причина стоять
    auto d = Stalled(); d.sinceBlock = 5.0; d.blockNx = 0; d.blockNz = -1; CHECK(FiresWithin(d, 1.0));    // старый упор
}
TEST(run_guard_respects_intentional_crouch) {
    auto a = Stalled(); a.tucked = true; a.crouchHeld = true; CHECK(!FiresWithin(a, 1.0));
    auto b = Stalled(); b.tucked = true; b.eyeH = 1.2; CHECK(!FiresWithin(b, 1.0));
    auto c = Stalled(); c.tucked = true; c.roomToStand = false; CHECK(!FiresWithin(c, 1.0));
}
TEST(run_guard_releases_stale_crouch_and_runs) {
    mevr::RunGuard g; auto in = Stalled(); in.tucked = true; auto o = Run(g, in, 0.5);
    CHECK(o.release); CHECK(o.boost);
}
TEST(run_guard_stops_at_08_target_and_resets) {
    mevr::RunGuard g; auto in = Stalled(); auto o = Run(g, in, 0.5); CHECK(o.boost);
    in.vz = 5.8; o = g.Step(in); CHECK(!o.boost);
    in.vz = 1.6; o = g.Step(in); CHECK(!o.boost);   // новый застой снова ждёт 0.4 с
}
TEST(run_guard_gives_up_after_2s_and_cools_down) {
    mevr::RunGuard g; auto in = Stalled(); bool gave = false; mevr::RunGuardOut o;
    for (double t = 0; t < 2.6; t += in.dt) { o = g.Step(in); gave = gave || o.gaveUp; }
    CHECK(gave); CHECK(!o.boost);
    o = Run(g, in, 1.0); CHECK(!o.boost);
    o = Run(g, in, 1.6); CHECK(o.boost);   // после 2 с паузы и новых 0.4 с застоя — снова помогает
}
TEST(run_guard_counts_where_speed_was_lost) {
    mevr::RunGuard g; auto in = Stalled();
    in.locoSpeed = 1.67; in.bodyPreSpeed = 1.6; in.prevOutSpeed = 1.6;   // Traversal срезал 1.67 -> 1.6
    auto o = Run(g, in, 0.2);
    in.locoSpeed = 1.6; in.prevOutSpeed = 1.67; in.bodyPreSpeed = 1.6; in.locoGrounded = false;   // срез между тиками, локомоции сказали «не на земле»
    bool fired = false; for (int i = 0; i < 30 && !fired; ++i) { o = g.Step(in); fired = o.fired; }
    CHECK(fired); CHECK(o.diag.ticks > 20); CHECK(o.diag.trvCut > 5); CHECK(o.diag.outsideCut > 5); CHECK(o.diag.locoAir > 5);
    CHECK(o.diag.stallSec >= 0.4);
}
// 02.12 (прогон 01.12 22:24): 6 ложных срабатываний на обычном старте с места (0.2 -> 2.1 м/с за 0.4 с при accelUp=5),
// и молчание на реальном застое 1.7-1.9 м/с — без следа, почему.
TEST(run_guard_quiet_on_normal_acceleration_from_rest) {
    mevr::RunGuard g; auto in = Stalled(); in.vz = 0.0; bool any = false;
    for (double t = 0; t < 1.5 && in.vz < 7.0; t += in.dt) { const auto o = g.Step(in); any = any || o.fired || o.boost; in.vz += 5.0 * in.dt; }
    CHECK(!any);
}
TEST(run_guard_fires_on_slow_creep_plateau) {
    mevr::RunGuard g; auto in = Stalled(); bool fired = false;
    for (double t = 0; t < 1.0 && !fired; t += in.dt) { fired = g.Step(in).fired; in.vz += 0.3 * in.dt; }   // ползёт 0.3 м/с² — застой
    CHECK(fired);
}
TEST(run_guard_uses_target_without_speed_scale) {
    auto a = Stalled(); a.target = 2.1; a.speedScale = 0.3; CHECK(FiresWithin(a, 1.0));   // цель урезана множителем, а приседа не держат
    auto b = Stalled(); b.target = 2.1; b.speedScale = 0.3; b.tucked = true; b.crouchHeld = true; CHECK(!FiresWithin(b, 1.0));   // намеренный присед — законно
}
TEST(run_guard_reports_why_it_stays_quiet_once_per_episode) {
    mevr::RunGuard g; auto in = Stalled(); in.runS = 1.0; in.wallBlocked = true; in.blockNx = 0; in.blockNz = -1;
    int quiet = 0; int why = 0; mevr::RunGuardOut o;
    for (double t = 0; t < 3.0; t += in.dt) { o = g.Step(in); if (o.quiet) { ++quiet; why = o.quietWhy; } }
    CHECK(quiet == 1); CHECK((why & mevr::RunGuard::kWhyWall) != 0); CHECK(!o.boost);
    auto w = Stalled(); w.runS = 0.2; w.wallBlocked = true; w.blockNx = 0; w.blockNz = -1; mevr::RunGuard g2; int q2 = 0;   // руками не машут — это не жалоба
    for (double t = 0; t < 3.0; t += w.dt) q2 += g2.Step(w).quiet ? 1 : 0;
    CHECK(q2 == 0);
}
TEST(run_guard_quiet_report_names_low_target) {
    mevr::RunGuard g; auto in = Stalled(); in.runS = 1.0; in.target = 2.0; int why = 0;
    for (double t = 0; t < 2.0; t += in.dt) { const auto o = g.Step(in); if (o.quiet) why = o.quietWhy; }
    CHECK((why & mevr::RunGuard::kWhyLowTarget) != 0);
}
