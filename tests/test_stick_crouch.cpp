#include "harness.hpp"
#include "../core/drive_core.hpp"
#include "../core/vr_menu.hpp"

namespace {
constexpr const char* kStickCrouchKey = "turn.stickCrouch";
struct StickCrouchSim {
    trav::World world;
    trav::BoxWorld query{&world};
    mevr::DriveCore core{&query};
    mevr::DriveIn input;
    mevr::DriveObs observation;
    mevr::DriveOut output;

    StickCrouchSim() {
        observation.valid = true;
        input.head.p = {0, 1.7f, 0};
        input.hand[0].p = {-0.25f, 1.2f, -0.3f};
        input.hand[1].p = {0.25f, 1.2f, -0.3f};
    }
    void Step(int n = 1) {
        for (int i = 0; i < n; ++i) {
            output = core.step(input, observation);
            if (!output.active) continue;
            observation.x = output.feet.x;
            observation.feet = output.feet.y;
            observation.z = output.feet.z;
            observation.vx = output.vel.x;
            observation.vy = output.vel.y;
            observation.vz = output.vel.z;
        }
    }
    void Enable() { core.ApplyTurnProfile("turn.stickCrouch = 1\n"); }
    bool Held() const { return core.trv().crouchHeld(); }
};
}

TEST(stick_crouch_setting_is_available_in_player_settings_and_persists) {
    auto menu = mevr::VrMenu::Default().SettingsOnlyCopy();
    auto* item = menu.Find(kStickCrouchKey);
    CHECK(item != nullptr);
    if (!item) return;
    CHECK(item->kind == mevr::MenuKind::Toggle);
    CHECK_NEAR(item->value, 0, 1e-9);
    item->value = 1;
    StickCrouchSim s;
    s.core.ApplyTurnProfile(menu.SerializeParams());
    s.Step();
    s.input.stickR[1] = -1;
    s.Step();
    CHECK(s.Held());
}

TEST(stick_crouch_is_opt_in_and_reserves_vertical_axis_without_changing_horizontal_turns) {
    StickCrouchSim stock;
    stock.Step();
    stock.input.stickR[1] = -1;
    stock.Step(20);
    CHECK(!stock.Held());
    CHECK_NEAR(std::fabs(stock.output.yaw), 3.14159265, .01);

    StickCrouchSim s;
    s.Enable();
    s.Step();
    s.input.stickR[0] = .61f;
    s.input.stickR[1] = -1;
    s.Step(20);
    CHECK(!s.Held());
    CHECK_NEAR(s.output.yaw, 0, .001);
    s.input.stickR[0] = .9f;
    s.input.stickR[1] = 0;
    s.Step();
    CHECK(!s.Held());
    CHECK_NEAR(s.output.yaw, .52359878, .001);
    s.input.stickR[0] = 0;
    s.Step(10);
    s.input.stickR[1] = -.75f;
    s.Step();
    CHECK(!s.Held());
    s.input.stickR[1] = -.76f;
    s.input.stickR[0] = .60f;
    s.Step();
    CHECK(s.Held());
}

TEST(stick_crouch_uses_neutral_release_lowers_view_and_preserves_head_input) {
    StickCrouchSim s;
    s.Enable();
    s.Step(10);
    const auto initial = s.output;
    const double handY = s.core.handWorld[0].y;
    s.input.stickR[1] = -1;
    s.Step(48);
    CHECK(s.Held() && s.output.hh < initial.hh);
    CHECK_NEAR(initial.rigOrigin.y - s.output.rigOrigin.y, .8, .025);
    CHECK_NEAR(handY - s.core.handWorld[0].y, .8, .025);
    s.input.stickR[1] = -.3f;
    s.Step();
    CHECK(s.Held());
    s.input.stickR[1] = 0;
    s.input.stickR[0] = .16f;
    s.Step();
    CHECK(s.Held());
    s.input.stickR[0] = .14f;
    s.input.stickR[1] = -.14f;
    s.Step(48);
    CHECK(!s.Held());
    CHECK_NEAR(s.output.hh, initial.hh, .01);
    CHECK_NEAR(s.output.rigOrigin.y, initial.rigOrigin.y, .025);

    s.input.head.p.y = 1.1f;
    s.input.crouchBtn = true;
    s.input.stickR[1] = -1;
    s.Step(48);
    CHECK(s.Held());
    CHECK_NEAR(s.output.rigOrigin.y, initial.rigOrigin.y, .025);
    s.input.stickR[0] = s.input.stickR[1] = 0;
    s.Step(30);
    CHECK(s.Held() && s.output.hh < initial.hh);
}

TEST(stick_crouch_does_not_retrigger_until_neutral_after_menu_loss_reset_or_profile_reload) {
    for (int interrupted = 0; interrupted < 5; ++interrupted) {
        StickCrouchSim s;
        s.Enable();
        s.input.stickR[1] = -1;
        s.Step();
        CHECK(!s.Held());
        s.input.stickR[1] = 0;
        s.Step();
        s.input.stickR[1] = -1;
        s.Step();
        CHECK(s.Held());
        s.Enable();
        s.Step();
        CHECK(s.Held());
        if (interrupted == 0) {
            s.input.turnInputFrozen = true;
            s.input.stickR[1] = 0;
            s.Step();
            CHECK(!s.Held());
            s.input.turnInputFrozen = false;
            s.input.stickR[1] = -1;
        } else if (interrupted == 1) {
            s.input.tracking = false;
            s.Step();
            CHECK(!s.output.active);
            s.input.tracking = true;
        } else if (interrupted == 2) {
            s.core.Reset();
        } else if (interrupted == 3) {
            s.core.ApplyTurnProfile("");
            s.Step();
            CHECK(!s.Held());
            CHECK_NEAR(s.output.yaw, 0, .001);
            s.Enable();
        } else {
            s.input.handOk[1] = false;
            s.input.stickR[1] = 0;
            s.Step();
            CHECK(!s.Held());
            s.input.handOk[1] = true;
            s.input.stickR[1] = -1;
        }
        s.Step(3);
        CHECK(!s.Held());
        s.input.stickR[1] = 0;
        s.Step();
        s.input.stickR[1] = -1;
        s.Step();
        CHECK(s.Held());
    }
}

TEST(stick_crouch_starts_existing_running_slide) {
    StickCrouchSim s;
    s.Enable();
    s.input.stickL[1] = 1;
    s.input.runIntensity = 1;
    s.Step(144);
    CHECK(std::hypot(s.output.vel.x, s.output.vel.z) > s.core.trv().params().slideMinSpeed);
    s.input.stickR[1] = -1;
    s.Step();
    CHECK(s.core.events.slideBegan);
    CHECK(s.core.trv().slidingNow());
    CHECK_NEAR(s.output.yaw, 0, .001);
}

TEST(stick_crouch_camera_respects_floor_during_low_seated_slide) {
    StickCrouchSim s;
    s.Enable();
    s.input.head.p.y = .95f;
    s.input.stickL[1] = 1;
    s.input.runIntensity = 1;
    s.Step(144);
    s.input.stickR[1] = -1;
    s.Step(36);
    CHECK(s.core.trv().slidingNow());
    CHECK(s.output.rigOrigin.y + s.input.head.p.y - s.output.feet.y > .19);
}
