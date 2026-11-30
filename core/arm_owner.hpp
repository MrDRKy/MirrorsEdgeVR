#pragma once
#include <cstdint>
#include <cmath>

namespace mevr {
// Семантические состояния адаптера, не числовые EMovement движка.
enum class ArmNativeOwner { None, Grab, GrabPullUp, AgainstWall, Slide, Cutscene, Unknown };
enum class ArmOwnerReason { Disabled, Inactive, TrackingLost, NoNativePose, InvalidTime, InvalidConfig, WorldChanged, Native, Ik };
struct ArmOwnerInput {
    uint64_t generation = 0;
    bool enabled = false, gameplay = false, focused = false;
    bool trackingValid = false, trackingFresh = false, nativePoseValid = false;
    ArmNativeOwner nativeOwner = ArmNativeOwner::None;
};
struct ArmOwnerOutput {
    float ikWeight = 0;
    bool allowWrite = false, resetHistory = true;
    ArmOwnerReason reason = ArmOwnerReason::Disabled;
};
struct ArmOwnerConfig { float enterRate = 6, exitRate = 4; };
// Один экземпляр на руку. Результат разрешает единственный visual writer,
// который смешивает свежую native baseline с ИК; сам класс память игры не пишет.
class ArmOwner {
public:
    explicit ArmOwner(ArmOwnerConfig config = {}) : config_(config) {}
    ArmOwnerOutput Step(const ArmOwnerInput& i, double dt) {
        if (!std::isfinite(config_.enterRate) || !std::isfinite(config_.exitRate) ||
            config_.enterRate <= 0 || config_.exitRate <= 0) return Stop(ArmOwnerReason::InvalidConfig);
        if (!std::isfinite(dt) || dt < 0 || dt > .1) return Stop(ArmOwnerReason::InvalidTime);
        if (!i.enabled) return Stop(ArmOwnerReason::Disabled);
        if (!i.gameplay || !i.focused) return Stop(ArmOwnerReason::Inactive);
        if (!i.trackingValid || !i.trackingFresh) return Stop(ArmOwnerReason::TrackingLost);
        if (!i.nativePoseValid) return Stop(ArmOwnerReason::NoNativePose);
        switch (i.nativeOwner) {
            case ArmNativeOwner::None: case ArmNativeOwner::Grab: case ArmNativeOwner::GrabPullUp:
            case ArmNativeOwner::AgainstWall: case ArmNativeOwner::Slide: case ArmNativeOwner::Cutscene: break;
            default: return Stop(ArmOwnerReason::NoNativePose);
        }
        const bool first = !worldKnown_;
        if (worldKnown_ && generation_ != i.generation) {
            generation_ = i.generation;
            return Stop(ArmOwnerReason::WorldChanged);
        }
        generation_ = i.generation; worldKnown_ = true;
        const bool native = i.nativeOwner != ArmNativeOwner::None;
        const float delta = static_cast<float>((native ? config_.exitRate : config_.enterRate) * dt);
        weight_ = native ? (weight_ > delta ? weight_ - delta : 0) :
                           (1 - weight_ > delta ? weight_ + delta : 1);
        return {weight_, weight_ > 0, first || weight_ == 0, native ? ArmOwnerReason::Native : ArmOwnerReason::Ik};
    }
    void Reset() { weight_ = 0; generation_ = 0; worldKnown_ = false; }
private:
    ArmOwnerOutput Stop(ArmOwnerReason reason) { weight_ = 0; return {0, false, true, reason}; }
    ArmOwnerConfig config_;
    float weight_ = 0;
    uint64_t generation_ = 0;
    bool worldKnown_ = false;
};
}
