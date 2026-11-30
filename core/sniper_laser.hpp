#pragma once
// Лазерный прицел снайперки — чистая математика (docs/specs/ME_SNIPER_LASER_SCOPE_2026_11_29.md, п.1).
// Только значения, без Windows/D3D/XR (см. tests/test_core_boundary.cpp).
// Единицы: UE — см (X вперёд, Y вправо, Z вверх); стерео-мир — метры (X вправо, Y вверх, -Z вперёд),
// та же конверсия без сдвига origin, что coord::Map (core/ue_to_trav.hpp) и drive_service GlassTravPoint:
// позы глаз (Stereo::cur[e].pose) лежат в мировых координатах игры.
// Механика повторяет TdKillZoneVolume.UpdateBeam (research/me-uc): луч от дула по трейсу до первого
// попадания (промах — конец на максимальной дистанции), точка — только при попадании.
#include "mevr_math.hpp"
#include "menu_quad.hpp"   // QuadVert: проекция точки глаза и полоса луча в тех же типах, что квады прокси
#include <cmath>
#include <cstdint>

namespace mevr {

// UE-точка (см) -> стерео-мир (м). uuPerM <= 0 — масштаб считается 100 (как в Stereo::uu_per_m по умолчанию).
inline Vec3 UePointM(const float p[3], float uuPerM) {
    const float s = 1.f / (uuPerM > 0.01f ? uuPerM : 100.f);
    return {p[1] * s, p[2] * s, -p[0] * s};
}

// Луч лазера: конец и длина (UE, см). dir не обязан быть единичным; промах/кривой ввод — конец на
// maxDist вдоль нормализованного dir, ok=false. hit с невалидной точкой трактуется как промах.
struct LaserRay {
    float end[3] = {};
    float len = 0;
    bool ok = false;
};
inline LaserRay LaserRayEnd(const float muzzle[3], const float dir[3], bool hit, const float hitLoc[3], float maxDist) {
    LaserRay r;
    double d2 = 0;
    for (int i = 0; i < 3; ++i) d2 += double(dir[i]) * dir[i];
    const bool dirOk = std::isfinite(d2) && d2 > 1e-9 && std::isfinite(maxDist) && maxDist > 0.f;
    const bool hitOk = hit && hitLoc && std::isfinite(hitLoc[0]) && std::isfinite(hitLoc[1]) && std::isfinite(hitLoc[2]);
    if (hitOk) {
        double len = 0;
        for (int i = 0; i < 3; ++i) { r.end[i] = hitLoc[i]; const double d = double(hitLoc[i]) - muzzle[i]; len += d * d; }
        r.len = float(std::sqrt(len));
        r.ok = true;
        return r;
    }
    const double k = dirOk ? double(maxDist) / std::sqrt(d2) : 0.0;
    for (int i = 0; i < 3; ++i) r.end[i] = muzzle[i] + float(double(dir[i]) * k);
    r.len = dirOk ? maxDist : 0.f;
    return r;
}

// Затухание яркости по расстоянию (м): 1 до fadeStartM, линейно к fadeMin к fadeEndM, дальше fadeMin.
// Кривой диапазон или дистанция — без затухания (луч виден, а не исчезает из-за ошибки ввода).
inline float LaserFade(float distM, float fadeStartM, float fadeEndM, float fadeMin) {
    if (!std::isfinite(distM) || distM <= fadeStartM || fadeEndM <= fadeStartM || fadeMin >= 1.f) return 1.f;
    if (distM >= fadeEndM) return fadeMin;
    const float t = (distM - fadeStartM) / (fadeEndM - fadeStartM);
    return 1.f + (fadeMin - 1.f) * t;
}

// Отрезок в системе глаза (r = Rotate(Conj(eyeQ), p - eyeP), -z вперёд): обрезка по ближней плоскости
// -z = nearZ. false — отрезок целиком за глазом (рисовать нечего). Меняет зашедшую за плоскость точку.
inline bool ClipSegNearZ(Vec3& a, Vec3& b, float nearZ) {
    const bool ain = a.z <= nearZ, bin = b.z <= nearZ;
    if (!ain && !bin) return false;
    if (ain != bin) {
        const Vec3& inP = ain ? a : b;
        const Vec3& outP = ain ? b : a;
        const float t = (nearZ - inP.z) / (outP.z - inP.z);
        const Vec3 c{inP.x + (outP.x - inP.x) * t, inP.y + (outP.y - inP.y) * t, nearZ};
        if (ain) b = c; else a = c;
    }
    return std::isfinite(a.x) && std::isfinite(a.y) && std::isfinite(b.x) && std::isfinite(b.y);
}

// Точка в системе глаза -> панель глаза в пикселях (как хвост ProjectPointToEye, core/menu_quad.hpp,
// но без поворота и отсечения — вызывающий обязан сам обрезать по ближней плоскости).
inline QuadVert ProjectEyePoint(const Vec3& r, float tanL, float tanR, float tanU, float tanD,
                                float x0, float y0, float halfW, float halfH) {
    const float zf = -r.z;
    const float zz = zf > 1e-6f ? zf : 1e-6f;
    return {x0 + (r.x / zz - tanL) / (tanR - tanL) * halfW, y0 + (tanU - r.y / zz) / (tanU - tanD) * halfH, 1.f / zz, 0.f, 0.f};
}

// Вершина оверлея (XYZRHW|DIFFUSE, как CV в stereo.hpp UiPointerDraw).
struct LaserVert { float x, y, z, rhw; uint32_t c; };   // 20 байт: FVF XYZRHW|DIFFUSE (z=0)

// Полоса луча (4 вершины под D3DPT_TRIANGLESTRIP) вдоль проекции a->b шириной 2*halfWpx,
// цвета концов c0/c1. false — вырожденная проекция (длина < 0.001 px) или кривой ввод.
inline bool LaserStrip(const QuadVert& a, const QuadVert& b, float halfWpx, uint32_t c0, uint32_t c1, LaserVert out[4]) {
    if (!std::isfinite(a.x) || !std::isfinite(a.y) || !std::isfinite(b.x) || !std::isfinite(b.y) ||
        !(halfWpx > 0.f) || !std::isfinite(halfWpx) || !(a.rhw > 0.f) || !(b.rhw > 0.f)) return false;
    const float dx = b.x - a.x, dy = b.y - a.y;
    const float len = std::sqrt(dx * dx + dy * dy);
    if (!(len > 1e-3f)) return false;
    const float px = -dy / len * halfWpx, py = dx / len * halfWpx;
    out[0] = {a.x + px, a.y + py, 0.f, a.rhw, c0};
    out[1] = {a.x - px, a.y - py, 0.f, a.rhw, c0};
    out[2] = {b.x - px, b.y - py, 0.f, b.rhw, c1};
    out[3] = {b.x + px, b.y + py, 0.f, b.rhw, c1};
    return true;
}

// Точка попадания: веер (центр + замкнутое кольцо 17 точек, 18 вершин под D3DPT_TRIANGLEFAN с 16
// примитивами — та же геометрия, что disc в stereo.hpp UiPointerDraw).
inline int LaserDotFan(float cx, float cy, float rhw, float radiusPx, uint32_t color, LaserVert out[18]) {
    if (!(radiusPx > 0.5f) || !std::isfinite(radiusPx) || !std::isfinite(cx) || !std::isfinite(cy) || !(rhw > 0.f)) return 0;
    out[0] = {cx, cy, 0.f, rhw, color};
    for (int i = 0; i <= 16; ++i) {
        const float an = 6.2831853f * float(i) / 16.f;
        out[1 + i] = {cx + std::cos(an) * radiusPx, cy + std::sin(an) * radiusPx, 0.f, rhw, color};
    }
    return 18;
}

// Кадр луча для рендера: точки в UE-см (мир игры), hit — рисовать ли точку попадания.
struct SniperLaserView {
    bool on = false, hit = false;
    float startUe[3] = {};
    float endUe[3] = {};
};

// Один результат трассы луча с признаком «невидимое препятствие» (Actor.bHidden): 30.11, Convoy —
// у снайперского гнезда невидимая коллизия у самого дула (лог: «попал: StaticMeshActor длина=0 см»).
struct LaserTraceHit {
    bool hit = false, hidden = false;
    float loc[3] = {};
};
// Первый ВИДИМЫЙ результат цепочки трасс (невидимые препятствия перешагивают повторной трассой):
// индекс в hits, -1 — все скрытые или промах: точки не ставим, луч тянем до конца. n<=0 → -1.
inline int LaserPickVisible(const LaserTraceHit* hits, int n) {
    for (int i = 0; hits && i < n; ++i) if (hits[i].hit && !hits[i].hidden) return i;
    return -1;
}
// Старт повторной трассы ЗА невидимым препятствием: точка попадания + dir*pushUe. Кривой/нулевой
// push — остаёмся на месте (лучше потерять одну итерацию, чем уехать от реальной геометрии).
inline void LaserSkipStart(const float loc[3], const float dir[3], float pushUe, float out[3]) {
    const bool ok = std::isfinite(pushUe) && pushUe > 0.f;
    for (int i = 0; i < 3; ++i) out[i] = loc[i] + (ok ? dir[i] * pushUe : 0.f);
}

}  // namespace mevr
