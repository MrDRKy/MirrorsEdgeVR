#pragma once
// Крен вида (балка, потом воллран): поворот кадра глаза вокруг горизонтальной оси взгляда. roll>0 — верх вида наклоняется вправо.
// Знак определяется по самому кадру (right·up'>0), поэтому не зависит от handedness осей игры. Позиция глаза не меняется.
#include <atomic>
#include <cmath>
#include "eye_matrix.hpp"
namespace mevr {
inline std::atomic<bool>& CoilAutoHide() { static std::atomic<bool> v{false}; return v; }   // авто-поджатие над колючкой: плашку CoilJump не показываем
inline std::atomic<bool>& WallClingFlag() { static std::atomic<bool> v{false}; return v; }   // пишет drive_service (воллклаймб), читает frame_out → хост смягчает порог прыжка
inline std::atomic<float>& ViewRollRad() { static std::atomic<float> v{0.f}; return v; }   // пишет drive_service, читает stereo
inline bool ApplyViewRoll(EyeFrame* f, double roll) {
    if (!f || !std::isfinite(roll) || std::fabs(roll) < 1e-5) return true;
    const double gl = std::hypot((double)f->fwd.x, (double)f->fwd.y);   // игра: Z вверх
    if (gl < 0.05) return false;                                         // взгляд вертикально — оси нет
    const double ax = f->fwd.x / gl, ay = f->fwd.y / gl;
    auto rod = [&](Vec3 v, double a) {   // Родригес вокруг (ax,ay,0)
        const double c = std::cos(a), s = std::sin(a), d = ax * v.x + ay * v.y;
        const double kx = ay * v.z, ky = -ax * v.z, kz = ax * v.y - ay * v.x;
        return Vec3{(float)(v.x * c + kx * s + ax * d * (1 - c)), (float)(v.y * c + ky * s + ay * d * (1 - c)), (float)(v.z * c + kz * s)};
    };
    const Vec3 u = rod(f->up, std::fabs(roll));
    const double sgn = (u.x * f->right.x + u.y * f->right.y + u.z * f->right.z) >= 0 ? 1.0 : -1.0;   // вправо = в сторону right
    const double a = sgn * roll;
    f->right = rod(f->right, a); f->up = rod(f->up, a); f->fwd = rod(f->fwd, a);
    return true;
}
}  // namespace mevr
