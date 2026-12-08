#include "harness.hpp"
#include "../core/cine_detect.hpp"
using namespace mevr;
// Детектор катсцены по логу 03.11 (прогон с сумкой): bCinematicMode не ставится ни разу, поэтому признаки - bIgnoreMoveInput+Physics, ViewTarget не пешка,
// расстояние камеры рендера до пешки. Вход после 2 тиков подряд, выход после 0.5 с без признаков (гистерезис, без дребезга).
namespace {
CineSample S(int ig, int phys, bool vtPawn, float dist, bool vtKnown = true) { CineSample s; s.ignoreMove = ig; s.phys = phys; s.viewTargetPawn = vtPawn; s.viewTargetKnown = vtKnown; s.renderDistUu = dist; return s; }
void Run(CineDetect& d, const CineSample& s, int n, float dt = 0.1f) { for (int i = 0; i < n; ++i) d.update(s, dt); }
}
TEST(cine_normal_gameplay_stays_off) { CineDetect d; Run(d, S(0, 1, true, 65), 50); CHECK(!d.active()); }
TEST(cine_opening_cameraactor_detected) { CineDetect d; Run(d, S(2, 4, false, 1900), 3); CHECK(d.active()); }
TEST(cine_bag_ignoremove_phys0_detected_even_when_camera_near_pawn) { CineDetect d; Run(d, S(2, 0, true, 78), 3); CHECK(d.active()); }
TEST(cine_far_render_camera_during_gameplay_transition_does_not_enter) {
    CineDetect d;
    Run(d, S(0, 1, true, 10725), 5); CHECK(!d.active());
    Run(d, S(0, 1, true, 13240), 5); CHECK(!d.active());
    Run(d, S(0, 2, false, 7923, false), 5); CHECK(!d.active());
}
TEST(cine_far_camera_with_input_locked_detects) {
    CineDetect d; Run(d, S(2, 1, true, 9700), 3); CHECK(d.active());
}
TEST(cine_single_tick_blip_ignored) { CineDetect d; d.update(S(2, 0, true, 78), 0.1f); d.update(S(0, 1, true, 65), 0.1f); Run(d, S(0, 1, true, 65), 10); CHECK(!d.active()); }
TEST(cine_exit_needs_half_second_quiet) { CineDetect d; Run(d, S(2, 0, true, 78), 5); CHECK(d.active()); Run(d, S(0, 1, true, 65), 3); CHECK(d.active()); Run(d, S(0, 1, true, 65), 3); CHECK(!d.active()); }
TEST(cine_short_gap_inside_cutscene_does_not_drop) { CineDetect d; Run(d, S(2, 0, true, 78), 5); Run(d, S(0, 1, true, 65), 2); Run(d, S(2, 0, true, 78), 5); CHECK(d.active()); CHECK(d.entries() == 1); }
// 30.11 (HMD, финальная катсцена): игра вернула управление (ignoreMove=0, phys 1, камера у пешки) — выход за 0.35 с, а не за 0.5 с; промежуток 0.2 с внутри сцены всё ещё не рвёт её.
TEST(cine_explicit_release_exits_faster_than_half_second) { CineDetect d; Run(d, S(2, 0, true, 78), 5); CHECK(d.active()); Run(d, S(0, 1, true, 65), 4); CHECK(!d.active()); }
TEST(cine_player_ignoremove_with_walking_is_not_cutscene) { CineDetect d; Run(d, S(1, 1, true, 51), 20); CHECK(!d.active()); }
TEST(cine_unknown_viewtarget_does_not_trigger) { CineDetect d; Run(d, S(0, 1, false, -1.f, false), 20); CHECK(!d.active()); }

// Лог 04.11: на загрузке уровня камера рендера ещё на старом месте (21149 uu, 12079 uu) - это не катсцена (камеры сцен 1900-9700 uu).
TEST(cine_level_load_teleport_distance_is_not_cutscene) { CineDetect d; Run(d, S(0, 1, true, 21149), 5); CHECK(!d.active()); }

