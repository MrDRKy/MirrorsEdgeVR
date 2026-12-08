#pragma once
// Оружие в руке игрока (docs/specs/ME_WEAPONS_PLAN_2026_10_25.md): чистая логика без движка — спуск триггера и поза пальцев.
#include <algorithm>
#include <cmath>
namespace mevr {
inline constexpr int WeaponLeadHand(unsigned heldMask) { return (heldMask & 1u) ? 0 : 1; }
// Ведущая рука нового оружия (решение 28.11 «выбор ведущей руки» + 07.12 левша): подобранное с пола ведёт рука, которая его
// взяла (0 левая, 1 правая); выданное/отобранное без руки-подборщика — правая, у левши (input.swapSticks) — левая.
inline constexpr int WeaponAcquireLeadHand(bool pickedByHand, int pickupHand, bool lefty) {
    return pickedByHand && (pickupHand == 0 || pickupHand == 1) ? pickupHand : (lefty ? 0 : 1);
}

struct WeaponGripEdges {
    unsigned Update(const float* grip, unsigned busy) {
        unsigned pressed = 0;
        for (int hand = 0; hand < 2; ++hand) {
            const float current = grip ? grip[hand] : 0.f;
            // Гистерезис по состоянию, а не по сырому значению прошлого кадра: плавный захват, прошедший полосу 0.5..0.6 между кадрами,
            // тоже даёт одно нажатие (прежнее условие «было < 0.5, стало > 0.6» такой захват теряло — грип сжат, а подбора нет).
            const bool down = held[hand] ? current > .5f : current > .6f;
            if (down && !held[hand]) pressed |= 1u << hand;
            held[hand] = down;
            previous[hand] = current;
        }
        return pressed & ~busy;
    }
    bool held[2] = {false, false};   // грип зажат (порог 0.6, отпускание ниже 0.5) независимо от занятости руки
    float previous[2] = {};
};

// Спуск: press/release по фронту триггера. Пока выключен (меню, пауза) — фронты не отдаёт; удержанный при включении триггер
// не считается нажатием, пока его не отпустили. Минимальный интервал между выстрелами не даёт очереди из дребезга.
struct WeaponTrigger {
    struct Out { bool press = false, release = false; };
    double minIntervalS = 0.10;
    Out Step(double dt, bool down, bool enabled) {
        Out o; t_ += dt;
        if (!enabled) { if (held_) { o.release = true; held_ = false; } latched_ = down; return o; }
        if (latched_) { if (!down) latched_ = false; return o; }
        if (down && !held_) { if (t_ >= minIntervalS) { held_ = true; t_ = 0; o.press = true; } }
        else if (!down && held_) { held_ = false; o.release = true; }
        return o;
    }
    bool held() const { return held_; }
    void Reset() { held_ = false; latched_ = false; t_ = 1e9; }
private:
    bool held_ = false, latched_ = false; double t_ = 1e9;
};

// Поза пальцев с пистолетом: средний/безымянный/мизинец и большой обхватывают рукоять (не слабее wrap, сильнее — по аналогу грипа),
// указательный лежит на скобе и ложится на спуск по триггеру. Значения 0 = открыто .. 1 = кулак (как SetFingers).
struct PistolFingers {
    float wrap = 0.85f, indexRest = 0.15f, indexPull = 0.85f, thumb = 0.55f, rate = 22.f, touchAt = 0.03f, touchLevel = 0.35f;   // touchAt: аналог триггера, с которого палец лёг на спуск; touchLevel: доля хода пальца в момент касания; rate: 1/с, скорость сглаживания указательного
    float chain[5] = {0, 0, 0, 0, 0};   // средний, безымянный, мизинец, указательный, большой (порядок цепочек SetFingers)
    void Step(double dt, float grip, bool trigger) { StepA(dt, grip, trigger ? 1.f : 0.f); }
    // Указательный по стадиям: лежит на скобе (аналог 0) -> палец ложится на спуск (чуть тронут) -> жмёт (до выстрела и дальше)
    void StepA(double dt, float grip, float trig) {
        grip = std::clamp(grip, 0.f, 1.f); trig = std::clamp(trig, 0.f, 1.f);
        const float k = std::min(1.f, float(dt) * rate), tgt = trig > touchAt ? indexRest + (indexPull - indexRest) * (touchLevel + (1.f - touchLevel) * trig) : indexRest;
        index_ += (tgt - index_) * k;
        const float fist = std::max(wrap, grip);
        chain[0] = chain[1] = chain[2] = fist; chain[3] = index_; chain[4] = std::max(thumb, grip * 0.9f);
    }
    void Reset() { index_ = indexRest; }
private:
    float index_ = 0.15f;
};

// Смещение/поворот меша оружия относительно сокета кисти (задаёт пользователь, по умолчанию нули). Значения в см и градусах.
struct WeaponOffset {
    double pos[3] = {0, 0, 0}, rotDeg[3] = {0, 0, 0};   // pos: X,Y,Z сокета; rotDeg: pitch, yaw, roll
    bool IsZero() const { for (int i = 0; i < 3; ++i) if (pos[i] != 0 || rotDeg[i] != 0) return false; return true; }
    bool Same(const WeaponOffset& o) const { for (int i = 0; i < 3; ++i) if (pos[i] != o.pos[i] || rotDeg[i] != o.rotDeg[i]) return false; return true; }
    static int Units(double deg) { return int(std::lround(deg * (65536.0 / 360.0))); }   // UE rotator: 65536 на оборот
};

// Per-field presence distinguishes an explicit zero from an unspecified setting.
inline WeaponOffset MergeWeaponHandOffsets(const WeaponOffset& base, const WeaponOffset& own, unsigned mask) {
    WeaponOffset out = base;
    for (int i = 0; i < 3; ++i) {
        if (mask & (1u << i)) out.pos[i] = own.pos[i];
        if (mask & (1u << (i + 3))) out.rotDeg[i] = own.rotDeg[i];
    }
    return out;
}

}  // namespace mevr
