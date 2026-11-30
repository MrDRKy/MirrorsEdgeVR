// Физический присед: голова опускается ниже «стоячей» высоты -> кнопка приседа/подката (B на паде). Стоячая высота адаптируется вверх сразу,
// вниз очень медленно; гистерезис, чтобы дрожь на границе не дёргала кнопку.
#include "../core/crouch_detect.hpp"
#include "harness.hpp"
using namespace mevr;
TEST(crouch_standing_is_not_crouch) {
    CrouchDetect c; for (int i = 0; i < 100; ++i) CHECK(!c.Update(1.7f, 0.014f));
}
TEST(crouch_drop_triggers_and_release_has_hysteresis) {
    CrouchDetect c; for (int i = 0; i < 50; ++i) c.Update(1.7f, 0.014f);
    CHECK(!c.Update(1.55f, 0.014f));          // -15 см: ещё нет
    CHECK(c.Update(1.40f, 0.014f));           // -30 см: присед
    CHECK(c.Update(1.52f, 0.014f));           // -18 см: удерживается (гистерезис)
    CHECK(!c.Update(1.65f, 0.014f));          // почти встал: отпущено
}
TEST(crouch_stand_height_adapts_up_within_a_second) {
    CrouchDetect c; for (int i = 0; i < 10; ++i) c.Update(1.5f, 0.014f);   // сначала начал с низкой позы
    for (int i = 0; i < 72 * 3; ++i) c.Update(1.75f, 1.f / 72);   // держится выше >1 с: стоячая высота подтянулась
    CHECK(c.Update(1.45f, 0.014f));           // отсчёт от 1.75, а не от 1.5
}
TEST(crouch_stand_height_sinks_slowly_when_player_stays_lower) {
    CrouchDetect c; for (int i = 0; i < 10; ++i) c.Update(1.7f, 0.014f);
    bool ever = false; for (int i = 0; i < 72 * 60; ++i) ever |= c.Update(1.62f, 1.f / 72);   // минуту стоит чуть ниже: не присед
    CHECK(!ever);
}
TEST(crouch_recenter_resets_height) {
    CrouchDetect c; for (int i = 0; i < 10; ++i) c.Update(1.7f, 0.014f);
    c.Reset(); for (int i = 0; i < 5; ++i) CHECK(!c.Update(1.4f, 0.014f));   // новая стоячая высота 1.4
}
TEST(crouch_nonfinite_is_ignored) {
    CrouchDetect c; for (int i = 0; i < 10; ++i) c.Update(1.7f, 0.014f);
    CHECK(!c.Update(NAN, 0.014f));
}
TEST(crouch_short_head_spike_does_not_make_release_stick) {
    // видео 22.10 00:52: скачок головы 1.55→1.68 (~0.3 с) поднимал стоячую высоту; обычное стояние 1.55 оказывалось на 13 см ниже -> присед не отпускался
    CrouchDetect c; for (int i = 0; i < 72; ++i) c.Update(1.55f, 1.f / 72);
    for (int i = 0; i < 22; ++i) c.Update(1.68f, 1.f / 72);
    for (int i = 0; i < 72; ++i) c.Update(1.55f, 1.f / 72);
    bool on = false; for (int i = 0; i < 72; ++i) on = c.Update(1.25f, 1.f / 72);
    CHECK(on);
    bool off = true; for (int i = 0; i < 36; ++i) off = c.Update(1.55f, 1.f / 72);   // встал в обычную позу, полсекунды
    CHECK(!off);
}
TEST(crouch_nonpositive_or_nonfinite_dt_does_not_move_stand_height) {
    CrouchDetect c; for (int i = 0; i < 50; ++i) c.Update(1.7f, 0.014f);
    const float s = c.stand;
    c.Update(1.9f, -0.5f); CHECK(c.stand == s);          // отрицательный dt не двигает базу «в обратную сторону»
    c.Update(1.9f, 0.f);   CHECK(c.stand == s);
    c.Update(1.9f, NAN);   CHECK(c.stand == s);
    CHECK(!c.Update(1.45f, -1.f));                        // и не меняет состояние приседа
}
