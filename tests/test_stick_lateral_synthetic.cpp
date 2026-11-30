// Synthetic DriveCore inputs: no recorded head or controller poses are used.
// These cases exercise the stick response; they do not replay a real session.
#include "harness.hpp"
#include "../core/drive_core.hpp"
using namespace mevr;

namespace {
struct Result { double fwd, side; };
Result Steady(float x, float expo, float sideDamp) {
    trav::World world;
    trav::BoxWorld boxes{&world};
    DriveCore core{&boxes};
    DriveObs obs;
    DriveOut out;
    obs.valid = true;
    obs.x = 0; obs.feet = 0; obs.z = 0;
    world.boxes.push_back({{-6, -1, 6}, {6, 0, -40}});
    DriveIn in;
    in.head.p = {0, 1.7f, 0}; in.head.q = {0, 0, 0, 1};
    in.hand[0].p = {-0.25f, 1.2f, -0.3f}; in.hand[1].p = {0.25f, 1.2f, -0.3f};
    in.hand[0].q = in.hand[1].q = {0, 0, 0, 1};
    in.handOk[0] = in.handOk[1] = true;
    in.stickL[0] = x; in.stickL[1] = 0.980f; in.runIntensity = 1.9f;
    auto tick = [&] {
        out = core.step(in, obs);
        obs = {true, out.feet.x, out.feet.y, out.feet.z, out.vel.x, out.vel.y, out.vel.z};
    };
    tick();
    core.loco.p.stickExpo = expo; core.loco.p.sideDamp = sideDamp;
    for (int k = 0; k < 72 * 5; ++k) tick();
    return {(double)out.vel.x * out.fwdX + (double)out.vel.z * out.fwdZ,
            (double)out.vel.x * -out.fwdZ + (double)out.vel.z * out.fwdX};
}
}

TEST(stick_lateral_synthetic_small_input_stays_under_trial_criterion) {
    for (float x : {-0.201f, 0.201f}) {
        const auto r = Steady(x, 0.7f, 1.0f);
        CHECK(std::fabs(r.side) < 0.4);
        CHECK(r.fwd > 6.5);
    }
}
TEST(stick_lateral_synthetic_curve_differs_from_linear) {
    const auto curve = Steady(-0.201f, 0.7f, 1.0f);
    const auto linear = Steady(-0.201f, 0.0f, 1.0f);
    CHECK(std::fabs(linear.side) > 2.0 * std::fabs(curve.side));
    CHECK(std::fabs(linear.side) > 0.4);
    CHECK(std::fabs(curve.side - linear.side) > 0.4);
}
TEST(stick_lateral_synthetic_side_damp_off_by_default) {
    CHECK_NEAR(LocoParams{}.sideDamp, 0.0f, 1e-6f);
    const auto off = Steady(-0.201f, 0.7f, 0.0f);
    const auto on = Steady(-0.201f, 0.7f, 1.0f);
    CHECK(std::fabs(off.side) > std::fabs(on.side));
}
TEST(stick_lateral_synthetic_full_deflection_preserves_motion) {
    const auto curve = Steady(1.0f, 0.7f, 1.0f);
    const auto linear = Steady(1.0f, 0.0f, 1.0f);
    const auto right = Steady(-1.0f, 0.7f, 1.0f);
    CHECK(std::fabs(curve.side) > 2.5);
    CHECK(std::fabs(curve.side) > 0.85 * std::fabs(linear.side));
    CHECK(std::fabs(curve.side + right.side) < 0.15);
}
