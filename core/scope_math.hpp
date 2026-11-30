#pragma once
// Чистая математика линзы-прицела (T-SCOPE-DESIGN, пункт 5 спеки ME_SNIPER_LASER_SCOPE): расстояние
// глаз—линза и коэффициент проявления с гистерезисом, выбор глаза, базис и FOV узкого кадра по оси
// ствола, сдвиг ближней плоскости (оторвать кадр линзы от геометрии оружия), углы квада апертуры.
// Координаты — UU мира игры, как в eye_matrix.hpp; D3D/UE не подключаются, всё тестируется тестами.
#include <cmath>
#include "mevr_math.hpp"
#include "shm_protocol.hpp"
#include "eye_matrix.hpp"
namespace mevr {
namespace scopedetail {
inline float Dot(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline float Len(Vec3 a) { return std::sqrt(Dot(a, a)); }
inline Vec3 Cross(Vec3 a, Vec3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
inline Vec3 Norm(Vec3 a) { const float l = Len(a); return l > 1e-9f ? a * (1.f / l) : a; }
inline float Clamp01(float v) { return v < 0.f ? 0.f : (v > 1.f ? 1.f : v); }
inline float Smooth01(float t) { t = Clamp01(t); return t * t * (3.f - 2.f * t); }
}  // namespace scopedetail

// Параметры «глазного бокса» линзы: где и как плавно проявляется картинка. Метры.
struct ScopeBox {
    float fullM = 0.06f;    // ближе — проявлена полностью (глаз у окуляра)
    float fadeM = 0.15f;    // дальше — ноль (начало проявления)
    float latM = 0.035f;    // боковое смещение глаза от оси ствола: дальше — ноль
    float coneDeg = 30.f;   // глаз смотрит на линзу не дальше этого угла от оси ствола
    float onM = 0.12f;      // гистерезис захвата: включить, когда минимальное расстояние глаз < onM
    float offM = 0.20f;     // выключить, когда > offM (дороже включения — нет мерцания на границе)
};
// Метрика одного глаза относительно линзы (ocular — центр окуляра, UU; barrel — единичная ось ствола).
struct ScopeEyeMetric { float distM = 0, latM = 0, axisDeg = 0; bool valid = false; };
inline ScopeEyeMetric ScopeMetric(Vec3 eye, Vec3 ocular, Vec3 barrel, float uuPerM) {
    using scopedetail::Dot; using scopedetail::Len; using scopedetail::Cross;
    ScopeEyeMetric m;
    const Vec3 d = ocular - eye;   // от глаза к линзе
    const float len = Len(d);
    if (!(len > 1e-3f) || !(uuPerM > 1e-3f)) return m;   // глаз в самой линзе/мусор — не валидно
    m.valid = true;
    m.distM = len / uuPerM;
    m.latM = Len(Cross(d, barrel)) / uuPerM;   // расстояние от глаза до прямой оси ствола
    const float c = Dot(d, barrel) / len;      // косинус угла (глаз->линза) к оси
    m.axisDeg = std::acos(c < -1.f ? -1.f : (c > 1.f ? 1.f : c)) * 57.29578f;
    return m;
}
// Коэффициент проявления в одном глазу: плавный по расстоянию, боку и углу, 0..1.
inline float ScopeEyeAlpha(const ScopeEyeMetric& m, const ScopeBox& box) {
    using scopedetail::Smooth01;
    if (!m.valid || !(box.fadeM > box.fullM)) return 0.f;
    const float dist = Smooth01((box.fadeM - m.distM) / (box.fadeM - box.fullM));
    const float lat = 1.f - Smooth01((m.latM - box.latM) / (box.latM * 0.6f));      // спад до нуля за 60% сверх допуска
    const float cone = 1.f - Smooth01((m.axisDeg - box.coneDeg) / (box.coneDeg * 0.5f));
    return dist * lat * cone;
}
// Гистерезис захвата линзы (экономия GPU): включение ближе onM, выключение дальше offM.
struct ScopeGate {
    bool active = false;
    bool Update(float minEyeDistM, const ScopeBox& box) {
        if (active) { if (minEyeDistM > box.offM) active = false; }
        else if (minEyeDistM < box.onM) active = true;
        return active;
    }
};
// «Снайперский» глазной бокс линзы — единственное место с этими порогами (не задавать инлайн в game/).
// 30.11, HMD-лог Convoy (651–725 с): при естественном прицеливании глаз встаёт НА ОСИ СТВОЛА в 12–22 см
// позади окуляра — бок 10–16 см (окуляр поднят на weapon.scope.up, кисть держит винтовку ниже головы),
// угол глаз→окуляр 27–77°. Прежний бокс (lat 5 см / конус 40° / fade 22 см) давал alpha=0 всегда:
// захват включался («линза включена: глаз до окуляра 17.9 см»), но ScopePickEye возвращал -1 и линза
// не рисовалась ни разу. Пороги ниже принимают позы из лога и по-прежнему гасят линзу издалека.
inline ScopeBox SniperScopeBox() {
    ScopeBox b;
    // 30.11 (HMD): расширение бокса до 0.20/0.45/0.16/0.34/0.45 откатили — пользователь: раньше было лучше; причина «линзы нет» была в якоре (ось «верх» оружия), не в боксе.
    b.fullM = 0.10f;
    b.fadeM = 0.35f;
    b.latM = 0.13f;     // боковой допуск: глаз на оси ствола, окуляр на scope.up выше — это не «мимо линзы»
    b.coneDeg = 75.f;
    b.onM = 0.22f;
    b.offM = 0.32f;
    return b;
}
// Глаз, которым смотрят в линзу: максимальная альфа; prefer (0/1) — ручной выбор ведущего глаза, -1 — авто.
inline int ScopePickEye(const float alpha[2], int prefer = -1) {
    if (prefer == 0 || prefer == 1) { if (alpha[prefer] > 0.f) return prefer; }
    if (alpha[0] > 0.f && alpha[0] >= alpha[1]) return 0;
    if (alpha[1] > 0.f) return 1;
    return -1;
}
// Ориентация кадра линзы: fwd = ось ствола, up — ближайший к мировому верху (UE: Z). Ствол вертикален —
// запасной верх от мировой оси X, чтобы базис не вырождался.
inline EyeFrame ScopeEyeFrame(Vec3 ocular, Vec3 barrel) {
    using scopedetail::Cross; using scopedetail::Norm; using scopedetail::Len;
    const Vec3 f = Norm(barrel);
    const Vec3 worldUp{0.f, 0.f, 1.f};
    Vec3 r = Cross(worldUp, f);
    if (Len(r) < 0.1f) r = Cross(Vec3{1.f, 0.f, 0.f}, f);   // ствол ~вертикален
    r = Norm(r);
    return EyeFrame{r, Cross(f, r), f, ocular};
}
// То же, но «верх» кадра задан оружием (линза жёстко сидит на стволе: вращение оружия вокруг оси вращает и картинку).
// upHint вырожден/параллелен стволу — как ScopeEyeFrame.
inline EyeFrame ScopeEyeFrameUp(Vec3 ocular, Vec3 barrel, Vec3 upHint) {
    using scopedetail::Cross; using scopedetail::Norm; using scopedetail::Len;
    const Vec3 f = Norm(barrel);
    Vec3 r = Cross(upHint, f);
    if (Len(r) < 0.1f) return ScopeEyeFrame(ocular, barrel);
    r = Norm(r);
    return EyeFrame{r, Cross(f, r), f, ocular};
}
// FOV узкого кадра: halfFovDeg — горизонтальный полуугол, aspect = w/h RT (квадрат = 1).
inline EyeFov ScopeFov(float halfFovDeg, float aspect) {
    const float h = halfFovDeg * kPi / 180.f;
    const float v = std::atan(std::tan(h) / (aspect > 1e-3f ? aspect : 1.f));
    return EyeFov{-h, h, v, -v};
}
// Сдвиг ближней плоскости кадра: z' = a*z + b*w, w' = w (масштаб x/y не трогаем). Отсечение геометрии
// оружия перед линзой: UE-проекция zn/zf -> zn' (дальше), zf прежний. Матрица пост-умножается к BuildEyeClip.
// clip.z = A*z_view + B, clip.w = z_view: A = zf/(zf-zn), B = -zn*zf/(zf-zn); a = B'/B, b = A' - B'A/B.
inline bool ScopeNearRemap(float zn, float zf, float znNew, float out[16]) {
    if (!(zf > zn && zn > 0.f && znNew > 0.f && znNew < zf)) return false;
    const float A = zf / (zf - zn), B = -zn * zf / (zf - zn);
    const float A2 = zf / (zf - znNew), B2 = -znNew * zf / (zf - znNew);
    if (!(std::fabs(B) > 1e-12f)) return false;
    const float a = B2 / B, b = A2 - B2 * A / B;
    for (int i = 0; i < 16; ++i) out[i] = 0.f;
    out[0] = 1.f; out[5] = 1.f; out[10] = a; out[11] = 0.f; out[14] = b; out[15] = 1.f;
    return true;
}
// Углы апертуры линзы в мире: круг радиуса radius в плоскости, перпендикулярной оси (как MenuQuadCorners:
// TL,TR,BR,BL по кругу; u вправо, v вниз). fwd — ось ствола, up — из ScopeEyeFrame.
inline void ScopeQuadCorners(Vec3 center, Vec3 fwd, Vec3 up, float radius, Vec3 pos[4], float uv[4][2]) {
    using scopedetail::Cross; using scopedetail::Norm;
    const Vec3 ex = Norm(Cross(up, fwd));
    const float sx[4] = {-1.f, 1.f, 1.f, -1.f}, sy[4] = {1.f, 1.f, -1.f, -1.f};
    for (int i = 0; i < 4; ++i) {
        pos[i] = center + ex * (sx[i] * radius) + up * (sy[i] * radius);
        uv[i][0] = sx[i] > 0 ? 1.f : 0.f; uv[i][1] = sy[i] > 0 ? 0.f : 1.f;
    }
}
}  // namespace mevr
