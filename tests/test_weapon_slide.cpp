#include "harness.hpp"
#include "../core/weapon_slide.hpp"
// 31.10: затвор отходит на выстрел и возвращается, на последнем патроне встаёт на задержку
TEST(slide_goes_back_on_shot_and_returns) {
    mevr::WeaponSlide s; CHECK(s.Offset() == 0);
    s.Shot(false); double mx = 0; for (int i = 0; i < 200; ++i) { s.Step(1.0 / 144); mx = std::max(mx, s.Offset()); }
    CHECK_NEAR(mx, s.travel, 1e-9); CHECK(s.Offset() == 0);
}
TEST(slide_locks_back_when_empty_and_releases_with_ammo) {
    mevr::WeaponSlide s; s.Shot(true); for (int i = 0; i < 200; ++i) s.Step(1.0 / 144);
    CHECK_NEAR(s.Offset(), s.travel, 1e-9); CHECK(s.Locked());
    s.SetAmmo(0); for (int i = 0; i < 50; ++i) s.Step(1.0 / 144); CHECK_NEAR(s.Offset(), s.travel, 1e-9);
    s.SetAmmo(8); for (int i = 0; i < 200; ++i) s.Step(1.0 / 144); CHECK(s.Offset() == 0 && !s.Locked());
}
TEST(slide_rapid_shots_do_not_exceed_travel) {
    mevr::WeaponSlide s; double mx = 0; for (int i = 0; i < 400; ++i) { if (i % 9 == 0) s.Shot(false); s.Step(1.0 / 144); mx = std::max(mx, s.Offset()); }
    CHECK(mx <= s.travel + 1e-9);
}
