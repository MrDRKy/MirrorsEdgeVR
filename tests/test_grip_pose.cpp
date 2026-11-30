#include "harness.hpp"
#include "../core/grip_pose.hpp"
using namespace mevr::grip;
namespace {
double Len(Vec a) { return std::sqrt(Dot(a, a)); }
const Vec kN{-1, 0, 0};          // стена справа от игрока: нормаль от стены к игроку
const Vec kAnchor{0, 2.0, 0};
const int kEdge = 2, kPlane = 1, kBar = 3;   // совпадает с Traversal::GripKind
}
TEST(grip_pose_edge_hanging_is_corner_hook) {
    const Pose p = Compute(kEdge, kAnchor, kN, 0.4);   // рука на 40 см выше плеча — вис снизу
    CHECK(p.on);
    CHECK(std::fabs(Len(p.fingers) - 1) < 1e-9 && std::fabs(Len(p.palm) - 1) < 1e-9);
    CHECK(std::fabs(Dot(p.fingers, p.palm)) < 1e-6);
    CHECK(p.palm.x > 0.5 && p.palm.y < 0);            // ладонь давит в стену (против нормали «к игроку») и чуть вниз
    CHECK(p.fingers.y > 0.7);                          // пальцы смотрят вверх, через кромку
    CHECK(p.straight < 1e-9);
    CHECK(p.curl[0] > 0.7 && p.curl[3] > 0.7);        // пальцы согнуты крюком
    CHECK(p.wrist.y < kAnchor.y);                      // запястье под кромкой
    CHECK(p.wrist.x < kAnchor.x);                      // и ближе к игроку
}
TEST(grip_pose_edge_on_top_is_flat_palm) {
    const Pose p = Compute(kEdge, kAnchor, kN, -0.2);   // плечо выше кромки — стоим на опоре
    CHECK(p.on);
    CHECK(p.straight > 1 - 1e-9);
    CHECK(p.palm.y < -0.99);                           // ладонь смотрит вниз, на опору
    CHECK(p.fingers.x > 0.99);                         // пальцы вперёд от игрока (против нормали)
    CHECK(p.curl[0] < 0.2);                            // кисть почти раскрыта
    CHECK(p.wrist.y > kAnchor.y && p.wrist.x < kAnchor.x);
}
TEST(grip_pose_straightens_monotonically_while_rising) {
    double prev = -1;
    for (double d = 0.4; d >= -0.2; d -= 0.05) {
        const Pose p = Compute(kEdge, kAnchor, kN, d);
        CHECK(p.straight >= prev - 1e-12);
        prev = p.straight;
    }
    const Pose mid = Compute(kEdge, kAnchor, kN, 0.125);
    CHECK(mid.straight > 0.2 && mid.straight < 0.8);
    CHECK(mid.curl[0] < Compute(kEdge, kAnchor, kN, 0.4).curl[0] && mid.curl[0] > Compute(kEdge, kAnchor, kN, -0.2).curl[0]);
}
TEST(grip_pose_plane_is_always_flat_palm) {
    for (double d : {0.4, 0.1, -0.3}) {
        const Pose p = Compute(kPlane, kAnchor, kN, d);
        CHECK(p.on && p.straight > 1 - 1e-9 && p.palm.y < -0.99);
    }
}
TEST(grip_pose_rejects_bar_none_and_degenerate_normal) {
    CHECK(!Compute(kBar, kAnchor, kN, 0.4).on);
    CHECK(!Compute(0, kAnchor, kN, 0.4).on);
    CHECK(!Compute(kEdge, kAnchor, Vec{0, 0, 0}, 0.4).on);
    CHECK(!Compute(kEdge, kAnchor, Vec{0, 1, 0}, 0.4).on);   // вертикальная «нормаль» без горизонтальной части
    const Pose nan = Compute(kEdge, kAnchor, kN, std::nan(""));   // нет оценки плеча — угловой хват, а не мусор
    CHECK(nan.on && nan.straight < 1e-9);
}
TEST(grip_pose_blend_dir_endpoints_and_unit_length) {
    const Vec a{1, 0, 0}, b{0, 1, 0};
    CHECK(Len(BlendDir(a, b, 0.5)) > 0.999 && Len(BlendDir(a, b, 0.5)) < 1.001);
    CHECK(Dot(BlendDir(a, b, 0), a) > 0.9999);
    CHECK(Dot(BlendDir(a, b, 1), b) > 0.9999);
    const Vec o{-1, 0, 0};   // противоположные: не NaN
    const Vec m = BlendDir(a, o, 0.5);
    CHECK(std::isfinite(m.x + m.y + m.z) && std::fabs(Len(m) - 1) < 1e-6);
}
TEST(grip_pose_lock_ramps_both_ways_within_blend_time) {
    double l = 0;
    for (int i = 0; i < 5; ++i) l = LockStep(l, true, 0.02, 0.10);
    CHECK(l > 0.999);
    for (int i = 0; i < 2; ++i) l = LockStep(l, false, 0.02, 0.10);
    CHECK(l > 0.3 && l < 0.7);
    for (int i = 0; i < 3; ++i) l = LockStep(l, false, 0.02, 0.10);
    CHECK(l < 1e-9);
    CHECK(LockStep(0.5, true, 0.0, 0.10) == 0.5);      // dt=0 не двигает
    CHECK(LockStep(0.5, true, 1.0, 0.0) == 1.0);       // нулевое время — мгновенно
}
TEST(grip_pose_rise_limit_slows_straightening_but_drops_instantly) {
    double s = 0;
    for (int i = 0; i < 10; ++i) s = RiseLimit(s, 1.0, 0.02, 0.8);   // 0.2 с — игра уже подняла тело
    CHECK(s > 0.2 && s < 0.3);
    for (int i = 0; i < 50; ++i) s = RiseLimit(s, 1.0, 0.02, 0.8);
    CHECK(s == 1.0);
    CHECK(RiseLimit(0.9, 0.2, 0.02, 0.8) == 0.2);       // падение — сразу
    CHECK(RiseLimit(0.3, 0.3, 0.02, 0.8) == 0.3);
    CHECK(RiseLimit(0.3, 1.0, 0.0, 0.8) == 0.3);        // dt=0 не двигает
    const Pose forced = Compute(kEdge, kAnchor, kN, -0.2, {}, 0.25);   // плечо над кромкой, но выпрямлено только на 25%
    CHECK(forced.straight == 0.25 && forced.curl[0] > Compute(kEdge, kAnchor, kN, -0.2).curl[0]);
}
TEST(grip_pose_sane_normal_rejects_side_face) {
    const Vec anchor{0, 2, 0}, player{0, 1, -0.6};          // игрок стоит со стороны -z
    const Vec good{0, 0, -1}, side{0.97, 0, 0.26};
    CHECK(SaneNormal(good, anchor, player, nullptr, 0.5).z == -1);   // годная остаётся как есть
    const Vec viaOther = SaneNormal(side, anchor, player, &good, 0.5);
    CHECK(viaOther.z == -1 && viaOther.x == 0);                      // боковая заменяется нормалью второй руки
    const Vec viaPlayer = SaneNormal(side, anchor, player, nullptr, 0.5);
    CHECK(viaPlayer.z < -0.99);                                      // иначе — направление на игрока
    const Vec badOther{1, 0, 0};
    CHECK(SaneNormal(side, anchor, player, &badOther, 0.5).z < -0.99);   // негодная вторая рука не берётся
    CHECK(SaneNormal(side, anchor, Vec{0, 1, 0}, nullptr, 0.5).x == side.x);   // игрок над якорем — направления нет, не трогаем
}
TEST(grip_pose_fence_keeps_fingers_hooked_while_palm_and_thumb_straighten) {
    const Pose hang = Compute(kEdge, kAnchor, kN, 0.4, {}, -1, 1), up = Compute(kEdge, kAnchor, kN, -0.2, {}, -1, 1);
    CHECK(up.straight > 1 - 1e-9);
    CHECK(std::fabs(up.curl[0] - hang.curl[0]) < 1e-9 && up.curl[0] > 0.7);   // пальцы остались загнутыми
    CHECK(up.curl[4] < hang.curl[4]);                                          // большой выпрямился
    CHECK(up.palm.y < -0.99 && up.fingers.x > 0.99);                           // ориентация — прямая ладонь, как раньше
}
TEST(grip_pose_corner_is_palm_on_facade_with_base_joint_bend_then_flat) {
    const Pose hang = Compute(kEdge, kAnchor, kN, 0.4, {}, -1, 2);
    CHECK(hang.fingers.y > 0.95 && hang.palm.x > 0.95);                        // пальцы вверх, ладонь на фасад (давит против нормали «к игроку»)
    CHECK(hang.js[0] == 0 && hang.js[1] == 1 && hang.js[2] == 0 && hang.js[3] == 0);   // сгиб только в основании
    CHECK(hang.curl[0] >= 0.99);
    const Pose up = Compute(kEdge, kAnchor, kN, -0.2, {}, -1, 2), legacy = Compute(kEdge, kAnchor, kN, -0.2);
    CHECK(std::fabs(up.fingers.x - legacy.fingers.x) < 1e-9 && std::fabs(up.palm.y - legacy.palm.y) < 1e-9);   // конец смеси (прямая ладонь, «подача вперёд») не изменился
    CHECK(std::fabs(up.wrist.x - legacy.wrist.x) < 1e-9 && std::fabs(up.wrist.y - legacy.wrist.y) < 1e-9);
    CHECK(up.js[2] > 0.99 && up.js[3] > 0.99);
    CHECK(Compute(kPlane, kAnchor, kN, 0.4, {}, -1, 2).js[2] == 1);          // плоскость формой не меняется
}
TEST(grip_pose_shape_zero_is_legacy) {
    const Pose a = Compute(kEdge, kAnchor, kN, 0.1), b = Compute(kEdge, kAnchor, kN, 0.1, {}, -1, 0);
    CHECK(a.curl[0] == b.curl[0] && a.fingers.y == b.fingers.y && a.palm.x == b.palm.x);
}
TEST(grip_pose_fence_and_corner_hang_drop_5cm_corner_returns_when_straight) {
    Params none; none.fenceDrop = 0; none.cornerDrop = 0;
    for (double d : {0.4, 0.1, -0.2}) {   // забор: ровно −5 см по Y при любой высоте плеча
        CHECK(std::fabs(Compute(kEdge, kAnchor, kN, d, none, -1, 1).wrist.y - Compute(kEdge, kAnchor, kN, d, {}, -1, 1).wrist.y - 0.05) < 1e-9);
    }
    const double hang = Compute(kEdge, kAnchor, kN, 0.4, none, -1, 2).wrist.y - Compute(kEdge, kAnchor, kN, 0.4, {}, -1, 2).wrist.y;
    const double mid = Compute(kEdge, kAnchor, kN, 0.1, none, -1, 2).wrist.y - Compute(kEdge, kAnchor, kN, 0.1, {}, -1, 2).wrist.y;
    const double top = Compute(kEdge, kAnchor, kN, -0.2, none, -1, 2).wrist.y - Compute(kEdge, kAnchor, kN, -0.2, {}, -1, 2).wrist.y;
    CHECK(std::fabs(hang - 0.05) < 1e-9);                 // угол в висе: −5 см
    CHECK(mid > 0.001 && mid < 0.049);                    // по мере выпрямления смещение плавно уменьшается
    CHECK(std::fabs(top) < 1e-9);                         // выпрямился — прежнее положение
    CHECK(Compute(kPlane, kAnchor, kN, 0.4, {}, -1, 1).wrist.y == Compute(kPlane, kAnchor, kN, 0.4).wrist.y);   // плоскость не сдвигается
    CHECK(Compute(kEdge, kAnchor, kN, 0.4).wrist.y == Compute(kEdge, kAnchor, kN, 0.4, {}, -1, 0).wrist.y);     // форма 0 — прежняя поза
}
TEST(grip_pose_edge_on_slanted_facade_tilts_with_normal) {
    using namespace mevr::grip;
    Params p;
    const Vec n{0, 0, 1}, anchor{0, 2, 0};
    const Pose flat = Compute(2, anchor, n, 0.3, p, -1.0, 2);
    const Vec lean{0, std::sin(0.4), std::cos(0.4)};   // фасад откинут на ~23° от вертикали
    const Pose same = Compute(2, anchor, n, 0.3, p, -1.0, 2, &n);   // вертикальная нормаль - как прежде
    const Pose tilted = Compute(2, anchor, n, 0.3, p, -1.0, 2, &lean);
    CHECK_NEAR(flat.fingers.y, same.fingers.y, 1e-9);CHECK_NEAR(flat.palm.z, same.palm.z, 1e-9);
    CHECK(std::fabs(tilted.fingers.y - flat.fingers.y) > 0.02 || std::fabs(tilted.palm.y - flat.palm.y) > 0.02);   // кисть наклонилась
    CHECK_NEAR(Dot(tilted.fingers, tilted.palm), 0.0, 1e-6);                                                      // ортогональность сохранена
}
