#pragma once
// Плашка меню как плоскость мира (N-MENU-2, docs/research/ME_MENU_PATH_MAP_2026_11_01.md): проекция четырёх углов на глаз
// с отсечением по ближней плоскости. Раньше плашка была прямоугольником viewport, повёрнутым за головой (billboard).
// Согласовано с host/flat_pointer.hpp: центр, поворот yaw вокруг Y, нормаль (sin yaw, 0, cos yaw), u вправо, v вниз.
#include "mevr_math.hpp"
#include <cmath>

namespace mevr {

struct MenuQuad { Vec3 center; float yaw = 0, width = 1, height = 0.5625f; };
struct QuadVert { float x = 0, y = 0, rhw = 0, u = 0, v = 0; };   // XYZRHW-вершина: x,y в пикселях цели, rhw = 1/глубина

// Углы в мире по кругу TL, TR, BR, BL; uv как у указки (u = x/ш + 0.5, v = 0.5 - y/в).
inline void MenuQuadCorners(const MenuQuad& q, Vec3 pos[4], float uv[4][2]) {
    const float s = std::sin(q.yaw), c = std::cos(q.yaw);
    const Vec3 ex{c, 0.f, -s}, ey{0.f, 1.f, 0.f};
    const float hw = q.width * 0.5f, hh = q.height * 0.5f;
    const float sx[4] = {-1.f, 1.f, 1.f, -1.f}, sy[4] = {1.f, 1.f, -1.f, -1.f};
    for (int i = 0; i < 4; ++i) {
        pos[i] = q.center + ex * (sx[i] * hw) + ey * (sy[i] * hh);
        uv[i][0] = sx[i] > 0 ? 1.f : 0.f; uv[i][1] = sy[i] > 0 ? 0.f : 1.f;
    }
}

// Проекция на глаз. tan* — тангенсы краёв fov (tanL < 0 < tanR, tanD < 0 < tanU); (x0,y0,halfW,halfH) — панель глаза в пикселях цели.
// Возвращает число вершин веера (0 — плашка целиком за ближней плоскостью или данные невалидны). Лишнее за экраном отсекает железо.
inline int ProjectMenuQuad(const MenuQuad& q, Vec3 eyeP, Quat eyeQ, float tanL, float tanR, float tanU, float tanD,
                           float x0, float y0, float halfW, float halfH, QuadVert out[6], float nearZ = 0.05f) {
    if (!(tanR - tanL > 1e-6f) || !(tanU - tanD > 1e-6f) || !(halfW > 0.f) || !(halfH > 0.f)) return 0;
    Vec3 p[4]; float uv[4][2]; MenuQuadCorners(q, p, uv);
    struct V { Vec3 r; float u, v; } in[4], buf[8];
    const Quat inv = Conj(eyeQ);
    for (int i = 0; i < 4; ++i) {
        in[i] = {Rotate(inv, p[i] - eyeP), uv[i][0], uv[i][1]};
        if (!std::isfinite(in[i].r.x) || !std::isfinite(in[i].r.y) || !std::isfinite(in[i].r.z)) return 0;
    }
    int n = 0;
    for (int i = 0; i < 4; ++i) {   // Сазерленд — Ходжмен по плоскости -z = nearZ
        const V a = in[i], b = in[(i + 1) % 4];
        const bool ain = -a.r.z >= nearZ, bin = -b.r.z >= nearZ;
        if (ain) buf[n++] = a;
        if (ain != bin) {
            const float t = (-nearZ - a.r.z) / (b.r.z - a.r.z);
            buf[n++] = {{a.r.x + (b.r.x - a.r.x) * t, a.r.y + (b.r.y - a.r.y) * t, -nearZ}, a.u + (b.u - a.u) * t, a.v + (b.v - a.v) * t};
        }
    }
    if (n < 3) return 0;
    if (n > 6) n = 6;
    for (int i = 0; i < n; ++i) {
        const float zf = -buf[i].r.z, tx = buf[i].r.x / zf, ty = buf[i].r.y / zf;
        out[i] = {x0 + (tx - tanL) / (tanR - tanL) * halfW, y0 + (tanU - ty) / (tanU - tanD) * halfH, 1.f / zf, buf[i].u, buf[i].v};
    }
    return n;
}

// Одна точка мира на экране глаза; false — точка за ближней плоскостью (для лучей и курсора).
inline bool ProjectPointToEye(Vec3 world, Vec3 eyeP, Quat eyeQ, float tanL, float tanR, float tanU, float tanD,
                              float x0, float y0, float halfW, float halfH, QuadVert& out, float nearZ = 0.05f) {
    if (!(tanR - tanL > 1e-6f) || !(tanU - tanD > 1e-6f)) return false;
    const Vec3 r = Rotate(Conj(eyeQ), world - eyeP);
    const float zf = -r.z;
    if (!(zf >= nearZ) || !std::isfinite(r.x) || !std::isfinite(r.y)) return false;
    out = {x0 + (r.x / zf - tanL) / (tanR - tanL) * halfW, y0 + (tanU - r.y / zf) / (tanU - tanD) * halfH, 1.f / zf, 0.f, 0.f};
    return true;
}

// Пересечение луча с плоскостью плашки (как в host/flat_pointer.hpp): u вправо, v вниз; false — мимо плоскости/за спиной.
inline bool RayHitMenuQuad(const MenuQuad& q, Vec3 o, Vec3 d, float& u, float& v, Vec3& hit) {
    const float s = std::sin(q.yaw), c = std::cos(q.yaw);
    const Vec3 n{s, 0.f, c}, ex{c, 0.f, -s}, ey{0.f, 1.f, 0.f};
    const float den = n.x * d.x + n.y * d.y + n.z * d.z;
    if (std::fabs(den) < 1e-4f) return false;
    const Vec3 w = q.center - o;
    const float t = (n.x * w.x + n.y * w.y + n.z * w.z) / den;
    if (!(t > 0.f)) return false;
    hit = o + d * t;
    const Vec3 r = hit - q.center;
    const float x = r.x * ex.x + r.y * ex.y + r.z * ex.z, y = r.x * ey.x + r.y * ey.y + r.z * ey.z;
    u = x / q.width + 0.5f; v = 0.5f - y / q.height;
    return u >= 0.f && u <= 1.f && v >= 0.f && v <= 1.f;
}

}  // namespace mevr
