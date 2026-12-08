#pragma once
// Подбор оружия с пола (game/weapon_probe.hpp, PickupFromFloor): зона кисти вокруг оружия, окно памяти грипа и выбор ближайшего.
// Чистая логика без движка. Единицы: uu (см UE), uu/с, секунды; координаты — мировые UE (X, Y — горизонталь, Z — высота).
#include <algorithm>
#include <cmath>
#include <cstdint>
namespace mevr {

struct PickupTune {
    float wide = 1.5f;      // зона по горизонтали во столько раз шире, чем по высоте: оружие длинное и лежит плоско
    float low = 1.5f;       // в приседе и подкате зона больше во столько раз: кисть проносится выше и мимо оружия
    float lag = 0.12f;      // с: поза кисти берётся из кадра XR с запаздыванием; запас зоны = скорость пешки × lag
    float memory = 0.2f;    // с: грип и кисть могут сойтись у оружия с разницей по времени не больше этой
    bool hold = true;       // зажатый заранее грип берёт оружие, когда кисть дошла; false — только новое нажатие
};
constexpr float kPickupLagMax = 250.f;    // uu: потолок запаса на отставание (подкат под горку 16 м/с × 0.12 с ≈ 192)
constexpr float kPickupNearX = 1.5f;      // зона «кисть у оружия» (грип приберегается для подбора) во столько раз больше зоны подбора
constexpr float kPickupRememberX = 2.f;   // за окно памяти кисть может отъехать от оружия не дальше чем на это число зон

struct PickupReach { float horiz = 0.f, vert = 0.f; };   // полуоси зоны от центра оружия до кисти, uu

// Зона подбора для стойки и скорости пешки: эллипсоид вокруг центра оружия (полуось horiz по полу, vert по высоте).
// Запас на отставание кисти идёт по горизонтали целиком, по высоте наполовину: пешка движется в основном по полу, а полный запас
// по высоте на бегу (+60..+100 uu) дотягивал зону до уровня бедра — зажатый кулак подбирал оружие, пробегая мимо.
// Стоя без скорости прежняя сфера radius целиком внутри новой зоны (horiz >= vert = radius).
inline PickupReach PickupZone(float radius, const PickupTune& t, bool lowStance, float speedUuS) {
    PickupReach r;
    if (!(radius > 0.f)) return r;
    const float low = lowStance ? std::max(1.f, t.low) : 1.f;
    const float lag = std::isfinite(speedUuS) ? std::clamp(speedUuS * std::max(0.f, t.lag), 0.f, kPickupLagMax) : 0.f;
    r.vert = radius * low + lag * 0.5f;
    r.horiz = radius * low * std::max(1.f, t.wide) + lag;
    return r;
}
// Зона «кисть у оружия»: та же стойка, но без запаса на скорость, с запасом kPickupNearX. На бегу и в подкате она не разрастается
// вместе с зоной подбора: дальше неё грип цепляется за опоры как обычно.
inline PickupReach PickupNearZone(float radius, const PickupTune& t, bool lowStance) {
    const PickupReach z = PickupZone(radius, t, lowStance, 0.f);
    return {z.horiz * kPickupNearX, z.vert * kPickupNearX};
}

// Расстояние от оружия до отрезка движения кисти за кадр (from == to — точка), в единицах зоны: 0 — кисть в центре оружия,
// 1 — на границе. По высоте координата сжата в horiz/vert раз, так что зона-цилиндр становится шаром радиуса horiz.
inline float PickupGap(const float* from, const float* to, const float* weapon, const PickupReach& r) {
    if (!from || !to || !weapon || !(r.horiz > 0.f) || !(r.vert > 0.f)) return 1e9f;
    const float kz = r.horiz / r.vert;
    const float ax = from[0] - weapon[0], ay = from[1] - weapon[1], az = (from[2] - weapon[2]) * kz;
    const float bx = to[0] - weapon[0], by = to[1] - weapon[1], bz = (to[2] - weapon[2]) * kz;
    const float ex = bx - ax, ey = by - ay, ez = bz - az, len2 = ex * ex + ey * ey + ez * ez;
    float t = 0.f;
    if (len2 > 0.f) t = std::clamp(-(ax * ex + ay * ey + az * ez) / len2, 0.f, 1.f);   // ближайшая к оружию точка отрезка
    const float cx = ax + ex * t, cy = ay + ey * t, cz = az + ez * t;
    const float gap = std::sqrt(cx * cx + cy * cy + cz * cz) / r.horiz;
    return std::isfinite(gap) ? gap : 1e9f;
}

// Скорость пешки по смещению между кадрами (сглаживание 0.7/0.3). Пауза от 0.4 с или неизвестная позиция — скорость 0.
class PickupSpeed {
public:
    float Step(uint64_t nowMs, const float* loc) {
        if (!loc) { v_ = 0.f; have_ = false; return 0.f; }
        if (have_ && nowMs > last_ && nowMs - last_ < 400u) {
            const float dx = loc[0] - prev_[0], dy = loc[1] - prev_[1], dz = loc[2] - prev_[2];
            v_ = v_ * 0.7f + (std::sqrt(dx * dx + dy * dy + dz * dz) / (float(nowMs - last_) * 0.001f)) * 0.3f;
        } else v_ = 0.f;
        for (int k = 0; k < 3; ++k) prev_[k] = loc[k];
        last_ = nowMs; have_ = true;
        return v_;
    }
    void Reset() { v_ = 0.f; have_ = false; last_ = 0; }
private:
    float prev_[3] = {}, v_ = 0.f; uint64_t last_ = 0; bool have_ = false;
};

// Решение «взять» для двух кистей. Рука берёт оружие, когда кисть у него (или прошла мимо не позже memory секунд)
// И грип зажат (или нажат не позже memory секунд). Решение срабатывает один раз на каждое такое совпадение.
class WeaponPickup {
public:
    struct Hand {
        bool ok = false, busy = false;      // ok — позиция известна; busy — кисть занята (лазание, трос): не берёт
        bool press = false, down = false;   // грип с гистерезисом (WeaponGripEdges): press — нажатие в этом кадре, down — зажат
        const float* prev = nullptr;        // кисть в прошлом кадре (nullptr — неизвестна: проверяется только текущая точка)
        const float* now = nullptr;
    };
    struct Pick { int hand = -1, weapon = -1; float gap = 1e9f; };   // weapon — индекс в списке; gap — от кисти сейчас, в единицах зоны

