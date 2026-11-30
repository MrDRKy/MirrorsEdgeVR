#include "harness.hpp"
#include "../core/moving_support.hpp"

namespace {
mevr::SupportBox Box(double x, double y, double z, double ex, double ey, double ez) { return {x, y, z, ex, ey, ez}; }
}  // namespace

TEST(support_pick_requires_feet_in_box_and_on_top) {
    const mevr::SupportBox boxes[3] = {
        Box(0, 0, -100, 500, 500, 20),      // далеко по высоте
        Box(1500, 0, 10, 100, 100, 10),     // не под ногами
        Box(0, 0, 5, 200, 60, 5),           // верх = 10, ступни на 10
    };
    const double feet[3] = {0, 0, 10};
    CHECK(mevr::PickSupport(feet, boxes, 3, 8) == 2);
    const double high[3] = {0, 0, 30};      // 20 uu над верхом — не опора
    CHECK(mevr::PickSupport(high, boxes, 3, 8) == -1);
    const double aside[3] = {250, 0, 10};   // за краем по x
    CHECK(mevr::PickSupport(aside, boxes, 3, 8) == -1);
}

TEST(support_pick_prefers_closest_top) {
    const mevr::SupportBox boxes[2] = {Box(0, 0, 4, 100, 100, 5), Box(0, 0, 6, 100, 100, 6)};
    const double feet[3] = {0, 0, 10};
    CHECK(mevr::PickSupport(feet, boxes, 2, 8) == 0);   // верх 9 ближе к ступням, чем 12 (был equal-tie: 8 и 12)
}

TEST(support_carry_moves_with_box_and_skips_teleport) {
    const mevr::SupportBox prev = Box(1000, 2000, 300, 60, 60, 10);
    mevr::SupportBox cur = prev; cur.cx += 2.5; cur.cz -= 1.0;   // балка едет за тик
    auto c = mevr::CarryDelta(prev, cur, 50);
    CHECK(c.moved);
    CHECK_NEAR(c.dx, 2.5, 1e-9); CHECK_NEAR(c.dy, 0.0, 1e-9); CHECK_NEAR(c.dz, -1.0, 1e-9);
    mevr::SupportBox jump = prev; jump.cx += 900;                 // телепорт актора — не тянем игрока
    CHECK(!mevr::CarryDelta(prev, jump, 50).moved);
    CHECK(!mevr::CarryDelta(prev, prev, 50).moved);               // стоит
}
