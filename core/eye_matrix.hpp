#pragma once
// Пункт 5 спеки: матрица сцены c0 (view*proj, D3D, строки-векторы, мир в UU) -> камера игры -> матрица глаза для XR-позы/FOV.
// c0 = V*P, где V = [right up fwd; -C.right -C.up -C.fwd], P = diag-перспектива (fx, fy, A, 1/B): столбцы c0 содержат
// fx*right, fy*up, (A-часть) и fwd (w = глубина), поэтому камеру можно получить без отдельных V и P.
// Матрица глаза: out = M * c0 * T. M переносит мировую точку так, как её видела бы игровая камера, окажись она в позе глаза;
// T меняет проекцию на асимметричный XR-FOV (масштаб и сдвиг clip.x/y; глубина не трогается).
#include <cmath>
#include "mevr_math.hpp"
#include "shm_protocol.hpp"
namespace mevr {
struct SceneCam { Vec3 right, up, fwd, pos; float fx = 0, fy = 0; };
struct EyeFrame { Vec3 right, up, fwd, pos; };   // глаз в мировых осях игры

namespace eyedetail {
inline float Dot(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline float Len(Vec3 a) { return std::sqrt(Dot(a, a)); }
}  // namespace eyedetail

inline bool DecomposeScene(const float* c, SceneCam* out) {
    using namespace eyedetail;
    for (int i = 0; i < 16; ++i) if (!std::isfinite(c[i])) return false;
    const Vec3 c0{c[0], c[4], c[8]}, c1{c[1], c[5], c[9]}, c3{c[3], c[7], c[11]};
    const float fx = Len(c0), fy = Len(c1), lw = Len(c3);
    if (fx < 0.05f || fx > 50.f || fy < 0.05f || fy > 50.f) return false;   // нет перспективной проекции
    if (lw < 0.97f || lw > 1.03f) return false;                              // w = глубина вдоль единичного взгляда
    SceneCam k;
    k.fx = fx; k.fy = fy;
    k.right = c0 * (1.f / fx); k.up = c1 * (1.f / fy); k.fwd = c3 * (1.f / lw);
    if (std::fabs(Dot(k.right, k.up)) > 0.02f || std::fabs(Dot(k.right, k.fwd)) > 0.02f || std::fabs(Dot(k.up, k.fwd)) > 0.02f) return false;
    k.pos = (k.right * (c[12] / fx) + k.up * (c[13] / fy) + k.fwd * (c[15] / lw)) * -1.f;
    *out = k;
    return true;
}

inline void Mul4(const float* a, const float* b, float* out) {
    float r[16];
    for (int i = 0; i < 4; ++i) for (int j = 0; j < 4; ++j) { float s = 0; for (int k = 0; k < 4; ++k) s += a[i * 4 + k] * b[k * 4 + j]; r[i * 4 + j] = s; }
    for (int i = 0; i < 16; ++i) out[i] = r[i];
}

inline void BuildEyeClip(const float* c0, const SceneCam& cam, const EyeFrame& eye, const EyeFov& fov, float* out) {
    using namespace eyedetail;
    const Vec3 g[3] = {cam.right, cam.up, cam.fwd}, e[3] = {eye.right, eye.up, eye.fwd};
    float M[16] = {};
    // линейная часть: p' = Cg + sum_i g_i * (e_i . (p - Ce)); в строках-векторах M[r][col] = sum_i g_i[col] * e_i[r]
    for (int col = 0; col < 3; ++col) {
        const float gc[3] = {col == 0 ? g[0].x : col == 1 ? g[0].y : g[0].z, col == 0 ? g[1].x : col == 1 ? g[1].y : g[1].z,
                             col == 0 ? g[2].x : col == 1 ? g[2].y : g[2].z};
        for (int r = 0; r < 3; ++r) {
            const float er[3] = {r == 0 ? e[0].x : r == 1 ? e[0].y : e[0].z, r == 0 ? e[1].x : r == 1 ? e[1].y : e[1].z,
                                 r == 0 ? e[2].x : r == 1 ? e[2].y : e[2].z};
            M[r * 4 + col] = gc[0] * er[0] + gc[1] * er[1] + gc[2] * er[2];
        }
    }
    // перенос: b = Cg - A*Ce, (A*Ce)[col] = sum_i g_i[col] * (e_i . Ce)
    const float d0 = Dot(e[0], eye.pos), d1 = Dot(e[1], eye.pos), d2 = Dot(e[2], eye.pos);
    M[12] = cam.pos.x - (g[0].x * d0 + g[1].x * d1 + g[2].x * d2);
    M[13] = cam.pos.y - (g[0].y * d0 + g[1].y * d1 + g[2].y * d2);
    M[14] = cam.pos.z - (g[0].z * d0 + g[1].z * d1 + g[2].z * d2);
    M[15] = 1.f;
    const float tl = std::tan(fov.left), tr = std::tan(fov.right), tu = std::tan(fov.up), td = std::tan(fov.down);
    const float T[16] = {2.f / ((tr - tl) * cam.fx), 0, 0, 0,
                         0, 2.f / ((tu - td) * cam.fy), 0, 0,
                         0, 0, 1, 0,
                         -(tr + tl) / (tr - tl), -(tu + td) / (tu - td), 0, 1};
    float tmp[16];
    Mul4(M, c0, tmp);
    Mul4(tmp, T, out);
}
}  // namespace mevr
