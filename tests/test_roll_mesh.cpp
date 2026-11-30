#include "harness.hpp"
#include "../core/roll_mesh.hpp"
using namespace mevr;
static coord::Vec Pt(const RollMeshIn& in, const int rot[3], coord::Vec tr, coord::Vec q) {   // мировое смещение точки меша q от начала актёра
    using namespace rollmesh; const int yawR[3] = {0, in.actorYaw, 0};
    const coord::Vec a = Apply(FromRotator(yawR), tr), b = Apply(Mul(FromRotator(yawR), FromRotator(rot)), q);
    return {a.x + b.x, a.y + b.y, a.z + b.z};
}
static RollMeshIn Base(double pitch) { RollMeshIn i; i.axisTrav = {1, 0, 0}; i.pitch = pitch; i.actorYaw = 12000; i.head = {10, 5, 160}; i.tr0 = {-20, 0, -90}; i.rot0[1] = -16384; return i; }
TEST(roll_mesh_zero_pitch_keeps_pose) {
    const auto in = Base(0); const auto o = RollMeshPose(in);
    CHECK(o.valid);
    for (int k = 0; k < 3; ++k) CHECK(std::abs(o.rot[k] - in.rot0[k]) <= 1);
    CHECK_NEAR(o.tr.x, in.tr0.x, 1e-6); CHECK_NEAR(o.tr.y, in.tr0.y, 1e-6); CHECK_NEAR(o.tr.z, in.tr0.z, 1e-6);
}
TEST(roll_mesh_rotator_roundtrip) {
    const int r[3] = {3000, -9000, 2500}; int b[3]; rollmesh::ToRotator(rollmesh::FromRotator(r), b);
    for (int k = 0; k < 3; ++k) CHECK(std::abs(b[k] - r[k]) <= 2);
}
TEST(roll_mesh_head_point_stays_fixed) {
    for (double p : {0.5, 1.6, 3.1, 5.0}) {
        const auto in = Base(p); const auto o = RollMeshPose(in);
        // точка меша, которая в исходной позе совпадала с головой
        using namespace rollmesh; const int yawR[3] = {0, in.actorYaw, 0};
        const Mat c0 = Mul(FromRotator(yawR), FromRotator(in.rot0)); const coord::Vec ct = Apply(FromRotator(yawR), in.tr0);
        const coord::Vec q = Apply(Transpose(c0), coord::Vec{in.head.x - ct.x, in.head.y - ct.y, in.head.z - ct.z});
        const coord::Vec w = Pt(in, o.rot, o.tr, q);
        CHECK_NEAR(w.x, in.head.x, 0.05); CHECK_NEAR(w.y, in.head.y, 0.05); CHECK_NEAR(w.z, in.head.z, 0.05);
    }
}
TEST(roll_mesh_matches_camera_sense) {
    // четверть оборота вперёд: вектор «вперёд» меша (UE +X при yaw=0) уходит вниз, как взгляд камеры
    RollMeshIn in; in.axisTrav = {1, 0, 0}; in.pitch = 3.14159265358979 / 2; in.head = {0, 0, 0};
    const auto o = RollMeshPose(in);
    const coord::Vec f = rollmesh::Apply(rollmesh::FromRotator(o.rot), coord::Vec{1, 0, 0});
    CHECK_NEAR(f.z, -1, 1e-3); CHECK_NEAR(f.x, 0, 1e-3);
}
