#include "harness.hpp"
#include "../core/cutscene_zone.hpp"
using namespace mevr;
// C6 (ночь 02-03.11): зона свободы в катсцене. Внутри радиуса голова свободна, за ним мир сдвигается так, чтобы голова осталась на границе; радиус берётся из конфига сцены.
TEST(zone_inside_radius_no_shift) {
    const ZoneOut o = ZoneStep({0.5f, 0.f}, 2.0f, {0, 0}, 0.1f, 100.f);
    CHECK(std::fabs(o.shift.x) < 1e-6f && std::fabs(o.shift.z) < 1e-6f); CHECK(!o.outside);
}
TEST(zone_outside_shifts_to_boundary) {
    const ZoneOut o = ZoneStep({3.0f, 0.f}, 2.0f, {0, 0}, 0.1f, 100.f);
    CHECK(o.outside); CHECK(std::fabs(o.shift.x - 1.0f) < 1e-5f);   // нужно вернуть голову на 1 м внутрь
}
TEST(zone_shift_rate_limited) {
    const ZoneOut o = ZoneStep({3.0f, 0.f}, 2.0f, {0, 0}, 0.1f, 2.0f);   // макс 2 м/с * 0.1 с = 0.2 м
    CHECK(std::fabs(o.shift.x - 0.2f) < 1e-5f);
}
TEST(zone_diagonal_direction) {
    const ZoneOut o = ZoneStep({3.0f, 4.0f}, 2.0f, {0, 0}, 0.1f, 100.f);   // |d|=5, нужно 3 м по направлению (0.6,0.8)
    CHECK(std::fabs(o.shift.x - 1.8f) < 1e-4f && std::fabs(o.shift.z - 2.4f) < 1e-4f);
}
TEST(zone_bad_input_is_safe) {
    const ZoneOut o = ZoneStep({NAN, 0.f}, 2.0f, {0, 0}, 0.1f, 5.f);
    CHECK(!o.outside); CHECK(o.shift.x == 0.f && o.shift.z == 0.f);
    const ZoneOut p = ZoneStep({1, 0}, -1.0f, {0, 0}, 0.1f, 5.f); CHECK(!p.outside);   // отрицательный радиус - зона выключена
}
TEST(zone_config_radius_per_scene) {
    ZoneConfig c; c.def = 2.0f; c.Set("faith_bag", 0.4f);
    CHECK(std::fabs(c.Radius("faith_bag") - 0.4f) < 1e-6f); CHECK(std::fabs(c.Radius("other") - 2.0f) < 1e-6f); CHECK(std::fabs(c.Radius("") - 2.0f) < 1e-6f);
    c.Set("faith_bag", 1.5f); CHECK(std::fabs(c.Radius("faith_bag") - 1.5f) < 1e-6f);   // повторная запись заменяет
}
