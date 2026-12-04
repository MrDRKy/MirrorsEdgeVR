#include "harness.hpp"
#include "../core/run_witness_schedule.hpp"
TEST(run_witness_limits_interval_and_reports_truncation_once) {
    mevr::RunWitnessSchedule s(100, 2);
    CHECK(s.Step(1000)==mevr::RunWitnessAction::Sample);
    CHECK(s.Step(1099)==mevr::RunWitnessAction::None);
    CHECK(s.Step(1100)==mevr::RunWitnessAction::Sample);
    CHECK(s.Step(1200)==mevr::RunWitnessAction::Limit);
    CHECK(s.Step(1300)==mevr::RunWitnessAction::None);
}
TEST(run_witness_clock_reversal_resumes_without_excess_samples) {
    mevr::RunWitnessSchedule s(100, 3);
    CHECK(s.Step(2000)==mevr::RunWitnessAction::Sample);
    CHECK(s.Step(900)==mevr::RunWitnessAction::Sample);
    CHECK(s.Step(999)==mevr::RunWitnessAction::None);
    CHECK(s.Step(1000)==mevr::RunWitnessAction::Sample);
}
