#pragma once
// Решатель руки для записи в SpaceBases после UpdateSkelPose (пространство компонента, FMatrix 4x4, векторы-строки: строки 0..2 — оси кости, строка 3 — положение).
// Двухкостный ИК плечо(S) -> локоть(E) -> кисть(W): длины костей берутся из текущей позы (не растягиваются), направление сгиба — полюс.
// Ориентация кости сохраняет её скрутку: поворот по кратчайшей дуге от старого направления сегмента к новому.
// Кисть: либо следует за предплечьем, либо ориентируется по контроллеру (пальцы F, ладонь N в пространстве компонента); пальцы (потомки кисти)
// переносятся жёстко вместе с кистью (ApplyRigid).
#include <cmath>
#include <algorithm>

namespace mevr {
namespace arm {

struct V3 { float x = 0, y = 0, z = 0; };
inline V3 operator+(V3 a, V3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline V3 operator-(V3 a, V3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline V3 operator*(V3 a, float s) { return {a.x * s, a.y * s, a.z * s}; }
inline float Dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline V3 Cross(V3 a, V3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
inline float Len(V3 a) { return std::sqrt(Dot(a, a)); }
inline bool Finite(V3 a) { return std::isfinite(a.x) && std::isfinite(a.y) && std::isfinite(a.z); }
inline V3 Norm(V3 a, V3 fallback = {1, 0, 0}) { const float l = Len(a); return l > 1e-6f ? a * (1.f / l) : fallback; }

struct R3 { float m[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1}; };   // строки: v' = v * R (v — строка)
inline V3 Apply(V3 v, const R3& r) { return {v.x * r.m[0] + v.y * r.m[3] + v.z * r.m[6], v.x * r.m[1] + v.y * r.m[4] + v.z * r.m[7], v.x * r.m[2] + v.y * r.m[5] + v.z * r.m[8]}; }
inline R3 Mul(const R3& a, const R3& b) {   // сначала a, потом b
    R3 r; for (int i = 0; i < 3; ++i) for (int j = 0; j < 3; ++j) r.m[i * 3 + j] = a.m[i * 3] * b.m[j] + a.m[i * 3 + 1] * b.m[3 + j] + a.m[i * 3 + 2] * b.m[6 + j]; return r; }
inline R3 Transpose(const R3& a) { R3 r; for (int i = 0; i < 3; ++i) for (int j = 0; j < 3; ++j) r.m[i * 3 + j] = a.m[j * 3 + i]; return r; }
// Поворот по кратчайшей дуге от a к b (единичные), формула Родрига: v' = v*R
inline R3 Arc(V3 a, V3 b) {
    a = Norm(a); b = Norm(b); R3 r; const float c = Dot(a, b);
    if (c > 0.999999f) return r;
    V3 ax; if (c < -0.999999f) { ax = std::fabs(a.x) < 0.9f ? Cross(a, {1, 0, 0}) : Cross(a, {0, 1, 0}); ax = Norm(ax); const float k = 2.f;   // разворот на 180° вокруг любой перпендикулярной оси
        const float xx = ax.x, yy = ax.y, zz = ax.z; r.m[0] = 1 - k * (yy * yy + zz * zz); r.m[1] = k * xx * yy; r.m[2] = k * xx * zz; r.m[3] = k * xx * yy; r.m[4] = 1 - k * (xx * xx + zz * zz); r.m[5] = k * yy * zz; r.m[6] = k * xx * zz; r.m[7] = k * yy * zz; r.m[8] = 1 - k * (xx * xx + yy * yy); return r; }
    ax = Cross(a, b); const float s2 = Dot(ax, ax), f = (1.f - c) / s2;
    // R = I + K + K^2 * f  (K — кососимметричная матрица оси), для векторов-строк используем транспонированную форму
    const float kx = ax.x, ky = ax.y, kz = ax.z;
    float K[9] = {0, kz, -ky, -kz, 0, kx, ky, -kx, 0};   // v*K = ax x v  (строка * матрица)
    float K2[9]; for (int i = 0; i < 3; ++i) for (int j = 0; j < 3; ++j) K2[i * 3 + j] = K[i * 3] * K[j] + K[i * 3 + 1] * K[3 + j] + K[i * 3 + 2] * K[6 + j];
    for (int i = 0; i < 9; ++i) r.m[i] = (i % 4 == 0 ? 1.f : 0.f) + K[i] + K2[i] * f;
    return r;
}

// Поворот вектора v вокруг единичной оси ax на угол rad (правило правой руки; Родриг)
inline V3 RollAbout(V3 v, V3 ax, float rad) { ax = Norm(ax); const float c = std::cos(rad), s = std::sin(rad); return v * c + Cross(ax, v) * s + ax * (Dot(ax, v) * (1.f - c)); }

// Сдвиг плеча к якорю реального плеча: режем по длине (направление сохраняется), NaN -> нет сдвига
inline V3 ClampShift(V3 d, float cap) { const float l = Len(d); if (!(l == l) || !Finite(d)) return {0, 0, 0}; return l > cap ? d * (cap / l) : d; }

// Кость из индексного диапазона «потомков кисти» переносится вместе с кистью только если это палец (рядом с кистью, <= maxDist см); служебные кости
// (ME: правая #70/#72, левая #42/#43 — 50+ см от кисти, #72 на шее) остаются на месте: иначе поворот контроллера утаскивает камеру/куллинг за рукой
inline bool CarriesWithHand(V3 child, V3 wrist, float maxDist = 20.f) { const V3 d = child - wrist; return Finite(d) && Len(d) <= maxDist; }

struct Bone { V3 ax[3]; V3 t; };   // строки 0..2 — оси, t — положение

inline Bone RotateAxes(const Bone& b, const R3& r) { Bone o = b; for (int i = 0; i < 3; ++i) o.ax[i] = Apply(b.ax[i], r); return o; }

struct ArmIn {
    Bone shoulder, elbow, wrist;     // текущая поза (после анимации)
    V3 target;                       // желаемое положение кисти (пространство компонента)
    V3 pole;                         // куда «смотрит» локоть (направление, пространство компонента)
    bool handFromController = false; // true: ориентация кисти задаётся F/N; false: кисть следует за предплечьем
    V3 fingers, palm;                // желаемые направления пальцев и нормали ладони (пространство компонента)
    V3 fingersAxisSign{1, 0, 0};     // какая ось кости кисти — пальцы (+X для левой; для правой зеркальной — -X, т.е. {-1,0,0})
    V3 palmAxisSign{0, 0, 1};        // какая ось кости кисти — нормаль ладони (знак учитывает зеркальность)
    float slack = 1.0f;              // максимум растяжения: |W-S| <= slack*(a+b)
    float pinMax = 0.f;              // >0: если цель дальше досягаемости, плечо сдвигается к цели (не более pinMax) — кисть всегда в руке игрока, а не «палка» из тела
};
struct ArmOut {
    bool ok = false;
    bool distributed = false;        // explicit controller-chain helper frame; no second half-twist overlay
    Bone helper;
    Bone shoulder, elbow, wrist;     // новая поза (кисть: положение и ориентация)
    R3 handDelta;                    // поворот кисти (старая ориентация -> новая): применять к потомкам вокруг старого положения кисти
    V3 wristOld;                     // старое положение кисти (центр поворота потомков)
    float reach = 0;                 // |W-S| после ограничения
    bool clamped = false;            // цель дальше досягаемости
    float scaleUsed = 0;             // >0: фактический масштаб длины руки в этом решении (контроллерный путь, мягкий предел); 0 — решатель его не задаёт
};

inline ArmOut Solve(const ArmIn& in) {
    ArmOut o; o.shoulder = in.shoulder; o.elbow = in.elbow; o.wrist = in.wrist; o.wristOld = in.wrist.t;
    const V3 S0 = in.shoulder.t, E0 = in.elbow.t, W0 = in.wrist.t;
    V3 S = S0;
    const float a = Len(E0 - S), b = Len(W0 - E0);
    if (!(a > 1.f && b > 1.f) || !Finite(in.target) || !Finite(S) || !Finite(E0) || !Finite(W0)) return o;
    V3 to = in.target - S; float d = Len(to); const V3 u = Norm(to, Norm(W0 - S));
    const float dMax = (a + b) * std::max(1.0f, in.slack) - 0.01f, dMin = std::fabs(a - b) + 0.5f;
    if (in.pinMax > 0.f && d > dMax) { const float sh = std::min(d - dMax, in.pinMax); S = S0 + u * sh; to = in.target - S; d = Len(to); }
    o.clamped = d > dMax; d = std::min(std::max(d, dMin), dMax); o.reach = d;
    const float x = (d * d + a * a - b * b) / (2.f * d), h = std::sqrt(std::max(a * a - x * x, 0.f));   // x — проекция плеча-локтя на u, h — вынос локтя
    V3 pole = in.pole - u * Dot(in.pole, u);
    if (Len(pole) < 1e-4f) { pole = (E0 - S) - u * Dot(E0 - S, u); }   // полюс вдоль цели — берём текущий сгиб
    pole = Norm(pole, {0, 1, 0});
    const V3 E = S + u * x + pole * h, W = S + u * d;
    // плечо и предплечье: дуга от старого направления сегмента к новому
    const R3 r1 = Arc(E0 - S0, E - S);
    o.shoulder = RotateAxes(in.shoulder, r1); o.shoulder.t = S;
    Bone fore = RotateAxes(in.elbow, r1);   // предплечье сначала едет вместе с плечом, потом доворачивается на дугу (направление после r1 -> нужное)
    const V3 foreDirAfterR1 = Apply(W0 - E0, r1);
    const R3 r2 = Arc(foreDirAfterR1, W - E);
    o.elbow = RotateAxes(fore, r2); o.elbow.t = E;
    // кисть
    Bone hand = RotateAxes(RotateAxes(in.wrist, r1), r2); hand.t = W;
    if (in.handFromController) {
        // оси кисти: пальцы и ладонь заданы; третья ось — векторное произведение с сохранением «руки» (знака) старой ориентации
        const V3 F = Norm(in.fingers), N0 = in.palm; V3 N = N0 - F * Dot(N0, F); N = Norm(N, Norm(Cross(F, {0, 1, 0}), {0, 0, 1}));
        const V3 fs = in.fingersAxisSign, ps = in.palmAxisSign;
        // индексы осей: ненулевой компонент fs/ps указывает ось (0..2) и знак
        auto axisOf = [](V3 s, int* idx, float* sg) { if (std::fabs(s.x) > 0.5f) { *idx = 0; *sg = s.x; } else if (std::fabs(s.y) > 0.5f) { *idx = 1; *sg = s.y; } else { *idx = 2; *sg = s.z; } };
        int fi, pi; float fsg, psg; axisOf(fs, &fi, &fsg); axisOf(ps, &pi, &psg);
        if (fi != pi) {
            const int ti = 3 - fi - pi;
            V3 ax[3]; ax[fi] = F * fsg; ax[pi] = N * psg;
            // третья ось: направление выбираем так, чтобы определитель (рука) совпал со старой ориентацией кисти
            const float detOld = Dot(Cross(in.wrist.ax[0], in.wrist.ax[1]), in.wrist.ax[2]);
            V3 t3 = Cross(ax[(ti + 1) % 3], ax[(ti + 2) % 3]);   // для правой тройки (ti,ti+1,ti+2) — циклический порядок
            if (detOld < 0) t3 = t3 * -1.f;
            ax[ti] = t3;
            for (int i = 0; i < 3; ++i) hand.ax[i] = ax[i];
        }
    }
    o.wrist = hand;
    // поворот для потомков: R_old^T * R_new (строки осей — ортонормированный базис)
    R3 ro, rn; for (int i = 0; i < 3; ++i) { ro.m[i * 3] = in.wrist.ax[i].x; ro.m[i * 3 + 1] = in.wrist.ax[i].y; ro.m[i * 3 + 2] = in.wrist.ax[i].z; rn.m[i * 3] = hand.ax[i].x; rn.m[i * 3 + 1] = hand.ax[i].y; rn.m[i * 3 + 2] = hand.ax[i].z; }
    o.handDelta = Mul(Transpose(ro), rn);
    o.ok = Finite(E) && Finite(W);
    return o;
}

// Жёсткий перенос потомка кисти: положение вокруг старой кисти, оси поворачиваются на handDelta, затем сдвиг в новую кисть
inline Bone ApplyRigid(const Bone& b, const ArmOut& o) {
    Bone r = RotateAxes(b, o.handDelta); r.t = o.wrist.t + Apply(b.t - o.wristOld, o.handDelta); return r;
}

}  // namespace arm
}  // namespace mevr
