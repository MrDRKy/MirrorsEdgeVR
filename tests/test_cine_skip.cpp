#include "harness.hpp"
#include "../core/cine_skip.hpp"
using namespace mevr;
// 07.12: пропуск катсцены удержанием любого курка — один импульс Back на удержание, только в катсцене.
namespace {
int Run(CineSkipHold& s, bool cine, float l, float r, float seconds, float dt = 1.f / 90.f) {
    int pulseFrames = 0; for (float t = 0; t < seconds; t += dt) if (s.Step(cine, l, r, dt)) ++pulseFrames; return pulseFrames;
}
}
TEST(cine_skip_hold_right_trigger_fires_once) {
    CineSkipHold s; Run(s, true, 0, 0, 0.1f);
    CHECK(Run(s, true, 0, 1, 0.7f) == 0); CHECK(s.fired() == 0);   // до порога 0.8 с — ничего
    CHECK(Run(s, true, 0, 1, 0.2f) > 0); CHECK(s.fired() == 1);
    Run(s, true, 0, 1, 3.f); CHECK(s.fired() == 1);                  // держим дальше — повторов нет
}
TEST(cine_skip_left_trigger_also_works) {
    CineSkipHold s; Run(s, true, 0, 0, 0.1f); Run(s, true, 0.9f, 0, 1.f); CHECK(s.fired() == 1);
}
TEST(cine_skip_pulse_is_bounded_then_released) {
    CineSkipHold s; Run(s, true, 0, 0, 0.1f); Run(s, true, 1, 0, 0.85f);
    const int frames = Run(s, true, 1, 0, 1.f); CHECK(frames < 20);   // ~0.15 с при 90 Гц, потом кнопка отпущена (OnRelease)
    CHECK(!s.Step(true, 1, 0, 1.f / 90.f));
}
TEST(cine_skip_release_rearms) {
    CineSkipHold s; Run(s, true, 0, 0, 0.1f); Run(s, true, 1, 0, 1.f); Run(s, true, 0, 0, 0.2f); Run(s, true, 0, 1, 1.f);
    CHECK(s.fired() == 2);
}
TEST(cine_skip_short_taps_do_not_accumulate) {
    CineSkipHold s; Run(s, true, 0, 0, 0.1f);
    for (int i = 0; i < 6; ++i) { Run(s, true, 1, 0, 0.5f); Run(s, true, 0, 0, 0.1f); }
    CHECK(s.fired() == 0);
}
TEST(cine_skip_never_outside_cutscene) {
    CineSkipHold s; CHECK(Run(s, false, 1, 1, 3.f) == 0); CHECK(s.fired() == 0);
}
TEST(cine_skip_trigger_held_into_cutscene_needs_release) {
    CineSkipHold s; Run(s, false, 0, 1, 0.5f);       // удар/подкат курком в геймплее
    Run(s, true, 0, 1, 2.f); CHECK(s.fired() == 0);  // начало катсцены с зажатым курком — не пропускаем
    Run(s, true, 0, 0, 0.1f); Run(s, true, 0, 1, 1.f); CHECK(s.fired() == 1);
}
TEST(cine_skip_cutscene_end_resets_progress) {
    CineSkipHold s; Run(s, true, 0, 0, 0.1f); Run(s, true, 1, 0, 0.6f); CHECK(s.progress() > 0.5f);
    Run(s, false, 0, 0, 0.1f); CHECK(s.progress() == 0.f);
    Run(s, true, 0, 0, 0.1f); Run(s, true, 1, 0, 0.6f); CHECK(s.fired() == 0);   // старое удержание не досчитывается
}
TEST(cine_skip_hysteresis_keeps_hold) {
    CineSkipHold s; Run(s, true, 0, 0, 0.1f); Run(s, true, 0.7f, 0, 0.4f); Run(s, true, 0.4f, 0, 0.5f);   // 0.4 > release 0.3 — всё ещё нажат
    CHECK(s.fired() == 1);
}
TEST(cine_skip_disabled_and_bad_input) {
    CineSkipHold s; s.SetHold(0.f); Run(s, true, 0, 0, 0.1f); Run(s, true, 1, 1, 3.f); CHECK(s.fired() == 0);
    CineSkipHold n; n.SetHold(NAN); Run(n, true, 1, 1, 3.f); CHECK(n.fired() == 0);
    CineSkipHold b; Run(b, true, 0, 0, 0.1f); Run(b, true, NAN, INFINITY, 2.f); CHECK(b.fired() == 0);   // мусор курка = не нажат
    CineSkipHold d; Run(d, true, 0, 0, 0.1f); for (int i = 0; i < 200; ++i) d.Step(true, 1, 0, NAN); CHECK(d.fired() == 0);
}
