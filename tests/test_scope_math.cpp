// Пункт 5 спеки ME_SNIPER_LASER_SCOPE (T-SCOPE-DESIGN): метрика глаз—линза, проявление с гистерезисом,
// выбор глаза, базис/FOV узкого кадра по оси ствола, сдвиг ближней плоскости, углы квада апертуры.
// Проверяем проекцию точек, как в test_eye_matrix.cpp, а не внутренние поля.
#include <cmath>
#include "../core/scope_math.hpp"
#include "../core/shm_protocol.hpp"
#include "harness.hpp"
using namespace mevr;

namespace {
// Как в test_eye_matrix.cpp: c0 = V*P (D3D, LH, строки-векторы, мир в UU).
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
// NDC (x/w, y/w, z/w) точки; false — за камерой (w <= 0).
bool Ndc3(const float* c, Vec3 p, float* x, float* y, float* z, float* w) {
    const float cx = p.x * c[0] + p.y * c[4] + p.z * c[8] + c[12];
    const float cy = p.x * c[1] + p.y * c[5] + p.z * c[9] + c[13];
    const float cz = p.x * c[2] + p.y * c[6] + p.z * c[10] + c[14];
    const float cw = p.x * c[3] + p.y * c[7] + p.z * c[11] + c[15];
    if (cw < 1e-4f) return false;
    *x = cx / cw; *y = cy / cw; *z = cz / cw; *w = cw;
    return true;
}
// Игровая камера смотрит +X (оси UE), линза — центр окуляра, ствол +X; uuPerM = 100.
const Vec3 kR{0, 1, 0}, kU{0, 0, 1}, kF{1, 0, 0}, kC{100, 200, 170}, kOcular{40, 200, 171}, kBarrel{1, 0, 0};
const float kUu = 100.f;
}  // namespace

