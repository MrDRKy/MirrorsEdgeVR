#pragma once
// Закон уровня таза марионетки (F1 кейса «ноги в камере», спека ME_LEGS_IN_CAMERA_2026_11_21).
// corr — вертикальная поправка меша, uu: <0 меш ниже (таз от головы), >0 выше.
// gap — «глаз − таз», uu; refGap — эталон стоя; bias — небольшой запас вниз.
// Выделен из DriveService::LegLevelTick в чистую функцию для тестов; интеграция — в game/drive_service.hpp.
#include <cmath>
#include <algorithm>

namespace mevr {

struct LegLevelIn {
    double dt = 1.0 / 60.0;
    bool grounded = true;        // на земле: ноги пристёгнуты к полу, поправка не нужна
    bool air = false;            // воздух/вис/трос: держим «глаз-таз» на эталоне
    bool climbingBegan = false;  // в этом кадре начался вис: seed целевой поправкой сразу
    bool haveRef = false;        // эталон refGap выучен (стоя на земле)
    double gap = 0, refGap = 0;  // uu
    double corr = 0;             // текущая поправка, uu
    double biasUu = 6.0;
    double maxDownUu = 120.0, maxUpUu = 75.0;
    double hardGapUu = 30.0;     // 22.11: таз не выше «глаз − 30» — жёсткий пол, вне ограничения скорости
};

struct LegLevelOut {
    double corr = 0;
    bool seeded = false;        // в этом шаге применён seed входа в вис
    bool hardClamped = false;   // сработал жёсткий пол уровня таза (рывок перехвата)
};

// Тело заглушки удалено — реальный закон (спека ME_LEGS_IN_CAMERA_2026_11_21).
inline LegLevelOut LegLevelStep(const LegLevelIn& in) {
    LegLevelOut o;
    if (in.grounded) { o.corr = 0.0; return o; }   // земля: ноги пристёгнуты к полу, поправка мгновенно в ноль («не в полу» важнее; разрыв гасит клэмп ног F2)
    if (!in.haveRef) { o.corr = in.corr * std::exp(-in.dt * 6.0); return o; }   // нет эталона — затухание, не погоня
    const double err = in.gap - in.refGap - in.biasUu;   // <0 — таз слишком близко к голове: меш вниз
    if (in.climbingBegan) {   // вход в вис: целевая поправка сразу, не разгон с нуля (кейс A «ноги в камере»)
        o.corr = std::clamp(in.corr + err, -in.maxDownUu, in.maxUpUu);
        o.seeded = true;
        return o;
    }
    if (!in.air) { o.corr = in.corr * std::exp(-in.dt * 6.0); return o; }   // кувырок/dip/подкат — покой
    // воздух/вис: таз слишком близко — сходимся быстрее (до 30/с), слишком низко — прежние 8/с (не проваливать ноги)
    const double rate = err < 0 ? std::clamp(8.0 + (-err) * 0.6, 8.0, 30.0) : 8.0;
    o.corr = std::clamp(in.corr + err * std::min(1.0, in.dt * rate), -in.maxDownUu, in.maxUpUu);
    // 22.11: жёсткий пол «таз не выше глаз − 30» — рывок перехвата уводит тело вверх быстрее,
    // чем сходится ограниченный по скорости регулятор (лог 21.11 15:52: таз до −3/−7 выше глаз).
    // Добавка мгновенная, вне rate-лимита; граница maxDown общая.
    const double hardErr = in.gap - in.hardGapUu;
    if (hardErr < 0) {
        o.corr = std::clamp(o.corr + hardErr, -in.maxDownUu, in.maxUpUu);
        o.hardClamped = true;
    }
    return o;
}

}  // namespace mevr
