// Пункт 5 спеки (стерео): разложение матрицы сцены c0 (view*proj, строки-векторы, мировое пространство UU)
// и построение матрицы глаза для XR-позы/FOV. Тесты проверяют проекцию точек, а не внутренние поля.
#include <cmath>
#include "../core/eye_matrix.hpp"
#include "../core/shm_protocol.hpp"
#include "harness.hpp"
using namespace mevr;

namespace {
// c0 = V * P по правилам D3D (LH, строки-векторы): v = (p - C) в базисе (right, up, fwd), потом проекция.
void MakeC0(Vec3 right, Vec3 up, Vec3 fwd, Vec3 C, float fx, float fy, float zn, float zf, float* c) {
    const float V[16] = {right.x, up.x, fwd.x, 0, right.y, up.y, fwd.y, 0, right.z, up.z, fwd.z, 0,
                         -(C.x * right.x + C.y * right.y + C.z * right.z), -(C.x * up.x + C.y * up.y + C.z * up.z),
                         -(C.x * fwd.x + C.y * fwd.y + C.z * fwd.z), 1};
    const float A = zf / (zf - zn), B = -zn * zf / (zf - zn);
    const float P[16] = {fx, 0, 0, 0, 0, fy, 0, 0, 0, 0, A, 1, 0, 0, B, 0};
    for (int r = 0; r < 4; ++r) for (int k = 0; k < 4; ++k) {
        float s = 0; for (int j = 0; j < 4; ++j) s += V[r * 4 + j] * P[j * 4 + k]; c[r * 4 + k] = s;
    }
}
// Проекция точки: clip = [p,1]*c; возвращает NDC (x/w, y/w).
bool Ndc(const float* c, Vec3 p, float* x, float* y) {
    float cx = p.x * c[0] + p.y * c[4] + p.z * c[8] + c[12];
    float cy = p.x * c[1] + p.y * c[5] + p.z * c[9] + c[13];
    float cw = p.x * c[3] + p.y * c[7] + p.z * c[11] + c[15];
    if (cw < 1e-4f) return false;
    *x = cx / cw; *y = cy / cw; return true;
}
// Игровая камера: смотрит по +X, вправо +Y, вверх +Z (оси UE), в точке (100, 200, 170), fov ~ 90 по горизонтали
const Vec3 kR{0, 1, 0}, kU{0, 0, 1}, kF{1, 0, 0}, kC{100, 200, 170};
}  // namespace

