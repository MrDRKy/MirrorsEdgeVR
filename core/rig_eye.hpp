#pragma once
// Глаз из рига Traversal (vrtest): eye_world = R(yaw)·eye_stage + rigOrigin (мир Traversal, м), затем в оси и единицы игры.
// Заменяет EyeFrameInGame в режиме «марионетка»: камера ME не участвует, ведущее — тело Traversal.
#include <cmath>
#include "eye_matrix.hpp"
#include "ue_to_trav.hpp"
namespace mevr {
struct RigPose { double ox = 0, oy = 0, oz = 0, yaw = 0, pitch = 0; bool valid = false; double axx = 0, axz = 0; bool axisFixed = false; };   // axisFixed: ось кувырка (мир Traversal, горизонталь) зафиксирована на старте кувырка   // мир Traversal, рад
inline coord::Vec RigPointFromStage(const RigPose& rig,Vec3 p) {
    const double c=std::cos(rig.yaw),s=std::sin(rig.yaw);
    return {rig.ox+c*p.x-s*p.z,rig.oy+p.y,rig.oz+s*p.x+c*p.z};
}
// Ось кувырка — горизонталь, перпендикулярная ВЗГЛЯДУ (не телу): кувырок идёт «вперёд по взгляду». Взгляд вертикально — ось «вправо» рига.
inline coord::Vec RollAxis(const RigPose& rig, const Pose& eye) {
    if (rig.axisFixed) return coord::Vec{rig.axx, 0, rig.axz};
    const double c = std::cos(rig.yaw), s = std::sin(rig.yaw);
    auto rot = [&](Vec3 v) { return coord::Vec{v.x * c - v.z * s, v.y, v.x * s + v.z * c}; };
    const Vec3 f = Rotate(eye.q, Vec3{0, 0, -1});
    coord::Vec g = rot(f);
    double gl = std::sqrt(g.x * g.x + g.z * g.z);
    if (gl < 0.5) {   // взгляд круче ~60° вверх/вниз: курс по горизонтали от взгляда плывёт (за вертикалью разворот на 180°) — берём «вверх» головы: при взгляде вниз он смотрит вперёд, вверх — назад
        const coord::Vec u = rot(Rotate(eye.q, Vec3{0, 1, 0}));
        const double sg = f.y < 0 ? 1.0 : -1.0, ul = std::sqrt(u.x * u.x + u.z * u.z);
        if (ul > 0.05) { g = coord::Vec{u.x * sg, 0, u.z * sg}; gl = ul; }
    }
    return gl > 0.05 ? coord::Vec{-g.z / gl, 0, g.x / gl} : rot({1, 0, 0});
}
// Родригес вокруг ax (единичная) на -pitch: общий поворот камеры и рук в кувырке
inline coord::Vec RollFlip(const coord::Vec& ax, double pitch, coord::Vec v) {
    const double cp = std::cos(pitch), sp = std::sin(pitch);
    const double d = ax.x * v.x + ax.y * v.y + ax.z * v.z;
    const coord::Vec k{ax.y * v.z - ax.z * v.y, ax.z * v.x - ax.x * v.z, ax.x * v.y - ax.y * v.x};
    return coord::Vec{v.x * cp + d * ax.x * (1 - cp) - k.x * sp, v.y * cp + d * ax.y * (1 - cp) - k.y * sp, v.z * cp + d * ax.z * (1 - cp) - k.z * sp};
}
inline bool EyeFrameFromRig(const RigPose& rig, const Pose& eye, EyeFrame* out) {
    if (!rig.valid) return false;
    const double c = std::cos(rig.yaw), s = std::sin(rig.yaw);
    auto rot = [&](Vec3 v) { return coord::Vec{v.x * c - v.z * s, v.y, v.x * s + v.z * c}; };
    const coord::Map m;   // 100 uu/м, нулевое начало
    // Кувырок с вращением: поворот взгляда вперёд (вниз) вокруг горизонтальной оси «вправо от взгляда» на rig.pitch (0 — без вращения).
    const coord::Vec ax = RollAxis(rig, eye);
    auto flip = [&](coord::Vec v) { return RollFlip(ax, rig.pitch, v); };
    auto vec = [&](Vec3 axis, Vec3* o) {
        coord::Vec u; if (!coord::TravNormal(flip(rot(Rotate(eye.q, axis))), u)) return false;
        *o = {(float)u.x, (float)u.y, (float)u.z}; return true; };
    coord::Vec p; if (!m.TravPoint(RigPointFromStage(rig,eye.p), p)) return false;
    EyeFrame e;
    if (!vec({1, 0, 0}, &e.right) || !vec({0, 1, 0}, &e.up) || !vec({0, 0, -1}, &e.fwd)) return false;
    e.pos = {(float)p.x, (float)p.y, (float)p.z};
    *out = e; return true;
}
}  // namespace mevr
