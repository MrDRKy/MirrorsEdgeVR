#include "harness.hpp"
#include "../core/roll_sounds.hpp"
using namespace mevr;
namespace {
// Прогоняет таймлайн dt-шагами, возвращает все FootDown в порядке выдачи.
std::vector<int> Run(RollSounds& r, double total, double dt = 1.0 / 90.0) {
    std::vector<int> out; int buf[8];
    for (double t = 0; t < total; t += dt) { const int n = r.Step(dt, buf, 8); for (int i = 0; i < n; ++i) out.push_back(buf[i]); }
    return out;
}
}
TEST(roll_sounds_timeline_matches_me_footstep_notifies) {   // fallinglandroll: 9 Footstep-нотифаев (selected-movement-notifies.json), Roll=34 дважды
    RollSounds r; r.Start(1.0);
    const std::vector<int> got = Run(r, 1.4);
    const int want[] = {10, 22, -22, 34, 5, -5, 34, 2, -2};
    CHECK(got.size() == 9);
    for (size_t i = 0; i < got.size() && i < 9; ++i) CHECK(got[i] == want[i]);
}
TEST(roll_sounds_scale_compresses_timeline) {   // наш кувырок короче анимации ME (1.27 с): масштаб 0.5 — всё за ~0.64 с
    RollSounds r; r.Start(0.5);
    CHECK(Run(r, 0.70).size() == 9);
}
TEST(roll_sounds_idle_before_start_and_after_end) {
    RollSounds r; CHECK(Run(r, 2.0).empty());
    r.Start(1.0); CHECK(Run(r, 1.4).size() == 9); CHECK(Run(r, 2.0).empty());
}
TEST(roll_sounds_restart_resets_and_stop_cancels) {
    RollSounds r; r.Start(1.0); Run(r, 0.3);
    r.Start(1.0); CHECK(Run(r, 1.4).size() == 9);
    r.Start(1.0); Run(r, 0.1); r.Stop(); CHECK(Run(r, 2.0).empty());
}
TEST(roll_sounds_bad_scale_is_ignored) {
    RollSounds r; r.Start(0.0); CHECK(Run(r, 2.0).empty());
    r.Start(-1.0); CHECK(Run(r, 2.0).empty());
    r.Start(std::nan("")); CHECK(Run(r, 2.0).empty());
}
