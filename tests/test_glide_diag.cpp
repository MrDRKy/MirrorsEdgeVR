#include "harness.hpp"
#include "../core/drive_core.hpp"
// D41: метрики рук для лога «глайд включён» (DriveCore::glideDiag) считаются из входа последнего шага.
namespace {
mevr::DriveIn Base() { mevr::DriveIn i; i.dt = 1. / 90; i.head.p = {0, 1.7f, 0}; i.handOk[0] = i.handOk[1] = true; return i; }
mevr::DriveObs Obs() { mevr::DriveObs b; b.valid = true; b.feet = 0; return b; }
}
TEST(glide_diag_reports_spread_and_height_below_head) {
    trav::World w; trav::BoxWorld q(&w); mevr::DriveCore c(&q);
    auto i = Base(); i.hand[0].p = {-0.6f, 1.5f, -0.1f}; i.hand[1].p = {0.6f, 1.5f, -0.1f};
    c.step(i, Obs());
    const double* d = c.glideDiag();
    CHECK_NEAR(d[0], 1.2, 0.02); CHECK(d[1] > 0.1 && d[1] < 0.35); CHECK_NEAR(d[1], d[2], 0.02); CHECK_NEAR(d[3], 0.0, 0.02);
}
TEST(glide_diag_is_nan_when_hand_untracked) {
    trav::World w; trav::BoxWorld q(&w); mevr::DriveCore c(&q);
    auto i = Base(); i.hand[0].p = {-0.6f, 1.5f, -0.1f}; i.hand[1].p = {0.6f, 1.5f, -0.1f}; i.handOk[1] = false;
    c.step(i, Obs());
    CHECK(!std::isfinite(c.glideDiag()[0]));
}
