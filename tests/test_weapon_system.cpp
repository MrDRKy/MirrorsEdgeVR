#include "harness.hpp"
#include "../core/weapon_weight.hpp"
#include "../core/weapon_grip.hpp"
#include "../core/weapon_recoil.hpp"
#include <cmath>
using namespace mevr;
using namespace mevr::wpn;
TEST(twohand_barrel_zone_respects_valid_geometry_and_endpoints) {
    CHECK_NEAR(SupportDistanceToBarrelCm({30, 4, 0}, {0, 0, 0}, {50, 0, 0}), 4.0, 1e-6);
    CHECK_NEAR(SupportDistanceToBarrelCm({50, 0, 0}, {0, 0, 0}, {50, 0, 0}), 9.0, 1e-6);
    CHECK(SupportDistanceToBarrelCm({1, 0, 0}, {0, 0, 0}, {0, 0, 0}) > 1e6);
    CHECK(SupportDistanceToBarrelCm({NAN, 0, 0}, {0, 0, 0}, {50, 0, 0}) > 1e6);
}
namespace {
const double dt = 1.0 / 72;
Pose P(double x, double y, double z, Q r = Q{}) { return Pose{{x, y, z}, r}; }
}

// ---- вес
TEST(weight_table_matches_tf2vr) {
    CHECK(WeightFor(WeaponClass::Light).posTau == 0.04 && WeightFor(WeaponClass::Light).rotTau == 0.06);
    CHECK(WeightFor(WeaponClass::Medium).posTau == 0.065 && WeightFor(WeaponClass::Medium).rotTau == 0.09);
    CHECK(WeightFor(WeaponClass::Heavy).posTau == 0.09 && WeightFor(WeaponClass::Heavy).rotTau == 0.13);
}
TEST(weight_classify_names) {
    CHECK(ClassifyWeapon("mp_weapon_wingman") == WeaponClass::Light);
    CHECK(ClassifyWeapon("mp_weapon_pdw") == WeaponClass::Light);
    CHECK(ClassifyWeapon("mp_weapon_lstar") == WeaponClass::Heavy);
    CHECK(ClassifyWeapon("mp_weapon_defender") == WeaponClass::Heavy);
    CHECK(ClassifyWeapon("mp_weapon_rspn101") == WeaponClass::Medium);
    CHECK(ClassifyWeapon("TdWeapon_Pistol_Colt1911") == WeaponClass::Light);
    CHECK(ClassifyWeapon("TdWeapon_Heavy") == WeaponClass::Heavy);
    CHECK(ClassifyWeapon("TdWeapon_Light") == WeaponClass::Medium);
    CHECK(ClassifyWeapon("???") == WeaponClass::Medium);
}
TEST(weight_first_sample_snaps_then_follows_with_lag) {
    WeaponSmoother s; s.cls = WeaponClass::Heavy;
    auto a = s.Step(dt, P(0, 0, 0), false); CHECK(a.pos.x == 0);
    auto b = s.Step(dt, P(1, 0, 0), false); CHECK(b.pos.x > 0 && b.pos.x < 0.5);
    for (int i = 0; i < 200; ++i) b = s.Step(dt, P(1, 0, 0), false);
    CHECK(std::fabs(b.pos.x - 1) < 1e-3);
}
TEST(weight_heavier_lags_more) {
    WeaponSmoother l, h; l.cls = WeaponClass::Light; h.cls = WeaponClass::Heavy;
    l.Step(dt, P(0, 0, 0), false); h.Step(dt, P(0, 0, 0), false);
    Pose a, b; for (int i = 0; i < 4; ++i) { a = l.Step(dt, P(1, 0, 0), false); b = h.Step(dt, P(1, 0, 0), false); }
    CHECK(a.pos.x > b.pos.x);
}
TEST(weight_frame_rate_independent) {
    WeaponSmoother a, b; a.cls = b.cls = WeaponClass::Medium;
    a.Step(0.01, P(0, 0, 0), false); b.Step(0.01, P(0, 0, 0), false);
    Pose x = a.Step(0.02, P(1, 0, 0), false);
    b.Step(0.01, P(1, 0, 0), false); Pose y = b.Step(0.01, P(1, 0, 0), false);
    CHECK(std::fabs(x.pos.x - y.pos.x) < 1e-9);
}
TEST(weight_two_hand_makes_rotation_stiffer) {
    Q r = AxisAngle({0, 0, 1}, 1.0);
    WeaponSmoother one, two; one.cls = two.cls = WeaponClass::Medium;
    one.Step(dt, P(0, 0, 0), false); two.Step(dt, P(0, 0, 0), true);
    Pose a = one.Step(dt, P(0, 0, 0, r), false), b = two.Step(dt, P(0, 0, 0, r), true);
    CHECK(AngleDeg(b.rot, r) < AngleDeg(a.rot, r));
}
TEST(weight_reset_disabled_and_strength) {
    WeaponSmoother s; s.cls = WeaponClass::Heavy; s.Step(dt, P(0, 0, 0), false);
    CHECK(s.Step(dt, P(1, 0, 0), false, true).pos.x == 1);      // reset
    s.enabled = false; CHECK(s.Step(dt, P(2, 0, 0), false).pos.x == 2);
    s.enabled = true; s.strength = 0; s.Step(dt, P(0, 0, 0), false, true);
    CHECK(s.Step(dt, P(5, 0, 0), false).pos.x == 5);            // strength 0 = без сглаживания
}
TEST(weight_survives_garbage) {
    WeaponSmoother s; s.Step(dt, P(1, 2, 3), false);
    Pose keep = s.Current();
    s.Step(dt, P(NAN, 0, 0), false); s.Step(NAN, P(1, 1, 1), false); s.Step(-1.0, P(9, 9, 9), false); s.Step(0.0, P(9, 9, 9), false);
    CHECK(std::isfinite(s.Current().pos.x)); CHECK(s.Current().pos.x == keep.pos.x);
    double n = s.Current().rot.w * s.Current().rot.w + s.Current().rot.x * s.Current().rot.x + s.Current().rot.y * s.Current().rot.y + s.Current().rot.z * s.Current().rot.z;
    CHECK(std::fabs(n - 1) < 1e-9);
}
TEST(weight_rotation_stays_unit_and_converges) {
    WeaponSmoother s; s.cls = WeaponClass::Heavy; s.Step(dt, P(0, 0, 0), false);
    Q tgt = AxisAngle({1, 1, 0}, 2.5);
    Pose p; for (int i = 0; i < 300; ++i) { p = s.Step(dt, Pose{{0, 0, 0}, tgt}, false); double n = p.rot.w * p.rot.w + p.rot.x * p.rot.x + p.rot.y * p.rot.y + p.rot.z * p.rot.z; CHECK(std::fabs(n - 1) < 1e-9); }
    CHECK(AngleDeg(p.rot, tgt) < 0.1);
}

