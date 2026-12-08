#pragma once
// Стрелка «куда бежать» на правую B (07.12, docs/NAV_ARROW_2026_12_07.md) — чистая математика.
// Только значения, без Windows/D3D/XR (см. tests/test_core_boundary.cpp).
// Цель — та же точка, что у штатного LookAt ME: TdGameInfo.GetLookAtPoint (research/me-uc/TdGame/TdGameInfo.uc:136) —
// ближайшая к игроку из ActiveLookAtPoints, дальше 100000 uu не берётся. Вместо поворота камеры (LookAtPress)
// рисуем красную стрелку на уровне груди; реф поведения у края поля зрения — VRunner AC_DangerIndicator.
// Единицы: мир UE (X вперёд, Y вправо, Z вверх), длины в uu; метры переводятся через uuPerM (как Stereo::uu_per_m).
// Угол рыскания «+» = вправо.
#include "mevr_math.hpp"
#include <cmath>
#include <cstdlib>
#include <string>

namespace mevr {

// Ключ params_live «nav.arrowOnB» (последняя строка выигрывает; true/false/число). Нет строки — def (по умолчанию 1:
// правая B показывает стрелку и не жмёт подкат; 0 — B снова подкат, как до 07.12).
inline bool NavArrowOnBFromLive(const std::string& text, bool def = true) {
    static const char kKey[] = "nav.arrowOnB";
    const size_t kl = sizeof kKey - 1;
    bool v = def;
    size_t pos = text.compare(0, 3, "\xEF\xBB\xBF") == 0 ? 3 : 0;   // BOM (Notepad UTF-8)
    while (pos < text.size()) {
        size_t end = text.find('\n', pos); if (end == std::string::npos) end = text.size();
        const std::string ln = text.substr(pos, end - pos); pos = end + 1;
        const size_t b = ln.find_first_not_of(" \t");
        if (b == std::string::npos || ln.compare(b, kl, kKey) != 0) continue;
        const size_t q = ln.find_first_not_of(" \t", b + kl);
        if (q == std::string::npos || ln[q] != '=') continue;   // «nav.arrowOnBx = …» — другой ключ
        std::string val = ln.substr(q + 1);
        val.erase(0, val.find_first_not_of(" \t"));
        while (!val.empty() && (val.back() == '\r' || val.back() == ' ' || val.back() == '\t')) val.pop_back();
        if (val == "true") v = true;
        else if (val == "false") v = false;
        else { char* e = nullptr; const double d = std::strtod(val.c_str(), &e); if (e && e != val.c_str() && *e == 0 && std::isfinite(d)) v = d > 0.5; }
    }
    return v;
}

// Ближайшая к игроку точка (pts — n троек xyz, uu). Как GetLookAtPoint: строго ближе maxDistUe, при равенстве — первая.
// Нечисловые точки пропускаются. -1 — нет подходящей.
inline int NavPickNearest(const float player[3], const float* pts, int n, float maxDistUe = 100000.f) {
    if (!player || !pts || n <= 0) return -1;
    double best = double(maxDistUe) * maxDistUe;
    int bi = -1;
    for (int i = 0; i < n; ++i) {
        const float* p = pts + 3 * i;
        if (!std::isfinite(p[0]) || !std::isfinite(p[1]) || !std::isfinite(p[2])) continue;
        const double dx = double(p[0]) - player[0], dy = double(p[1]) - player[1], dz = double(p[2]) - player[2];
        const double d2 = dx * dx + dy * dy + dz * dz;
        if (d2 < best) { best = d2; bi = i; }
    }
    return bi;
}

// Видимость: пока B зажата и ещё holdAfterS после отпускания; проявление/исчезание за fadeS (линейно по альфе).
// Без цели альфа гаснет. Шаг — каждый игровой тик.
struct NavArrowTimer {
    float holdAfterS = 2.5f, fadeS = 0.15f;
    float alpha = 0.f;
    bool pressed = false;      // фронт нажатия на этом шаге
    float Step(bool held, bool havePoint, float dt) {
        if (!std::isfinite(dt) || dt < 0.f) dt = 0.f;
        pressed = held && !prevHeld_;
        prevHeld_ = held;
        if (held) sinceRelease_ = 0.f; else if (sinceRelease_ < 1e6f) sinceRelease_ += dt;
        const float target = (wanted() && havePoint) ? 1.f : 0.f;
        const float k = fadeS > 1e-4f ? dt / fadeS : 1.f;
        alpha = alpha < target ? std::fmin(target, alpha + k) : std::fmax(target, alpha - k);
        return alpha;
    }
    // Стрелка должна быть видна (зажата или в окне после отпускания) — тогда же обновляется цель.
    bool wanted() const { return prevHeld_ || sinceRelease_ < holdAfterS; }
    void Reset() { prevHeld_ = false; sinceRelease_ = 1e9f; alpha = 0.f; pressed = false; }
private:
    bool prevHeld_ = false;
    float sinceRelease_ = 1e9f;
};

// Угол рыскания от горизонтального направления взгляда на цель (рад, «+» вправо, (-pi..pi]).
// false — взгляд вертикален или цель над/под головой (горизонтальной проекции нет).
inline bool NavRelYaw(Vec3 eye, Vec3 fwd, Vec3 target, float* outYaw) {
    const float fl = std::sqrt(fwd.x * fwd.x + fwd.y * fwd.y);
    const float tx = target.x - eye.x, ty = target.y - eye.y;
    const float tl = std::sqrt(tx * tx + ty * ty);
    if (!(fl > 1e-4f) || !(tl > 1e-3f) || !std::isfinite(fl) || !std::isfinite(tl)) return false;
    const float fx = fwd.x / fl, fy = fwd.y / fl, ux = tx / tl, uy = ty / tl;
    const float yaw = std::atan2(fx * uy - fy * ux, fx * ux + fy * uy);
    if (!std::isfinite(yaw)) return false;
    if (outYaw) *outYaw = yaw;
    return true;
}

// Край поля зрения по рысканию: доля от половины горизонтального FOV (наименьшей из сторон обоих глаз, tan > 0).
inline float NavEdgeYaw(float tanHalfMin, float frac = 0.65f) {
    const float t = std::isfinite(tanHalfMin) && tanHalfMin > 0.05f ? tanHalfMin : 1.f;
    return std::fmin(1.2f, std::fmax(0.1f, std::atan(t) * frac));
}

struct NavArrowParams {
    float distM = 0.8f;          // центр стрелки перед головой по горизонтали взгляда
    float dropM = 0.35f;         // ниже глаз (08.12 (3): ниже, чтобы горизонтальную стрелку было видно сверху)
    float lenM = 0.25f;          // длина стрелки
    float centerDeg = 10.f;      // цель почти по центру -> короткая стрелка
    float centerScale = 0.6f;
    float tiltDeg = 0.f;         // 08.12 (3): наклон к глазу поднимал острие — стрелка «указывала вверх»; плоскость горизонтальна
    float behindDeg = 100.f;     // дальше — цель «за спиной»: стрелка у края поля зрения острием в сторону поворота
};

// 08.12 (2): один цельный объёмный наконечник-шеврон (острие, два задних угла, вырез сзади по центру) вместо трёх
// шевронов из пересекающихся брусков — их наложения при полупрозрачности без z-buffer давали видимые стыки
// («несколько стрелок из плохо соединённых прямоугольников»). Треугольники не перекрываются: сначала боковые стенки
// (темнее), последней — верхняя грань. relYaw/edge сохраняют контракт плоской стрелки.
struct NavArrowShape {
    static constexpr int kChevronCount = 1;
    static constexpr int kTrianglesPerChevron = 10;
    static constexpr int kTriangleCount = kChevronCount * kTrianglesPerChevron;
    static constexpr int kVertexCount = kTriangleCount * 3;
    Vec3 v[kVertexCount];
    float brightness[kVertexCount] = {};
    float alpha[kVertexCount] = {};
    float chevronAlpha[kChevronCount] = {};
    Vec3 tip{};
    int vertexCount = 0, triangleCount = 0, chevronCount = 0;
    float relYaw = 0.f;
    bool edge = false, ok = false;
};
inline NavArrowShape NavArrowBuild(Vec3 eye, Vec3 fwd, Vec3 target, float uuPerM, float edgeYawRad, const NavArrowParams& p = {}) {
    NavArrowShape s;
    float rel = 0.f;
    if (!NavRelYaw(eye, fwd, target, &rel)) return s;
    const float u = uuPerM > 0.01f && std::isfinite(uuPerM) ? uuPerM : 100.f;
    const float fl = std::sqrt(fwd.x * fwd.x + fwd.y * fwd.y);
    const float fx = fwd.x / fl, fy = fwd.y / fl;
    const float kDeg = 3.14159265f / 180.f;
    float posYaw = 0.f, dirYaw = rel, len = p.lenM;
    if (std::fabs(rel) > p.behindDeg * kDeg) {
        const float sg = rel > 0.f ? 1.f : -1.f;
        posYaw = sg * edgeYawRad;
        dirYaw = sg * 90.f * kDeg;
        s.edge = true;
    } else if (std::fabs(rel) < p.centerDeg * kDeg) {
        len *= p.centerScale;
    }
    // Поворот горизонтального вектора вправо на угол a: (x cos a - y sin a, x sin a + y cos a).
    auto rot = [&](float a) { const float c = std::cos(a), sn = std::sin(a); return Vec3{fx * c - fy * sn, fx * sn + fy * c, 0.f}; };
    const Vec3 pd = rot(posYaw), d = rot(dirYaw);
    const Vec3 side{-d.y, d.x, 0.f};   // вправо от направления стрелки
    const Vec3 c = eye + pd * (p.distM * u) + Vec3{0.f, 0.f, -p.dropM * u};
    const float L = len * u, headL = 0.45f * L, headW = 0.30f * L, tailW = 0.10f * L;
    (void)headL; (void)headW; (void)tailW;
    // Контур в плоскости стрелки (вдоль d, вбок side): острие T, задние углы Lb/Rb, вырез N по центру сзади.
    const float half = 0.40f * L, wing = 0.36f * L, notch = 0.30f * L, thickness = 0.07f * L;
    const float topZ = c.z + thickness * 0.5f, bottomZ = c.z - thickness * 0.5f;
    int n = 0;
    auto point = [&](float along, float lateral, float z) { return c + d * along + side * lateral + Vec3{0.f, 0.f, z - c.z}; };
    auto addTri = [&](const Vec3& a, const Vec3& b, const Vec3& cc, float bright, float al) {
        if (n + 3 > NavArrowShape::kVertexCount) return false;
        s.v[n] = a; s.v[n + 1] = b; s.v[n + 2] = cc;
        s.brightness[n] = s.brightness[n + 1] = s.brightness[n + 2] = bright;
        s.alpha[n] = s.alpha[n + 1] = s.alpha[n + 2] = al;
        n += 3;
        return true;
    };
    const float outline[4][2] = {{half, 0.f}, {-half, wing}, {-half + notch, 0.f}, {-half, -wing}};   // T, Rb, N, Lb
    const float wallBright[4] = {0.45f, 0.70f, 0.70f, 0.45f};   // передние кромки темнее, кромки выреза светлее
    for (int e = 0; e < 4; ++e) {
        const float* p0 = outline[e]; const float* p1 = outline[(e + 1) % 4];
        const Vec3 a0 = point(p0[0], p0[1], topZ), a1 = point(p1[0], p1[1], topZ);
        const Vec3 b0 = point(p0[0], p0[1], bottomZ), b1 = point(p1[0], p1[1], bottomZ);
        if (!addTri(a0, b0, b1, wallBright[e], 1.f) || !addTri(a0, b1, a1, wallBright[e], 1.f)) return s;
    }
    const Vec3 T = point(outline[0][0], outline[0][1], topZ), Rb = point(outline[1][0], outline[1][1], topZ);
    const Vec3 N = point(outline[2][0], outline[2][1], topZ), Lb = point(outline[3][0], outline[3][1], topZ);
    if (!addTri(T, Rb, N, 1.f, 1.f) || !addTri(T, N, Lb, 1.f, 1.f)) return s;
    s.chevronAlpha[0] = 1.f;
    s.tip = T;
    // Наклон плоскости к глазу: чем дальше точка от глаза по горизонтали, тем выше (лицом к взгляду, а не плашмя).
    const float kTilt = std::tan(p.tiltDeg * kDeg);
    auto tilt = [&](Vec3& q) { const Vec3 o = q - c; q.z += (o.x * pd.x + o.y * pd.y) * kTilt; };
    for (int i = 0; i < n; ++i) tilt(s.v[i]);
    tilt(s.tip);
    for (int i = 0; i < n; ++i) {
        if (!std::isfinite(s.v[i].x) || !std::isfinite(s.v[i].y) || !std::isfinite(s.v[i].z)) return s;
    }
    s.vertexCount = n;
    s.triangleCount = n / 3;
    s.chevronCount = NavArrowShape::kChevronCount;
    s.relYaw = rel;
    s.ok = true;
    return s;
}

}  // namespace mevr
