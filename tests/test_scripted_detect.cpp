#include "../core/scripted_detect.hpp"
#include "harness.hpp"
using namespace mevr;
TEST(scripted_gameplay_fov_stays_gameplay) {
    ScriptedDetector d; for (int i = 0; i < 100; ++i) d.Update(1.0f); CHECK(!d.scripted);
}
TEST(scripted_cinematic_fov_switches_after_debounce) {
    ScriptedDetector d; bool ch = false;
    for (int i = 0; i < 4; ++i) { ch = d.Update(1.43f); CHECK(!ch); CHECK(!d.scripted); }
    CHECK(d.Update(1.43f)); CHECK(d.scripted);
}
TEST(scripted_single_outlier_ignored) {
    ScriptedDetector d; for (int i = 0; i < 10; ++i) d.Update(1.0f);
    d.Update(1.43f); d.Update(1.0f); for (int i = 0; i < 10; ++i) d.Update(1.0f); CHECK(!d.scripted);
}
TEST(scripted_returns_to_gameplay) {
    ScriptedDetector d; for (int i = 0; i < 6; ++i) d.Update(1.43f); CHECK(d.scripted);
    for (int i = 0; i < 6; ++i) d.Update(1.0f); CHECK(!d.scripted);
}
TEST(scripted_nonfinite_does_not_switch) {
    ScriptedDetector d; for (int i = 0; i < 10; ++i) d.Update(NAN); CHECK(!d.scripted);
}
// 15.11: подбор сумки на Stormdrain_p — игра на ~1 с сменила FOV, но ввод не отключала и камера осталась на пешке.
// Такое мигание FOV не катсцена: бег руками, руки и поворот тела не гасим.
static GameControl IntactCtl() { GameControl g; g.known = true; g.ignoreMove = 0; g.viewTargetPawn = true; g.cinematic = 0; return g; }
TEST(scripted_fov_blip_with_game_control_is_not_cutscene) {
    CHECK(!EffectiveFovScripted(true, IntactCtl(), 16));
}
TEST(scripted_fov_with_ignore_move_stays_cutscene) {
    GameControl g = IntactCtl(); g.ignoreMove = 2; CHECK(EffectiveFovScripted(true, g, 16));
}
TEST(scripted_fov_with_foreign_view_target_stays_cutscene) {
    GameControl g = IntactCtl(); g.viewTargetPawn = false; CHECK(EffectiveFovScripted(true, g, 16));
}
TEST(scripted_fov_with_cinematic_mode_stays_cutscene) {
    GameControl g = IntactCtl(); g.cinematic = 1; CHECK(EffectiveFovScripted(true, g, 16));
}
TEST(scripted_fov_with_native_move_stays_cutscene) {
    GameControl g = IntactCtl(); g.nativeMove = true; CHECK(EffectiveFovScripted(true, g, 16));
}
TEST(scripted_fov_unknown_or_stale_control_stays_cutscene) {
    GameControl g; CHECK(EffectiveFovScripted(true, g, 16));          // ещё не прочитано
    CHECK(EffectiveFovScripted(true, IntactCtl(), 1000));              // устаревший замер (игровой поток стоит)
    GameControl m = IntactCtl(); m.menu = true; CHECK(EffectiveFovScripted(true, m, 16));
}
TEST(scripted_no_fov_change_is_never_cutscene) {
    GameControl g = IntactCtl(); g.ignoreMove = 2; CHECK(!EffectiveFovScripted(false, g, 16));
}
