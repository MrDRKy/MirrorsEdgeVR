#include "harness.hpp"
#include "../core/nav_arrow.hpp"
#include <algorithm>
#include <cmath>

using namespace mevr;

namespace {
const float kD = 3.14159265f / 180.f;
Vec3 Centroid(const NavArrowShape& s, int a, int n) { Vec3 c; for (int i = a; i < a + n; ++i) c = c + s.v[i]; return c * (1.f / n); }
}

TEST(nav_arrow_key_defaults_on_and_last_line_wins) {
    CHECK(NavArrowOnBFromLive(""));
    CHECK(!NavArrowOnBFromLive("nav.arrowOnB = 0\n"));
    CHECK(!NavArrowOnBFromLive("loco.turnMax = 3\r\nnav.arrowOnB=false\r\n"));
    CHECK(NavArrowOnBFromLive("nav.arrowOnB = 0\nnav.arrowOnB = 1\n"));
    CHECK(NavArrowOnBFromLive("nav.arrowOnB = true"));
    CHECK(NavArrowOnBFromLive("nav.arrowOnBx = 0\n"));        // другой ключ
    CHECK(NavArrowOnBFromLive("nav.arrowOnB = abc\n"));       // мусор — умолчание
    CHECK(!NavArrowOnBFromLive("  nav.arrowOnB = 0  \n"));
    CHECK(!NavArrowOnBFromLive("\xEF\xBB\xBFnav.arrowOnB = 0\n"));   // BOM в начале файла
}

TEST(nav_arrow_pick_nearest_like_get_look_at_point) {
    const float pl[3] = {0.f, 0.f, 0.f};
    const float pts[] = {1000.f, 0.f, 0.f, -300.f, 0.f, 100.f, 0.f, std::nanf(""), 0.f, 200000.f, 0.f, 0.f};
    CHECK(NavPickNearest(pl, pts, 4) == 1);
    CHECK(NavPickNearest(pl, pts, 0) == -1);
    CHECK(NavPickNearest(pl, nullptr, 3) == -1);
    const float far1[] = {200000.f, 0.f, 0.f};
    CHECK(NavPickNearest(pl, far1, 1) == -1);                 // дальше 100000 uu — как в UC
    const float tie[] = {0.f, 500.f, 0.f, 0.f, -500.f, 0.f};
    CHECK(NavPickNearest(pl, tie, 2) == 0);                   // при равенстве — первая
}

TEST(nav_arrow_timer_shows_while_held_plus_hold_after_with_fade) {
    NavArrowTimer t;
    CHECK(t.Step(false, true, 0.01f) == 0.f);
    CHECK(!t.wanted());
    t.Step(true, true, 0.05f);
    CHECK(t.pressed);
    CHECK_NEAR(t.alpha, 0.05f / 0.15f, 1e-4);
    t.Step(true, true, 0.05f); CHECK(!t.pressed);
    t.Step(true, true, 0.1f);
    CHECK_NEAR(t.alpha, 1.f, 1e-6);
    float tt = 0.f;
    while (tt < 2.4f) { t.Step(false, true, 0.1f); tt += 0.1f; }
    CHECK_NEAR(t.alpha, 1.f, 1e-6);                          // 2.4 с после отпускания — ещё видна
    CHECK(t.wanted());
    t.Step(false, true, 0.2f);                                // 2.6 с — гаснет
    CHECK(!t.wanted());
    CHECK(t.alpha < 1.f);
    t.Step(false, true, 0.2f);
    CHECK(t.alpha == 0.f);
}

TEST(nav_arrow_timer_no_point_stays_hidden_and_press_edge_reported) {
    NavArrowTimer t;
    t.Step(true, false, 0.05f);
    CHECK(t.pressed);
    CHECK(t.alpha == 0.f);
    t.Step(true, true, 0.3f);
    CHECK_NEAR(t.alpha, 1.f, 1e-6);
    t.Step(true, false, 0.05f);                               // цель пропала — гаснет даже при зажатой B
    CHECK(t.alpha < 1.f);
    t.Step(false, false, -1.f);                               // кривой dt не ломает
    CHECK(std::isfinite(t.alpha));
}

TEST(nav_arrow_rel_yaw_sign_right_positive) {
    float y = 0.f;
    CHECK(NavRelYaw({0, 0, 170}, {1, 0, 0}, {0, 500, 0}, &y));
    CHECK_NEAR(y, 90.f * kD, 1e-4);                           // цель справа (+Y)
    CHECK(NavRelYaw({0, 0, 170}, {1, 0, -0.5f}, {500, -500, 900}, &y));
    CHECK_NEAR(y, -45.f * kD, 1e-4);                          // наклон головы и высота цели не влияют
    CHECK(!NavRelYaw({0, 0, 0}, {0, 0, 1}, {500, 0, 0}, &y)); // взгляд вертикально
    CHECK(!NavRelYaw({0, 0, 0}, {1, 0, 0}, {0, 0, 900}, &y)); // цель над головой
}

