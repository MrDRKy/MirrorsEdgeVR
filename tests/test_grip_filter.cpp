#include "harness.hpp"
#include "../core/grip_filter.hpp"
using namespace mevr;
TEST(grip_filter_short_dip_does_not_release) {
    GripFilter f; f.step(true, 0.01);
    bool g = true; for (int i = 0; i < 6; ++i) g = f.step(false, 1.0 / 90);   // 67 мс < 100 мс
    CHECK(g); CHECK(f.step(true, 1.0 / 90));
}
TEST(grip_filter_real_release_after_debounce) {
    GripFilter f; f.step(true, 0.01);
    bool g = true; for (int i = 0; i < 12; ++i) g = f.step(false, 1.0 / 90);   // 133 мс
    CHECK(!g);
}
TEST(grip_filter_press_is_immediate_and_idle_stays_off) {
    GripFilter f; CHECK(!f.step(false, 0.01)); CHECK(f.step(true, 0.01));
}
TEST(grip_filter_reset_drops_hold) {
    GripFilter f; f.step(true, 0.01); f.reset(); CHECK(!f.step(false, 1.0 / 90));
}