TEST(eye_decompose_recovers_camera) {
    float c[16]; MakeC0(kR, kU, kF, kC, 1.0f, 1.7778f, 10, 20000, c);
    SceneCam cam;
    CHECK(DecomposeScene(c, &cam));
    CHECK_NEAR(cam.fx, 1.0, 1e-3); CHECK_NEAR(cam.fy, 1.7778, 1e-3);
    CHECK_NEAR(cam.right.y, 1.0, 1e-4); CHECK_NEAR(cam.up.z, 1.0, 1e-4); CHECK_NEAR(cam.fwd.x, 1.0, 1e-4);
    CHECK_NEAR(cam.pos.x, 100.0, 0.05); CHECK_NEAR(cam.pos.y, 200.0, 0.05); CHECK_NEAR(cam.pos.z, 170.0, 0.05);
}
TEST(eye_decompose_rotated_camera) {
    // камера повёрнута на 40 градусов вокруг Z и наклонена вниз
    const float a = 0.7f, cs = std::cos(a), sn = std::sin(a);
    Vec3 f{cs, sn, -0.3f}; float l = std::sqrt(f.x * f.x + f.y * f.y + f.z * f.z); f = {f.x / l, f.y / l, f.z / l};
    Vec3 r{-sn, cs, 0};
    Vec3 u{r.y * f.z - r.z * f.y, r.z * f.x - r.x * f.z, r.x * f.y - r.y * f.x};   // r x f
    float ul = std::sqrt(u.x * u.x + u.y * u.y + u.z * u.z); u = {u.x / ul, u.y / ul, u.z / ul};
    float c[16]; MakeC0(r, u, f, {-50, 30, 160}, 0.9f, 1.6f, 10, 20000, c);
    SceneCam cam; CHECK(DecomposeScene(c, &cam));
    CHECK_NEAR(cam.pos.x, -50.0, 0.1); CHECK_NEAR(cam.pos.y, 30.0, 0.1); CHECK_NEAR(cam.pos.z, 160.0, 0.1);
    CHECK_NEAR(cam.fwd.x, f.x, 1e-4); CHECK_NEAR(cam.right.y, r.y, 1e-4);
}
TEST(eye_decompose_rejects_non_scene_matrices) {
    SceneCam cam; float z[16] = {};
    CHECK(!DecomposeScene(z, &cam));                       // нули
    float id[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    CHECK(!DecomposeScene(id, &cam));                      // нет перспективы (w не зависит от глубины)
    float c[16]; MakeC0(kR, kU, kF, kC, 1.0f, 1.7778f, 10, 20000, c);
    for (int k = 0; k < 4; ++k) { c[k] *= 3.f; c[4 + k] *= 0.5f; c[8 + k] *= 1.f; }   // искажённые столбцы: базис не ортогонален
    c[3] += 0.4f; c[7] += 0.5f;
    CHECK(!DecomposeScene(c, &cam));
    float nan[16]; MakeC0(kR, kU, kF, kC, 1.0f, 1.7778f, 10, 20000, nan); nan[5] = NAN;
    CHECK(!DecomposeScene(nan, &cam));
}
TEST(eye_same_pose_and_fov_gives_same_matrix) {
    float c[16], o[16]; MakeC0(kR, kU, kF, kC, 1.0f, 1.7778f, 10, 20000, c);
    SceneCam cam; CHECK(DecomposeScene(c, &cam));
    EyeFov fov{-std::atan(1.0f / 1.0f), std::atan(1.0f / 1.0f), std::atan(1.0f / 1.7778f), -std::atan(1.0f / 1.7778f)};
    BuildEyeClip(c, cam, {kR, kU, kF, kC}, fov, o);
    for (int i = 0; i < 16; ++i) CHECK_NEAR(o[i], c[i], 1e-2 * (1 + std::fabs(c[i])));
}
TEST(eye_translation_shifts_world_the_other_way) {
    float c[16], o[16]; MakeC0(kR, kU, kF, kC, 1.0f, 1.7778f, 10, 20000, c);
    SceneCam cam; CHECK(DecomposeScene(c, &cam));
    EyeFov fov{-std::atan(1.0f), std::atan(1.0f), std::atan(1.0f / 1.7778f), -std::atan(1.0f / 1.7778f)};
    const float d = 3.2f;   // глаз сдвинут вправо на 3.2 UU
    BuildEyeClip(c, cam, {kR, kU, kF, kC + kR * d}, fov, o);
    const Vec3 p{600, 250, 150};
    float ox, oy, gx, gy;
    CHECK(Ndc(o, p, &ox, &oy)); CHECK(Ndc(c, p - kR * d, &gx, &gy));
    CHECK_NEAR(ox, gx, 1e-4); CHECK_NEAR(oy, gy, 1e-4);
}
TEST(eye_off_axis_fov_shifts_center) {
    float c[16], o[16]; MakeC0(kR, kU, kF, kC, 1.0f, 1.7778f, 10, 20000, c);
    SceneCam cam; CHECK(DecomposeScene(c, &cam));
    // XR-подобный асимметричный FOV: влево 50, вправо 40, вверх 45, вниз 55 градусов
    const float d2r = 3.14159265f / 180.f;
    EyeFov fov{-50 * d2r, 40 * d2r, 45 * d2r, -55 * d2r};
    BuildEyeClip(c, cam, {kR, kU, kF, kC}, fov, o);
    // точка точно по взгляду: tan_x = 0 -> ndc = -(tr+tl)/(tr-tl)
    float x, y; CHECK(Ndc(o, kC + kF * 500.f, &x, &y));
    const float tl = std::tan(fov.left), tr = std::tan(fov.right), tu = std::tan(fov.up), td = std::tan(fov.down);
    CHECK_NEAR(x, -(tr + tl) / (tr - tl), 1e-4); CHECK_NEAR(y, -(tu + td) / (tu - td), 1e-4);
    // края кадра: направления на границы FOV дают ndc = -1/+1
    const Vec3 left = kC + kF * 500.f + kR * (500.f * tl), up = kC + kF * 500.f + kU * (500.f * tu);
    CHECK(Ndc(o, left, &x, &y)); CHECK_NEAR(x, -1.0, 1e-4);
    CHECK(Ndc(o, up, &x, &y)); CHECK_NEAR(y, 1.0, 1e-4);
}
TEST(eye_rotated_eye_looks_at_its_forward) {
    float c[16], o[16]; MakeC0(kR, kU, kF, kC, 1.0f, 1.7778f, 10, 20000, c);
    SceneCam cam; CHECK(DecomposeScene(c, &cam));
    EyeFov fov{-0.9f, 0.9f, 0.9f, -0.9f};
    const float a = 0.5f, cs = std::cos(a), sn = std::sin(a);   // глаз повёрнут вокруг Z (up) на 0.5 рад
    Vec3 ef{cs, sn, 0}, er{-sn, cs, 0}, eu{0, 0, 1};
    BuildEyeClip(c, cam, {er, eu, ef, kC}, fov, o);
    float x, y; CHECK(Ndc(o, kC + ef * 700.f, &x, &y));
    CHECK_NEAR(x, 0.0, 1e-4); CHECK_NEAR(y, 0.0, 1e-4);
    CHECK(Ndc(o, kC + er * 100.f + ef * 700.f, &x, &y)); CHECK(x > 0.0f);   // правее взгляда -> правее центра
}
TEST(eye_depth_is_preserved) {
    float c[16], o[16]; MakeC0(kR, kU, kF, kC, 1.0f, 1.7778f, 10, 20000, c);
    SceneCam cam; CHECK(DecomposeScene(c, &cam));
    EyeFov fov{-0.9f, 0.7f, 0.8f, -0.9f};
    BuildEyeClip(c, cam, {kR, kU, kF, kC + kR * 3.f}, fov, o);
    const Vec3 p{900, 200, 170};
    // z_clip/w меняется только от расстояния вдоль взгляда: сдвиг вправо не должен менять глубину
    float zc = p.x * o[2] + p.y * o[6] + p.z * o[10] + o[14], wc = p.x * o[3] + p.y * o[7] + p.z * o[11] + o[15];
    float zg = p.x * c[2] + p.y * c[6] + p.z * c[10] + c[14], wg = p.x * c[3] + p.y * c[7] + p.z * c[11] + c[15];
    CHECK_NEAR(zc / wc, zg / wg, 1e-4);
}
