#pragma once
// Пункт 5 спеки: поза глаза XR (STAGE, правые оси, метры) -> кадр глаза в мировых осях игры (UU) относительно игровой камеры.
// Игровая камера задаёт положение персонажа и курс; её питч/крен/тряска не переносятся (глаз смотрит туда, куда смотрит голова).
// Оси мира игры (UE): +Z вверх. XR-вперёд (-z) -> горизонтальный взгляд игры, XR-вправо (+x) -> горизонтальное «вправо» игры.
#include <cmath>
#include "eye_matrix.hpp"
#include "mevr_math.hpp"
namespace mevr {
struct VrRef { Vec3 pos; float yaw = 0; };   // поза головы XR в момент рекалибровки (позиция STAGE и курс)

inline Vec3 Cross3(Vec3 a, Vec3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
inline bool IsRightUpCrossFwd(const SceneCam& c) { return eyedetail::Dot(Cross3(c.up, c.fwd), c.right) > 0.f; }

inline float HeadYawXr(Quat q) {
    const Vec3 f = Rotate(q, {0, 0, -1});
    return std::atan2(-f.x, -f.z);
}
namespace vrdetail {
inline Vec3 RotYaw(Vec3 v, float th) {   // вокруг +y правой системы XR
    const float c = std::cos(th), s = std::sin(th);
    return {v.x * c + v.z * s, v.y, -v.x * s + v.z * c};
}
inline Vec3 Norm(Vec3 v, bool* ok) {
    const float l = eyedetail::Len(v);
    if (l < 1e-6f) { *ok = false; return {}; }
    return v * (1.f / l);
}
}  // namespace vrdetail

// uu_per_m: единиц игры на метр (в ME 100). false — игровая камера вырождена (смотрит строго вверх/вниз).
inline bool EyeFrameInGame(const SceneCam& cam, const Pose& eye, const VrRef& ref, float uu_per_m, EyeFrame* out) {
    using namespace vrdetail;
    const Vec3 Uw{0, 0, 1};
    bool ok = true;
    Vec3 fh = cam.fwd; fh.z = 0;
    if (eyedetail::Len(fh) < 0.2f) return false;
    const Vec3 Fh = Norm(fh, &ok);
    Vec3 rh = cam.right; rh.z = 0;
    rh = rh - Fh * eyedetail::Dot(rh, Fh);
    const Vec3 Rh = Norm(rh, &ok);
    if (!ok) return false;
    auto map = [&](Vec3 v) { return Rh * v.x + Uw * v.y + Fh * (-v.z); };
    auto dir = [&](Vec3 axis) { return map(RotYaw(Rotate(eye.q, axis), -ref.yaw)); };
    Vec3 d = eye.p - ref.pos;
    d = RotYaw(d, -ref.yaw);
    EyeFrame e;
    e.right = dir({1, 0, 0}); e.up = dir({0, 1, 0}); e.fwd = dir({0, 0, -1});
    e.pos = cam.pos + map(d) * uu_per_m;
    *out = e;
    return true;
}
}  // namespace mevr
