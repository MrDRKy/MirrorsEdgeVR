#include "harness.hpp"
#include "../core/arm_owner.hpp"
#include <limits>
using namespace mevr;
namespace {
ArmOwnerInput GoodArm() {
    ArmOwnerInput i; i.generation = 1;
    i.enabled = i.gameplay = i.focused = i.trackingValid = i.trackingFresh = i.nativePoseValid = true;
    return i;
}
ArmOwnerOutput FullArm(ArmOwner& owner, ArmOwnerInput i = GoodArm()) {
    ArmOwnerOutput o;
    for (int n = 0; n < 20; ++n) o = owner.Step(i, .02);
    return o;
}
}
TEST(arm_owner_defaults_never_authorize_write) {
    ArmOwner owner; const auto o = owner.Step({}, .02);
    CHECK(o.ikWeight == 0 && !o.allowWrite && o.resetHistory);
}
TEST(arm_owner_enters_ik_gradually_and_is_frame_rate_independent) {
    ArmOwner a, b; auto i = GoodArm();
    auto first = a.Step(i, .02);
    CHECK_NEAR(first.ikWeight, .12, 1e-6);
    CHECK(first.allowWrite && first.reason == ArmOwnerReason::Ik);
    auto oa = a.Step(i, .08); auto ob = b.Step(i, .1);
    CHECK_NEAR(oa.ikWeight, .6, 1e-6);
    CHECK_NEAR(oa.ikWeight, ob.ikWeight, 1e-6);
    CHECK_NEAR(FullArm(a).ikWeight, 1, 1e-6);
}
TEST(arm_owner_each_native_owner_blends_out_without_extra_writers) {
    for (auto native : {ArmNativeOwner::Grab, ArmNativeOwner::GrabPullUp, ArmNativeOwner::AgainstWall,
                       ArmNativeOwner::Slide, ArmNativeOwner::Cutscene}) {
        ArmOwner owner; auto i = GoodArm(); FullArm(owner, i); i.nativeOwner = native;
        auto o = owner.Step(i, .025);
        CHECK_NEAR(o.ikWeight, .9, 1e-6);
        CHECK(o.allowWrite && o.reason == ArmOwnerReason::Native && !o.resetHistory);
        o = FullArm(owner, i);
        CHECK(o.ikWeight == 0 && !o.allowWrite);
        i.nativeOwner = ArmNativeOwner::None;
        o = owner.Step(i, .02); CHECK_NEAR(o.ikWeight, .12, 1e-6);
    }
}
TEST(arm_owner_invalid_or_stale_input_cancels_immediately_even_at_zero_dt) {
    for (int cause = 0; cause < 8; ++cause) {
        ArmOwner owner; auto i = GoodArm(); FullArm(owner, i);
        switch (cause) {
          case 0: i.enabled = false; break;
          case 1: i.gameplay = false; break;
          case 2: i.focused = false; break;
          case 3: i.trackingValid = false; break;
          case 4: i.trackingFresh = false; break;
          case 5: i.nativePoseValid = false; break;
          case 6: i.nativeOwner = ArmNativeOwner::Unknown; break;
          case 7: i.nativeOwner = static_cast<ArmNativeOwner>(1000); break;
        }
        const auto o = owner.Step(i, 0);
        CHECK(o.ikWeight == 0 && !o.allowWrite && o.resetHistory);
        const auto recovered = owner.Step(GoodArm(), .02);
        CHECK_NEAR(recovered.ikWeight, .12, 1e-6);
    }
}
TEST(arm_owner_world_change_drops_old_weight_and_history) {
    ArmOwner owner; auto i = GoodArm(); FullArm(owner, i); i.generation = 2;
    auto o = owner.Step(i, .02);
    CHECK(o.ikWeight == 0 && !o.allowWrite && o.resetHistory);
    CHECK(o.reason == ArmOwnerReason::WorldChanged);
    o = owner.Step(i, .02); CHECK_NEAR(o.ikWeight, .12, 1e-6);
    owner.Reset(); o = owner.Step(i, .02); CHECK_NEAR(o.ikWeight, .12, 1e-6);
}
TEST(arm_owner_bad_time_and_config_never_publish_weight) {
    for (double dt : {-1.0, .101, std::numeric_limits<double>::infinity(), std::numeric_limits<double>::quiet_NaN()}) {
        ArmOwner owner; FullArm(owner); const auto o = owner.Step(GoodArm(), dt);
        CHECK(o.ikWeight == 0 && !o.allowWrite && o.reason == ArmOwnerReason::InvalidTime);
    }
    for (float bad : {-1.0f, 0.0f, std::numeric_limits<float>::infinity(), std::numeric_limits<float>::quiet_NaN()}) {
        for (int side = 0; side < 2; ++side) {
            ArmOwner owner({side ? 6.0f : bad, side ? bad : 4.0f});
            const auto o = owner.Step(GoodArm(), .02);
            CHECK(o.ikWeight == 0 && !o.allowWrite && o.reason == ArmOwnerReason::InvalidConfig);
        }
    }
}
TEST(arm_owner_left_and_right_are_independent_and_zero_dt_does_not_advance) {
    ArmOwner left, right; FullArm(left); FullArm(right); auto i = GoodArm();
    i.nativeOwner = ArmNativeOwner::Grab;
    CHECK_NEAR(left.Step(i, .1).ikWeight, .6, 1e-6);
    CHECK_NEAR(right.Step(GoodArm(), .1).ikWeight, 1, 1e-6);
    CHECK_NEAR(left.Step(GoodArm(), 0).ikWeight, .6, 1e-6);
}
