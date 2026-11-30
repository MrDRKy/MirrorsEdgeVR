#include "harness.hpp"
#include "../core/menu_pointer.hpp"
using namespace mevr; using namespace mevr::wpn;
TEST(pointer_first_sample_snaps_then_lags) {
    MenuPointerFilter f; V3 d = f.Dir(1.0 / 72, {1, 0, 0}); CHECK(std::fabs(d.x - 1) < 1e-9);
    V3 e = f.Dir(1.0 / 72, {0, 1, 0});
    CHECK(e.y > 0.0 && e.y < 0.5);                       // отстаёт: a = 1-exp(-0.0139/0.045) ~ 0.27
    for (int i = 0; i < 100; ++i) e = f.Dir(1.0 / 72, {0, 1, 0});
    CHECK(e.y > 0.999);
}
TEST(pointer_filter_frame_rate_independent) {
    MenuPointerFilter a, b; a.Dir(0.01, {1, 0, 0}); b.Dir(0.01, {1, 0, 0});
    V3 x = a.Dir(0.02, {0, 1, 0}); b.Dir(0.01, {0, 1, 0}); V3 y = b.Dir(0.01, {0, 1, 0});
    CHECK(std::fabs(std::atan2(x.y, x.x) - std::atan2(y.y, y.x)) < 0.08);   // одно время — почти тот же угол (нормировка даёт малую разницу)
}
TEST(pointer_bad_input_keeps_last) {
    MenuPointerFilter f; f.Dir(0.01, {0, 0, 1}); V3 d = f.Dir(0.01, {NAN, 0, 0}); CHECK(std::fabs(d.z - 1) < 1e-9);
    d = f.Dir(0.01, {0, 0, 0}); CHECK(std::fabs(d.z - 1) < 1e-9);
}
TEST(trigger_hysteresis_55_35) {
    MenuPointerFilter f;
    CHECK(!f.Trigger(0.5).down); auto c = f.Trigger(0.6); CHECK(c.down && c.pressed);
    c = f.Trigger(0.4); CHECK(c.down && !c.pressed && !c.released);   // между порогами держим
    c = f.Trigger(0.3); CHECK(!c.down && c.released);
    CHECK(!f.Trigger(0.5).down);                                      // обратно в полосе — не нажимаем
}
TEST(trigger_cancel_on_lost_and_nan) {
    MenuPointerFilter f; f.Trigger(1.0);
    auto c = f.Trigger(1.0, true); CHECK(c.cancelled && !c.down && !c.released);
    CHECK(!f.Trigger(NAN).down);
    f.Trigger(1.0); f.Reset(); CHECK(!f.Trigger(0.4).down);
}