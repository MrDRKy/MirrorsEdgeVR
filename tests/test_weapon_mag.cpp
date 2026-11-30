#include "harness.hpp"
#include "../core/weapon_mag.hpp"
#include <cmath>
#include <limits>

using namespace mevr;

static void LoadMagazine(WeaponMag& m, int rounds = -1) {
    CHECK(m.GrabMagazine(rounds)); CHECK(m.InsertMagazine());
}

TEST(weapon_mag_empty_rack_chambers_round) {
    WeaponMagProfile p; p.capacity = 7; p.hasAction = true;
    WeaponMag m(p); LoadMagazine(m, 7); m.RackStart(); m.RackRelease();
    CHECK(m.state().chambered); CHECK(m.state().magazineRounds == 6); CHECK(m.state().racks == 1);
}
TEST(weapon_mag_rack_with_chambered_round_ejects_it) {
    WeaponMag m; LoadMagazine(m, 7); m.RackStart(); m.RackRelease();
    CHECK(m.state().chambered); CHECK(m.state().magazineRounds == 6);
    m.RackStart(); m.RackRelease();
    CHECK(m.state().chambered); CHECK(m.state().magazineRounds == 5); CHECK(m.state().ejections == 1);
}
TEST(weapon_mag_cannot_fire_while_holding_action) {
    WeaponMag m; LoadMagazine(m, 2); m.RackStart(); m.RackProgress(1); m.RackRelease();
    m.RackStart(); CHECK(!m.Fire()); CHECK(m.state().holdingAction);
}
TEST(weapon_mag_empty_action_stays_locked_back) {
    WeaponMagProfile p; p.capacity = 1; p.lockBackWhenEmpty = true;
    WeaponMag m(p); LoadMagazine(m, 1); m.RackStart(); m.RackRelease(); CHECK(m.Fire());
    m.RackStart(); m.RackRelease();
    CHECK(!m.state().chambered); CHECK(m.state().actionLockedBack);
}
TEST(weapon_mag_insert_while_action_is_held_chambers_on_release) {
    WeaponMag m; m.RackStart(); CHECK(m.GrabMagazine(3)); CHECK(m.InsertMagazine()); CHECK(!m.state().chambered);
    m.RackRelease(); CHECK(m.state().chambered); CHECK(m.state().magazineRounds == 2);
}
TEST(weapon_mag_interrupted_rack_releases_cleanly) {
    WeaponMag m; LoadMagazine(m, 3); m.RackStart(); m.RackRelease();
    m.RackStart(); m.RackProgress(.4); m.RackCancel();
    CHECK(!m.state().holdingAction); CHECK(m.state().chambered);
}
TEST(weapon_mag_second_reload_cycle_is_independent) {
    WeaponMag m; LoadMagazine(m, 2); m.RackStart(); m.RackRelease(); CHECK(m.Fire());
    CHECK(m.state().canFire); CHECK(m.Fire()); CHECK(!m.state().canFire);
    CHECK(m.EjectMagazine()); CHECK(m.DropMagazine()); CHECK(m.GrabMagazine(2)); CHECK(m.InsertMagazine());
    m.RackStart(); m.RackRelease(); CHECK(m.state().racks == 2); CHECK(m.Fire());
}
TEST(weapon_mag_individual_reload_and_nan_are_safe) {
    WeaponMagProfile p; p.capacity = 3; p.individualReload = true;
    WeaponMag m(p); LoadMagazine(m, 0); CHECK(m.AddRound()); CHECK(m.state().magazineRounds == 1);
    m.RackProgress(std::numeric_limits<double>::quiet_NaN());
    m.Step(std::numeric_limits<double>::quiet_NaN());
    CHECK(std::isfinite(m.state().actionProgress)); CHECK(m.state().magazineRounds == 1);
}
TEST(weapon_mag_empty_pouch_emits_hint_event) {
    WeaponMagProfile p; p.emptyPouch = true;
    WeaponMag m(p); CHECK(!m.GrabMagazine());
    CHECK(m.events().size() == 1);
    CHECK(m.events()[0].kind == WeaponMagEventKind::EmptyPouch);
}
TEST(weapon_mag_profile_segments_drive_events_and_progress) {
    WeaponMagProfile p; p.extractionSeconds = .3; p.insertionSeconds = .4; p.rackTravelSeconds = .2;
    WeaponMag m(p); CHECK(m.GrabMagazine()); CHECK_NEAR(m.events().back().durationSeconds, .3, 1e-12);
    CHECK(m.InsertMagazine()); CHECK_NEAR(m.events().back().durationSeconds, .4, 1e-12);
    CHECK(m.RackStart()); m.Step(.05); CHECK_NEAR(m.state().actionProgress, .25, 1e-12);
    CHECK_NEAR(m.events().back().durationSeconds, .2, 1e-12);
}
