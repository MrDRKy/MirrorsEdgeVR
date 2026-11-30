#pragma once
// Маленькая математика оружия в double (docs/specs/ME_WEAPON_SYSTEM_2026_10_29.md): вектор, кватернион, slerp, FromTo. Без движка.
#include <cmath>
#include <algorithm>
namespace mevr { namespace wpn {

struct V3 { double x = 0, y = 0, z = 0; };
struct Q { double w = 1, x = 0, y = 0, z = 0; };
struct Pose { V3 pos; Q rot; };

inline V3 operator+(V3 a, V3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline V3 operator-(V3 a, V3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline V3 operator*(V3 a, double s) { return {a.x * s, a.y * s, a.z * s}; }
inline double Dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline V3 Cross(V3 a, V3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
inline double Len(V3 a) { return std::sqrt(Dot(a, a)); }
inline V3 Norm(V3 a) { const double l = Len(a); return l > 1e-12 ? a * (1.0 / l) : V3{}; }
inline bool Finite(V3 a) { return std::isfinite(a.x) && std::isfinite(a.y) && std::isfinite(a.z); }
inline bool Finite(Q a) { return std::isfinite(a.w) && std::isfinite(a.x) && std::isfinite(a.y) && std::isfinite(a.z); }

inline Q Normalize(Q q) {
    const double l = std::sqrt(q.w * q.w + q.x * q.x + q.y * q.y + q.z * q.z);
    if (!(l > 1e-12)) return Q{};
    return {q.w / l, q.x / l, q.y / l, q.z / l};
}
inline Q Mul(Q a, Q b) {
    return {a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z, a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y,
            a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x, a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w};
}
inline Q Conj(Q q) { return {q.w, -q.x, -q.y, -q.z}; }
inline V3 Rotate(Q q, V3 v) {
    const V3 u{q.x, q.y, q.z}; const V3 t = Cross(u, v) * 2.0;
    return v + t * q.w + Cross(u, t);
}
inline double AngleDeg(Q a, Q b) {
    const double d = std::min(1.0, std::fabs(a.w * b.w + a.x * b.x + a.y * b.y + a.z * b.z));
    return 2.0 * std::acos(d) * 57.29577951308232;
}
inline Q AxisAngle(V3 axis, double rad) {
    axis = Norm(axis); const double s = std::sin(rad * 0.5);
    return {std::cos(rad * 0.5), axis.x * s, axis.y * s, axis.z * s};
}
// Кратчайший поворот a -> b (единичные векторы); антипараллельные — поворот на 180° вокруг любой перпендикулярной оси.
inline Q FromTo(V3 a, V3 b) {
    a = Norm(a); b = Norm(b);
    if (Len(a) < 0.5 || Len(b) < 0.5) return Q{};
    const double d = Dot(a, b);
    if (d > 1.0 - 1e-12) return Q{};
    if (d < -1.0 + 1e-9) {
        V3 axis = Cross(V3{1, 0, 0}, a); if (Len(axis) < 1e-6) axis = Cross(V3{0, 1, 0}, a);
        return AxisAngle(axis, 3.141592653589793);
    }
    const V3 c = Cross(a, b);
    return Normalize(Q{1.0 + d, c.x, c.y, c.z});
}
inline Q Slerp(Q a, Q b, double t) {
    double d = a.w * b.w + a.x * b.x + a.y * b.y + a.z * b.z;
    if (d < 0) { b = {-b.w, -b.x, -b.y, -b.z}; d = -d; }
    t = std::clamp(t, 0.0, 1.0);
    if (d > 0.9995) return Normalize(Q{a.w + (b.w - a.w) * t, a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t});
    const double th = std::acos(std::min(1.0, d)), s = std::sin(th);
    const double wa = std::sin((1.0 - t) * th) / s, wb = std::sin(t * th) / s;
    return Normalize(Q{wa * a.w + wb * b.w, wa * a.x + wb * b.x, wa * a.y + wb * b.y, wa * a.z + wb * b.z});
}
// Кватернион из ортонормального правого базиса (колонки a,b,c: Rotate(q,ex)=a, Rotate(q,ey)=b, Rotate(q,ez)=c). Метод Шеппарда.
inline Q FromBasis(V3 a, V3 b, V3 c) {
    const double m00 = a.x, m10 = a.y, m20 = a.z, m01 = b.x, m11 = b.y, m21 = b.z, m02 = c.x, m12 = c.y, m22 = c.z;
    const double tr = m00 + m11 + m22; Q q;
    if (tr > 0) { const double s = std::sqrt(tr + 1.0) * 2; q = {0.25 * s, (m21 - m12) / s, (m02 - m20) / s, (m10 - m01) / s}; }
    else if (m00 > m11 && m00 > m22) { const double s = std::sqrt(1.0 + m00 - m11 - m22) * 2; q = {(m21 - m12) / s, 0.25 * s, (m01 + m10) / s, (m02 + m20) / s}; }
    else if (m11 > m22) { const double s = std::sqrt(1.0 + m11 - m00 - m22) * 2; q = {(m02 - m20) / s, (m01 + m10) / s, 0.25 * s, (m12 + m21) / s}; }
    else { const double s = std::sqrt(1.0 + m22 - m00 - m11) * 2; q = {(m10 - m01) / s, (m02 + m20) / s, (m12 + m21) / s, 0.25 * s}; }
    return Normalize(q);
}inline V3 Lerp(V3 a, V3 b, double t) { return a + (b - a) * t; }
inline double Smooth(double t) { t = std::clamp(t, 0.0, 1.0); return t * t * (3.0 - 2.0 * t); }

}}  // namespace mevr::wpn
