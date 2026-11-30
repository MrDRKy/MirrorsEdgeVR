#pragma once
#include "../core/shm_protocol.hpp"
namespace mevr {
enum class SimScenario { Standing, Walking, Turn90, StepIntoWall };
struct SimParams {
    uint32_t seed = 0x4d455652;
    uint32_t hz = 72;
    uint32_t width = 2112, height = 2304;
    float head_height_m = 1.65f;
    float ipd_m = 0.064f;
};
// Stateless: the same scenario/frame/parameters always yield the same payload.
// OpenXR axes/metres. Walking: 0->0.5 m (0..1 s), hold (1..2), return (2..3).
// StepIntoWall uses the same path; the consumer owns collision (test wall 0.2 m).
ViewsPayload SimViews(SimScenario scenario, uint64_t frame, const SimParams& params = {});
} // namespace mevr
