#include "harness.hpp"
#include "../core/move_sounds.hpp"
using namespace mevr;
namespace {
int Count(MoveSounds& m, bool grounded, double speed, double secs, int* first = nullptr, int* second = nullptr) {
    int n = 0;
    for (int i = 0; i < (int)(secs * 90); ++i) {
        const int f = m.stepFoot(grounded, speed, 1.0 / 90);
        if (f) { if (n == 0 && first) *first = f; if (n == 1 && second) *second = f; ++n; }
    }
    return n;
}
}
TEST(move_sounds_no_steps_when_standing_or_airborne) {
    MoveSounds m; CHECK(Count(m, true, 0.0, 3.0) == 0); CHECK(Count(m, false, 6.0, 3.0) == 0);
}
TEST(move_sounds_run_cadence_alternates_feet) {
    MoveSounds m; int a = 0, b = 0;
    const int n = Count(m, true, 6.0, 3.0, &a, &b);
    CHECK(n >= 6 && n <= 10);   // бег ~ 2.5-3 шага в секунду
    CHECK(a != 0 && b != 0 && a == -b);
}
TEST(move_sounds_walk_is_slower_than_run) {
    MoveSounds w, r;
    CHECK(Count(w, true, 1.8, 4.0) < Count(r, true, 6.0, 4.0));
}
TEST(move_sounds_slow_creep_is_silent) {
    MoveSounds m; CHECK(Count(m, true, 0.4, 4.0) == 0);
}
