#include "harness.hpp"
#include "../core/drive_core.hpp"
#include "../core/vr_menu.hpp"
using namespace mevr;

TEST(beta_turn_menu_reaches_live_controller_and_preserves_defaults) {
    VrMenu menu = VrMenu::Default();
    auto* mode = menu.Find("turn.smooth");
    auto* angle = menu.Find("turn.snapAngleDeg");
    auto* speed = menu.Find("turn.smoothSpeedDeg");
    CHECK(mode && angle && speed); if (!mode || !angle || !speed) return;
    trav::World world; trav::BoxWorld query{&world}; DriveCore core{&query}; core.ApplyTurnProfile(menu.SerializeParams());
    CHECK(core.turner.config().mode == turn::Mode::Snap);
    CHECK_NEAR(core.turner.config().snapAngleDeg, 30, 1e-6);
    mode->value = 1; angle->value = 45; speed->value = 180;
    core.ApplyTurnProfile(menu.SerializeParams());
    CHECK(core.turner.config().mode == turn::Mode::Smooth);
    CHECK_NEAR(core.turner.config().snapAngleDeg, 45, 1e-6);
    CHECK_NEAR(core.turner.config().smoothSpeedDeg, 180, 1e-6);
    turn::Input in; in.axisX = 1; in.dt = .1;
    core.turner.step(in); CHECK(core.turner.deltaYawDeg() > 0);
    core.ApplyTurnProfile("");
    CHECK(core.turner.config().mode == turn::Mode::Snap);
    CHECK_NEAR(core.turner.config().snapAngleDeg, 30, 1e-6);
}

TEST(beta_turn_rejects_invalid_values_and_limits_extremes) {
    trav::World world; trav::BoxWorld query{&world}; DriveCore core{&query};
    core.ApplyTurnProfile("turn.smooth = nan\nturn.snapAngleDeg = inf\nturn.smoothSpeedDeg = rubbish\n");
    CHECK(core.turner.config().mode == turn::Mode::Snap);
    CHECK_NEAR(core.turner.config().snapAngleDeg, 30, 1e-6);
    CHECK_NEAR(core.turner.config().smoothSpeedDeg, 120, 1e-6);
    core.ApplyTurnProfile("turn.snapAngleDeg = 999\nturn.smoothSpeedDeg = -50\n");
    CHECK_NEAR(core.turner.config().snapAngleDeg, 180, 1e-6);   // 27.11: шаг до 180° (экран VR Settings)
    CHECK_NEAR(core.turner.config().smoothSpeedDeg, 30, 1e-6);
}
