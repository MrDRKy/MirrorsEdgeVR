#pragma once
#include <cmath>
namespace mevr {
struct Vec2 { float x = 0, y = 0; };
struct Vec3 { float x = 0, y = 0, z = 0; };
struct Quat { float x = 0, y = 0, z = 0, w = 1; };
struct Pose { Vec3 p; Quat q; };

inline Vec3 operator+(Vec3 a, Vec3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline Vec3 operator-(Vec3 a, Vec3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline Vec3 operator*(Vec3 a, float s) { return {a.x * s, a.y * s, a.z * s}; }
inline Quat Mul(Quat a, Quat b) {
    return {a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y, a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x,
            a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w, a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z};
}
inline Quat Conj(Quat q) { return {-q.x, -q.y, -q.z, q.w}; }
inline Quat Normalize(Quat q) {
    float n = std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w);
    if (n < 1e-12f) return {0, 0, 0, 1};
    return {q.x / n, q.y / n, q.z / n, q.w / n};
}
inline Vec3 Rotate(Quat q, Vec3 v) {
    Quat r = Mul(Mul(q, Quat{v.x, v.y, v.z, 0}), Conj(q));
    return {r.x, r.y, r.z};
}
inline Quat FromAxisAngle(Vec3 axis, float rad) {
    float s = std::sin(rad * 0.5f);
    return Normalize({axis.x * s, axis.y * s, axis.z * s, std::cos(rad * 0.5f)});
}
// Поворот вокруг оси Z (вверх в координатах UE3), радианы.
inline float YawZ(Quat q) {
    return std::atan2(2.f * (q.w * q.z + q.x * q.y), 1.f - 2.f * (q.y * q.y + q.z * q.z));
}
inline Quat QuatYawZ(float rad) { return FromAxisAngle({0, 0, 1}, rad); }
constexpr float kPi = 3.14159265358979f;
}  // namespace mevr