// ---- вторая рука
namespace {
SupportIn In(double dist, double grip, double d = dt) { SupportIn i; i.dt = d; i.dist = dist; i.grip = grip; return i; }
SupportOut Run(SupportGrip& g, int n, double dist, double grip) { SupportOut o; for (int i = 0; i < n; ++i) o = g.Step(In(dist, grip)); return o; }
}
TEST(grip_enter_requires_range_and_grip) {
    SupportGrip g; g.p.mode = GripMode::Hold;
    CHECK(Run(g, 20, 0.5, 1.0).state == SupportState::Idle);          // далеко
    g.Reset(); CHECK(Run(g, 20, 0.05, 0.0).state == SupportState::Idle);   // рядом, но без грипа
    g.Reset(); auto o = Run(g, 2, 0.05, 1.0); CHECK(o.state == SupportState::Joining);
    o = Run(g, 30, 0.05, 1.0); CHECK(o.state == SupportState::Held && o.w > 0.99 && o.twoHanded);
}
TEST(grip_blend_in_is_gradual_no_jump) {
    SupportGrip g; g.p.mode = GripMode::Hold; double prev = 0, maxStep = 0;
    for (int i = 0; i < 40; ++i) { auto o = g.Step(In(0.05, 1.0)); maxStep = std::max(maxStep, o.w - prev); prev = o.w; }
    CHECK(prev > 0.99); CHECK(maxStep < 0.35);
}
TEST(grip_hold_releases_with_blend_out) {
    SupportGrip g; g.p.mode = GripMode::Hold; Run(g, 40, 0.05, 1.0);
    auto o = g.Step(In(0.05, 0.0)); CHECK(o.state == SupportState::Leaving && o.w > 0.9);
    o = Run(g, 40, 0.05, 0.0); CHECK(o.state == SupportState::Idle && o.w == 0);
}
TEST(grip_exit_by_distance_has_hysteresis_and_time) {
    SupportGrip g; g.p.mode = GripMode::Hold; Run(g, 40, 0.05, 1.0);
    auto o = Run(g, 5, 0.15, 1.0); CHECK(o.state == SupportState::Held);     // между enter и exit — держим
    o = Run(g, 5, 0.30, 1.0); CHECK(o.state == SupportState::Held);          // дальше exit, но меньше exitTime
    o = Run(g, 30, 0.30, 1.0); CHECK(o.state == SupportState::Leaving || o.state == SupportState::Idle);
    SupportGrip g2; g2.p.mode = GripMode::Hold; Run(g2, 40, 0.05, 1.0);
    for (int i = 0; i < 6; ++i) g2.Step(In(0.30, 1.0));                      // кратко за пределом
    auto o2 = Run(g2, 5, 0.05, 1.0); CHECK(o2.state == SupportState::Held);  // вернулась — хват сохранён
}
TEST(grip_toggle_latches_until_next_press) {
    SupportGrip g; g.p.mode = GripMode::Toggle; Run(g, 3, 0.05, 1.0);
    auto o = Run(g, 40, 0.05, 0.0); CHECK(o.state == SupportState::Held && o.latched);   // отпустили — держит
    o = Run(g, 2, 0.05, 1.0); CHECK(o.state == SupportState::Leaving || o.state == SupportState::Idle);
}
TEST(grip_hybrid_tap_latches_long_press_holds) {
    SupportGrip g; g.p.mode = GripMode::Hybrid;
    Run(g, 5, 0.05, 1.0); Run(g, 3, 0.05, 0.0);                               // короткий тап (~70 мс)
    auto o = Run(g, 30, 0.05, 0.0); CHECK(o.state == SupportState::Held && o.latched);
    SupportGrip h; h.p.mode = GripMode::Hybrid; Run(h, 40, 0.05, 1.0);        // долгое удержание
    o = Run(h, 40, 0.05, 0.0); CHECK(o.state == SupportState::Idle);
}
TEST(grip_consumed_or_untracked_blocks_and_drops) {
    SupportGrip g; g.p.mode = GripMode::Hold; Run(g, 40, 0.05, 1.0);
    SupportIn i = In(0.05, 1.0); i.tracked = false;
    SupportOut o; for (int k = 0; k < 40; ++k) o = g.Step(i);
    CHECK(o.state == SupportState::Idle && o.w == 0);
    SupportGrip c; c.p.mode = GripMode::Hold; SupportIn j = In(0.05, 1.0); j.consumed = true;
    for (int k = 0; k < 10; ++k) o = c.Step(j);
    CHECK(o.state == SupportState::Idle);
}
TEST(grip_reenter_second_time_works) {
    SupportGrip g; g.p.mode = GripMode::Hold;
    for (int round = 0; round < 3; ++round) {
        auto o = Run(g, 40, 0.05, 1.0); CHECK(o.state == SupportState::Held);
        o = Run(g, 40, 0.05, 0.0); CHECK(o.state == SupportState::Idle);
    }
}
TEST(grip_near_assist_pistol_without_grip) {
    SupportGrip g; g.p.allowNear = true;
    SupportIn i = In(0.5, 0.0); i.distMain = 0.08; SupportOut o; for (int k = 0; k < 40; ++k) o = g.Step(i);
    CHECK(o.nearAssist && std::fabs(o.w - 0.3) < 1e-3 && !o.twoHanded && o.state == SupportState::Idle);
    i.distMain = 0.5; for (int k = 0; k < 40; ++k) o = g.Step(i); CHECK(o.w == 0);
    SupportGrip n; i.distMain = 0.08; for (int k = 0; k < 10; ++k) o = n.Step(i); CHECK(o.w == 0);   // выключено по умолчанию
}
TEST(grip_survives_nan_dt_and_distance) {
    SupportGrip g; SupportIn i = In(NAN, 1.0, NAN); auto o = g.Step(i);
    CHECK(o.state == SupportState::Idle && std::isfinite(o.w));
}
TEST(two_point_aim_follows_support_hand_relative_to_grab) {
    Q main = Q{}; V3 mainPos{0, 0, 0}, sup0{0.2, 0.1, 0};
    V3 L0 = CaptureLine(main, mainPos, sup0);
    // в момент захвата поправки нет
    CHECK(AngleDeg(TwoPointAim(main, mainPos, sup0, L0, 1.0), main) < 1e-4);
    // опорная кисть ушла по Y: ствол (локальная +X) повернулся ровно на угол между линиями
    V3 sup1{0.2, 0.3, 0}; Q q = TwoPointAim(main, mainPos, sup1, L0, 1.0);
    double want = std::atan2(0.3, 0.2) - std::atan2(0.1, 0.2);
    V3 bar = Rotate(q, V3{1, 0, 0}); CHECK(std::fabs(std::atan2(bar.y, bar.x) - want) < 1e-6);
    // половинный вес = половина поворота; w=0 = только ведущая
    Q h = TwoPointAim(main, mainPos, sup1, L0, 0.5); CHECK(std::fabs(AngleDeg(main, h) - AngleDeg(main, q) * 0.5) < 1e-6);
    CHECK(AngleDeg(TwoPointAim(main, mainPos, sup1, L0, 0.0), main) < 1e-4);
}
TEST(two_point_aim_follows_main_rotation_too) {
    Q main = AxisAngle({0, 0, 1}, 0.7); V3 mainPos{1, 2, 3};
    V3 sup0 = mainPos + Rotate(main, V3{0.2, 0.1, 0}); V3 L0 = CaptureLine(main, mainPos, sup0);
    CHECK(AngleDeg(TwoPointAim(main, mainPos, sup0, L0, 1.0), main) < 1e-4);   // кисти двигаются вместе — поправки нет
}
TEST(two_point_aim_degenerate_cases_keep_main) {
    Q main = AxisAngle({0, 0, 1}, 0.3); V3 L0{0.2, 0.1, 0};
    CHECK(AngleDeg(TwoPointAim(main, {0, 0, 0}, {0.01, 0, 0}, L0, 1.0), main) < 1e-4);   // слишком близко
    CHECK(AngleDeg(TwoPointAim(main, {0, 0, 0}, {NAN, 0, 0}, L0, 1.0), main) < 1e-4);
    CHECK(AngleDeg(TwoPointAim(main, {0, 0, 0}, {0.2, 0, 0}, V3{NAN, 0, 0}, 1.0), main) < 1e-4);
    Q anti = TwoPointAim(Q{}, {0, 0, 0}, {-0.4, 0, 0}, V3{0.4, 0, 0}, 1.0);              // антипараллельно: без NaN
    CHECK(Finite(anti));
}
// ---- отдача
TEST(recoil_rest_is_zero_and_scale_zero_is_zero) {
    WeaponRecoil r; r.Step(dt); CHECK(r.Settled());
    r.scales.global = 0; r.Fire(false, false, false); r.Step(dt); CHECK(r.Settled());
}
TEST(recoil_kicks_up_and_back_then_settles) {
    WeaponRecoil r; r.Fire(false, false, false);
    double maxP = 0, maxB = 0; for (int i = 0; i < 20; ++i) { r.Step(dt); maxP = std::max(maxP, r.Out().pitchDeg); maxB = std::max(maxB, r.Out().backCm); }
    CHECK(maxP > 1.0 && maxP < 6.0); CHECK(maxB > 0.5);
    for (int i = 0; i < 400; ++i) r.Step(dt);
    CHECK(r.Settled());
}
TEST(recoil_two_hand_halves_and_ads_reduces) {
    auto peak = [](bool two, bool ads) { WeaponRecoil r; r.Fire(two, ads, false); double m = 0; for (int i = 0; i < 40; ++i) { r.Step(1.0 / 144); m = std::max(m, r.Out().pitchDeg); } return m; };
    double one = peak(false, false), two = peak(true, false), ads = peak(false, true);
    CHECK(std::fabs(two - one * 0.5) < one * 0.02); CHECK(ads < one && ads > two);
}
TEST(recoil_energy_does_not_blow_up_in_burst_at_any_dt) {
    for (double h : {1.0 / 30, 1.0 / 72, 1.0 / 144, 0.05}) {
        WeaponRecoil r; r.cls = WeaponClass::Heavy; double peak = 0;
        for (int i = 0; i < 600; ++i) { if (i % int(0.08 / h + 1) == 0 && i < 300) r.Fire(false, false, false); r.Step(h); peak = std::max(peak, std::fabs(r.Out().pitchDeg)); }
        CHECK(peak < 60.0); for (int i = 0; i < 2000; ++i) r.Step(h); CHECK(r.Settled());
    }
}
TEST(recoil_haptics_by_class_and_camera_off_by_default) {
    WeaponRecoil l, h; l.cls = WeaponClass::Light; h.cls = WeaponClass::Heavy;
    auto a = l.Fire(false, false, false), b = h.Fire(false, false, false);
    CHECK(a.amp > 0 && b.amp > 0 && b.hz < a.hz + 100 && a.ms != b.ms);
    for (int i = 0; i < 5; ++i) { l.Step(dt); } CHECK(l.Out().cameraPitchDeg == 0);
    l.scales.camera = 0.2; l.Fire(false, false, false); l.Step(dt); CHECK(l.Out().cameraPitchDeg > 0);
}
TEST(recoil_survives_bad_dt) {
    WeaponRecoil r; r.Fire(false, false, false); r.Step(NAN); r.Step(-1); r.Step(0); r.Step(1e9);
    CHECK(std::isfinite(r.Out().pitchDeg));
}
TEST(from_basis_round_trips_all_branches) {
    const Q qs[] = {Q{}, AxisAngle({1, 0, 0}, 3.0), AxisAngle({0, 1, 0}, 3.0), AxisAngle({0, 0, 1}, 3.0), AxisAngle({1, 2, 3}, 1.1), AxisAngle({-1, 0.3, 0.2}, 2.5)};
    for (const Q& q : qs) {
        Q r = FromBasis(Rotate(q, {1, 0, 0}), Rotate(q, {0, 1, 0}), Rotate(q, {0, 0, 1}));
        CHECK(AngleDeg(q, r) < 1e-4);
    }
}// 31.10: разброс отдачи — вбок (yaw) и по высоте, сила в scales.random
TEST(recoil_random_spreads_sideways_and_scale_zero_disables_it) {
    auto yawPeak = [](double rnd, double rY) { WeaponRecoil r; r.scales.random = rnd; r.Fire(false, false, false, 1.0, rY, 0.0); double m = 0; for (int i = 0; i < 40; ++i) { r.Step(1.0 / 144); m = std::max(m, std::fabs(r.Out().yawDeg)); } return m; };
    CHECK(yawPeak(1.0, 1.0) > 0.2); CHECK(yawPeak(1.0, -1.0) > 0.2); CHECK(yawPeak(0.0, 1.0) < 1e-9); CHECK(yawPeak(2.0, 1.0) > 1.5 * yawPeak(1.0, 1.0));
    auto sign = [](double rY) { WeaponRecoil r; r.Fire(false, false, false, 1.0, rY, 0.0); double s = 0; for (int i = 0; i < 12; ++i) { r.Step(1.0 / 144); s += r.Out().yawDeg; } return s; };
    CHECK(sign(1.0) * sign(-1.0) < 0);   // разный знак случайности — разные стороны
}
TEST(recoil_random_pitch_varies_height_but_stays_upwards) {
    auto peak = [](double rP) { WeaponRecoil r; r.Fire(false, false, false, 1.0, 0.0, rP); double m = 0; for (int i = 0; i < 40; ++i) { r.Step(1.0 / 144); m = std::max(m, r.Out().pitchDeg); } return m; };
    CHECK(peak(1.0) > peak(-1.0)); CHECK(peak(-1.0) > 0.5);
}

TEST(weight_rotation_reduced_without_changing_position_response) {
    WeaponSmoother reference, fast, instant; reference.cls=fast.cls=instant.cls=WeaponClass::Medium;
    reference.rotationScale=1; fast.rotationScale=0.25; instant.rotationScale=0;
    Pose r, f, z, target; for(int i=0;i<=180;++i){target=P(i/90.0,0,0,AxisAngle({0,0,1},1.5707963267948966*i/90.0)); r=reference.Step(1.0/90,target,false);f=fast.Step(1.0/90,target,false);z=instant.Step(1.0/90,target,false);}
    CHECK(AngleDeg(r.rot,target.rot)>6); CHECK(AngleDeg(f.rot,target.rot)<2.5); CHECK(AngleDeg(z.rot,target.rot)<0.01);
    CHECK_NEAR(r.pos.x,f.pos.x,1e-9); CHECK_NEAR(r.pos.x,z.pos.x,1e-9);
}