    float sweepMax = 200.f;   // uu за кадр: быстрее — скачок отслеживания или перенос рига, отрезок не проверяется

    // Один кадр. weapons — центры оружия на полу, по 3 float (n штук); reach — зона подбора, nearZone — зона «кисть у оружия».
    // Возвращает, какой рукой какое оружие взять (hand < 0 — ничего); nearMask — биты свободных кистей у оружия, считая окно памяти.
    Pick Step(const Hand* hands, const float* weapons, int n, const PickupReach& reach, const PickupReach& nearZone, float dt, const PickupTune& tune, unsigned* nearMask = nullptr) {
        if (!(std::isfinite(dt) && dt > 0.f)) dt = 0.f;
        const float mem = std::isfinite(tune.memory) ? std::max(0.f, tune.memory) : 0.f;
        const float sweep2 = sweepMax > 0.f ? sweepMax * sweepMax : 0.f;
        unsigned nearBits = 0; Pick best;
        for (int h = 0; h < 2; ++h) {
            const Hand& hd = hands[h];
            nearT_[h] += dt; pressT_[h] += dt;
            if (!hd.ok || !hd.now) { nearT_[h] = pressT_[h] = 1e9f; want_[h] = false; continue; }
            if (hd.press) pressT_[h] = 0.f;
            if (hd.busy) { nearT_[h] = 1e9f; want_[h] = false; continue; }
            const bool sweep = hd.prev && hd.prev != hd.now && Dist2(hd.prev, hd.now) <= sweep2;
            float nowGap = 1e9f, hitGap = 1e9f, nearGap = 1e9f; int idx = -1;
            for (int i = 0; i < n; ++i) {
                const float* w = weapons + 3 * i;
                const float g = PickupGap(hd.now, hd.now, w, reach);
                if (g < nowGap) { nowGap = g; idx = i; }
                if (g < hitGap) hitGap = g;
                const float gn = PickupGap(hd.now, hd.now, w, nearZone);
                if (gn < nearGap) nearGap = gn;
                if (sweep) {
                    const float gs = PickupGap(hd.prev, hd.now, w, reach); if (gs < hitGap) hitGap = gs;
                    const float ns = PickupGap(hd.prev, hd.now, w, nearZone); if (ns < nearGap) nearGap = ns;
                }
            }
            if (hitGap < 1.f) nearT_[h] = 0.f;
            if (nearGap < 1.f || nearT_[h] <= mem) nearBits |= 1u << h;
            if (release_[h]) pressT_[h] = 1e9f;                  // нажатие, сделанное до отпуска после броска, окно памяти не открывает
            if (release_[h] && !hd.down) release_[h] = false;   // отпустил грип — снова можно брать
            const bool grip = !release_[h] && ((tune.hold && hd.down) || pressT_[h] <= mem);
            const bool want = (hitGap < 1.f || nearT_[h] <= mem) && grip;
            const bool fire = want && !want_[h];
            want_[h] = want;
            if (fire && idx >= 0 && nowGap < kPickupRememberX && nowGap < best.gap) best = Pick{h, idx, nowGap};
        }
        if (nearMask) *nearMask = nearBits;
        return best;
    }
    // После сброса оружия: эти руки снова берут с пола только отпустив грип (иначе брошенное через меню при зажатом грипе вернётся в руку)
    void RequireRelease(unsigned mask) { for (int h = 0; h < 2; ++h) if (mask & (1u << h)) release_[h] = true; }
    // Пока подбора нет (оружие в руках, меню, пауза после броска): накопленное решение сбрасывается, защёлчка отпуска остаётся
    void Reset() { for (int h = 0; h < 2; ++h) { nearT_[h] = pressT_[h] = 1e9f; want_[h] = false; } }
private:
    static float Dist2(const float* a, const float* b) { const float x = a[0] - b[0], y = a[1] - b[1], z = a[2] - b[2]; return x * x + y * y + z * z; }
    float nearT_[2] = {1e9f, 1e9f}, pressT_[2] = {1e9f, 1e9f}; bool want_[2] = {false, false}, release_[2] = {false, false};
};
}  // namespace mevr
