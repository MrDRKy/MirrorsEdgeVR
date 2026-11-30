#include "harness.hpp"
#include "../core/hand_button.hpp"
#include <limits>

TEST(direct_button_commit_preserves_flags_and_counts_only_success) {
    using mevr::DirectButtonEvent;
    DirectButtonEvent ready{0x40, 7, 0x20};
    CHECK(mevr::CanBeginDirectButton(ready, 1));
    const auto success = mevr::FinishDirectButton(ready, true, 1, 2);
    CHECK(success.interactBits == 0x40);
    CHECK(success.triggerCount == 8);
    CHECK(success.outputBits == 0x22);
    const auto failure = mevr::FinishDirectButton(ready, false, 1, 2);
    CHECK(failure.interactBits == ready.interactBits);
    CHECK(failure.triggerCount == ready.triggerCount);
    CHECK(failure.outputBits == ready.outputBits);
    CHECK(!mevr::CanBeginDirectButton(DirectButtonEvent{0x41, 7, 0x20}, 1));
}
