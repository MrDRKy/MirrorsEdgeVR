#include "harness.hpp"
#include "../core/vr_menu.hpp"
#include <cstdio>
// D44: аудит понятности настроек — сколько Toggle/Stepper меню по умолчанию без подсказки. Только печать + проверка, что меню непустое.
TEST(menu_hints_audit_lists_settings_without_hint) {
    const mevr::VrMenu m = mevr::VrMenu::Default();
    int total = 0, bare = 0;
    for (const auto& t : m.tabs) {
        int tb = 0, tt = 0;
        for (const auto& it : t.items) {
            if (it.kind != mevr::MenuKind::Toggle && it.kind != mevr::MenuKind::Stepper) continue;
            ++tt; if (it.hint.empty()) { ++tb; std::printf("MENU_NOHINT [%s] %s\n", t.name.c_str(), it.label.c_str()); }
        }
        std::printf("MENU_TAB %s settings=%d nohint=%d\n", t.name.c_str(), tt, tb); total += tt; bare += tb;
    }
    std::printf("MENU_TOTAL settings=%d nohint=%d\n", total, bare);
    CHECK(total > 0);
}
