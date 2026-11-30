// Тело следует за головой поворотом: правый стик пада (RX) крутит игровую камеру, пока голова повёрнута далеко от тела;
// ref.yaw уходит вместе с телом (картинка не двоит поворот); скриптовая камера (кат-сцена) не крутит голову и не вызывает погоню.
#include <cmath>
#include "../core/body_turn.hpp"
#include "harness.hpp"
using namespace mevr;
namespace {
const float D = 3.14159265f / 180.f;
BodyTurnIn In(float headRelDeg, float gameDeg, float dt = 0.014f, float user = 0, bool fov = false) {
    BodyTurnIn i; i.head_rel = headRelDeg * D; i.game_yaw = gameDeg * D; i.game_valid = true; i.user_turn = user; i.fov_scripted = fov; i.dt = dt; return i;
}
}  // namespace
TEST(bodyturn_small_offset_does_nothing) {
    BodyTurn t; BodyTurnOut o = t.Update(In(10, 0)); o = t.Update(In(10, 0));
    CHECK_NEAR(o.rx, 0.0, 1e-6); CHECK(!o.scripted);
}
TEST(bodyturn_head_left_turns_body_left_and_right_right) {
    BodyTurn a; a.Update(In(60, 0)); BodyTurnOut l = a.Update(In(60, 0)); CHECK(l.rx < -0.05f);
    BodyTurn b; b.Update(In(-60, 0)); BodyTurnOut r = b.Update(In(-60, 0)); CHECK(r.rx > 0.05f);
}
TEST(bodyturn_hysteresis_keeps_turning_until_release) {
    BodyTurn t; t.Update(In(60, 0)); t.Update(In(60, 0));
    CHECK(t.Update(In(20, 0)).rx < 0.f);        // ниже engage, но выше release — продолжает
    CHECK_NEAR(t.Update(In(5, 0)).rx, 0.0, 1e-6);   // ниже release — стоп
    CHECK_NEAR(t.Update(In(20, 0)).rx, 0.0, 1e-6);  // и снова не включается до engage
}
TEST(bodyturn_base_starts_at_game_yaw_and_follows_game_turns) {
    BodyTurn t; BodyTurnOut o = t.Update(In(0, 10)); CHECK_NEAR(o.base_yaw, 10.0 * D, 1e-5);
    o = t.Update(In(0, 14, 0.014f, 1.f)); CHECK_NEAR(o.base_yaw, 14.0 * D, 1e-5);   // стик пользователя: взгляд уходит с игрой
}
TEST(bodyturn_teleport_jump_moves_base_with_game) {
    BodyTurn t; t.Update(In(0, 120)); BodyTurnOut o = t.Update(In(0, -156));
    CHECK_NEAR(o.base_yaw, -156.0 * D, 1e-4);
}
TEST(bodyturn_base_is_wrapped) {
    BodyTurn t; t.Update(In(0, 179)); BodyTurnOut o = t.Update(In(0, -179, 0.014f, 1.f)); CHECK_NEAR(o.base_yaw, -179.0 * D, 1e-4);
}
TEST(bodyturn_view_is_smooth_while_body_chases_head) {
    // голова медленно поворачивается влево; игра отвечает на RX с задержкой 4 кадра и скоростью 120 град/с.
    // Взгляд E = B + head - ref (ref=0) не должен зависеть от курса игры: шаг E за кадр == шаг головы.
    BodyTurn t; float g = 0, headDeg = 0; float rxq[4] = {0, 0, 0, 0}; double maxDev = 0; float prevE = 0; bool first = true;
    for (int i = 0; i < 400; ++i) {
        headDeg += (i < 200 ? 0.8f : 0.f);   // ~57 град/с
        BodyTurnOut o = t.Update(In(headDeg, g));
        const float E = o.base_yaw / D + headDeg;
        if (!first) maxDev = std::fmax(maxDev, std::fabs((E - prevE) - (i < 200 ? 0.8f : 0.f)));
        first = false; prevE = E;
        rxq[i % 4] = o.rx; g += -rxq[(i + 1) % 4] * 120.f * 0.014f;
    }
    CHECK(maxDev < 1e-3);
    CHECK(std::fabs(g - headDeg) < 12.f);
}
TEST(bodyturn_err_includes_body_offset) {
    BodyTurn t; t.Update(In(0, 0)); BodyTurnOut o = t.Update(In(0, -40, 0.014f, 1.f));   // пользователь повернул игру на 40 вправо: база ушла
    CHECK_NEAR(o.err, 0.0, 1e-4);
}
TEST(bodyturn_unrequested_fast_rotation_is_scripted_and_frozen) {
    BodyTurn t; float g = 0; BodyTurnOut o;
    for (int i = 0; i < 20; ++i) { g += 90.f * 0.014f; o = t.Update(In(0, g)); }
    CHECK(o.scripted); CHECK_NEAR(o.rx, 0.0, 1e-6);
}
TEST(bodyturn_scripted_ends_after_calm) {
    BodyTurn t; float g = 0; BodyTurnOut o;
    for (int i = 0; i < 20; ++i) { g += 90.f * 0.014f; t.Update(In(0, g)); }
    for (int i = 0; i < 80; ++i) o = t.Update(In(0, g));   // ~1.1 c тишины
    CHECK(!o.scripted);
}
TEST(bodyturn_fov_scripted_blocks_following) {
    BodyTurn t; t.Update(In(60, 0, 0.014f, 0, true)); BodyTurnOut o = t.Update(In(60, 0, 0.014f, 0, true));
    CHECK(o.scripted); CHECK_NEAR(o.rx, 0.0, 1e-6);
}
TEST(bodyturn_invalid_game_yaw_is_safe) {
    BodyTurn t; BodyTurnIn i = In(60, 0); i.game_valid = false; BodyTurnOut o = t.Update(i);
    CHECK(std::isfinite(o.rx));
    i.game_yaw = NAN; i.game_valid = true; o = t.Update(i); CHECK(std::isfinite(o.rx));
}
TEST(bodyturn_rx_above_game_deadzone) {
    BodyTurn t; t.Update(In(32, 0)); BodyTurnOut o = t.Update(In(32, 0)); CHECK(std::fabs(o.rx) >= 0.45f);
}

