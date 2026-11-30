#include "harness.hpp"
#include <string>
#include "../core/spawn_yaw.hpp"
#include "../core/scripted_detect.hpp"   // T-DB19AD4B: ControlEdgeTag/GameControlFromPacked
using mevr::SpawnYawSample;
using mevr::GameControl;
namespace {
constexpr double kNaN = std::numeric_limits<double>::quiet_NaN();
bool TagIs(const SpawnYawSample& s, const char* want) { return std::string(s.Tag()) == want; }
GameControl IntactCtl() { GameControl g; g.known = true; g.ignoreMove = 0; g.viewTargetPawn = true; g.cinematic = 0; return g; }
const char* EdgeTag(bool mailNoGameplay, const GameControl& g, uint64_t ageMs, bool cineNow = false, bool nativeMove = false) {
    return mevr::ControlEdgeTag(mailNoGameplay, g, ageMs, cineNow, nativeMove);
}
}
TEST(spawn_yaw_delta_wraps_mod_360) {
    CHECK_NEAR(SpawnYawSample::DeltaDeg(355, 5), -10, 1e-9);
    CHECK_NEAR(SpawnYawSample::DeltaDeg(-90, 90), 180, 1e-9);
    CHECK(std::isnan(SpawnYawSample::DeltaDeg(kNaN, 10)));
}
TEST(spawn_yaw_tag_distinguishes_three_sources) {
    SpawnYawSample pc; pc.pawnDeg = 30; pc.ctrlDeg = 34;
    CHECK(TagIs(pc, "pawn=контроллер"));   // камера не прочитана — тег по двум доказанным источникам
    SpawnYawSample pcam; pcam.pawnDeg = 10; pcam.ctrlDeg = 190; pcam.camYaw = 12; pcam.camPitch = 0; pcam.camRoll = 0;
    CHECK(TagIs(pcam, "pawn=камера"));
    SpawnYawSample ccam; ccam.pawnDeg = 100; ccam.ctrlDeg = 200; ccam.camYaw = 202; ccam.camPitch = 5; ccam.camRoll = 0;
    CHECK(TagIs(ccam, "контроллер=камера"));
    SpawnYawSample none; none.pawnDeg = 10; none.ctrlDeg = 200;
    CHECK(TagIs(none, "неопределено"));   // старое поведение
}
TEST(spawn_yaw_garbage_camera_ignored) {
    SpawnYawSample bad; bad.pawnDeg = 10; bad.ctrlDeg = 200; bad.camYaw = 0.5; bad.camPitch = kNaN; bad.camRoll = 123456;
    CHECK(TagIs(bad, "неопределено"));   // сдвинутый POV (мусорный roll) не даёт ложного тега
}

// T-DB19AD4B: край перехвата управления — отделяем факт потери управления (bIgnoreMoveInput/кинематика/катсцена)
// от почты геймплея. Контракт ControlEdgeTag (core/scripted_detect.hpp).
TEST(ctrl_edge_intact_and_mail_separated) {
    const GameControl g = IntactCtl();
    CHECK(std::string(EdgeTag(false, g, 16)) == "нет");                    // факт цел, почта геймплея
    CHECK(std::string(EdgeTag(true, g, 16)) == "почта-без-факта");         // m.gameplay=0 = FOV-признак+стерео+C0 вместе, не доказанный FOV
}
TEST(ctrl_edge_fact_signals_win_over_mail_absence) {
    GameControl ig = IntactCtl(); ig.ignoreMove = 2;
    CHECK(std::string(EdgeTag(false, ig, 16)) == "факт");                  // игра отключила ввод
    GameControl mm = IntactCtl(); mm.menu = true;
    CHECK(std::string(EdgeTag(false, mm, 16)) == "факт");
    GameControl cn = IntactCtl(); cn.cinematic = 1;
    CHECK(std::string(EdgeTag(false, cn, 16)) == "факт");
    GameControl vt = IntactCtl(); vt.viewTargetPawn = false;
    CHECK(std::string(EdgeTag(false, vt, 16)) == "факт");
    const GameControl g = IntactCtl();
    CHECK(std::string(EdgeTag(false, g, 16, true, false)) == "факт");       // cineanchor-факт
    CHECK(std::string(EdgeTag(false, g, 16, false, true)) == "факт");       // MOVE_Cutscene/MOVE_Interact
    CHECK(std::string(EdgeTag(false, g, 1000)) == "протух-замер");          // протухший факт — НЕ потеря управления
    CHECK(std::string(EdgeTag(false, GameControl{}, 16)) == "нет-замера"); // публикация ещё не шла
}
TEST(ctrl_edge_fact_and_mail_together) {
    GameControl ig = IntactCtl(); ig.ignoreMove = 3;
    CHECK(std::string(EdgeTag(true, ig, 16)) == "факт+почта");
    const GameControl g = IntactCtl();
    CHECK(std::string(EdgeTag(true, g, 16, true, false)) == "факт+почта");
}
TEST(ctrl_edge_unpack_matches_bits) {
    const uint32_t packed = 1u | (3u << 1) | (1u << 9) | (2u << 10) | (1u << 12) | (1u << 13);
    const GameControl g = mevr::GameControlFromPacked(packed);
    CHECK(g.known && g.ignoreMove == 3 && g.viewTargetPawn && g.cinematic == 1 && g.nativeMove && g.menu);
    const GameControl zero = mevr::GameControlFromPacked(0);
    CHECK(!zero.known && zero.cinematic == -1 && !zero.nativeMove);
}
