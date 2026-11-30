#include "harness.hpp"
#include "../core/weapon_ads.hpp"
using namespace mevr; using namespace mevr::wpn;
namespace {
AdsIn In(V3 eye) { return AdsIn{eye, {0, 0, 0}, {1, 0, 0}, {1, 0, 0}}; }   // прицел в нуле, ось +X, взгляд вдоль оси
}
TEST(ads_enters_when_eye_behind_sight_on_axis) {
    AdsDetector d; CHECK(d.Step(In({-0.3, 0.0, 0.0})));
}
TEST(ads_rejects_too_close_too_far_or_off_axis) {
    AdsDetector d;
    CHECK(!d.Step(In({-0.02, 0, 0})));       // слишком близко (< 0.05)
    CHECK(!d.Step(In({-1.4, 0, 0})));        // слишком далеко (> 1.25)
    CHECK(!d.Step(In({-0.3, 0.05, 0})));     // боковое смещение 5 см > 4 см
    CHECK(!d.Step(In({0.3, 0, 0})));         // глаз впереди прицела
}
TEST(ads_gaze_angle_limit) {
    AdsDetector d; AdsIn a = In({-0.3, 0, 0});
    a.gaze = Rotate(AxisAngle({0, 0, 1}, 30.0 * 0.0174532925), {1, 0, 0}); CHECK(!d.Step(a));   // 30° > 28°
    a.gaze = Rotate(AxisAngle({0, 0, 1}, 20.0 * 0.0174532925), {1, 0, 0}); CHECK(d.Step(a));
}
TEST(ads_hysteresis_holds_in_wider_band_and_does_not_enter_there) {
    AdsDetector d;
    CHECK(!d.Step(In({-0.3, 0.05, 0})));    // 5 см: снаружи входа
    CHECK(d.Step(In({-0.3, 0.0, 0})));      // вошли
    CHECK(d.Step(In({-0.3, 0.05, 0})));     // 5 см < 5.5 см удержания — держим
    CHECK(!d.Step(In({-0.3, 0.06, 0})));    // 6 см — вышли
    CHECK(!d.Step(In({-0.3, 0.05, 0})));    // и в полосу удержания заново не входим
}
TEST(ads_bad_input_resets) {
    AdsDetector d; d.Step(In({-0.3, 0, 0})); CHECK(d.on());
    AdsIn a = In({NAN, 0, 0}); CHECK(!d.Step(a)); CHECK(!d.on());
    AdsIn b = In({-0.3, 0, 0}); b.sightDir = {0, 0, 0}; CHECK(!d.Step(b));
}