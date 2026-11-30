#include "harness.hpp"
#include "../core/eye_anchor.hpp"
using namespace mevr;
TEST(eye_anchor_local_offset_roundtrips_through_yaw) {
    const float yaw = 0.7f;   // UE yaw (вправо +)
    const float lx = 12.f, ly = -5.f;   // вперёд / вправо
    const float c = std::cos(yaw), s = std::sin(yaw);
    const float camx = 100.f + lx * c - ly * s, camy = 200.f + lx * s + ly * c;
    float of = 0, orr = 0; EyeAnchorLocal(camx, camy, 100.f, 200.f, yaw, &of, &orr);
    CHECK_NEAR(of, lx, 1e-3); CHECK_NEAR(orr, ly, 1e-3);
    float ex = 0, ey = 0; EyeAnchorWorld(100.f, 200.f, 0.f, 0.f, 0.f, of, orr, yaw, &ex, &ey);
    CHECK_NEAR(ex, camx, 1e-3); CHECK_NEAR(ey, camy, 1e-3);
}
TEST(eye_anchor_predicts_one_frame_of_velocity) {
    float ex = 0, ey = 0; EyeAnchorWorld(0.f, 0.f, 300.f, -60.f, 0.02f, 0.f, 0.f, 0.f, &ex, &ey);
    CHECK_NEAR(ex, 6.f, 1e-4); CHECK_NEAR(ey, -1.2f, 1e-4);
}
TEST(eye_anchor_rejects_nonfinite_and_calibrates_only_when_still) {
    float ex = 7, ey = 7; CHECK(!EyeAnchorWorld(NAN, 0.f, 0.f, 0.f, 0.f, 0.f, 0.f, 0.f, &ex, &ey));
    CHECK(EyeStill(10.f, 5.f, 20.f)); CHECK(!EyeStill(30.f, 5.f, 20.f));
}
