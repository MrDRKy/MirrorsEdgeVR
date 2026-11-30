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

}  // namespace mevr