TEST(bodyturn_self_driven_fast_rotation_is_not_scripted) {
    BodyTurn t; BodyTurnIn i = In(0, 0); i.self_driven = true; t.Update(i);
    for (int k = 1; k <= 20; ++k) { i = In(0, 5.f * k); i.self_driven = true; CHECK(!t.Update(i).scripted); }   // 5 град за 14 мс = 360 град/с: быстрый поворот головы игрока при ведении тела прокси
}
// 28.11 (видео 16:56): игра повернула контроллер (катсцена -94 -> 30 град, возрождение) — Rebase ставит базу на новый курс, гасит погоню и скрипт-режим.
TEST(bodyturn_rebase_sets_base_and_clears_chase) {
    BodyTurn t; t.Update(In(0, -94)); t.Update(In(60, -94)); BodyTurnOut c = t.Update(In(60, -94)); CHECK(c.rx != 0.f);   // шла погоня
    t.Rebase(30.f * D);
    BodyTurnOut o = t.Update(In(0, 30.f)); CHECK_NEAR(o.base_yaw, 30.0 * D, 1e-5); CHECK_NEAR(o.rx, 0.0, 1e-6); CHECK(!o.scripted);
    // дальше игра и голова не расходятся — тишина
    o = t.Update(In(0, 30.f)); CHECK_NEAR(o.err, 0.0, 1e-5); CHECK_NEAR(o.rx, 0.0, 1e-6);
}
TEST(bodyturn_rebase_with_invalid_game_keeps_new_base) {
    BodyTurn t; t.Update(In(0, -94)); t.Rebase(30.f * D);
    BodyTurnIn i = In(0, -94); i.game_valid = false; BodyTurnOut o = t.Update(i);   // хост ждёт, пока кадр игры дойдёт до целевого курса
    CHECK_NEAR(o.base_yaw, 30.0 * D, 1e-5); CHECK(o.base_valid);
    o = t.Update(In(0, 30.f)); CHECK_NEAR(o.base_yaw, 30.0 * D, 1e-5); CHECK_NEAR(o.rx, 0.0, 1e-6);
}
TEST(bodyturn_rebase_non_finite_is_safe) {
    BodyTurn t; t.Update(In(0, 10)); t.Rebase(NAN); BodyTurnOut o = t.Update(In(0, 10)); CHECK(std::isfinite(o.rx));
}
// 29.11: окно хвата Ropeburn — игра крутит контроллер, база взгляда стоит (смотрим на противника), тело голову не догоняет.
TEST(bodyturn_hold_base_keeps_view_where_camera_was) {
    BodyTurn t; t.Update(In(0, -94)); BodyTurnOut o;
    for (int i = 0; i < 40; ++i) { BodyTurnIn b = In(0, -94.f - 0.25f * i); b.hold_base = true; o = t.Update(b); }
    CHECK_NEAR(o.base_yaw, -94.0 * D, 1e-4); CHECK_NEAR(o.rx, 0.0, 1e-6); CHECK(o.scripted);
}
