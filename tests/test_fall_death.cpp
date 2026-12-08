#include "harness.hpp"
#include "../core/fall_death.hpp"
#include "../src/shared/gestures/traversal_params.hpp"

using namespace mevr;

TEST(hard_landing_reduces_speed_without_stopping) {
    CHECK_NEAR(7.0 * HardLandingSpeedScale(7.0), 6.35, 1e-9);
    CHECK_NEAR(1.0 * HardLandingSpeedScale(1.0), .8, 1e-9);
    CHECK_NEAR(HardLandingSpeedScale(0.0), 1, 1e-9);
}

static VoidFallIn Deep() { VoidFallIn i; i.belowSafeM = 46; i.fallHeightUu = 4600; i.killReady = true; return i; }

TEST(fall_death_shallow_does_nothing) { VoidFallIn i = Deep(); i.belowSafeM = 30; CHECK(DecideVoidFall(i) == VoidFallAction::None); }
TEST(fall_death_lethal_fall_kills_not_teleports) { CHECK(DecideVoidFall(Deep()) == VoidFallAction::Kill); }
TEST(fall_death_kill_requested_once_then_waits) { VoidFallIn i = Deep(); i.killTried = true; CHECK(DecideVoidFall(i) == VoidFallAction::None); }
TEST(fall_death_no_death_after_wait_falls_back_to_teleport) { VoidFallIn i = Deep(); i.killTried = true; i.killWaitExpired = true; CHECK(DecideVoidFall(i) == VoidFallAction::Teleport); }
TEST(fall_death_zipline_fall_teleports) { VoidFallIn i = Deep(); i.zipFall = true; CHECK(DecideVoidFall(i) == VoidFallAction::Teleport); }
TEST(fall_death_landed_unavailable_teleports) { VoidFallIn i = Deep(); i.killReady = false; CHECK(DecideVoidFall(i) == VoidFallAction::Teleport); }
TEST(fall_death_below_lethal_height_teleports) { VoidFallIn i = Deep(); i.fallHeightUu = 500; CHECK(DecideVoidFall(i) == VoidFallAction::Teleport); }

TEST(soft_surface_cancels_fall_damage_even_when_lethal_height) {
    CHECK(FallDamageCancelled(993, 530, false, 0, true));
    CHECK(FallDamageCancelled(1500, 530, false, 1000, true));
    CHECK(!FallDamageCancelled(993, 530, false, 0, false));   // без мата и без приседа - урон
    CHECK(!FallDamageCancelled(400, 530, false, 0, true));    // ниже порога жёсткой посадки урона и так нет, решение не нужно
}
TEST(crouch_soft_keeps_lethal_limit) {
    CHECK(FallDamageCancelled(800, 530, true, 1000, false));
    CHECK(!FallDamageCancelled(1100, 530, true, 1000, false));
    CHECK(FallDamageCancelled(1100, 530, true, 0, false));
}
// HMD 26.11 (лог mevr2 365.1 и 404.6 с): падение 10.41 м по ядру (960 uu по игре), присед на посадке — кувырок отклонён
// rollMaxFall=9 (traversal trySlide), а урон погашен присядом (softLandMaxFall=10 м). Присед без кувырка не должен гасить урон.
TEST(crouch_soft_requires_roll_height) {
    CHECK(!CrouchSoftLanding(true, 10.41, 4.0, 9.0));   // кувырок отклонён по высоте -> урон не гасим
    CHECK(CrouchSoftLanding(true, 8.0, 4.0, 9.0));      // кувырок допустим -> гасим как раньше
    CHECK(!CrouchSoftLanding(false, 8.0, 4.0, 9.0));    // без приседа/подката не гасим
    CHECK(CrouchSoftLanding(true, 10.41, 4.0, 0.0));    // rollMaxFall <= 0: верхней границы нет (как в traversal)
    CHECK(CrouchSoftLanding(true, 4.5, 6.0, 3.0));      // max < min: граница не ниже rollMinFall (D37)
    CHECK(!CrouchSoftLanding(true, 6.5, 6.0, 3.0));
}
// 08.12: падение 9.04 м (pawn 879 uu < родных 1000 uu FallingUncontrolledHeight) шло без кувырка и с уроном — порог был 9 м.
TEST(default_roll_max_fall_matches_native_death_height) {
    const trav::Params d;
    CHECK(d.rollMaxFall >= 9.99);
    CHECK(mevr::CrouchSoftLanding(true, 9.04, d.rollMinFall, d.rollMaxFall));
}
