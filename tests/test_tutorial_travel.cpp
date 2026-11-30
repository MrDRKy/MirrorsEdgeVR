#include "harness.hpp"
#include "../core/tutorial_travel.hpp"
#include <cwchar>

TEST(tutorial_travel_command_is_whitelisted) {
    CHECK(std::wcscmp(mevr::kTutorialTravelCommand,
                      L"open Tutorial_p?game=TdGame.TdSPTutorialGame") == 0);
}

TEST(tutorial_travel_request_is_consumed_before_attempt_and_never_retries) {
    bool used = false;
    CHECK(mevr::ConsumeTutorialTravelRequest(false, used) == mevr::TutorialTravelRequest::Ignore);
    CHECK(!used);
    CHECK(mevr::ConsumeTutorialTravelRequest(true, used) == mevr::TutorialTravelRequest::Attempt);
    CHECK(used);
    CHECK(mevr::ConsumeTutorialTravelRequest(true, used) == mevr::TutorialTravelRequest::Ignore);
    CHECK(used);
}
