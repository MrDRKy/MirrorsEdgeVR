// 07.12 настройки VR Settings (пользователь): перекат авто/выкл. (roll.mode), левша — стики местами (input.swapSticks)
// с ведущей рукой оружия, режим тела «только руки с IK» (body.mode).
#include "../src/shared/gestures/traversal.hpp"
#include "../core/input_map.hpp"
#include "../core/body_mode.hpp"
#include "../core/weapon_hold.hpp"
#include "../core/vr_menu.hpp"
#include "harness.hpp"
namespace {
// Падение с 5 м; crouch — держать присед в воздухе и сразу после посадки. Возвращает: был ли кувырок; soft — мягкая посадка на тике касания.
bool FallAndRoll(double mode, bool crouch, bool* softAtLand = nullptr) {
    trav::World w; trav::Params p; trav::setParam(p, "rollMode", mode);
    trav::Traversal t(p, &w); t.teleport(0, 5, 0);
    bool landed = false; int after = 0;
    for (int k = 0; k < 600; ++k) {
        trav::Input i; i.dt = 1. / 90; i.fx = 0; i.fz = 1;
        if (!t.body.grounded) t.body.vz = 5.0;
        i.crouch = crouch && (!landed || after < 30);
        t.step(i);
        if (t.events.landed && !landed) { landed = true; if (softAtLand) *softAtLand = t.softLanding(); }
        if (t.events.rolled) return true;
        if (landed && ++after > 90) return false;
    }
    return false;
}
}
TEST(roll_mode_pure_choice) {
    CHECK(trav::rollModeOf(0) == 0 && trav::rollModeOf(1) == 1 && trav::rollModeOf(2) == 2);
    CHECK(trav::rollModeOf(7) == 0 && trav::rollModeOf(-1) == 0 && trav::rollModeOf(1.2) == 1);
    CHECK(trav::rollModeWants(0, true) && !trav::rollModeWants(0, false));   // штатно — по жесту
    CHECK(trav::rollModeWants(1, false) && trav::rollModeWants(1, true));    // авто — всегда
    CHECK(!trav::rollModeWants(2, true) && !trav::rollModeWants(2, false));  // выкл. — никогда
    CHECK(trav::rollModeAutoSoft(1, 0.0, 5, 2, 0.35));
    CHECK(!trav::rollModeAutoSoft(1, 0.0, 1.5, 2, 0.35));   // ниже высоты кувырка — обычная посадка
    CHECK(!trav::rollModeAutoSoft(1, 0.5, 5, 2, 0.35));     // окно кувырка кончилось
    CHECK(!trav::rollModeAutoSoft(0, 0.0, 5, 2, 0.35) && !trav::rollModeAutoSoft(2, 0.0, 5, 2, 0.35));
    trav::Params p; CHECK_NEAR(p.rollMode, 0, 1e-12);       // умолчание = прежнее поведение
}
TEST(roll_mode_traversal_normal_auto_off) {
    CHECK(FallAndRoll(0, true));          // штатно: присед -> кувырок
    CHECK(!FallAndRoll(0, false));        // штатно без приседа кувырка нет
    bool soft = false;
    CHECK(FallAndRoll(1, false, &soft));  // авто: без жеста
    CHECK(soft);                          // и посадка мягкая уже на тике касания (урон не применится)
    CHECK(FallAndRoll(1, true));
    CHECK(!FallAndRoll(2, true, &soft));  // выкл.: даже с приседом нет
    CHECK(soft);                          // присед по-прежнему гасит урон (правило приседа не меняли)
    CHECK(!FallAndRoll(2, false, &soft)); CHECK(!soft);
}
TEST(swap_sticks_moves_axes_and_clicks) {
    float s[4] = {0.1f, 0.2f, 0.3f, 0.4f}; uint32_t b = mevr::btn::LStick | mevr::btn::A;
    mevr::SwapPadSticks(s, b);
    CHECK_NEAR(s[0], 0.3, 1e-6); CHECK_NEAR(s[1], 0.4, 1e-6); CHECK_NEAR(s[2], 0.1, 1e-6); CHECK_NEAR(s[3], 0.2, 1e-6);
    CHECK(b == (mevr::btn::RStick | mevr::btn::A));
    float s2[4] = {}; uint32_t both = mevr::btn::LStick | mevr::btn::RStick; mevr::SwapPadSticks(s2, both); CHECK(both == (mevr::btn::LStick | mevr::btn::RStick));
    mevr::SwapPadSticks(s, b); CHECK_NEAR(s[0], 0.1, 1e-6); CHECK(b == (mevr::btn::LStick | mevr::btn::A));   // дважды — исходное
}
TEST(weapon_lead_hand_follows_picking_hand_and_lefty_default) {
    CHECK(mevr::WeaponAcquireLeadHand(true, 0, false) == 0);   // взял левой — левая ведущая
    CHECK(mevr::WeaponAcquireLeadHand(true, 1, true) == 1);    // левша взял правой — правая
    CHECK(mevr::WeaponAcquireLeadHand(false, 0, false) == 1);  // выдача/отбор — правая (как было)
    CHECK(mevr::WeaponAcquireLeadHand(false, 1, true) == 0);   // у левши — левая
    CHECK(mevr::WeaponAcquireLeadHand(true, -1, true) == 0);
}
TEST(body_mode_lower_body_actions) {
    CHECK(mevr::BodyModeOf(0) == 0 && mevr::BodyModeOf(1) == 1 && mevr::BodyModeOf(3) == 0);
    CHECK(mevr::BodyModeLowerAction(1, true, false, false) == 1);    // скрыть
    CHECK(mevr::BodyModeLowerAction(1, true, true, true) == -1);     // уже скрыта
    CHECK(mevr::BodyModeLowerAction(1, false, false, false) == -1);  // третье лицо — не трогаем
    CHECK(mevr::BodyModeLowerAction(0, true, true, true) == 0);      // вернуть свою правку
    CHECK(mevr::BodyModeLowerAction(0, true, true, false) == -1);    // чужое скрытие не трогаем
    CHECK(mevr::BodyModeLowerAction(0, true, false, false) == -1);
}
TEST(vr_options_menu_keys_and_defaults) {
    const mevr::VrMenu m = mevr::VrMenu::Default();
    const auto* r = m.Find("roll.mode"); const auto* s = m.Find("input.swapSticks"); const auto* b = m.Find("body.mode");
    CHECK(r && s && b); if (!r || !s || !b) return;
    CHECK(r->def == 0 && r->min == 0 && r->max == 2 && r->step == 1);
    CHECK(s->def == 0 && s->kind == mevr::MenuKind::Toggle);
    CHECK(b->def == 0 && b->max == 1);
    CHECK(m.SerializeParams().empty());   // умолчания не пишутся — старые профили не меняются
}
