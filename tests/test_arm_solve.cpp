// Решатель руки для записи в SpaceBases: длины костей сохраняются, кисть в цели (если достижима), оси ортонормированы, пальцы едут жёстко.
#include <cmath>
#include "../core/arm_solve.hpp"
#include "harness.hpp"
using namespace mevr::arm;
namespace {
Bone Ident(V3 t) { Bone b; b.ax[0] = {1, 0, 0}; b.ax[1] = {0, 1, 0}; b.ax[2] = {0, 0, 1}; b.t = t; return b; }
ArmIn Arm() { ArmIn in; in.shoulder = Ident({0, 0, 0}); in.elbow = Ident({24.57f, 0, 0}); in.wrist = Ident({50.38f, 0, 0}); in.pole = {0, 1, 0}; return in; }   // рука прямо вдоль +X
float D(V3 a, V3 b) { return Len(a - b); }
bool Ortho(const Bone& b) { return std::fabs(Len(b.ax[0]) - 1) < 1e-3f && std::fabs(Len(b.ax[1]) - 1) < 1e-3f && std::fabs(Len(b.ax[2]) - 1) < 1e-3f && std::fabs(Dot(b.ax[0], b.ax[1])) < 1e-3f && std::fabs(Dot(b.ax[0], b.ax[2])) < 1e-3f && std::fabs(Dot(b.ax[1], b.ax[2])) < 1e-3f; }
}
TEST(armsolve_arc_maps_a_to_b) {
    for (V3 b : {V3{0, 1, 0}, V3{0, 0, 1}, V3{-1, 0, 0}, V3{0.3f, 0.5f, -0.8f}}) { const R3 r = Arc({1, 0, 0}, b); const V3 v = Apply({1, 0, 0}, r); CHECK(D(v, Norm(b)) < 1e-4f); }
}
TEST(armsolve_reachable_target_lengths_preserved) {
    ArmIn in = Arm(); in.target = {20, 15, -10}; const ArmOut o = Solve(in);
    CHECK(o.ok); CHECK(!o.clamped);
    CHECK(D(o.wrist.t, in.target) < 1e-2f);
    CHECK(std::fabs(D(o.elbow.t, o.shoulder.t) - 24.57f) < 1e-2f); CHECK(std::fabs(D(o.wrist.t, o.elbow.t) - 25.81f) < 1e-2f);
    CHECK(Ortho(o.shoulder)); CHECK(Ortho(o.elbow)); CHECK(Ortho(o.wrist));
}
TEST(armsolve_elbow_follows_pole) {
    ArmIn in = Arm(); in.target = {30, 0, 0}; in.pole = {0, 1, 0}; ArmOut o = Solve(in); CHECK(o.elbow.t.y > 5.f);
    in.pole = {0, -1, 0}; o = Solve(in); CHECK(o.elbow.t.y < -5.f);
}
TEST(armsolve_unreachable_is_clamped_not_stretched) {
    ArmIn in = Arm(); in.target = {200, 0, 0}; const ArmOut o = Solve(in);
    CHECK(o.ok); CHECK(o.clamped);
    CHECK(std::fabs(D(o.wrist.t, o.shoulder.t) - (24.57f + 25.81f)) < 0.2f);
    CHECK(std::fabs(D(o.elbow.t, o.shoulder.t) - 24.57f) < 1e-2f);
}
TEST(armsolve_bad_input_is_untouched) {
    ArmIn in = Arm(); in.target = {NAN, 0, 0}; const ArmOut o = Solve(in); CHECK(!o.ok); CHECK(D(o.wrist.t, in.wrist.t) < 1e-6f);
}
TEST(armsolve_hand_from_controller_aligns_fingers_and_palm) {
    ArmIn in = Arm(); in.target = {30, 5, 0}; in.handFromController = true; in.fingers = {0, 0, 1}; in.palm = {1, 0, 0};
    in.fingersAxisSign = {1, 0, 0}; in.palmAxisSign = {0, 0, 1};
    const ArmOut o = Solve(in);
    CHECK(D(o.wrist.ax[0], {0, 0, 1}) < 1e-3f);   // ось X кисти = пальцы
    CHECK(Ortho(o.wrist));
    CHECK(Dot(o.wrist.ax[2], {1, 0, 0}) > 0.99f); // ось Z кисти = нормаль ладони
}
TEST(armsolve_right_hand_mirrored_axes_and_handedness_preserved) {
    ArmIn in = Arm(); in.wrist.ax[0] = {-1, 0, 0}; in.wrist.ax[1] = {0, 1, 0}; in.wrist.ax[2] = {0, 0, 1};   // зеркальная кость (определитель < 0)
    in.target = {30, 5, 0}; in.handFromController = true; in.fingers = {0, 0, 1}; in.palm = {0, 1, 0};
    in.fingersAxisSign = {-1, 0, 0}; in.palmAxisSign = {0, 0, 1};
    const ArmOut o = Solve(in);
    CHECK(D(o.wrist.ax[0] * -1.f, {0, 0, 1}) < 1e-3f);   // -X = пальцы
    CHECK(Dot(Cross(o.wrist.ax[0], o.wrist.ax[1]), o.wrist.ax[2]) < 0);   // рука (знак определителя) сохранена
}
TEST(armsolve_children_move_rigidly_with_hand) {
    ArmIn in = Arm(); in.target = {10, 20, 5}; in.handFromController = true; in.fingers = {0, 1, 0}; in.palm = {1, 0, 0};
    const ArmOut o = Solve(in);
    const Bone child = Ident({50.38f + 8.f, 1.f, 0.f}); const Bone n = ApplyRigid(child, o);
    CHECK(std::fabs(D(n.t, o.wrist.t) - D(child.t, in.wrist.t)) < 1e-3f);
    CHECK(Ortho(n));
}
TEST(armsolve_pin_shoulder_reaches_far_target) {
    ArmIn in = Arm(); in.target = {200, 0, 0}; in.pinMax = 300.f; const ArmOut o = Solve(in);
    CHECK(o.ok); CHECK(!o.clamped);
    CHECK(D(o.wrist.t, in.target) < 1e-1f);   // кисть там, где контроллер
    CHECK(std::fabs(D(o.elbow.t, o.shoulder.t) - 24.57f) < 1e-2f); CHECK(std::fabs(D(o.wrist.t, o.elbow.t) - 25.81f) < 1e-2f);   // длины костей целы
    CHECK(o.shoulder.t.x > 100.f);   // плечо уехало к цели
    CHECK(Ortho(o.shoulder)); CHECK(Ortho(o.elbow)); CHECK(Ortho(o.wrist));
}
TEST(armsolve_pin_shoulder_untouched_when_reachable) {
    ArmIn in = Arm(); in.target = {20, 15, -10}; in.pinMax = 300.f; const ArmOut o = Solve(in);
    CHECK(D(o.shoulder.t, in.shoulder.t) < 1e-5f); CHECK(D(o.wrist.t, in.target) < 1e-2f);
}
TEST(armsolve_pin_shoulder_shift_is_limited) {
    ArmIn in = Arm(); in.target = {200, 0, 0}; in.pinMax = 30.f; const ArmOut o = Solve(in);
    CHECK(o.clamped); CHECK(D(o.shoulder.t, in.shoulder.t) < 30.01f);
}
TEST(armsolve_roll_about_axis_rotates_palm_keeps_length) {
    const V3 n{0, 1, 0}, ax{1, 0, 0};
    CHECK(D(RollAbout(n, ax, 0.f), n) < 1e-6f);
    const V3 r = RollAbout(n, ax, 1.5707963f); CHECK(std::fabs(Len(r) - 1.f) < 1e-5f); CHECK(std::fabs(Dot(r, ax)) < 1e-5f); CHECK(std::fabs(std::fabs(r.z) - 1.f) < 1e-4f);
    CHECK(D(RollAbout(r, ax, -1.5707963f), n) < 1e-4f);   // обратный поворот возвращает
}
TEST(armsolve_palm_on_bone_y_axis_aligns_with_controller_palm) {   // замер ME: пальцы вдоль +X (лев.), ладонь (сторона загиба пальцев) вдоль +Y
    ArmIn in = Arm(); in.target = {30, 5, 0}; in.handFromController = true; in.fingers = {0, 0, 1}; in.palm = {1, 0, 0};
    in.fingersAxisSign = {1, 0, 0}; in.palmAxisSign = {0, 1, 0};
    const ArmOut o = Solve(in);
    CHECK(D(o.wrist.ax[0], {0, 0, 1}) < 1e-3f); CHECK(Dot(o.wrist.ax[1], {1, 0, 0}) > 0.99f); CHECK(Ortho(o.wrist));
}

