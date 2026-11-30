#include "harness.hpp"
#include "../core/leg_eye_clamp.hpp"
#include <limits>

// F2 «ноги в камере»: выталкивание кости ноги из объёма у глаза (спека ME_LEGS_IN_CAMERA_2026_11_21.md).
using namespace mevr;

namespace {
constexpr double kNaN = std::numeric_limits<double>::quiet_NaN();
}

TEST(leg_eye_outside_radius_untouched) {
    const LegEyePoint eye{100, 200, 300}, pos{130, 200, 300};   // 30 uu от глаза, R=20
    const LegEyeResult r = LegEyePush(pos, eye, 20, 0, 5, false);
    CHECK(!r.pushed && r.p.x == pos.x && r.p.y == pos.y && r.p.z == pos.z);
}

TEST(leg_eye_inside_radius_pushed_radially_to_r) {
    const LegEyePoint eye{0, 0, 0}, pos{10, 0, 0};   // 10 uu, R=20
    const LegEyeResult r = LegEyePush(pos, eye, 20, -1000, 5, false);
    CHECK(r.pushed && !r.floorCapped);
    CHECK(std::fabs(r.p.x - 20.0) < 1e-9 && std::fabs(r.p.y) < 1e-9 && std::fabs(r.p.z) < 1e-9);
    // произвольное направление сохраняется
    const LegEyePoint q{3, 4, 0};   // |q|=5 → 20*(0.6,0.8,0)
    const LegEyeResult rq = LegEyePush(q, eye, 20, -1000, 5, false);
    CHECK(rq.pushed);
    CHECK(std::fabs(rq.p.x - 12.0) < 1e-9 && std::fabs(rq.p.y - 16.0) < 1e-9);
}

TEST(leg_eye_degenerate_pos_at_eye_pushes_straight_down) {
    const LegEyePoint eye{5, 5, 5}, pos{5, 5, 5};
    const LegEyeResult r = LegEyePush(pos, eye, 20, -1000, 5, false);
    CHECK(r.pushed);
    CHECK(r.p.x == 5.0 && r.p.y == 5.0 && r.p.z == -15.0);   // eye.z - 20
}

TEST(leg_eye_foot_respects_floor_even_if_it_reduces_clearance) {
    const LegEyePoint eye{0, 0, 0}, pos{10, 0, -14};   // 17.2 uu, толкает вниз-вбок
    const LegEyeResult r = LegEyePush(pos, eye, 20, -12, 5, true);   // пол -12, стопа не ниже -7
    CHECK(r.pushed && r.floorCapped);
    CHECK(r.p.z >= -7.0 - 1e-9);
    // не-стопа полом не подрезается
    const LegEyeResult k = LegEyePush(pos, eye, 20, -12, 5, false);
    CHECK(k.pushed && !k.floorCapped);
}

TEST(leg_eye_floor_nan_or_zero_radius_disables) {
    const LegEyePoint eye{0, 0, 0}, pos{10, 0, 0};
    CHECK(!LegEyePush(pos, eye, 0, -100, 5, true).pushed);
    const LegEyeResult r = LegEyePush(pos, eye, 20, kNaN, 5, true);   // пол неизвестен: просто радиально
    CHECK(r.pushed && !r.floorCapped);
}

// 22.11 «ноги выше уровня глаз»: плоскость «глаз − keepBelow» + горизонтальный отхат «ноги назад»
TEST(leg_eye_below_pushes_down_when_above_plane) {
    const LegEyePoint eye{0, 0, 100}, pos{30, 0, 110};   // горизонталь 30 ≤ 70, z выше плоскости 75
    const LegEyeResult r = LegEyeBelow(pos, eye, 25, 70, -1000, 15, 40);
    CHECK(r.pushed && !r.floorCapped);
    CHECK_NEAR(r.p.x, 40.0, 1e-9);                       // и вниз, и назад от глаза (30 → 40)
    CHECK_NEAR(r.p.y, 0.0, 1e-9);
    CHECK_NEAR(r.p.z, 75.0, 1e-9);                       // прижата к плоскости, не выше
}

TEST(leg_eye_below_untouched_when_below_plane_or_far_sideways) {
    const LegEyePoint eye{0, 0, 100};
    const LegEyeResult low = LegEyeBelow({30, 0, 60}, eye, 25, 70, -1000, 15, 40);   // ниже плоскости
    CHECK(!low.pushed);
    const LegEyeResult far = LegEyeBelow({200, 0, 110}, eye, 25, 70, -1000, 15, 40); // в стороне
    CHECK(!far.pushed);
    const LegEyeResult h45 = LegEyeBelow({45, 0, 110}, eye, 25, 70, -1000, 15, 40);  // дальше backMin: только вниз
    CHECK(h45.pushed && !h45.floorCapped);
    CHECK_NEAR(h45.p.x, 45.0, 1e-9);
    CHECK_NEAR(h45.p.z, 75.0, 1e-9);
}

TEST(leg_eye_below_floor_priority_over_plane) {
    const LegEyePoint eye{0, 0, -10}, pos{30, 0, 110};   // плоскость = -35, ниже пола
    const LegEyeResult r = LegEyeBelow(pos, eye, 25, 70, -12, 15, 40);
    CHECK(r.pushed && r.floorCapped);
    CHECK_NEAR(r.p.z, 3.0, 1e-9);                        // пол+margin приоритетнее плоскости
}

TEST(leg_eye_below_zero_disables) {
    const LegEyePoint eye{0, 0, 100};
    CHECK(!LegEyeBelow({30, 0, 110}, eye, 0, 70, -1000, 15, 40).pushed);
}

// 22.11 «ноги за спину» (запрос пользователя): кость уходит назад против взгляда, возврат через blend
TEST(leg_eye_back_pushes_in_front_bone_behind_the_back) {
    const LegEyePoint eye{0, 0, 100};
    const LegEyeResult r = LegEyeBack({50, 10, 90}, eye, 1, 0, 30, 1.0);   // вдоль взгляда +50
    CHECK(r.pushed);
    CHECK_NEAR(r.p.x, -30.0, 1e-9);   // ровно backMin за плоскостью глаза
    CHECK_NEAR(r.p.y, 10.0, 1e-9);    // высота и бок не тронуты
    CHECK_NEAR(r.p.z, 90.0, 1e-9);
}

TEST(leg_eye_back_already_behind_untouched_and_blend_scales) {
    const LegEyePoint eye{0, 0, 100};
    CHECK(!LegEyeBack({-50, 5, 90}, eye, 1, 0, 30, 1.0).pushed);   // уже за спиной
    const LegEyeResult half = LegEyeBack({50, 10, 90}, eye, 1, 0, 30, 0.5);   // возврат: половина сдвига
    CHECK(half.pushed);
    CHECK_NEAR(half.p.x, 10.0, 1e-9);
    CHECK(!LegEyeBack({50, 10, 90}, eye, 1, 0, 30, 0.0).pushed);   // blend 0 — выключено
    CHECK(!LegEyeBack({50, 10, 90}, eye, 0, 0, 30, 1.0).pushed);   // вырожденный взгляд
}
