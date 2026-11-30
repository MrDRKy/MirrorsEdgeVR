#pragma once
// Прицел оружия в руке (docs/specs/ME_WEAPONS_PLAN_2026_10_25.md): чистая математика без движка —
// направление ствола по вращению сокета дула, перевод направления в UE-rotator и подгонка ствола под луч контроллера.
#include "arm_solve.hpp"
#include <cmath>
#include <algorithm>
namespace mevr {

struct RotAxes { arm::V3 x, y, z; };
// Оси UE-rotator (pitch,yaw,roll в единицах 65536 на оборот): как FRotationMatrix::GetAxes в Unreal
inline RotAxes RotatorAxes(int pitchU, int yawU, int rollU) {
    const float k = 6.2831853f / 65536.f, p = pitchU * k, y = yawU * k, r = rollU * k;
    const float sp = std::sin(p), cp = std::cos(p), sy = std::sin(y), cy = std::cos(y), sr = std::sin(r), cr = std::cos(r);
    RotAxes a;
    a.x = {cp * cy, cp * sy, sp};
    a.y = {sr * sp * cy - cr * sy, sr * sp * sy + cr * cy, -sr * cp};
    a.z = {-(cr * sp * cy + sr * sy), cy * sr - cr * sp * sy, cr * cp};
    return a;
}
// Ось ствола в сокете: 0=+X 1=-X 2=+Y 3=-Y 4=+Z 5=-Z
inline arm::V3 BarrelDirection(const RotAxes& a, int axis) {
    const arm::V3 v = axis <= 1 ? a.x : axis <= 3 ? a.y : a.z; const float s = (axis & 1) ? -1.f : 1.f;
    return {v.x * s, v.y * s, v.z * s};
}
// Ось сокета, ближайшая к направлению «рукоять -> дуло» (когда ось ствола в сокете не известна заранее)
inline int NearestAxis(const RotAxes& a, arm::V3 d) {
    int best = 0; float bd = -2.f;
    for (int i = 0; i < 6; ++i) { const float c = arm::Dot(BarrelDirection(a, i), d); if (c > bd) { bd = c; best = i; } }
    return best;
}
// Направление -> UE-rotator (pitch,yaw; roll=0) в единицах 65536 на оборот
inline void DirToRotatorUnits(arm::V3 d, int out[3]) {
    d = arm::Norm(d); const float k = 65536.f / 6.2831853f;
    out[0] = int(std::lround(std::atan2(d.z, std::sqrt(d.x * d.x + d.y * d.y)) * k));
    out[1] = int(std::lround(std::atan2(d.y, d.x) * k)); out[2] = 0;
}
// Направление выстрела «из глаза через ось ствола» (задача SNIPER 30.11, Convoy: «стреляет мимо»):
// исходная игра начинает трассу пули В ГЛАЗУ (GetWeaponStartTraceLocation возвращает камеру, не дуло),
// и невидимая коллизия у ограждения гнезда стоит так, что луч из ДУЛА в неё упирается, а луч из глаза
// проходит над ней. Ведём луч из глаза в далёкую точку оси ствола (farUe от дула): на дистанции цели
// (десятки метров при farUe=15000) он сходится с линией лазера/ствола; глаз на оси — направление = ствол.
inline arm::V3 EyeThroughBarrelDir(arm::V3 eye, arm::V3 muzzle, arm::V3 barrel, float farUe) {
    return arm::Norm(muzzle + barrel * farUe - eye);
}
inline float AngleBetweenDeg(arm::V3 a, arm::V3 b) {
    a = arm::Norm(a); b = arm::Norm(b); return std::atan2(arm::Len(arm::Cross(a, b)), arm::Dot(a, b)) * 57.2957795f;
}
// Поворот вокруг оси (вектор поворота в локальных осях кисти: вдоль пальцев F, ладони N, бока S) применяется к F и N
inline void ApplyLocalRotation(arm::V3& f, arm::V3& n, const float rv[3]) {
    using namespace arm;
    const V3 side = Norm(Cross(f, n)); const V3 ax = f * rv[0] + n * rv[1] + side * rv[2]; const float ang = Len(ax);
    if (ang < 1e-7f) return;
    f = Norm(RollAbout(f, ax, ang)); n = Norm(RollAbout(n, ax, ang));
}
// Подгонка: накапливает поворот, совмещающий направление ствола с лучом контроллера, в локальных осях кисти
// (ствол жёстко связан с кистью, поэтому в локальных осях поворот постоянен и не зависит от позы руки).
struct BarrelFit {
    float sum[3] = {0, 0, 0}; int n = 0;
    void Reset() { sum[0] = sum[1] = sum[2] = 0; n = 0; }
    // barrel, aim — единичные направления в одной системе; f, n — оси кисти (пальцы, ладонь) в той же системе
    void Add(arm::V3 barrel, arm::V3 aim, arm::V3 f, arm::V3 nrm) {
        using namespace arm;
        barrel = Norm(barrel); aim = Norm(aim); const V3 cr = Cross(barrel, aim); const float s = Len(cr), c = Dot(barrel, aim);
        if (s < 1e-7f) { ++n; return; }
        const V3 rv = cr * (std::atan2(s, c) / s); const V3 side = Norm(Cross(f, nrm));
        sum[0] += Dot(rv, f); sum[1] += Dot(rv, nrm); sum[2] += Dot(rv, side); ++n;
    }
    void Result(float out[3], float maxDeg = 60.f) const {
        out[0] = out[1] = out[2] = 0; if (n <= 0) return;
        for (int i = 0; i < 3; ++i) out[i] = sum[i] / n;
        const float l = std::sqrt(out[0] * out[0] + out[1] * out[1] + out[2] * out[2]), lim = maxDeg * 0.0174532925f;
        if (l > lim) for (int i = 0; i < 3; ++i) out[i] *= lim / l;
    }
};


// 30.11: полная подгонка (ствол + крен). Совмещает кадр оружия (ствол b, верх p) с кадром контроллера (луч a, верх c) — «рука доворачивается по пушке»,
// а не по миру: поворот постоянен в осях кисти, поэтому не зависит от того, как крутили руку при хвате. Знак верха контроллера (Cross(луч, ладонь) = ±верх)
// неизвестен заранее: копим оба варианта и выбираем по среднему скалярному произведению с мировым верхом (только знак, не крен).
inline arm::V3 RotationVectorBetweenFrames(arm::V3 b, arm::V3 p, arm::V3 a, arm::V3 c) {
    using namespace arm;
    b = Norm(b); a = Norm(a); p = Norm(p - b * Dot(p, b)); c = Norm(c - a * Dot(c, a));
    const V3 w[3] = {b, p, Cross(b, p)}, t[3] = {a, c, Cross(a, c)};
    V3 S{0, 0, 0}; float tr = 0;
    for (int i = 0; i < 3; ++i) { const V3 x = Cross(w[i], t[i]); S = S + x; tr += Dot(w[i], t[i]); }
    const float sl = Len(S) * 0.5f, ang = std::atan2(sl, (tr - 1.f) * 0.5f);
    if (sl < 1e-6f) return {0, 0, 0};
    return S * (ang / (2.f * sl));
}
struct FrameFit {
    float sumP[3] = {0, 0, 0}, sumN[3] = {0, 0, 0}; float upDot = 0; int n = 0;
    void Reset() { for (int i = 0; i < 3; ++i) sumP[i] = sumN[i] = 0; upDot = 0; n = 0; }
    // barrel, up — оси оружия (UE-мир); aim, cu — луч контроллера и неподписанный «верх» (Norm(Cross(aim, ладонь до калибровки))); worldUp — только для знака
    void Add(arm::V3 barrel, arm::V3 up, arm::V3 aim, arm::V3 cu, arm::V3 f, arm::V3 nrm, arm::V3 worldUp) {
        using namespace arm;
        const V3 side = Norm(Cross(f, nrm));
        const V3 rp = RotationVectorBetweenFrames(barrel, up, aim, cu), rn = RotationVectorBetweenFrames(barrel, up, aim, cu * -1.f);
        sumP[0] += Dot(rp, f); sumP[1] += Dot(rp, nrm); sumP[2] += Dot(rp, side);
        sumN[0] += Dot(rn, f); sumN[1] += Dot(rn, nrm); sumN[2] += Dot(rn, side);
        upDot += Dot(cu, worldUp); ++n;
    }
    void Result(float out[3], float maxDeg = 170.f) const {
        out[0] = out[1] = out[2] = 0; if (n <= 0) return;
        const float* s = upDot >= 0 ? sumP : sumN;
        for (int i = 0; i < 3; ++i) out[i] = s[i] / n;
        const float l = std::sqrt(out[0] * out[0] + out[1] * out[1] + out[2] * out[2]), lim = maxDeg * 0.0174532925f;
        if (l > lim) for (int i = 0; i < 3; ++i) out[i] *= lim / l;
    }
};

}  // namespace mevr
