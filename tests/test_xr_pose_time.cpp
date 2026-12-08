#include "harness.hpp"
#include "../core/xr_pose_time.hpp"
using namespace mevr;

TEST(xr_pose_time_keeps_normal_prediction) {
    const auto p = PickXrPoseTime(1000000000 + 48000000, 1000000000);
    CHECK(!p.clamped && p.time == 1048000000 && p.leadNs == 48000000);
}
TEST(xr_pose_time_clamps_runtime_lead_jump_after_pause) {   // сессия 08.12 13:10: опережение +845 мс
    const auto p = PickXrPoseTime(1000000000 + 845000000, 1000000000);
    CHECK(p.clamped && p.time == 1050000000 && p.leadNs == 845000000);
}
TEST(xr_pose_time_unknown_now_passes_through) {
    const auto p = PickXrPoseTime(5000000000, 0);
    CHECK(!p.clamped && p.time == 5000000000);
}
