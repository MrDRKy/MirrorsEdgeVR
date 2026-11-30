#include "harness.hpp"
#include "../core/scripted_anchor.hpp"
using namespace mevr;
// C5 (ночь 02-03.11): якорь мировой ориентации на входе в катсцену. Поведение: вход - защёлка кадра-кандидата, пока катсцена - тот же кадр,
// выход/прерывание/смена уровня - сброс, повторный вход - новая защёлка. Невалидный кандидат не защёлкивается.
namespace {
AnchorFrame Yaw(float deg) { const float r = deg * 0.0174532925f, c = std::cos(r), s = std::sin(r); AnchorFrame f; f.fwd = {c, s, 0}; f.right = {-s, c, 0}; f.up = {0, 0, 1}; return f; }
}
TEST(anchor_latches_on_entry_and_holds) {
    ScriptedAnchor a; CHECK(!a.active());
    a.update(false, false, Yaw(10)); CHECK(!a.active());
    a.update(true, false, Yaw(20)); CHECK(a.active());
    a.update(true, false, Yaw(90)); a.update(true, false, Yaw(170));
    CHECK(std::fabs(a.frame().fwd.y - std::sin(20 * 0.0174532925f)) < 1e-5f);
}
TEST(anchor_clears_on_exit_and_relatches_on_reentry) {
    ScriptedAnchor a; a.update(true, false, Yaw(20)); a.update(false, false, Yaw(30)); CHECK(!a.active());
    a.update(true, false, Yaw(40)); CHECK(a.active()); CHECK(std::fabs(a.frame().fwd.y - std::sin(40 * 0.0174532925f)) < 1e-5f);
    CHECK(a.epoch() == 2);
}
TEST(anchor_level_change_inside_cutscene_relatches_with_new_epoch) {
    ScriptedAnchor a; a.update(true, false, Yaw(20)); const int e = a.epoch();
    a.update(true, true, Yaw(75)); CHECK(a.active()); CHECK(a.epoch() == e + 1); CHECK(std::fabs(a.frame().fwd.y - std::sin(75 * 0.0174532925f)) < 1e-5f);
}
TEST(anchor_level_change_outside_cutscene_is_noop) {
    ScriptedAnchor a; a.update(false, true, Yaw(75)); CHECK(!a.active()); CHECK(a.epoch() == 0);
}
TEST(anchor_rejects_invalid_candidate) {
    ScriptedAnchor a; AnchorFrame bad = Yaw(0); bad.fwd.x = NAN;
    a.update(true, false, bad); CHECK(!a.active());
    AnchorFrame zero{}; a.update(true, false, zero); CHECK(!a.active());
    a.update(true, false, Yaw(15)); CHECK(a.active());
}
TEST(anchor_reset_clears) {
    ScriptedAnchor a; a.update(true, false, Yaw(20)); a.reset(); CHECK(!a.active());
}
