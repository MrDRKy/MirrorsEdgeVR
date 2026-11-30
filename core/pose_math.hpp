#pragma once
// Пункт 3 спеки: OpenXR -> UE3.
// OpenXR: X вправо, Y вверх, -Z вперёд, метры, правая система.
// UE3:    X вперёд, Y вправо, Z вверх, UU, левая система.
// Преобразование — отражение M: (x,y,z)_xr -> (-z, x, y)_ue; поворот кватерниона при отражении:
// векторная часть переносится как аксиальный вектор (знак det=-1), w сохраняется.
#include <cmath>
#include "mevr_math.hpp"
#include "shm_protocol.hpp"
namespace mevr {
struct Mat4 { float m[4][4] = {}; };  // v_clip = M * v (столбцы), D3D LH, z -> 0..1, view-пространство: +Z вперёд

inline Vec3 XrToUeVec(Vec3 v, float uu_per_m) { return {-v.z * uu_per_m, v.x * uu_per_m, v.y * uu_per_m}; }
inline Quat XrToUeQuat(Quat q) { return Normalize({q.z, -q.x, -q.y, q.w}); }
inline Pose XrToUePose(const Pose& p, float uu_per_m) { return {XrToUeVec(p.p, uu_per_m), XrToUeQuat(p.q)}; }

inline Mat4 ProjectionFromFov(const EyeFov& f, float zn, float zf) {
    const float tl = std::tan(f.left), tr = std::tan(f.right), tu = std::tan(f.up), td = std::tan(f.down);
    Mat4 r;
    r.m[0][0] = 2.f / (tr - tl);
    r.m[0][2] = -(tr + tl) / (tr - tl);
    r.m[1][1] = 2.f / (tu - td);
    r.m[1][2] = -(tu + td) / (tu - td);
    r.m[2][2] = zf / (zf - zn);
    r.m[2][3] = -zn * zf / (zf - zn);
    r.m[3][2] = 1.f;
    return r;
}
// Применить якорь мира (позиция + ориентация в мире UE) к локальной позе (UE-координаты).
inline Pose AnchorToWorld(const Pose& anchor, const Pose& local) {
    return {anchor.p + Rotate(anchor.q, local.p), Normalize(Mul(anchor.q, local.q))};
}
}  // namespace mevr
