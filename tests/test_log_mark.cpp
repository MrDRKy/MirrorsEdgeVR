#include "harness.hpp"
#include "../core/log_mark.hpp"
using namespace mevr;
// Метка времени в лог: оба стика нажаты и удержаны, один раз на нажатие.
TEST(log_mark_needs_hold) {
    LogMark m; CHECK(!m.Update(true, 0.1)); CHECK(!m.Update(true, 0.1)); CHECK(m.n == 0);
    CHECK(m.Update(true, 0.15)); CHECK(m.n == 1);
}
TEST(log_mark_fires_once_per_press) {
    LogMark m; m.Update(true, 0.4); CHECK(m.n == 1);
    for (int i = 0; i < 100; ++i) CHECK(!m.Update(true, 0.1));
    CHECK(m.n == 1);
}
TEST(log_mark_release_rearms_second_press) {
    LogMark m; m.Update(true, 0.4); m.Update(false, 0.01); CHECK(m.Update(true, 0.4)); CHECK(m.n == 2);
}
TEST(log_mark_short_press_does_not_accumulate) {
    LogMark m; m.Update(true, 0.2); m.Update(false, 0.01); CHECK(!m.Update(true, 0.2)); CHECK(m.n == 0);
}
TEST(log_mark_bad_dt_is_ignored) {
    LogMark m; CHECK(!m.Update(true, -5.0)); CHECK(!m.Update(true, 0.0 / 1.0)); CHECK(m.n == 0);
}