// HMD 26.11 (лог2 227–229, 333–335, 384, 430 с): в режиме марионетки phys=4 всегда, поэтому одна блокировка ввода при камере у игрока
// включала вид катсцены на лифте (ignoreMove=2 1.3 с), нашем ударе/разоружении (1 с) и смерти. Решение пользователя: вид только там, где камеру ведёт игра.
namespace { CineSample P(int ig, float dist, bool own = false, bool dead = false) { CineSample s = S(ig, 4, true, dist); s.ownMove = own; s.dead = dead; return s; } }
TEST(cine_elevator_short_input_lock_is_not_cutscene) { CineDetect d; Run(d, P(2, 77), 13); Run(d, P(0, 79), 10); CHECK(!d.active()); CHECK(d.entries() == 0); }
TEST(cine_own_fist_or_disarm_clip_is_not_cutscene) { CineDetect d; Run(d, P(1, 49, true), 30); CHECK(!d.active()); }
TEST(cine_death_input_lock_is_not_cutscene) { CineDetect d; Run(d, P(1, 175, false, true), 45); CHECK(!d.active()); }
TEST(cine_long_input_lock_with_puppet_phys_still_detected) { CineDetect d; Run(d, P(2, 78), 25); CHECK(d.active()); }   // сцена с сумкой 04.11 (phys 4, >9 с): вход с задержкой ~2 с
TEST(cine_camera_driven_by_game_enters_immediately_even_if_own_move) { CineDetect d; CineSample s = S(1, 4, false, 1900); s.ownMove = true; Run(d, s, 3); CHECK(d.active()); }
// 27.11 (лог 22:42, сессия 1): ВХОД в момент смерти от падения держался 4 с — смерть защёлкивается на 6 с, активный вид сбрасывается.
TEST(cine_death_latches_and_drops_active_view) {
    CineDetect d; Run(d, P(2, 77), 25); CHECK(d.active());
    CineSample dead = P(1, 175, false, true); d.update(dead, 0.1f); CHECK(!d.active());
    Run(d, P(1, 175), 30); CHECK(!d.active());          // 3 с после смерти, признак «не мёртв» уже вернулся — всё ещё без вида
    Run(d, P(1, 175), 40); CHECK(!d.active());   // ignoreMove==1 катсценой не считается
}
// 27.11 (лог 22:42, 834-884 с): Health 1, MOVE_IntoClimb 50 с, ignoreMove=1 phys=4 — не катсцена (раньше держался вид 50 с).
TEST(cine_single_ignoremove_long_is_never_cutscene) { CineDetect d; Run(d, P(1, 79), 600); CHECK(!d.active()); CHECK(d.entries() == 0); }
// 27.11 (ревью): границы мягкого порога 1.5 с и защёлки смерти 6 с.
TEST(cine_soft_threshold_boundary_1_5_s) { { CineDetect d; Run(d, P(2, 77), 14); CHECK(!d.active()); } { CineDetect d; Run(d, P(2, 77), 16); CHECK(d.active()); } }
TEST(cine_hard_cutscene_after_death_waits_for_latch) {
    CineDetect d; d.update(P(1, 79, false, true), 0.1f);
    Run(d, S(2, 0, true, 78), 30); CHECK(!d.active());      // 3 с после смерти — глушится
    Run(d, S(2, 0, true, 78), 40); CHECK(d.active());       // после 6 с защёлка снята
}
// 27.11 (видео 08:37, Ropeburn): сбивание с ног — скрипт в состоянии контроллера "Ropeburn" (тело стоит, взгляд свободен, окно захвата оружия).
// ignoreMove=2 phys=0 viewTarget=пешка — та же подпись, что у сцены с сумкой 04.11, поэтому различаем по состоянию контроллера (TdPlayerController.uc 4651).
// Пока состояние Ropeburn — вид катсцены (рамка) выключен; после выхода из него признаки снова ведут к катсцене.
namespace { CineSample R(bool freeLook) { CineSample s = S(2, 0, true, 81); s.freeLookState = freeLook; return s; } }
TEST(cine_ropeburn_state_is_free_look_not_cutscene) { CineDetect d; Run(d, R(true), 40); CHECK(!d.active()); CHECK(d.entries() == 0); }
TEST(cine_ropeburn_state_drops_active_view_immediately) { CineDetect d; Run(d, R(false), 10); CHECK(d.active()); d.update(R(true), 0.1f); CHECK(!d.active()); }
TEST(cine_back_to_cutscene_after_ropeburn_ends) { CineDetect d; Run(d, R(false), 10); Run(d, R(true), 20); CHECK(!d.active()); Run(d, R(false), 5); CHECK(d.active()); }
TEST(cine_bag_scene_same_signature_without_ropeburn_state_is_still_cutscene) { CineDetect d; Run(d, R(false), 10); CHECK(d.active()); }
// Edge_p, stereo run 06.12: сцена известна с 57.640, но phys=4 давал задержку 1.5 с.
TEST(cine_known_bag_enters_on_two_ticks_without_waiting_soft_timeout) {
    CineDetect d; auto s = P(2, 70); s.knownBagScene = true;
    d.update(s, .016f); CHECK(!d.active()); d.update(s, .016f); CHECK(d.active());
}
TEST(cine_known_bag_signal_does_not_override_death_own_move_or_free_look) {
    for (int k = 0; k < 3; ++k) { CineDetect d; auto s = P(2,70); s.knownBagScene=true;
        s.dead = k == 0; s.ownMove = k == 1; s.freeLookState = k == 2;
        Run(d, s, 5, .016f); CHECK(!d.active()); }
}
