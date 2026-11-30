// Эффект урона: красная рамка затухает за kMs, выключатель гасит, сила масштабирует ширину.
#include "../game/damage_flash.hpp"
#include "harness.hpp"
using mevr_game::DamageFlash;
TEST(damage_flash_decays_and_ends) {
    DamageFlash::enabled.store(true); DamageFlash::Trigger(1.0f);
    const ULONGLONG s = DamageFlash::start.load();
    const float f0 = DamageFlash::Frac(s), fh = DamageFlash::Frac(s + DamageFlash::kMs / 2), fe = DamageFlash::Frac(s + DamageFlash::kMs);
    CHECK(f0 > 0.13f && f0 <= 0.14f); CHECK(fh > 0.06f && fh < f0); CHECK(fe == 0.f);
}
TEST(damage_flash_disabled_and_strength) {
    DamageFlash::enabled.store(true); DamageFlash::Trigger(0.4f);
    const ULONGLONG s = DamageFlash::start.load(); const float weak = DamageFlash::Frac(s);
    DamageFlash::Trigger(1.0f); const float strong = DamageFlash::Frac(DamageFlash::start.load());
    CHECK(weak < strong);
    DamageFlash::enabled.store(false); DamageFlash::start.store(0); DamageFlash::Trigger(1.0f);
    CHECK(DamageFlash::Frac(GetTickCount64()) == 0.f);
    DamageFlash::enabled.store(true);
}
TEST(damage_flash_disable_during_flash_stops_it) {
    DamageFlash::enabled.store(true); DamageFlash::Trigger(1.0f);
    const ULONGLONG s = DamageFlash::start.load(); CHECK(DamageFlash::Frac(s + 100) > 0.f);
    DamageFlash::enabled.store(false); CHECK(DamageFlash::Frac(s + 100) == 0.f);
    DamageFlash::enabled.store(true);
}
