#include "harness.hpp"
#include "../core/hand_button.hpp"
#include <limits>

TEST(hand_button_contact_fires_once_and_rearms_after_withdrawal) {
    mevr::HandButtonPress button;
    CHECK(!button.Update(4, 5));
    CHECK(!button.Update(4, 24));
    CHECK(button.Update(4, 14));
    CHECK(!button.Update(4, 20));
    CHECK(!button.Update(4, 14));
    CHECK(!button.Update(4, 24));
    CHECK(button.Update(4, 8));
}

TEST(hand_button_requires_rearming_after_target_or_tracking_change) {
    mevr::HandButtonPress button;
    CHECK(!button.Update(4, 25));
    CHECK(!button.Update(5, 9));
    CHECK(!button.Update(5, 25));
    CHECK(!button.Update(0, 0));
    CHECK(!button.Update(5, 9));
    CHECK(!button.Update(5, 25));
    CHECK(!button.Update(5, std::numeric_limits<double>::quiet_NaN()));
    CHECK(!button.Update(5, 9));
    CHECK(!button.Update(5, 25));
    CHECK(button.Update(5, 9));
}

