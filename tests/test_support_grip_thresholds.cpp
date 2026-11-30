#include "harness.hpp"
#include "../core/weapon_grip.hpp"
using namespace mevr;
// Гистерезис опорного грипа: вход >=0.60, удержание до падения ниже 0.35 (docs/research/ME_WEAPON_THRESHOLDS_2026_10_29.md).
namespace {
SupportOut Run(SupportGrip& g, double grip, int ticks = 30) {
    SupportIn in; in.dt = 1.0 / 72; in.dist = 0.02; in.distMain = 0.2; in.grip = grip; in.tracked = true;
    SupportOut o; for (int i = 0; i < ticks; ++i) o = g.Step(in); return o;
}
}
TEST(support_grip_below_enter_threshold_does_not_join) {
    SupportGrip g; g.p.mode = GripMode::Hold; g.p.allowNear = false;
    const SupportOut o = Run(g, 0.55);
    CHECK(o.state == SupportState::Idle);
}
TEST(support_grip_enter_at_060_and_hold_down_to_035) {
    SupportGrip g; g.p.mode = GripMode::Hold; g.p.allowNear = false;
    SupportOut o = Run(g, 0.62);
    CHECK(o.state == SupportState::Joining || o.state == SupportState::Held);
    o = Run(g, 0.40);   // между 0.35 и 0.60: удерживается
    CHECK(o.state == SupportState::Joining || o.state == SupportState::Held);
    o = Run(g, 0.30, 40);   // ниже 0.35: отпущено
    CHECK(o.state == SupportState::Idle || o.state == SupportState::Leaving);
}

// Режимы Toggle / Hybrid: у ложа (dist 0.02 < enterR), без «рядом».
TEST(support_grip_hybrid_tap_latches_and_second_press_releases) {
    SupportGrip g; g.p.mode = GripMode::Hybrid; g.p.allowNear = false;
    Run(g, 0.9, 5);                                   // ~0.07 с < tapTime
    SupportOut o = Run(g, 0.0, 30);                   // отпустили: защёлка
    CHECK(o.state == SupportState::Held && o.latched);
    Run(g, 0.9, 3);                                   // второе нажатие
    o = Run(g, 0.9, 40);
    CHECK(o.state == SupportState::Idle || o.state == SupportState::Leaving);
}
TEST(support_grip_hybrid_long_hold_releases_with_button) {
    SupportGrip g; g.p.mode = GripMode::Hybrid; g.p.allowNear = false;
    Run(g, 0.9, 40);                                  // ~0.55 с > tapTime
    const SupportOut o = Run(g, 0.0, 40);
    CHECK(o.state == SupportState::Idle || o.state == SupportState::Leaving);
}
TEST(support_grip_toggle_ignores_release_second_press_leaves) {
    SupportGrip g; g.p.mode = GripMode::Toggle; g.p.allowNear = false;
    Run(g, 0.9, 10);
    SupportOut o = Run(g, 0.0, 40);
    CHECK(o.state == SupportState::Held);
    Run(g, 0.9, 3);
    o = Run(g, 0.9, 40);
    CHECK(o.state == SupportState::Idle || o.state == SupportState::Leaving);
}
