#pragma once
#include <cmath>
#include <cstdint>

namespace mevr {

struct DirectButtonEvent {
    uint32_t interactBits;
    uint32_t triggerCount;
    uint32_t outputBits;
};
// Касание рукой без анимации подхода: TdPawn.NotifyActivateUsed запускает MOVE_Interact, только если bInteract события сброшен.
// Ставим bInteract на время UsedBy (игра сама увеличивает TriggerCount, но очищает импульсы выходов), затем возвращаем флаг и сами выставляем импульс выхода 0.
inline bool CanBeginDirectButton(const DirectButtonEvent& s, uint32_t interactMask) {
    return interactMask && !(s.interactBits & interactMask) && s.triggerCount != UINT32_MAX;
}
inline DirectButtonEvent FinishDirectButton(DirectButtonEvent s, bool accepted, uint32_t, uint32_t impulseMask) {
    if (accepted) { ++s.triggerCount; s.outputBits |= impulseMask; }
    return s;
}

class HandButtonPress {
public:
    bool Update(uint32_t target, double distanceCm) {
        if (!target || !std::isfinite(distanceCm)) {
            target_ = 0;
            armed_ = false;
            return false;
        }
        if (target_ != target) {
            target_ = target;
            armed_ = false;
        }
        if (distanceCm >= 23) armed_ = true;
        if (!armed_ || distanceCm >= 15) return false;
        armed_ = false;
        return true;
    }

private:
    uint32_t target_ = 0;
    bool armed_ = false;
};

}  // namespace mevr
