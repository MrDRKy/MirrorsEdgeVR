#include "harness.hpp"
#include "../core/gesture_bridge.hpp"
#include <cstdio>
// Интервью 30.10: одна любая рука (с оружием или без) должна давать полноценный бег.
// Замер: макс. run_intensity за 6 с маха ±0.25 м по глубине и ±0.1 м по высоте на 1.5 Гц; mask: бит0 — левая машет, бит1 — правая.
namespace {
float MaxRun(int mask, double hz = 72) {
    mevr::GestureBridge g; float mx = 0;
    for (int k = 0; k < int(6 * hz); ++k) {
        const double t = k / hz; const float ph = float(std::sin(t * 2 * 3.14159265 * 1.5));
        mevr::GestureBridgeIn in; in.time = t; in.head_tracked = in.hands_tracked = true; in.gameplay = true; in.stick[1] = 1.f;
        in.head.p = {0, 1.7f, 0}; in.head.q = {0, 0, 0, 1}; in.hand[0].q = in.hand[1].q = {0, 0, 0, 1};
        const float a0 = (mask & 1) ? ph : 0.f, a1 = (mask & 2) ? -ph : 0.f;
        in.hand[0].p = {-0.25f, 1.2f + 0.1f * a0, -0.2f + 0.25f * a0}; in.hand[1].p = {0.25f, 1.2f + 0.1f * a1, -0.2f + 0.25f * a1};
        mx = std::max(mx, g.Update(in).run_intensity);
    }
    return mx;
}
}
TEST(run_one_hand_measure_vs_two_hands) {
    const float both = MaxRun(3), left = MaxRun(1), right = MaxRun(2);
    std::printf("RUN_ONE_HAND both=%.3f left_only=%.3f right_only=%.3f\n", both, left, right);
    CHECK(both > 0.9f);
    CHECK(left > 0.5f && right > 0.5f);                    // одна рука даёт заметный бег
    CHECK_NEAR(left, right, 0.02);                         // симметрично, рука с оружием не хуже свободной
    CHECK(0.8f + 0.2f * left >= 0.9f);                     // масштаб стика при walk_floor=0.8: не менее 90% от полного
}