// --- 30.11 (задача SNIPER, лог mevr.log 651–725 с, миссия Convoy): линза ни разу не проявилась при
// естественном прицеливании — захват срабатывал («линза включена: глаз до окуляра 17.9 см», alpha=0.00),
// но глаз вставал на оси ствола в 12–22 см позади окуляра: бок 10–16 см, угол 27–77° (окуляр поднят
// над осью ствола на scope.up, кисть держит винтовку ниже головы). Прежний бокс (lat 5 см / конус 40°)
// давал alpha=0 всегда. «Снайперский» бокс из ядра должен принимать эти позы и гасить линзу издалека.
TEST(scope_sniper_box_accepts_hmd_aim_metrics) {
    const ScopeBox box = SniperScopeBox();
    const float near[][3] = {   // (дист см, бок см, угол°) — строки лога «[sniper-scope] метрика», 667–669 с
        {15.1f, 11.9f, 52.f}, {12.7f, 12.4f, 77.f}, {21.1f, 9.5f, 27.f}, {17.6f, 15.7f, 63.f}};
    for (const auto& r : near) {
        ScopeEyeMetric m; m.valid = true; m.distM = r[0] / 100.f; m.latM = r[1] / 100.f; m.axisDeg = r[2];
        CHECK(ScopeEyeAlpha(m, box) > 0.5f);
    }
    const float far[][3] = {    // издалека/сильно мимо — линза не проявляется (лог 651–703 с)
        {46.0f, 44.9f, 77.f}, {83.0f, 57.9f, 44.f}, {33.5f, 31.1f, 112.f}};
    for (const auto& r : far) {
        ScopeEyeMetric m; m.valid = true; m.distM = r[0] / 100.f; m.latM = r[1] / 100.f; m.axisDeg = r[2];
        CHECK_NEAR(ScopeEyeAlpha(m, box), 0.0, 1e-4);
    }
}
TEST(scope_sniper_box_gate_matches_hmd_distances) {
    const ScopeBox box = SniperScopeBox(); ScopeGate gate;
    CHECK(gate.Update(0.175f, box));   // «линза включена: 17.9 см» — захват ближе onM
    CHECK(gate.active);
    CHECK(gate.Update(0.24f, box));    // между порогами — держится (гистерезис)
    CHECK(gate.active);
    CHECK(!gate.Update(0.50f, box));   // дальше offM (0.32) — выключилась
    CHECK(!gate.active);
}
TEST(scope_metric_eye_behind_lens_on_axis) {
    const Vec3 eye{kOcular.x - 10.f, kOcular.y, kOcular.z};   // 10 см позади окуляра по оси
    const ScopeEyeMetric m = ScopeMetric(eye, kOcular, kBarrel, kUu);
    CHECK(m.valid);
    CHECK_NEAR(m.distM, 0.10, 1e-4);
    CHECK_NEAR(m.latM, 0.0, 1e-4);
    CHECK_NEAR(m.axisDeg, 0.0, 1e-3);
}
TEST(scope_metric_eye_off_axis) {
    const Vec3 eye{kOcular.x - 10.f, kOcular.y + 3.f, kOcular.z + 4.f};   // 3 UU вбок, 4 вверх
    const ScopeEyeMetric m = ScopeMetric(eye, kOcular, kBarrel, kUu);
    CHECK(m.valid);
    CHECK_NEAR(m.latM, 0.05, 1e-3);   // sqrt(3^2+4^2)/100
    CHECK(m.axisDeg > 0.f && m.axisDeg < 90.f);
    CHECK_NEAR(m.distM, std::sqrt(10.f * 10.f + 3.f * 3.f + 4.f * 4.f) / 100.f, 1e-4);
}
TEST(scope_metric_invalid_inputs) {
    ScopeEyeMetric m = ScopeMetric(kOcular, kOcular, kBarrel, kUu);   // глаз в самой линзе
    CHECK(!m.valid);
    m = ScopeMetric(kOcular - kBarrel * 10.f, kOcular, kBarrel, 0.f);   // мусорный масштаб
    CHECK(!m.valid);
}
TEST(scope_alpha_fades_with_distance) {
    ScopeBox box;
    ScopeEyeMetric m; m.valid = true; m.latM = 0; m.axisDeg = 0;
    m.distM = box.fullM;  CHECK_NEAR(ScopeEyeAlpha(m, box), 1.0, 1e-4);
    m.distM = 0.f;        CHECK_NEAR(ScopeEyeAlpha(m, box), 1.0, 1e-4);
    m.distM = box.fadeM;  CHECK_NEAR(ScopeEyeAlpha(m, box), 0.0, 1e-4);
    m.distM = (box.fullM + box.fadeM) * 0.5f;
    const float mid = ScopeEyeAlpha(m, box);
    CHECK(mid > 0.f && mid < 1.f);
    float prev = 1.f;
    for (float d = box.fullM; d <= box.fadeM; d += 0.005f) {   // монотонно убывает
        m.distM = d; const float a = ScopeEyeAlpha(m, box);
        CHECK(a <= prev + 1e-6); prev = a;
    }
}
TEST(scope_alpha_gates_lateral_and_cone) {
    ScopeBox box;
    ScopeEyeMetric m; m.valid = true; m.distM = 0.05f;
    m.latM = box.latM * 0.5f; m.axisDeg = 0.f;
    CHECK(ScopeEyeAlpha(m, box) > 0.9f);
    m.latM = box.latM * 1.8f;   // за спадом бокового допуска
    CHECK_NEAR(ScopeEyeAlpha(m, box), 0.0, 1e-4);
    m.latM = 0.f; m.axisDeg = box.coneDeg * 1.6f;   // глаз смотрит мимо линзы
    CHECK_NEAR(ScopeEyeAlpha(m, box), 0.0, 1e-4);
}
TEST(scope_gate_hysteresis) {
    ScopeBox box; ScopeGate gate;
    CHECK(!gate.Update(0.30f, box));   // далеко — не включается
    CHECK(!gate.active);
    CHECK(gate.Update(0.11f, box));    // ближе onM — включился
    CHECK(gate.active);
    CHECK(gate.Update(0.16f, box));    // между порогами — держится (гистерезис)
    CHECK(gate.active);
    CHECK(!gate.Update(0.21f, box));   // дальше offM — выключился
    CHECK(!gate.active);
    CHECK(!gate.Update(0.17f, box));   // между порогами — не включается обратно
    CHECK(gate.Update(0.05f, box));    // снова близко
    CHECK(gate.active);
}
TEST(scope_pick_eye_by_alpha) {
    const float a[2] = {0.8f, 0.2f};
    CHECK(ScopePickEye(a) == 0);
    const float b[2] = {0.1f, 0.9f};
    CHECK(ScopePickEye(b) == 1);
    const float z[2] = {0.f, 0.f};
    CHECK(ScopePickEye(z) == -1);
    const float p[2] = {0.9f, 0.1f};
    CHECK(ScopePickEye(p, 1) == 1);      // ручной выбор ведущего глаза
    CHECK(ScopePickEye(p, 0) == 0);
    const float q[2] = {0.9f, 0.f};
    CHECK(ScopePickEye(q, 1) == 0);      // выбранный глаз не видит линзу — автоматический
}
TEST(scope_eye_frame_orthonormal_along_barrel) {
    const float a = 0.6f, cs = std::cos(a), sn = std::sin(a);   // ствол повёрнут на ~34° вокруг Z и приподнят
    const Vec3 barrel{cs, sn, 0.25f};
    const EyeFrame f = ScopeEyeFrame(kOcular, barrel);
    auto dot = [](Vec3 x, Vec3 y) { return x.x * y.x + x.y * y.y + x.z * y.z; };
    auto len = [&](Vec3 x) { return std::sqrt(dot(x, x)); };
    CHECK_NEAR(len(f.right), 1.0, 1e-4); CHECK_NEAR(len(f.up), 1.0, 1e-4); CHECK_NEAR(len(f.fwd), 1.0, 1e-4);
    CHECK_NEAR(dot(f.right, f.up), 0.0, 1e-4);
    CHECK_NEAR(dot(f.right, f.fwd), 0.0, 1e-4);
    CHECK_NEAR(dot(f.up, f.fwd), 0.0, 1e-4);
    const float bl = (float)std::sqrt(dot(barrel, barrel));
    CHECK_NEAR(dot(f.fwd, barrel * (1.f / bl)), 1.0, 1e-4);   // fwd = ствол
    CHECK(dot(f.up, kU) > 0.5f);   // up ближе к мировому верху
    CHECK(f.pos.x == kOcular.x && f.pos.y == kOcular.y && f.pos.z == kOcular.z);
}
TEST(scope_eye_frame_vertical_barrel_fallback) {
    const EyeFrame f = ScopeEyeFrame(kOcular, Vec3{0.f, 0.f, 1.f});   // ствол строго вверх
    auto dot = [](Vec3 x, Vec3 y) { return x.x * y.x + x.y * y.y + x.z * y.z; };
    CHECK_NEAR(dot(f.right, f.up), 0.0, 1e-4);
    CHECK_NEAR(dot(f.right, f.fwd), 0.0, 1e-4);
    CHECK_NEAR(dot(f.up, f.fwd), 0.0, 1e-4);
    CHECK_NEAR(f.fwd.z, 1.0, 1e-4);
}
TEST(scope_fov_narrow_symmetric) {
    const EyeFov f = ScopeFov(4.f, 1.f);
    CHECK_NEAR(std::tan(f.right), std::tan(4.f * kPi / 180.f), 1e-6);
    CHECK_NEAR(std::tan(f.left), -std::tan(4.f * kPi / 180.f), 1e-6);
    CHECK_NEAR(std::tan(f.up), std::tan(4.f * kPi / 180.f), 1e-6);
    CHECK_NEAR(std::tan(f.down), -std::tan(4.f * kPi / 180.f), 1e-6);
    const EyeFov w = ScopeFov(4.f, 2.f);   // широкий RT: вертикальный полуугол вдвое меньше
    CHECK_NEAR(std::tan(w.up) * 2.f, std::tan(4.f * kPi / 180.f), 1e-5);
}
TEST(scope_near_remap_moves_near_plane) {
    float c0[16]; MakeC0(kR, kU, kF, kC, 1.0f, 1.7778f, 10, 20000, c0);
    SceneCam cam; CHECK(DecomposeScene(c0, &cam));
    const EyeFrame lens = ScopeEyeFrame(kOcular, kBarrel);
    float clip[16]; BuildEyeClip(c0, cam, lens, ScopeFov(4.f, 1.f), clip);
    float rz[16]; CHECK(ScopeNearRemap(10.f, 20000.f, 80.f, rz));
    float out[16]; Mul4(clip, rz, out);
    float x, y, z, w;
    const Vec3 nearP = kOcular + kF * 80.f;    // ровно новая ближняя плоскость
    CHECK(Ndc3(out, nearP, &x, &y, &z, &w)); CHECK_NEAR(z, 0.0, 1e-3);
    const Vec3 farP = kOcular + kF * 20000.f;
    CHECK(Ndc3(out, farP, &x, &y, &z, &w)); CHECK_NEAR(z, 1.0, 1e-3);
    const Vec3 closeP = kOcular + kF * 40.f;   // ближе новой ближней — отсекается
    float cz = closeP.x * out[2] + closeP.y * out[6] + closeP.z * out[10] + out[14];
    float cw = closeP.x * out[3] + closeP.y * out[7] + closeP.z * out[11] + out[15];
    CHECK(cz / cw < 0.f);
    const Vec3 midP = kOcular + kF * 1000.f;
    CHECK(Ndc3(out, midP, &x, &y, &z, &w)); CHECK(z > 0.f && z < 1.f);
}
TEST(scope_near_remap_keeps_xy_and_w) {
    float c0[16]; MakeC0(kR, kU, kF, kC, 1.0f, 1.7778f, 10, 20000, c0);
    SceneCam cam; CHECK(DecomposeScene(c0, &cam));
    float clip[16]; BuildEyeClip(c0, cam, ScopeEyeFrame(kOcular, kBarrel), ScopeFov(4.f, 1.f), clip);
    float rz[16]; CHECK(ScopeNearRemap(10.f, 20000.f, 80.f, rz));
    float out[16]; Mul4(clip, rz, out);
    const Vec3 p = kOcular + kF * 5000.f + kR * 60.f;
    float x1, y1, z1, w1, x2, y2, z2, w2;
    CHECK(Ndc3(clip, p, &x1, &y1, &z1, &w1));
    CHECK(Ndc3(out, p, &x2, &y2, &z2, &w2));
    CHECK_NEAR(x1, x2, 1e-5); CHECK_NEAR(y1, y2, 1e-5);   // кадр не сдвигается
    CHECK_NEAR(w1, w2, 1e-3);                              // w (глубина для rhw) не меняется
}
TEST(scope_near_remap_rejects_bad_args) {
    float rz[16];
    CHECK(!ScopeNearRemap(10.f, 20000.f, 20000.f, rz));   // новая ближняя = far
    CHECK(!ScopeNearRemap(10.f, 20000.f, 25000.f, rz));   // за far
    CHECK(!ScopeNearRemap(20000.f, 10.f, 80.f, rz));      // zn >= zf
    CHECK(!ScopeNearRemap(0.f, 20000.f, 80.f, rz));       // нулевая ближняя
}
TEST(scope_matrix_centers_barrel_direction) {
    // Камера игры смотрит +X, ствол повёрнут на 30°: точка вдоль СТВОЛА — в центре кадра линзы.
    float c0[16]; MakeC0(kR, kU, kF, kC, 1.0f, 1.7778f, 10, 20000, c0);
    SceneCam cam; CHECK(DecomposeScene(c0, &cam));
    const float a = 30.f * kPi / 180.f;
    const Vec3 barrel{std::cos(a), std::sin(a), 0.f};
    const EyeFrame lens = ScopeEyeFrame(kOcular, barrel);
    float clip[16]; BuildEyeClip(c0, cam, lens, ScopeFov(4.f, 1.f), clip);
    float x, y, z, w;
    const Vec3 p = kOcular + barrel * 5000.f;
    CHECK(Ndc3(clip, p, &x, &y, &z, &w));
    CHECK_NEAR(x, 0.0, 1e-4); CHECK_NEAR(y, 0.0, 1e-4);
    // край кадра: tan(4°)*5000 вдоль «право» базиса линзы -> ndc.x = +1
    const Vec3 edge = p + lens.right * (std::tan(4.f * kPi / 180.f) * 5000.f);
    CHECK(Ndc3(clip, edge, &x, &y, &z, &w));
    CHECK_NEAR(x, 1.0, 1e-3);
    // вне узкого конуса (в 3 раза шире края) — за кадром
    const Vec3 out3 = p + lens.right * (std::tan(12.f * kPi / 180.f) * 5000.f);
    CHECK(Ndc3(clip, out3, &x, &y, &z, &w));
    CHECK(x > 1.5f);
}
TEST(scope_quad_corners_in_aperture_plane) {
    const EyeFrame lens = ScopeEyeFrame(kOcular, kBarrel);
    const float r = 0.025f * kUu;   // апертура 2.5 см в UU
    Vec3 pos[4]; float uv[4][2];
    ScopeQuadCorners(kOcular, kBarrel, lens.up, r, pos, uv);
    auto dot = [](Vec3 x, Vec3 y) { return x.x * y.x + x.y * y.y + x.z * y.z; };
    for (int i = 0; i < 4; ++i) {
        const Vec3 d = pos[i] - kOcular;
        CHECK_NEAR(dot(d, kBarrel), 0.0, 1e-3);   // в плоскости, перпендикулярной оси
        CHECK_NEAR(std::sqrt(dot(d, d)), r * std::sqrt(2.f), 1e-3);
    }
    CHECK_NEAR(dot(pos[0] - pos[2], pos[0] - pos[2]), (2.f * r) * (2.f * r) * 2.f, 1e-3);   // TL-BR — диагональ
    CHECK(uv[0][0] == 0.f && uv[0][1] == 0.f);   // TL
    CHECK(uv[2][0] == 1.f && uv[2][1] == 1.f);   // BR
    // «верх» квада — вверх базиса линзы
    const Vec3 up2 = pos[0] - pos[3];   // TL-BL = вертикальная грань квада
    CHECK(dot(up2, lens.up) > 0.9f * std::sqrt(dot(up2, up2)));
}
TEST(scope_end_to_end_lens_matrix_full_pipeline) {
    // Полный конвейер: узкий кадр по стволу + отодвинутая ближняя + сдвиг окуляра от камеры.
    float c0[16]; MakeC0(kR, kU, kF, kC, 1.0f, 1.7778f, 10, 20000, c0);
    SceneCam cam; CHECK(DecomposeScene(c0, &cam));
    const float a = 30.f * kPi / 180.f;
    const Vec3 barrel{std::cos(a), std::sin(a), 0.f};
    const EyeFrame lens = ScopeEyeFrame(kOcular, barrel);
    float clip[16]; BuildEyeClip(c0, cam, lens, ScopeFov(4.f, 1.f), clip);
    float rz[16]; CHECK(ScopeNearRemap(10.f, 20000.f, 80.f, rz));
    float out[16]; Mul4(clip, rz, out);
    float x, y, z, w;
    // цель в 100 м вдоль ствола — центр кадра, в глубине [0..1]
    const Vec3 target = kOcular + barrel * 10000.f;
    CHECK(Ndc3(out, target, &x, &y, &z, &w));
    CHECK_NEAR(x, 0.0, 1e-4); CHECK_NEAR(y, 0.0, 1e-4); CHECK(z > 0.f && z < 1.f);
    // оружие (0.5 м перед окуляром) — отсечено дальней ближ plane
    const Vec3 gun = kOcular + barrel * 50.f;
    float cz = gun.x * out[2] + gun.y * out[6] + gun.z * out[10] + out[14];
    float cw = gun.x * out[3] + gun.y * out[7] + gun.z * out[11] + out[15];
    CHECK(cz / cw < 0.f);
}

TEST(scope_eye_frame_up_follows_weapon_roll) {
    // оружие повёрнуто вокруг оси ствола на 90°: «верх» оружия = мировой +Y -> up кадра линзы совпадает с ним, а не с мировым Z
    const Vec3 barrel{0.f, 0.f, -1.f}, wup{1.f, 0.f, 0.f};
    const EyeFrame f = ScopeEyeFrameUp({0.f, 0.f, 0.f}, barrel, wup);
    CHECK(std::fabs(f.up.x - 1.f) < 1e-5f && std::fabs(f.up.y) < 1e-5f && std::fabs(f.up.z) < 1e-5f);
    CHECK(std::fabs(f.fwd.z + 1.f) < 1e-5f);
    // верх параллелен стволу — запасной вариант (мировой верх), базис не вырождается
    const EyeFrame g = ScopeEyeFrameUp({0.f, 0.f, 0.f}, {0.f, 1.f, 0.f}, {0.f, 1.f, 0.f});
    CHECK(std::isfinite(g.up.x) && std::fabs(g.up.x * g.up.x + g.up.y * g.up.y + g.up.z * g.up.z - 1.f) < 1e-4f);
}
