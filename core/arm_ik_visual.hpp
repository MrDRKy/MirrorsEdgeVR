#pragma once
#include "arm_ik.hpp"
#include <cstdint>
namespace mevr {
struct ArmIkVisualOutput { ArmIkOut arm; bool usable = false; bool resetHistory = true; };
// Opt-in visual history only: никогда не перемещает цель кисти/gameplay anchor.
class ArmIkVisual {
public:
    explicit ArmIkVisual(float elbowRate = 2.617993878f) : rate_(elbowRate) {}
    ArmIkVisualOutput Step(Vec3 shoulder, Vec3 target, Vec3 pole, float upper, float fore,
                           double dt, bool tracked, uint64_t generation) {
        using namespace armik_detail;
        if (!tracked || !Finite(shoulder) || !Finite(target) || !Finite(pole) ||
            !std::isfinite(dt) || dt <= 0 || dt > .1 || !std::isfinite(rate_) || rate_ <= 0 ||
            !std::isfinite(upper) || !std::isfinite(fore) || upper <= 1e-4f || fore <= 1e-4f ||
            !std::isfinite(upper * upper + fore * fore) ||
            std::fabs(upper - fore) + .001f > (upper + fore) * .9999f) return Stop();
        if (worldKnown_ && generation != generation_) {
            Reset(); generation_ = generation; worldKnown_ = true; return {};
        }
        generation_ = generation; worldKnown_ = true;
        const auto raw = SolveArm(shoulder, target, pole, upper, fore);
        Vec3 axis = raw.hand - shoulder;
        const float distance = Len(axis);
        if (!Finite(raw.hand) || !Finite(raw.elbow) || !std::isfinite(distance) || distance <= 1e-6f) return Stop();
        axis = axis * (1 / distance);
        Vec3 desired = raw.elbow - shoulder;
        desired = desired - axis * Dot(desired, axis);
        const float desiredLength = Len(desired);
        if (!(desiredLength > 1e-6f) || !std::isfinite(desiredLength)) return Stop();
        desired = desired * (1 / desiredLength);
        bool first = !haveBend_;
        if (haveBend_) {
            Vec3 previous = bend_ - axis * Dot(bend_, axis);
            const float length = Len(previous);
            if (length > 1e-6f) {
                previous = previous * (1 / length);
                const float cosine = std::max(-1.0f, std::min(1.0f, Dot(previous, desired)));
                const float angle = std::acos(cosine);
                float turn = std::min(angle, static_cast<float>(rate_ * dt));
                if (Dot(Cross(previous, desired), axis) < 0) turn = -turn;
                desired = previous * std::cos(turn) + Cross(axis, previous) * std::sin(turn);
            } else first = true; // старая плоскость не переносится через ось цели
        }
        bend_ = desired; haveBend_ = true;
        return {SolveArm(shoulder, target, bend_, upper, fore), true, first};
    }
    void Reset() { haveBend_ = worldKnown_ = false; generation_ = 0; bend_ = {}; }
private:
    ArmIkVisualOutput Stop() { Reset(); return {}; }
    float rate_;
    Vec3 bend_{};
    uint64_t generation_ = 0;
    bool haveBend_ = false, worldKnown_ = false;
};
}
