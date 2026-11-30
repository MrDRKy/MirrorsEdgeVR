#include "harness.hpp"
#include "../core/weapon_aim.hpp"
#include "../core/weapon_hold.hpp"
#include <cmath>
namespace {
using mevr::arm::V3;
float Ang(V3 a, V3 b) { return mevr::AngleBetweenDeg(a, b); }
V3 Mix(V3 f, V3 n, V3 s, V3 local) { return f * local.x + n * local.y + s * local.z; }
}
TEST(rotator_axes_identity_and_yaw) {
    auto a = mevr::RotatorAxes(0, 0, 0); CHECK(std::fabs(a.x.x - 1) < 1e-5f); CHECK(std::fabs(a.y.y - 1) < 1e-5f); CHECK(std::fabs(a.z.z - 1) < 1e-5f);
    auto b = mevr::RotatorAxes(0, 16384, 0);   // yaw +90°: X смотрит в +Y
    CHECK(std::fabs(b.x.y - 1) < 1e-4f); CHECK(std::fabs(b.x.x) < 1e-4f);
    auto c = mevr::RotatorAxes(16384, 0, 0);   // pitch +90°: X смотрит вверх
    CHECK(std::fabs(c.x.z - 1) < 1e-4f);
}
TEST(barrel_direction_axis_signs_and_nearest) {
    auto a = mevr::RotatorAxes(0, 0, 0);
    CHECK(mevr::BarrelDirection(a, 0).x > 0.99f); CHECK(mevr::BarrelDirection(a, 1).x < -0.99f);
    CHECK(mevr::BarrelDirection(a, 2).y > 0.99f); CHECK(mevr::BarrelDirection(a, 5).z < -0.99f);
    CHECK(mevr::NearestAxis(a, V3{1, 0.2f, 0.3f}) == 0); CHECK(mevr::NearestAxis(a, V3{-1, 0, 0.1f}) == 1); CHECK(mevr::NearestAxis(a, V3{0.1f, -1, 0}) == 3);
}
TEST(dir_to_rotator_roundtrips_through_axes) {
    const V3 d = mevr::arm::Norm(V3{0.3f, -0.8f, 0.5f}); int r[3]; mevr::DirToRotatorUnits(d, r);
    const auto a = mevr::RotatorAxes(r[0], r[1], r[2]); CHECK(Ang(a.x, d) < 0.05f);
}
TEST(barrel_fit_aligns_barrel_with_aim_and_is_pose_independent) {
    using namespace mevr::arm;
    const V3 local = Norm(V3{0.9f, 0.3f, -0.2f});   // ствол в осях кисти: не совпадает с лучом контроллера
    mevr::BarrelFit fit;
    V3 f0, n0, s0;
    for (int i = 0; i < 40; ++i) {   // кисть вертится, ствол жёстко с ней, луч контроллера — по оси кисти до подгонки
        const float t = 0.07f * i; V3 f = Norm(V3{std::cos(t), std::sin(t) * 0.5f, 0.3f * std::sin(2 * t)}), up{0, 0, 1};
        V3 n = Norm(up - f * Dot(up, f)); V3 s = Norm(Cross(f, n)); if (i == 0) { f0 = f; n0 = n; s0 = s; }
        const V3 barrel = Mix(f, n, s, local), aim = f;
        fit.Add(barrel, aim, f, n);
    }
    float r[3]; fit.Result(r);
    for (int i : {0, 17, 39}) {   // после подгонки ствол совпадает с лучом контроллера в любой позе
        const float t = 0.07f * i; V3 f = Norm(V3{std::cos(t), std::sin(t) * 0.5f, 0.3f * std::sin(2 * t)}), up{0, 0, 1};
        V3 n = Norm(up - f * Dot(up, f)); V3 s = Norm(Cross(f, n)); const V3 aim = f;
        V3 f2 = f, n2 = n; mevr::ApplyLocalRotation(f2, n2, r); const V3 s2 = Norm(Cross(f2, n2));
        const V3 barrel2 = Mix(f2, n2, s2, local);
        CHECK(Ang(barrel2, aim) < 0.5f);
    }
    (void)f0; (void)n0; (void)s0;
}
TEST(frame_fit_aligns_barrel_and_roll_with_controller_pose_independent) {
    using namespace mevr::arm;
    // ствол и верх оружия жёстко в осях кисти; оружие повёрнуто в руке не по контроллеру (в т.ч. крен 90°)
    const V3 localB = Norm(V3{0.9f, 0.3f, -0.2f}); const V3 localU0 = Norm(V3{-0.1f, 0.2f, 0.95f});
    const V3 localU = Norm(localU0 - localB * Dot(localU0, localB));
    mevr::FrameFit fit; const V3 wz{0, 0, 1};
    auto frame = [&](int i, V3& f, V3& n, V3& cu) { const float t = 0.07f * i; f = Norm(V3{std::cos(t), std::sin(t) * 0.5f, 0.1f * std::sin(2 * t)});
        n = Norm(Cross(wz, f)); cu = Norm(Cross(f, n)); };   // ладонь горизонтальна (смотрит вбок), Cross(луч, ладонь) = ±верх
    for (int i = 0; i < 40; ++i) { V3 f, n, cu; frame(i, f, n, cu); const V3 s = Norm(Cross(f, n));
        fit.Add(Mix(f, n, s, localB), Mix(f, n, s, localU), f, cu, f, n, wz); }
    float r[3]; fit.Result(r);
    for (int i : {0, 17, 39}) { V3 f, n, cu; frame(i, f, n, cu); if (Dot(cu, wz) < 0) cu = cu * -1.f;
        V3 f2 = f, n2 = n; mevr::ApplyLocalRotation(f2, n2, r); const V3 s2 = Norm(Cross(f2, n2));
        const V3 b2 = Mix(f2, n2, s2, localB), u2 = Mix(f2, n2, s2, localU);
        CHECK(Ang(b2, f) < 0.5f);                                  // ствол по лучу контроллера
        const V3 cuo = Norm(cu - f * Dot(cu, f));
        CHECK(Ang(Norm(u2 - b2 * Dot(u2, b2)), cuo) < 1.0f); }     // верх оружия по верху контроллера (крен)
}
TEST(barrel_fit_zero_when_aligned_and_clamped_when_huge) {
    using namespace mevr::arm;
    mevr::BarrelFit fit; const V3 f{1, 0, 0}, n{0, 0, 1};
    for (int i = 0; i < 10; ++i) fit.Add(f, f, f, n);
    float r[3]; fit.Result(r); CHECK(std::fabs(r[0]) + std::fabs(r[1]) + std::fabs(r[2]) < 1e-5f);
    mevr::BarrelFit big; for (int i = 0; i < 10; ++i) big.Add(V3{-1, 0.001f, 0}, f, f, n);   // почти противоположные направления
    big.Result(r); const float l = std::sqrt(r[0] * r[0] + r[1] * r[1] + r[2] * r[2]); CHECK(l <= 60.f * 0.0174533f + 1e-4f);
}
TEST(pistol_fingers_trigger_stages_rest_touch_pull) {
    mevr::PistolFingers f;
    for (int i = 0; i < 100; ++i) f.StepA(1.0 / 72, 0.f, 0.f); const float rest = f.chain[3];
    for (int i = 0; i < 100; ++i) f.StepA(1.0 / 72, 0.f, 0.06f); const float touch = f.chain[3];
    for (int i = 0; i < 100; ++i) f.StepA(1.0 / 72, 0.f, 0.5f); const float half = f.chain[3];
    for (int i = 0; i < 100; ++i) f.StepA(1.0 / 72, 0.f, 1.0f); const float full = f.chain[3];
    CHECK(rest < 0.2f); CHECK(touch > rest + 0.2f); CHECK(touch < half); CHECK(half < full); CHECK(full > 0.8f);
}
