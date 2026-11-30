// T-829798AE: копия VR-меню «только настройки» для открытия из родного пункта «Настройки VR».
// Обычные VR-настройки показываются, разработческие пункты (выдача оружия, главное меню, диагностика,
// рестарт/задачи/выход) скрыты; хранилище значений общее — ключи не меняются.
#include "harness.hpp"
#include "../core/vr_menu.hpp"
using namespace mevr;

static bool HasAction(const VrMenu& m, const char* action) {
    for (const MenuTab& t : m.tabs) for (const MenuItem& it : t.items)
        if (it.kind == MenuKind::Button && it.action == action) return true;
    return false;
}

TEST(menu_settings_only_keeps_settings_and_strips_dev_actions) {
    const VrMenu full = VrMenu::Default();
    const VrMenu so = full.SettingsOnlyCopy();
    CHECK(so.open == false && so.focus == -2);
    CHECK(so.active >= 0 && (size_t)so.active < so.tabs.size() && so.tabs[so.active].name == "VR");
    // остаётся возврат и обычные настройки
    CHECK(HasAction(so, "resume"));
    CHECK(so.Find("arms.length_pct") != nullptr);
    CHECK(so.Find("turn.smooth") != nullptr);
    CHECK(so.Find("host.hands") != nullptr);
    CHECK(so.Find("host.cine_calib") == nullptr);
    CHECK(so.Find("host.cine_debug_calib") == nullptr);
    // разработческие пункты скрыты (уточнение контракта 25.11)
    for (const char* action : {"give_pistol", "main_menu", "quit", "save_diagnostics",
                               "restart_checkpoint", "tut_objectives", "drop_weapon"})
        CHECK(!HasAction(so, action));
    // динамические кнопки «Выдать» (give:<класс>) тоже не настройки — в копии их нет
    VrMenu withGive = full;
    { MenuTab t; t.name = u8"Выдать"; t.items.push_back(VrMenu::Button("TdWeapon_Pistol_Colt1911", "give:TdWeapon_Pistol_Colt1911")); withGive.tabs.push_back(t); }
    const VrMenu soGive = withGive.SettingsOnlyCopy();
    CHECK(!HasAction(soGive, "give:TdWeapon_Pistol_Colt1911"));
    // обычные настройки-вкладки не потеряны: не осталось только одной вкладки
    CHECK(so.tabs.size() >= 8);
    // исходное меню не менялось: полный набор на тройное Y
    CHECK(HasAction(full, "give_pistol") && HasAction(full, "save_diagnostics") && HasAction(full, "resume"));
    CHECK(full.Find("arms.length_pct") != nullptr);
}
