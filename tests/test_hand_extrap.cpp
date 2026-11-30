// C1 спеки ME_HAND_POSE_FRESHNESS_2026_11_21: экстраполяция поз голова/кисти до момента показа.
#include "harness.hpp"
#include "../core/hand_extrap.hpp"
#include <cmath>
#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

using namespace mevr;

namespace {
Vec3 V(double x, double y, double z) { return {float(x), float(y), float(z)}; }
Pose P(double x, double y, double z) { Pose p; p.p = V(x, y, z); return p; }
bool near3(Vec3 a, Vec3 b, double eps) { return std::fabs(a.x - b.x) <= eps && std::fabs(a.y - b.y) <= eps && std::fabs(a.z - b.z) <= eps; }
}  // namespace

TEST(handextrap_stationary_pose_not_shifted) {
    PoseExtrapolator e;
    e.Feed(P(1, 2, 3), 1000, 10);
    e.Feed(P(1, 2, 3), 1014, 11);
    const auto r = e.Apply(1020, true);
    CHECK(r.shifted == false);
    CHECK(near3(r.pose.p, V(1, 2, 3), 1e-6));
}

TEST(handextrap_single_sample_no_shift) {
    PoseExtrapolator e;
    e.Feed(P(.5f, .5f, .5f), 1000, 10);
    const auto r = e.Apply(1030, true);
    CHECK(r.shifted == false);
    CHECK(near3(r.pose.p, V(.5f, .5f, .5f), 1e-6));
}

TEST(handextrap_constant_velocity_shifts_exactly) {
    PoseExtrapolator e;
    e.Feed(P(0, 0, 0), 1000, 10);
    e.Feed(P(0.14f, 0, 0), 1014, 11);   // 10 м/с по X — выше клампа 8: скорость режется до 8
    const auto r = e.Apply(1014, true);  // now == stamp: dt = bias 13 мс
    CHECK(r.shifted);
    CHECK_NEAR(r.dtMs, 13.0, 1e-9);
    CHECK_NEAR(r.pose.p.x, 0.14 + 8.0 * 0.013, 1e-5);   // кламп скорости
    CHECK_NEAR(r.pose.p.y, 0.0, 1e-6);
}

TEST(handextrap_velocity_below_cap_not_clamped) {
    PoseExtrapolator e;
    e.Feed(P(0, 0, 0), 1000, 10);
    e.Feed(P(0.056f, 0, 0), 1014, 11);   // 4 м/с
    const auto r = e.Apply(1028, true);   // dt = 14 + 13 = 27 мс
    CHECK(r.shifted);
    CHECK_NEAR(r.dtMs, 27.0, 1e-9);
    CHECK_NEAR(r.pose.p.x, 0.056 + 4.0 * 0.027, 1e-5);
}

TEST(handextrap_dt_clamped_to_ceiling) {
    PoseExtrapolator e;
    e.Feed(P(0, 0, 0), 1000, 10);
    e.Feed(P(0.028f, 0, 0), 1014, 11);   // 2 м/с
    const auto r = e.Apply(1200, true);   // возраст 186 мс → dt обязан упасть до 50 мс
    CHECK(r.shifted);
    CHECK_NEAR(r.dtMs, 50.0, 1e-9);
    CHECK_NEAR(r.pose.p.x, 0.028 + 2.0 * 0.050, 1e-5);
}

TEST(handextrap_disabled_returns_last_pose) {
    PoseExtrapolator e;
    e.Feed(P(0, 0, 0), 1000, 10);
    e.Feed(P(0.056f, 0, 0), 1014, 11);
    const auto r = e.Apply(1028, false);
    CHECK(r.shifted == false);
    CHECK_NEAR(r.pose.p.x, 0.056, 1e-6);
}

TEST(handextrap_stale_sample_gap_drops_velocity) {
    PoseExtrapolator e;
    e.Feed(P(0, 0, 0), 1000, 10);
    e.Feed(P(0.056f, 0, 0), 1014, 11);   // скорость 4 м/с
    e.Feed(P(0.056f, 0, 0), 1300, 12);   // зазор 286 мс (> maxSampleDtMs) — скорость сброшена
    CHECK(e.hasVelocity() == false);
    const auto r = e.Apply(1310, true);
    CHECK(r.shifted == false);
    CHECK_NEAR(r.pose.p.x, 0.056, 1e-6);
}

TEST(handextrap_duplicate_frame_ignored) {
    PoseExtrapolator e;
    e.Feed(P(0, 0, 0), 1000, 10);
    e.Feed(P(0.028f, 0, 0), 1014, 11);
    e.Feed(P(9, 9, 9), 1028, 11);        // тот же frame_id — дубль, не сэмпл
    const auto r = e.Apply(1028, true);   // dt = 14 + 13
    CHECK_NEAR(r.pose.p.x, 0.028 + 2.0 * 0.027, 1e-5);  // скорость 2 м/с жива
    CHECK(e.lastStamp() == 1014);
}

TEST(handextrap_backward_time_not_extrapolated) {
    PoseExtrapolator e;
    e.Feed(P(0, 0, 0), 1000, 10);
    e.Feed(P(0.028f, 0, 0), 1014, 11);
    const auto r = e.Apply(1000, true);   // now раньше сэмпла: dt <= 0 — без доводки
    CHECK(r.shifted == false);
    CHECK_NEAR(r.pose.p.x, 0.028, 1e-6);
}

TEST(handextrap_rotation_extrapolated_with_cap) {
    PoseExtrapolator e;
    // 90° вокруг Y за 14 мс ≈ 111 рад/с — выше капа 30: доводка по капу
    const float a = float(M_PI / 2) * 0.5f;
    const Quat q1 = FromAxisAngle(V(0, 1, 0), -a), q2 = FromAxisAngle(V(0, 1, 0), a);
    Pose s1; s1.q = q1;
    Pose s2; s2.q = q2;
    e.Feed(s1, 1000, 10);
    e.Feed(s2, 1014, 11);
    const auto r = e.Apply(1014, true);   // dt = 13 мс
    CHECK(r.shifted);
    // ожидаемый довод: 30 рад/с * 0.013 = 0.39 рад вокруг +Y поверх q2
    const Quat want = Mul(FromAxisAngle(V(0, 1, 0), 0.39f), q2);
    const Quat got = r.pose.q;
    auto dot = want.x * got.x + want.y * got.y + want.z * got.z + want.w * got.w;
    if (dot < 0) dot = -dot;
    CHECK(dot > 0.9999f);
    // delta применяет тот же поворот к лучам aim
    const Vec3 aimIn = V(0, 0, -1);
    const Vec3 aimRot = Rotate(r.delta, aimIn);
    CHECK_NEAR(aimRot.x, Rotate(FromAxisAngle(V(0, 1, 0), 0.39f), aimIn).x, 1e-5);
    CHECK_NEAR(aimRot.z, Rotate(FromAxisAngle(V(0, 1, 0), 0.39f), aimIn).z, 1e-5);
}

TEST(handextrap_reset_clears_state) {
    PoseExtrapolator e;
    e.Feed(P(0, 0, 0), 1000, 10);
    e.Feed(P(0.028f, 0, 0), 1014, 11);
    e.Reset();
    CHECK(e.hasVelocity() == false);
    const auto r = e.Apply(1028, true);
    CHECK(r.shifted == false);
}
