#include "harness.hpp"
#include "../core/menu_quad.hpp"
#include <cmath>

using namespace mevr;

namespace {
constexpr float kT = 1.f;   // fov ±45°: tan = ±1
MenuQuad Q() { MenuQuad q; q.center = {0, 0, -1}; q.yaw = 0; q.width = 1.f; q.height = 0.5f; return q; }
int Project(const MenuQuad& q, Vec3 p, Quat r, QuadVert* o) { return ProjectMenuQuad(q, p, r, -kT, kT, kT, -kT, 0, 0, 1000, 1000, o); }
Quat Roll(float a) { return {0, 0, std::sin(a * 0.5f), std::cos(a * 0.5f)}; }
Quat Yaw(float a) { return {0, std::sin(a * 0.5f), 0, std::cos(a * 0.5f)}; }
}

TEST(menu_quad_facing_head_is_centered_rect_with_matching_uv) {
    QuadVert v[6]; const int n = Project(Q(), {0, 0, 0}, {0, 0, 0, 1}, v);
    CHECK(n == 4);
    // ширина 1 м на 1 м при tan ±1 → 500 px из 1000; высота 250 px; центр (500,500)
    CHECK(std::fabs(v[0].x - 250.f) < 0.01f && std::fabs(v[1].x - 750.f) < 0.01f);
    CHECK(std::fabs(v[0].y - 375.f) < 0.01f && std::fabs(v[3].y - 625.f) < 0.01f);
    CHECK(v[0].u == 0.f && v[0].v == 0.f && v[2].u == 1.f && v[2].v == 1.f);
    CHECK(std::fabs(v[0].rhw - 1.f) < 1e-5f);
}

TEST(menu_quad_head_roll_rotates_projected_rect_world_fixed) {
    QuadVert a[6], b[6];
    Project(Q(), {0, 0, 0}, {0, 0, 0, 1}, a);
    Project(Q(), {0, 0, 0}, Roll(0.5f), b);   // голова накренена, плашка в мире стоит
    CHECK(std::fabs(a[0].y - a[1].y) < 0.01f);   // без крена верхняя кромка горизонтальна
    CHECK(std::fabs(b[0].y - b[1].y) > 50.f);    // с креном — наклонена (billboard остался бы горизонтальным)
}

TEST(menu_quad_head_yaw_off_normal_gives_perspective_not_rect) {
    QuadVert v[6]; const int n = Project(Q(), {0, 0, 0}, Yaw(0.5f), v);   // смотрим вбок
    CHECK(n == 4);
    const float topW = v[1].x - v[0].x, botW = v[2].x - v[3].x;
    CHECK(std::fabs(topW - botW) < 0.01f);   // кромки вертикальны по x при чистом yaw, но…
    CHECK(std::fabs(v[0].rhw - v[1].rhw) > 1e-4f);   // …дальний и ближний края разной глубины: перспектива
}

TEST(menu_quad_behind_head_is_empty_and_partly_behind_is_clipped) {
    QuadVert v[6];
    MenuQuad behind = Q(); behind.center = {0, 0, 2};
    CHECK(Project(behind, {0, 0, 0}, {0, 0, 0, 1}, v) == 0);
    MenuQuad cross = Q(); cross.center = {0, 0, -0.02f}; cross.width = 2.f;   // часть углов перед головой, часть позади ближней плоскости
    const int n = Project(cross, {0, 0, 0}, {0, 0, 0, 1}, v);
    CHECK(n == 0 || n >= 3);
    for (int i = 0; i < n; ++i) CHECK(std::isfinite(v[i].x) && std::isfinite(v[i].y) && v[i].rhw > 0.f);
    // плоскость плашки перпендикулярна оси, все углы на z = -0.02 (< nearZ): целиком отсечена
    CHECK(n == 0);
    MenuQuad slant = Q(); slant.center = {0, 0, -0.5f}; slant.yaw = 1.2f; slant.width = 3.f;   // сильно повёрнута: один край близко, другой далеко/позади
    const int m = Project(slant, {0, 0, 0}, {0, 0, 0, 1}, v);
    CHECK(m >= 3);
    for (int i = 0; i < m; ++i) CHECK(std::isfinite(v[i].x) && v[i].rhw > 0.f);
}

TEST(menu_quad_corners_match_pointer_plane_axes) {
    MenuQuad q = Q(); q.yaw = 0.7f;
    Vec3 p[4]; float uv[4][2]; MenuQuadCorners(q, p, uv);
    const Quat r{0, std::sin(0.35f), 0, std::cos(0.35f)};   // как в host: Quat{0, sin(yaw/2), 0, cos(yaw/2)}
    const Vec3 ex = Rotate(r, {1, 0, 0}), ey = Rotate(r, {0, 1, 0});
    const Vec3 right = p[1] - p[0], down = p[3] - p[0];
    CHECK(std::fabs(right.x - ex.x * q.width) < 1e-5f && std::fabs(right.z - ex.z * q.width) < 1e-5f);
    CHECK(std::fabs(down.y + ey.y * q.height) < 1e-5f);   // v растёт вниз
}

TEST(menu_quad_invalid_inputs_give_zero) {
    QuadVert v[6];
    CHECK(ProjectMenuQuad(Q(), {0, 0, 0}, {0, 0, 0, 1}, 1.f, 1.f, 1.f, -1.f, 0, 0, 1000, 1000, v) == 0);   // tanR == tanL
    CHECK(ProjectMenuQuad(Q(), {0, 0, 0}, {0, 0, 0, 1}, -1.f, 1.f, 1.f, -1.f, 0, 0, 0, 1000, v) == 0);
}

TEST(menu_quad_ray_hit_matches_uv_and_misses_outside) {
    MenuQuad q = Q(); q.yaw = 0.f;   // центр (0,0,-1), ширина 1, высота 0.5, нормаль +Z
    float u = 0, v = 0; Vec3 h;
    CHECK(RayHitMenuQuad(q, {0, 0, 0}, {0, 0, -1}, u, v, h));
    CHECK(std::fabs(u - 0.5f) < 1e-5f && std::fabs(v - 0.5f) < 1e-5f);
    CHECK(RayHitMenuQuad(q, {0.5f, 0.25f, 0}, {0, 0, -1}, u, v, h));   // верхний правый угол
    CHECK(std::fabs(u - 1.f) < 1e-4f && std::fabs(v - 0.f) < 1e-4f);
    CHECK(!RayHitMenuQuad(q, {0.6f, 0, 0}, {0, 0, -1}, u, v, h));
    CHECK(!RayHitMenuQuad(q, {0, 0, 0}, {0, 0, 1}, u, v, h));   // за спиной
}

TEST(menu_quad_project_point_matches_quad_center_and_rejects_behind) {
    QuadVert p;
    CHECK(ProjectPointToEye({0, 0, -1}, {0, 0, 0}, {0, 0, 0, 1}, -1, 1, 1, -1, 0, 0, 1000, 1000, p));
    CHECK(std::fabs(p.x - 500.f) < 1e-3f && std::fabs(p.y - 500.f) < 1e-3f && std::fabs(p.rhw - 1.f) < 1e-5f);
    CHECK(!ProjectPointToEye({0, 0, 1}, {0, 0, 0}, {0, 0, 0, 1}, -1, 1, 1, -1, 0, 0, 1000, 1000, p));
}
