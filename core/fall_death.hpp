#pragma once
#include <algorithm>
// Решение при падении «в пустоту» (глубже порога ниже последней опоры): смерть как в ME или технический телепорт на опору.
// Нативное падение с высоты >= FallingUncontrolledHeight (10 м) убивает игрока, и ME сама возвращает его на чекпоинт; телепорт остаётся только для случая без смертельной высоты.
namespace mevr {

inline double HardLandingSpeedScale(double speedMps) {
    return speedMps > 0 ? 1 - std::min(0.2, 0.65 / speedMps) : 1;
}

// Гасит ли посадка урон от падения. Мат (физ. материал с bEnableSoftLanding, нативный IsLandingOnSoftObject) гасит любой урон, как в TdPlayerPawn.TakeFallingDamage;
// присед/подкат гасит только не смертельную высоту (softMaxFallUu <= 0 - предела нет).
inline bool FallDamageCancelled(double fallUu, double hardLandingUu, bool crouchSoft, double softMaxFallUu, bool softSurface) {
    if (!(fallUu > hardLandingUu)) return false;
    if (softSurface) return true;
    return crouchSoft && (softMaxFallUu <= 0 || fallUu <= softMaxFallUu);
}

// Присед/подкат на посадке гасит урон только там, где ядро вообще может сделать кувырок: та же верхняя граница, что в
// Traversal::trySlide (rollMaxFall, не ниже rollMinFall; <= 0 - без границы) и та же высота (Traversal::lastFallHeight, м).
// Иначе (HMD 26.11) присед выше rollMaxFall давал «ни кувырка, ни урона».
inline bool CrouchSoftLanding(bool softLanding, double coreFallM, double rollMinFall, double rollMaxFall) {
    if (!softLanding) return false;
    return !(rollMaxFall > 0 && coreFallM > std::max(rollMaxFall, rollMinFall));
}

enum class VoidFallAction { None, Teleport, Kill };

struct VoidFallIn {
    double belowSafeM = 0;        // на сколько метров ступни ниже последней опоры
    double fallHeightUu = 0;      // высота падения от последней опоры, uu (см)
    bool zipFall = false;         // после зиплайна урон от падения не применяется (как нативный EnterFallingHeight=80)
    bool killReady = false;       // Landed найден и урон от падения включён
    bool killTried = false;       // смерть уже запрошена в этом падении
    bool killWaitExpired = false; // после запроса смерти прошло время, а игра не умерла
};

inline VoidFallAction DecideVoidFall(const VoidFallIn& in, double thresholdM = 45.0, double lethalUu = 1000.0) {
    if (in.belowSafeM <= thresholdM) return VoidFallAction::None;
    if (in.killTried) return in.killWaitExpired ? VoidFallAction::Teleport : VoidFallAction::None;
    if (in.killReady && !in.zipFall && in.fallHeightUu >= lethalUu) return VoidFallAction::Kill;
    return VoidFallAction::Teleport;
}

}  // namespace mevr
