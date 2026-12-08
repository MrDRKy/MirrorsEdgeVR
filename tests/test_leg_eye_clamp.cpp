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

// 07.12 (спека ME_LEG_CLAMP_SWING_2026_12_07): нога поворачивается целиком вокруг бедра, таз двигает весь скелет.
namespace {
double D(const LegEyePoint& a, const LegEyePoint& b) { return std::sqrt((a.x-b.x)*(a.x-b.x)+(a.y-b.y)*(a.y-b.y)+(a.z-b.z)*(a.z-b.z)); }
}
TEST(leg_swing_rotate_keeps_lengths_and_moves_forward_point_down) {
    const LegEyePoint hip{0, 0, 100}, knee{40, 0, 100};
    const LegEyePoint r = LegSwingRotate(knee, hip, 1, 0, 3.14159265358979 / 2);
    CHECK_NEAR(D(r, hip), 40, 1e-6); CHECK_NEAR(r.z, 60, 1e-6); CHECK_NEAR(r.x, 0, 1e-6);   // вперёд -> вниз
    const LegEyePoint foot{0, 0, 60}; const LegEyePoint f = LegSwingRotate(foot, hip, 1, 0, 3.14159265358979 / 2);
    CHECK_NEAR(f.x, -40, 1e-6); CHECK_NEAR(f.z, 100, 1e-6);                                // вниз -> назад
    const LegEyePoint side = LegSwingRotate({0, 30, 100}, hip, 1, 0, 1.0); CHECK_NEAR(side.y, 30, 1e-9); CHECK_NEAR(side.z, 100, 1e-9);   // по оси не двигается
}
TEST(leg_swing_angle_zero_when_leg_clear) {
    LegSwingCfg c; c.air = true;
    const LegEyePoint eye{0, 0, 170}, hip{0, 0, 95}; const LegEyePoint pts[3] = {{0, 0, 50}, {0, 0, 8}, {10, 0, 2}};
    CHECK_NEAR(LegSwingAngle(hip, pts, 3, eye, 1, 0, c), 0, 0);
}
TEST(leg_swing_tucked_knee_rotates_whole_leg_out_of_view_intact) {
    LegSwingCfg c; c.air = true;   // r 20, плоскость глаз-50, радиус 110
    const LegEyePoint eye{0, 0, 170}, hip{0, 0, 105};
    const LegEyePoint pts[3] = {{35, 0, 135}, {20, 0, 95}, {32, 0, 90}};   // поджатие: колено вперёд-вверх у плоскости
    CHECK(LegPointBad(pts[0], eye, c));
    const double a = LegSwingAngle(hip, pts, 3, eye, 1, 0, c);
    CHECK(a > 0.05 && a < 2.7);
    LegEyePoint q[3]; for (int i = 0; i < 3; ++i) { q[i] = LegSwingRotate(pts[i], hip, 1, 0, a); CHECK(!LegPointBad(q[i], eye, c)); }
    CHECK_NEAR(D(q[0], hip), D(pts[0], hip), 1e-6); CHECK_NEAR(D(q[1], q[0]), D(pts[1], pts[0]), 1e-6); CHECK_NEAR(D(q[2], q[1]), D(pts[2], pts[1]), 1e-6);
    CHECK(LegSwingAngle(hip, pts, 3, eye, 1, 0, LegSwingCfg{}) < a + 1e-9);   // на земле плоскости нет — угол не больше
}
TEST(leg_swing_minimal_angle_not_overshooting) {
    LegSwingCfg c; c.air = true;
    const LegEyePoint eye{0, 0, 170}, hip{0, 0, 105}; const LegEyePoint pts[1] = {{35, 0, 135}};
    const double a = LegSwingAngle(hip, pts, 1, eye, 1, 0, c);
    CHECK(!LegPointBad(LegSwingRotate(pts[0], hip, 1, 0, a), eye, c));
    CHECK(LegPointBad(LegSwingRotate(pts[0], hip, 1, 0, a - 0.02), eye, c));   // чуть меньше — ещё в кадре
}
TEST(leg_hips_shift_moves_out_of_sphere_and_below_plane) {
    LegSwingCfg c; const LegEyePoint eye{0, 0, 170};
    const LegEyePoint d = LegHipsShift({10, 0, 165}, eye, c, kNaN);
    CHECK_NEAR(D({10 + d.x, d.y, 165 + d.z}, eye), 20, 1e-6);
    CHECK_NEAR(D(LegHipsShift({0, 0, 100}, eye, c, kNaN), {0, 0, 0}), 0, 0);   // далеко — без сдвига
    c.air = true; const LegEyePoint e = LegHipsShift({30, 0, 150}, eye, c, kNaN);
    CHECK(150 + e.z <= 170 - 50 + 1e-6);                                        // в воздухе — под плоскость
}
TEST(leg_clamp_quiet_in_roll_and_after_fall_landing) {
    CHECK(LegClampQuiet(0.5, 1.27, 9));  CHECK(LegClampQuiet(1.3, 1.27, 9)); CHECK(!LegClampQuiet(1.5, 1.27, 9));
    CHECK(LegClampQuiet(9, 1.27, 0.2));  CHECK(!LegClampQuiet(9, 1.27, 0.4));
    CHECK(!LegClampQuiet(-1, 1.27, -1));   // событий не было
}
