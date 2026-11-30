// Двухкостный ИК руки (плечо→локоть→кисть) по позе контроллера. Чистая математика, без игры: ядро для будущего ИК оригинальных рук ME.
// Система координат как в mevr_math.hpp (Z вверх). Рыскание yaw=0 — взгляд по +Y, правая сторона +X, положительный yaw — поворот влево (против часовой сверху).
#pragma once
#include <algorithm>
#include <cmath>
#include "mevr_math.hpp"
namespace mevr {
struct ArmIkOut {
    Vec3 elbow, hand;
    bool reached = false;   // кисть достала цель; false — рука вытянута по направлению к цели
    float stretch = 0;      // на сколько метров цель дальше полностью вытянутой руки
};
namespace armik_detail {
inline float Dot(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline float Len(Vec3 a) { return std::sqrt(Dot(a, a)); }
inline bool Finite(Vec3 a) { return std::isfinite(a.x) && std::isfinite(a.y) && std::isfinite(a.z); }
inline Vec3 Cross(Vec3 a, Vec3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
}  // namespace armik_detail

// shoulder — плечевой сустав, target — желаемая кисть, pole — направление, куда «смотрит» локоть (мировой вектор, не обязательно единичный/перпендикулярный).
inline ArmIkOut SolveArm(Vec3 shoulder, Vec3 target, Vec3 pole, float upper, float fore) {
    using namespace armik_detail;
    ArmIkOut o;
    // Длины приходят из профиля рига: проверяем их до fallback-цели и квадратов.
    if (!std::isfinite(upper) || !std::isfinite(fore) ||
        !std::isfinite(upper * upper + fore * fore)) {
        o.elbow = o.hand = Finite(shoulder) ? shoulder : Vec3{}; return o;
    }
    // Резерв для upper^2 - fore^2 + distance^2 в float law-of-cosines.
    if (!std::isfinite(4.0f * (upper * upper + fore * fore))) {
        o.elbow = o.hand = Finite(shoulder) ? shoulder : Vec3{}; return o;
    }
    if (!Finite(shoulder) || !(upper > 1e-4f) || !(fore > 1e-4f)) { o.elbow = o.hand = Finite(shoulder) ? shoulder : Vec3{}; return o; }
    if (!Finite(target)) target = shoulder + Vec3{0, 0, -(upper + fore)};
    if (!Finite(pole)) pole = {0, 0, -1};
    // API принимает направление любого масштаба: сначала масштабируем без
    // квадрата/reciprocal, иначе конечный большой pole разрушает нормализацию.
    const float poleScale = std::max(std::fabs(pole.x), std::max(std::fabs(pole.y), std::fabs(pole.z)));
    if (poleScale > 0) pole = {pole.x / poleScale, pole.y / poleScale, pole.z / poleScale};
    Vec3 d = target - shoulder; float D = Len(d);
    if (!std::isfinite(D)) { o.elbow = o.hand = shoulder; return o; }
    Vec3 a = D > 1e-5f ? d * (1.0f / D) : Vec3{0, 1, 0};
    const float maxD = (upper + fore) * 0.9999f, minD = std::fabs(upper - fore) + 1e-3f;
    // Численно вырожденный профиль не образует используемый безопасный диапазон.
    if (!(minD <= maxD)) { o.elbow = o.hand = shoulder; return o; }
    o.reached = D <= maxD;
    o.reached = o.reached && D >= minD;
    o.stretch = D > maxD ? D - (upper + fore) : 0.0f;
    if (o.stretch < 0) o.stretch = 0;
    const float Dc = D > maxD ? maxD : (D < minD ? minD : D);
    // перпендикуляр к оси руки в сторону полюса; запасные варианты, если полюс вдоль оси или нулевой
    Vec3 cands[3] = {pole, {0, 0, -1}, {1, 0, 0}};
    Vec3 perp{0, 0, -1};
    for (const Vec3& c : cands) {
        Vec3 p = c - a * Dot(c, a);
        const float l = Len(p);
        if (l > 1e-3f) { perp = p * (1.0f / l); break; }
    }
    const float x = (upper * upper - fore * fore + Dc * Dc) / (2.0f * Dc);
    const float h2 = upper * upper - x * x;
    const float h = h2 > 0 ? std::sqrt(h2) : 0.0f;
    o.elbow = shoulder + a * x + perp * h;
    o.hand = o.reached ? target : shoulder + a * Dc;
    if (o.reached && D < minD) o.hand = shoulder + a * Dc;   // цель слишком близко к плечу: кисть остаётся на минимальном вылете
    return o;
}

// Плечо по позе головы: от центра головы вниз на neckDrop и в сторону на половину ширины плеч (side: +1 правое, −1 левое).
inline Vec3 EstimateShoulder(Vec3 head, float yaw, int side, float shoulderWidth, float neckDrop) {
    const float c = std::cos(yaw), s = std::sin(yaw);
    const Vec3 right{c, s, 0};
    return head + right * (0.5f * shoulderWidth * (side >= 0 ? 1.0f : -1.0f)) + Vec3{0, 0, -neckDrop};
}

// Типичная ориентация локтя: наружу и вниз относительно корпуса, повёрнутого на yaw.
inline Vec3 DefaultElbowPole(float yaw, int side) {
    const float c = std::cos(yaw), s = std::sin(yaw), k = side >= 0 ? 1.0f : -1.0f;
    return Vec3{c * 0.6f * k, s * 0.6f * k, -0.8f};
}
// То же в произвольной системе координат: right и up — единичные оси корпуса (up — вверх), side +1 правая рука / −1 левая.
inline ArmIkOut SolveArmBody(Vec3 head, Vec3 right, Vec3 up, Vec3 hand, int side, float shoulderWidth, float neckDrop, float upper, float fore) {
    const float k = side >= 0 ? 1.0f : -1.0f;
    const Vec3 shoulder = head + right * (0.5f * shoulderWidth * k) - up * neckDrop;
    const Vec3 pole = right * (0.6f * k) - up * 0.8f;
    return SolveArm(shoulder, hand, pole, upper, fore);
}
}  // namespace mevr
