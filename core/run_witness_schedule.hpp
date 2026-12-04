#pragma once
#include <cstdint>
namespace mevr {
enum class RunWitnessAction { None, Sample, Limit };
class RunWitnessSchedule {
    uint64_t interval_, last_ = 0;
    unsigned limit_, count_ = 0;
    bool started_ = false, limitReported_ = false;
public:
    RunWitnessSchedule(uint64_t interval, unsigned limit) : interval_(interval), limit_(limit) {}
    RunWitnessAction Step(uint64_t now) {
        if (started_ && now >= last_ && now - last_ < interval_) return RunWitnessAction::None;
        if (count_ >= limit_) {
            if (limitReported_) return RunWitnessAction::None;
            limitReported_ = true;
            return RunWitnessAction::Limit;
        }
        started_ = true; last_ = now; ++count_;
        return RunWitnessAction::Sample;
    }
};
}