TEST(nav_arrow_shape_ahead_flat_at_chest_short_when_centered) {
    const NavArrowShape s = NavArrowBuild({0, 0, 170}, {1, 0, -0.3f}, {5000, 100, 0}, 100.f, 0.5f);
    CHECK(s.ok && !s.edge);
    CHECK(s.chevronCount == 1 && s.triangleCount == 10 && s.vertexCount == 30);   // 08.12 (2): один цельный наконечник
    CHECK(s.tip.x > 80.f);                                            // острие впереди центра 80 см
    float minX = s.v[0].x, maxX = s.v[0].x, minY = s.v[0].y, maxY = s.v[0].y;
    for (int i = 0; i < s.vertexCount; ++i) {
        minX = std::min(minX, s.v[i].x); maxX = std::max(maxX, s.v[i].x);
        minY = std::min(minY, s.v[i].y); maxY = std::max(maxY, s.v[i].y);
        CHECK(std::isfinite(s.brightness[i]) && std::isfinite(s.alpha[i]));
    }
    CHECK(maxX - minX < 25.f * 0.6f + 0.5f);                         // не длиннее прежней центрированной стрелки
    CHECK(maxY - minY < 25.f * 0.6f + 0.5f);                         // и не шире её головы
    CHECK(maxX - minX > 25.f * 0.6f * 0.75f);                        // 08.12: не съёжилась (0.025L шевроны не было видно)
    CHECK(maxY - minY > 25.f * 0.6f * 0.55f);
    float minZ = s.v[0].z, maxZ = s.v[0].z;
    for (int i = 0; i < s.vertexCount; ++i) { minZ = std::min(minZ, s.v[i].z); maxZ = std::max(maxZ, s.v[i].z); }
    CHECK(maxZ - minZ < 25.f * 0.6f * 0.07f + 0.01f);                 // 08.12 (3): горизонтальна — острие не выше хвоста (не «вверх»)
    CHECK_NEAR(s.chevronAlpha[0], 1.f, 1e-6);
    // 08.12 (2): верхняя грань — два последних треугольника, яркость 1; стенки темнее (объём без наложений брусков)
    for (int i = 0; i < 24; ++i) CHECK(s.brightness[i] < 0.9f);
    for (int i = 24; i < 30; ++i) CHECK_NEAR(s.brightness[i], 1.f, 1e-6);
}

TEST(nav_arrow_shape_right_target_points_right_full_length) {
    const NavArrowShape s = NavArrowBuild({0, 0, 170}, {1, 0, 0}, {0, 3000, 170}, 100.f, 0.5f);
    CHECK(s.ok && !s.edge);
    const Vec3 c = Centroid(s, 0, s.vertexCount);
    CHECK_NEAR(c.x, 80.f, 3.0);                                       // центр прямо по взгляду
    CHECK(s.tip.y > 8.f && std::fabs(s.tip.x - 80.f) < 1e-2f);        // острие вправо (+Y): 0.38 длины от центра (шевроны)
    CHECK(std::fabs(s.tip.y - c.y) > 8.f);
}

TEST(nav_arrow_shape_behind_target_clamped_to_view_edge) {
    const float edge = 30.f * kD;
    const NavArrowShape s = NavArrowBuild({0, 0, 170}, {1, 0, 0}, {-3000, -200, 170}, 100.f, edge);   // за спиной слева
    CHECK(s.ok && s.edge);
    CHECK(s.relYaw < -100.f * kD);
    const Vec3 c = Centroid(s, 0, s.vertexCount);                       // центр шевронов ~ центр стрелки
    const float posYaw = std::atan2(c.y, c.x);
    CHECK(posYaw < -20.f * kD && posYaw > -40.f * kD);                // у левого края
    CHECK(s.tip.y < c.y - 5.f);                                       // острие влево (в сторону поворота)
    const NavArrowShape r = NavArrowBuild({0, 0, 170}, {1, 0, 0}, {-3000, 200, 170}, 100.f, edge);
    CHECK(r.ok && r.edge && r.tip.y > 0.f);                           // за спиной справа — вправо
}

TEST(nav_arrow_shape_scales_with_uu_per_meter_and_rejects_bad_input) {
    const NavArrowShape a = NavArrowBuild({0, 0, 0}, {1, 0, 0}, {0, 3000, 0}, 50.f, 0.5f);
    CHECK(a.ok);
    CHECK_NEAR(Centroid(a, 0, a.vertexCount).x, 40.f, 2.0);
    CHECK(a.tip.z < -15.f && a.tip.z > -19.f);   // 0.35 м ниже глаз при 50 uu/м
    const NavArrowShape b = NavArrowBuild({0, 0, 0}, {0, 0, 1}, {0, 3000, 0}, 100.f, 0.5f);
    CHECK(!b.ok);
    const NavArrowShape c = NavArrowBuild({0, 0, 0}, {1, 0, 0}, {std::nanf(""), 0, 0}, 100.f, 0.5f);
    CHECK(!c.ok);
}

TEST(nav_arrow_edge_yaw_from_fov) {
    CHECK_NEAR(NavEdgeYaw(1.f), 0.65f * 45.f * kD, 1e-4);
    CHECK_NEAR(NavEdgeYaw(std::nanf("")), 0.65f * 45.f * kD, 1e-4);
    CHECK(NavEdgeYaw(100.f) <= 1.2f);
}
