#include <cmath>
#include "../core/pose_math.hpp"
#include "harness.hpp"
using namespace mevr;

static Vec3 M(Vec3 v) { return {-v.z, v.x, v.y}; }  // оракул: xr -> ue, метры (без масштаба)

TEST(pose_axes_mapping) {
    Vec3 f = XrToUeVec({0, 0, -1}, 100);   // вперёд
    CHECK_NEAR(f.x, 100, 1e-3); CHECK_NEAR(f.y, 0, 1e-3); CHECK_NEAR(f.z, 0, 1e-3);
    Vec3 r = XrToUeVec({1, 0, 0}, 100);    // вправо
    CHECK_NEAR(r.x, 0, 1e-3); CHECK_NEAR(r.y, 100, 1e-3); CHECK_NEAR(r.z, 0, 1e-3);
    Vec3 u = XrToUeVec({0, 1, 0}, 50);     // вверх
    CHECK_NEAR(u.x, 0, 1e-3); CHECK_NEAR(u.y, 0, 1e-3); CHECK_NEAR(u.z, 50, 1e-3);
}
TEST(pose_unit_roundtrip_scale) {
    Vec3 v = XrToUeVec({0.3f, 1.7f, -0.5f}, 52.5f);
    CHECK_NEAR(v.x / 52.5f, 0.5, 1e-5); CHECK_NEAR(v.y / 52.5f, 0.3, 1e-5); CHECK_NEAR(v.z / 52.5f, 1.7, 1e-5);
}
TEST(pose_quaternion_conjugation_property) {
    unsigned s = 7;
    auto rnd = [&] { s = s * 1664525u + 1013904223u; return ((s >> 8) & 0xFFFF) / 32768.f - 1.f; };
    for (int i = 0; i < 200; ++i) {
        Quat q = Normalize({rnd(), rnd(), rnd(), rnd() + 1.5f});
        Vec3 v{rnd(), rnd(), rnd()};
        Vec3 a = Rotate(XrToUeQuat(q), XrToUeVec(v, 1));
        Vec3 b = XrToUeVec(Rotate(q, v), 1);
        CHECK_NEAR(a.x, b.x, 1e-4); CHECK_NEAR(a.y, b.y, 1e-4); CHECK_NEAR(a.z, b.z, 1e-4);
        Quat c = XrToUeQuat(q);
        CHECK_NEAR(c.x * c.x + c.y * c.y + c.z * c.z + c.w * c.w, 1, 1e-4);
    }
}
TEST(pose_identity_quaternion_stays_identity) {
    Quat c = XrToUeQuat({0, 0, 0, 1});
    CHECK_NEAR(c.x, 0, 1e-6); CHECK_NEAR(c.y, 0, 1e-6); CHECK_NEAR(c.z, 0, 1e-6); CHECK_NEAR(c.w, 1, 1e-6);
}
TEST(pose_full_pose_conversion) {
    Pose p; p.p = {0.1f, 1.6f, -0.2f}; p.q = Normalize({0.1f, 0.5f, 0.2f, 0.8f});
    Pose o = XrToUePose(p, 100);
    Vec3 e = M(p.p) * 100.f;
    CHECK_NEAR(o.p.x, e.x, 1e-3); CHECK_NEAR(o.p.y, e.y, 1e-3); CHECK_NEAR(o.p.z, e.z, 1e-3);
    Quat q = XrToUeQuat(p.q);
    CHECK_NEAR(o.q.w, q.w, 1e-6);
}

static void Project(const Mat4& m, Vec3 v, double* nx, double* ny, double* nz, double* w) {
    double c[4];
    const double in[4] = {v.x, v.y, v.z, 1};
    for (int r = 0; r < 4; ++r) { c[r] = 0; for (int k = 0; k < 4; ++k) c[r] += (double)m.m[r][k] * in[k]; }
    *w = c[3]; *nx = c[0] / c[3]; *ny = c[1] / c[3]; *nz = c[2] / c[3];
}
TEST(pose_projection_symmetric_edges_and_depth) {
    EyeFov f{-0.7853982f, 0.7853982f, 0.7853982f, -0.7853982f};
    Mat4 P = ProjectionFromFov(f, 10.f, 1000.f);
    double x, y, z, w;
    Project(P, {100, 0, 100}, &x, &y, &z, &w);  CHECK_NEAR(x, 1, 1e-4); CHECK_NEAR(y, 0, 1e-4); CHECK_NEAR(w, 100, 1e-3);
    Project(P, {-100, 0, 100}, &x, &y, &z, &w); CHECK_NEAR(x, -1, 1e-4);
    Project(P, {0, 100, 100}, &x, &y, &z, &w);  CHECK_NEAR(y, 1, 1e-4);
    Project(P, {0, -100, 100}, &x, &y, &z, &w); CHECK_NEAR(y, -1, 1e-4);
    Project(P, {0, 0, 10}, &x, &y, &z, &w);     CHECK_NEAR(z, 0, 1e-4);
    Project(P, {0, 0, 1000}, &x, &y, &z, &w);   CHECK_NEAR(z, 1, 1e-4);
}
TEST(pose_projection_asymmetric_quest_like_fov) {
    EyeFov f{-0.95f, 0.75f, 0.85f, -0.90f};
    Mat4 P = ProjectionFromFov(f, 10.f, 5000.f);
    double x, y, z, w;
    double z0 = 200;
    Project(P, {(float)(z0 * std::tan(0.75)), 0, (float)z0}, &x, &y, &z, &w);  CHECK_NEAR(x, 1, 1e-4);
    Project(P, {(float)(z0 * std::tan(-0.95)), 0, (float)z0}, &x, &y, &z, &w); CHECK_NEAR(x, -1, 1e-4);
    Project(P, {0, (float)(z0 * std::tan(0.85)), (float)z0}, &x, &y, &z, &w);  CHECK_NEAR(y, 1, 1e-4);
    Project(P, {0, (float)(z0 * std::tan(-0.90)), (float)z0}, &x, &y, &z, &w); CHECK_NEAR(y, -1, 1e-4);
}
TEST(pose_anchor_identity) {
    Pose a; Pose l; l.p = {10, 20, 30}; l.q = QuatYawZ(0.4f);
    Pose w = AnchorToWorld(a, l);
    CHECK_NEAR(w.p.x, 10, 1e-4); CHECK_NEAR(w.p.y, 20, 1e-4); CHECK_NEAR(w.p.z, 30, 1e-4);
    CHECK_NEAR(YawZ(w.q), 0.4, 1e-4);
}
TEST(pose_anchor_yaw_and_translation) {
    Pose a; a.p = {100, 0, 0}; a.q = QuatYawZ(kPi / 2);
    Pose l; l.p = {10, 0, 0};
    Pose w = AnchorToWorld(a, l);
    CHECK_NEAR(w.p.x, 100, 1e-3); CHECK_NEAR(w.p.y, 10, 1e-3); CHECK_NEAR(w.p.z, 0, 1e-3);
    CHECK_NEAR(YawZ(w.q), kPi / 2, 1e-4);
}
