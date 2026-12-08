#pragma once
// Клэмп кости ноги у глаза (F2 кейса «ноги в камере», спека ME_LEGS_IN_CAMERA_2026_11_21).
// Мир UE, uu. Точка кости ближе R к глазу выталкивается радиально от глаза на R;
// стопа (isFoot) не опускается ниже floorZ + margin («ноги не в полу»).
// 22.11 (фидбек HMD-прогона 15:52): при перехватах таз поднимался выше глаз (лог «голова-таз»=-3/-7),
// радиальный клэмп не мешает ногам быть НАД камерой — добавлен LegEyeBelow: в воздухе/висе кость
// вблизи глаза по горизонтали не поднимается выше плоскости «глаз − keepBelow».
#include <cmath>

namespace mevr {

struct LegEyePoint { double x = 0, y = 0, z = 0; };

struct LegEyeResult {
    LegEyePoint p;        // новая (или прежняя) точка
    bool pushed = false;  // пришлось сдвинуть
    bool floorCapped = false;  // сдвиг подрезан полом
};

inline LegEyeResult LegEyePush(const LegEyePoint& pos, const LegEyePoint& eye, double r,
                               double floorZ, double margin, bool isFoot) {
    LegEyeResult res{pos, false, false};
    if (!(r > 0.0) || !std::isfinite(r)) return res;
    const double dx = pos.x - eye.x, dy = pos.y - eye.y, dz = pos.z - eye.z;
    const double d = std::sqrt(dx * dx + dy * dy + dz * dz);
    if (!std::isfinite(d) || d >= r) return res;   // вне объёма — не трогаем (нормальный вид ног сохраняется)
    res.pushed = true;
    LegEyePoint n;
    if (d < 1e-6) {   // вырожденный случай: кость в самом глазу — строго вниз
        n = {eye.x, eye.y, eye.z - r};
    } else {
        const double k = r / d;   // радиально от глаза на R
        n = {eye.x + dx * k, eye.y + dy * k, eye.z + dz * k};
    }
    if (isFoot && std::isfinite(floorZ) && n.z < floorZ + margin) {   // «ноги не в полу»: стопа не ниже пола
        n.z = floorZ + margin;
        res.floorCapped = true;
    }
    res.p = n;
    return res;
}

// Плоскость «глаза − keepBelow»: кость вблизи глаза по горизонтали (≤ horizon) не поднимается выше неё.
// 22.11 (идея пользователя «ноги назад»): кость одновременно уводится горизонтально от глаза
// до backMin — для ноги перед камерой это «назад», за нижний край кадра; возврат автоматический,
// когда кость опустится ниже плоскости или выйдет из радиуса (отдельного состояния нет).
// Кости ниже плоскости и в стороне не трогаются; пол (floorZ + margin) приоритетнее плоскости.
inline LegEyeResult LegEyeBelow(const LegEyePoint& pos, const LegEyePoint& eye, double keepBelow,
                                double horizon, double floorZ, double margin, double backMin) {
    LegEyeResult res{pos, false, false};
    if (!(keepBelow > 0.0) || !std::isfinite(keepBelow) || !(horizon > 0.0)) return res;
    const double dx = pos.x - eye.x, dy = pos.y - eye.y;
    const double h = std::sqrt(dx * dx + dy * dy);
    if (!std::isfinite(h) || h > horizon) return res;   // в стороне — естественная поза, не трогаем
    const double zLimit = eye.z - keepBelow;
    if (pos.z <= zLimit) return res;                    // уже ниже плоскости — ок
    res.pushed = true;
    LegEyePoint n{pos.x, pos.y, zLimit};
    if (h > 1e-3 && h < backMin) {   // «ноги назад»: от глаза по горизонтали до backMin (направление сохраняется)
        const double k = backMin / h;
        n.x = eye.x + dx * k;
        n.y = eye.y + dy * k;
    }
    if (std::isfinite(floorZ) && n.z < floorZ + margin) {
        n.z = floorZ + margin;
        res.floorCapped = true;
    }
    res.p = n;
    return res;
}

// «Ноги за спину» (22.11, запрос пользователя): кость сдвигается назад по горизонтали,
// против направления взгляда, до backMin за плоскость глаза — целиком из поля зрения.
// blend: 1 — мгновенный ввод (кадр захвата), затухание ~8/с — плавный возврат вперёд.
// Возвращает только x/y (высоту ведёт LegEyeBelow); fwd горизонтальный (не обязательно единичный).
inline LegEyeResult LegEyeBack(const LegEyePoint& pos, const LegEyePoint& eye,
                               double fwdX, double fwdZ, double backMin, double blend) {
    LegEyeResult res{pos, false, false};
    if (!(blend > 0.0) || !(backMin > 0.0)) return res;
    const double L = std::sqrt(fwdX * fwdX + fwdZ * fwdZ);
    if (!(L > 1e-6) || !std::isfinite(L)) return res;
    const double fx = fwdX / L, fz = fwdZ / L;
    const double along = (pos.x - eye.x) * fx + (pos.y - eye.y) * fz;   // «вперёд» положительное
    const double deficit = along + backMin;                             // >0 — кость впереди допустимой границы (надо назад)
    if (deficit <= 0.0) return res;                                     // уже за спиной
    const double shift = deficit * blend;
    if (shift <= 1e-9) return res;
    res.p = {pos.x - fx * shift, pos.y - fz * shift, pos.z};            // назад: против взгляда
    res.pushed = true;
    return res;
}

// 07.12 (спека ME_LEG_CLAMP_SWING_2026_12_07): перенос костей по одной рвал меш (повороты костей оставались от анимации).
// Теперь нога поворачивается целиком вокруг бедра «назад-вниз», а таз двигает весь скелет одним сдвигом.
struct LegSwingCfg {
    double r = 20.0;          // сфера у глаза (legs.eyeClearCm)
    double keepBelow = 50.0;  // плоскость «глаз − keepBelow» (legs.keepBelowCm), только в воздухе
    double horizon = 110.0;   // плоскость действует ближе этого по горизонтали
    bool air = false;
    double maxRad = 2.6;      // ~150°: дальше нога пошла бы вверх за спиной
};
// Поворот точки вокруг бедра на ang по оси up×взгляд: точка впереди уходит вниз, точка снизу — назад.
inline LegEyePoint LegSwingRotate(const LegEyePoint& p, const LegEyePoint& hip, double fwdX, double fwdY, double ang) {
    const double L = std::sqrt(fwdX * fwdX + fwdY * fwdY);
    if (!(L > 1e-9) || !std::isfinite(ang) || ang == 0.0) return p;
    const double sx = -fwdY / L, sy = fwdX / L;   // s = up × fwd (sz = 0)
    const double vx = p.x - hip.x, vy = p.y - hip.y, vz = p.z - hip.z;
    const double c = std::cos(ang), sn = std::sin(ang), dot = sx * vx + sy * vy;
    const double cx = sy * vz, cy = -sx * vz, cz = sx * vy - sy * vx;   // s × v
    return {hip.x + vx * c + cx * sn + sx * dot * (1 - c), hip.y + vy * c + cy * sn + sy * dot * (1 - c), hip.z + vz * c + cz * sn};
}
// Насколько кость «в кадре» (0 — чисто): глубина в сфере + (в воздухе) высота над плоскостью.
inline double LegPointDepth(const LegEyePoint& p, const LegEyePoint& eye, const LegSwingCfg& c) {
    const double dx = p.x - eye.x, dy = p.y - eye.y, dz = p.z - eye.z;
    double bad = 0.0;
    if (c.r > 0.0) { const double d = std::sqrt(dx * dx + dy * dy + dz * dz); if (d < c.r) bad += c.r - d; }
    if (c.air && c.keepBelow > 0.0 && std::sqrt(dx * dx + dy * dy) <= c.horizon) { const double over = p.z - (eye.z - c.keepBelow); if (over > 0.0) bad += over; }
    return std::isfinite(bad) ? bad : 0.0;
}
inline bool LegPointBad(const LegEyePoint& p, const LegEyePoint& eye, const LegSwingCfg& c) { return LegPointDepth(p, eye, c) > 1e-9; }
// Минимальный угол поворота ноги (рад), при котором ни одна кость не в кадре; 0 — нога и так чистая.
// Если чистого угла нет — угол с наименьшей суммарной глубиной.
inline double LegSwingAngle(const LegEyePoint& hip, const LegEyePoint* pts, int n, const LegEyePoint& eye, double fwdX, double fwdY, const LegSwingCfg& c) {
    auto depth = [&](double a) { double s = 0; for (int i = 0; i < n; ++i) s += LegPointDepth(LegSwingRotate(pts[i], hip, fwdX, fwdY, a), eye, c); return s; };
    if (n <= 0 || depth(0.0) <= 1e-9) return 0.0;
    const double step = 0.05;   // ~3°
    double prev = 0.0, best = 0.0, bestD = depth(0.0);
    for (double a = step; a <= c.maxRad + 1e-9; a += step) {
        const double d = depth(a);
        if (d <= 1e-9) {   // уточнить границу бисекцией
            double lo = prev, hi = a;
            for (int k = 0; k < 20; ++k) { const double m = 0.5 * (lo + hi); (depth(m) <= 1e-9 ? hi : lo) = m; }
            return hi;
        }
        if (d < bestD) { bestD = d; best = a; }
        prev = a;
    }
    return best;
}
// Сдвиг всего скелета, чтобы таз вышел из сферы у глаза и (в воздухе) ушёл под плоскость; {0,0,0} — не нужен.
inline LegEyePoint LegHipsShift(const LegEyePoint& hips, const LegEyePoint& eye, const LegSwingCfg& c, double floorZ) {
    LegEyeResult r = LegEyePush(hips, eye, c.r, floorZ, 15.0, false);
    if (!r.pushed && c.air && c.keepBelow > 0.0) r = LegEyeBelow(hips, eye, c.keepBelow, c.horizon, floorZ, 15.0, 40.0);
    if (!r.pushed) return {0, 0, 0};
    return {r.p.x - hips.x, r.p.y - hips.y, r.p.z - hips.z};
}
// Клэмп молчит в кувырке (тело поворачивается само) и 0,35 с после посадки с падения. Отрицательное время — события не было.
inline bool LegClampQuiet(double sinceRollS, double rollDurS, double sinceFallLandS) {
    if (sinceRollS >= 0.0 && sinceRollS < rollDurS + 0.1) return true;
    if (sinceFallLandS >= 0.0 && sinceFallLandS < 0.35) return true;
    return false;
}

}  // namespace mevr
