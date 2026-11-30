#include "harness.hpp"
#include "../core/hand_calibration.hpp"
using namespace mevr;using namespace mevr::arm;
TEST(hand_calibration_legacy_then_side_override_is_order_independent) {
    for(const auto text:{std::string("handL.offF_cm=0\nhandOffF_cm=3\narmRoll_deg=30\nhandScale_pct=125\n"),
        std::string("handOffF_cm=3\narmRoll_deg=30\nhandScale_pct=125\nhandL.offF_cm=0\n")}) {
        const auto p=ParseHandCalibration(text);
        CHECK_NEAR(p.hand[0].value[0],0,1e-6);CHECK_NEAR(p.hand[1].value[0],0,1e-6);
        CHECK_NEAR(p.hand[0].value[5],30,1e-6);CHECK_NEAR(p.hand[1].value[6],125,1e-6);
    }
}
TEST(hand_calibration_reparse_resets_removed_values_and_rejects_bad_numbers) {
    auto p=ParseHandCalibration("handL.offF_cm=2.5\nhandR.offS_cm=-3\nhandL.yaw_deg=90\n");
    CHECK_NEAR(p.hand[0].value[0],2.5,1e-6);CHECK_NEAR(p.hand[1].value[2],0,1e-6);
    p=ParseHandCalibration("handL.offF_cm=nan\nhandR.scale_pct=inf\nhandL.yaw_deg=5junk\n");
    CHECK_NEAR(p.hand[0].value[0],0,1e-6);CHECK_NEAR(p.hand[0].value[4],0,1e-6);CHECK_NEAR(p.hand[1].value[6],100,1e-6);
}
TEST(hand_calibration_offsets_follow_controller_not_world_and_rotation_keeps_origin) {
    HandCalibration p;p.value[0]=2.5;p.value[1]=-1;p.value[2]=3;
    V3 w{10,20,30},f{0,0,-1},n{1,0,0};CHECK(CalibrateHand(p,w,f,n));
    CHECK_NEAR(w.x,9,1e-5);CHECK_NEAR(w.y,17,1e-5);CHECK_NEAR(w.z,27.5,1e-5);
    p={};p.value[3]=90;w={1,2,3};f={1,0,0};n={0,1,0};CHECK(CalibrateHand(p,w,f,n));
    CHECK_NEAR(w.x,1,1e-6);CHECK_NEAR(w.y,2,1e-6);CHECK_NEAR(w.z,3,1e-6);
    CHECK_NEAR(f.x,0,1e-5);CHECK_NEAR(f.y,1,1e-5);CHECK_NEAR(n.x,-1,1e-5);
}
TEST(hand_calibration_independent_yaw_roll_and_degenerate_rejection) {
    HandCalibration p;p.value[4]=90;V3 w{},f{1,0,0},n{0,1,0};CHECK(CalibrateHand(p,w,f,n));
    CHECK_NEAR(f.z,-1,1e-5);CHECK_NEAR(n.y,1,1e-5);
    p={};p.value[5]=90;f={1,0,0};n={0,1,0};CHECK(CalibrateHand(p,w,f,n));CHECK_NEAR(n.z,1,1e-5);
    f={};n={};CHECK(!CalibrateHand(p,w,f,n));
}
