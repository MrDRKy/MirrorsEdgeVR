// 29.11: зона вентиля — кисть у колеса/двери не должна запускать клаймб; вдали от вентиля хват работает как обычно.
#include "harness.hpp"
#include "../core/valve_zone.hpp"
using namespace mevr;
TEST(valve_zone_hand_at_rim_and_door_is_inside) {
    const double c[3] = {-7472, 28365, 2422};
    const double rim[3] = {-7472 + 39, 28365, 2422 + 5}, door[3] = {-7472 + 100, 28365 + 20, 2422 - 70};
    CHECK(InValveZone(rim, c, 39));
    CHECK(InValveZone(door, c, 39));   // тот же хват двери, что запускал клаймб (лог 1538.438: кисть у двери рядом с колесом)
}
TEST(valve_zone_far_or_other_floor_is_outside) {
    const double c[3] = {-7472, 28365, 2422};
    const double far[3] = {-7472 + 300, 28365, 2422}, up[3] = {-7472, 28365, 2422 + 200};
    CHECK(!InValveZone(far, c, 39));
    CHECK(!InValveZone(up, c, 39));   // выше зоны — обычный хват (уступ над дверью)
}
TEST(valve_zone_rejects_bad_input) {
    const double c[3] = {0, 0, 0}, nan3[3] = {std::nan(""), 0, 0}, ok[3] = {1, 1, 1};
    CHECK(!InValveZone(nan3, c, 39));
    CHECK(!InValveZone(ok, c, 0));
}