// Сдвиг плеча к якорю реального плеча: при сжатой капсуле (хват) нужно 90+ см, потолок 50 оставлял плечо выше настоящего (лог шлема 18.10)
TEST(armsolve_shoulder_shift_follows_anchor_up_to_cap) {
    const V3 big = ClampShift({1.f, 94.f, 20.f}, 150.f);
    CHECK(std::fabs(big.y - 94.f) < 1e-3f); CHECK(std::fabs(big.z - 20.f) < 1e-3f);   // 96 см < 150: не режем
    const V3 huge = ClampShift({0.f, 300.f, 0.f}, 150.f);
    CHECK(std::fabs(Len(huge) - 150.f) < 1e-3f); CHECK(huge.y > 149.f);   // режем по длине, направление сохраняется
    const V3 bad = ClampShift({NAN, 0.f, 0.f}, 150.f);
    CHECK(Len(bad) == 0.f);   // NaN -> нет сдвига
}

// Служебные кости в индексном диапазоне «потомков кисти» (ME: правая #70/#72 в 56–65 см от кисти, #72 стоит на шее; левая #42/#43) нельзя
// переносить жёстко вместе с кистью: поворот контроллера утаскивал их (и камеру/куллинг) за рукой. Переносим только пальцы — рядом с кистью.
TEST(armsolve_only_fingers_carry_with_hand) {
    const V3 wrist{-23.f, -126.f, 102.f};
    CHECK(CarriesWithHand({-23.f - 10.1f, -126.f - 3.6f, 102.f - 11.f}, wrist));    // палец (#65 справа, ~15 см)
    CHECK(CarriesWithHand({-23.f + 3.5f, -126.f - 3.1f, 102.f - 10.4f}, wrist));
    CHECK(!CarriesWithHand({-23.f + 16.3f, -126.f - 56.5f, 102.f - 7.6f}, wrist));  // #70: 59 см
    CHECK(!CarriesWithHand({-23.f + 65.4f, -126.f - 15.3f, 102.f - 20.9f}, wrist)); // #72: 70 см
    CHECK(!CarriesWithHand({NAN, 0.f, 0.f}, wrist));                                // мусор не переносим
}
