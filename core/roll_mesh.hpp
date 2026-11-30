#pragma once
// Кувырок с вращением, вариант B: меш пешки поворачивается вокруг головы тем же поворотом, что и камера (RollFlip), без вращающего клипа.
// Всё в осях UE (X вперёд, Y вправо, Z вверх, uu, FRotator 65536/оборот). Ось и знак берутся из trav (RollAxis/RollFlip), чтобы совпасть с камерой.
#include "rig_eye.hpp"
#include "ue_to_trav.hpp"
#include <cmath>

namespace mevr {
struct RollMeshIn {
    coord::Vec axisTrav{1, 0, 0};   // ось из RollAxis (в осях trav)
    double pitch = 0;               // rig.pitch, рад
    int actorYaw = 0;               // yaw актёра, ед. UE
    coord::Vec head{};              // голова относительно начала актёра, мировые оси UE, uu
    coord::Vec tr0{};               // исходный Translation меша (локально к актёру)
    int rot0[3] = {0, 0, 0};        // исходный Rotation меша: pitch, yaw, roll в ед. UE
};
struct RollMeshOut { int rot[3] = {0, 0, 0}; coord::Vec tr{}; bool valid = false; };
namespace rollmesh {
struct Mat { double m[3][3]; };   // столбцы = образы базисных осей
inline coord::Vec Apply(const Mat& a, coord::Vec v) { return {a.m[0][0]*v.x+a.m[0][1]*v.y+a.m[0][2]*v.z, a.m[1][0]*v.x+a.m[1][1]*v.y+a.m[1][2]*v.z, a.m[2][0]*v.x+a.m[2][1]*v.y+a.m[2][2]*v.z}; }
inline Mat Mul(const Mat& a, const Mat& b) { Mat r{}; for (int i = 0; i < 3; ++i) for (int j = 0; j < 3; ++j) { double s = 0; for (int k = 0; k < 3; ++k) s += a.m[i][k]*b.m[k][j]; r.m[i][j] = s; } return r; }
inline Mat Transpose(const Mat& a) { Mat r{}; for (int i = 0; i < 3; ++i) for (int j = 0; j < 3; ++j) r.m[i][j] = a.m[j][i]; return r; }
inline double ToRad(int u) { return u * (2 * 3.14159265358979323846 / 65536.0); }
// FRotationMatrix: столбцы — оси X,Y,Z локали в мире
inline Mat FromRotator(const int r[3]) {
    const double sp = std::sin(ToRad(r[0])), cp = std::cos(ToRad(r[0])), sy = std::sin(ToRad(r[1])), cy = std::cos(ToRad(r[1])), sr = std::sin(ToRad(r[2])), cr = std::cos(ToRad(r[2]));
    const coord::Vec X{cp*cy, cp*sy, sp}, Y{sr*sp*cy - cr*sy, sr*sp*sy + cr*cy, -sr*cp}, Z{-(cr*sp*cy + sr*sy), cy*sr - cr*sp*sy, cr*cp};
    Mat a{}; a.m[0][0] = X.x; a.m[1][0] = X.y; a.m[2][0] = X.z; a.m[0][1] = Y.x; a.m[1][1] = Y.y; a.m[2][1] = Y.z; a.m[0][2] = Z.x; a.m[1][2] = Z.y; a.m[2][2] = Z.z; return a;
}
inline int ToUnits(double rad) { return (int)std::llround(rad * (65536.0 / (2 * 3.14159265358979323846))); }
inline void ToRotator(const Mat& a, int out[3]) {
    const coord::Vec X{a.m[0][0], a.m[1][0], a.m[2][0]}, Y{a.m[0][1], a.m[1][1], a.m[2][1]}, Z{a.m[0][2], a.m[1][2], a.m[2][2]};
    const double pitch = std::atan2(X.z, std::hypot(X.x, X.y)), yaw = std::atan2(X.y, X.x);
    const coord::Vec sy{-std::sin(yaw), std::cos(yaw), 0};
    const double roll = std::atan2(Z.x*sy.x + Z.y*sy.y + Z.z*sy.z, Y.x*sy.x + Y.y*sy.y + Y.z*sy.z);
    out[0] = ToUnits(pitch); out[1] = ToUnits(yaw); out[2] = ToUnits(roll);
}
// Поворот камеры в осях UE: R(v) = M · RollFlip(ax, pitch, M⁻¹ v), так знак тот же, что у EyeFrameFromRig
inline Mat WorldRoll(const coord::Vec& axTrav, double pitch) {
    Mat a{};
    const coord::Vec e[3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
    for (int j = 0; j < 3; ++j) { const coord::Vec t = RollFlip(axTrav, pitch, coord::UeAxes(e[j])); const coord::Vec u = coord::TravAxes(t); a.m[0][j] = u.x; a.m[1][j] = u.y; a.m[2][j] = u.z; }
    return a;
}
}  // namespace rollmesh
inline RollMeshOut RollMeshPose(const RollMeshIn& in) {
    using namespace rollmesh;
    RollMeshOut o;
    if (!coord::Finite(in.axisTrav) || !coord::Finite(in.head) || !coord::Finite(in.tr0) || !std::isfinite(in.pitch)) return o;
    const int yawR[3] = {0, in.actorYaw, 0};
    const Mat cy = FromRotator(yawR), cyI = Transpose(cy), R = WorldRoll(in.axisTrav, in.pitch);
    // компонентная ориентация: Cy⁻¹ · R · Cy · M0
    const Mat m0 = FromRotator(in.rot0), nm = Mul(cyI, Mul(R, Mul(cy, m0)));
    ToRotator(nm, o.rot);
    // голова остаётся на месте: T' = Cy⁻¹ (H − R (H − Cy T))
    const coord::Vec cyT = Apply(cy, in.tr0), d{in.head.x - cyT.x, in.head.y - cyT.y, in.head.z - cyT.z}, rd = Apply(R, d);
    o.tr = Apply(cyI, coord::Vec{in.head.x - rd.x, in.head.y - rd.y, in.head.z - rd.z});
    o.valid = true; return o;
}
}  // namespace mevr
