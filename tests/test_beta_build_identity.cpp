#include "harness.hpp"
#include "../core/vr_menu.hpp"
using namespace mevr;

TEST(beta_menu_shows_host_build_identity) {
    const auto menu = VrMenu::Default();
    bool found = false;
    for (const auto& tab : menu.tabs) for (const auto& item : tab.items) {
        if (item.label.find(u8"Сборка хоста: ") == 0) {
            found = item.kind == MenuKind::Label && item.label.size() > std::string(u8"Сборка хоста: ").size();
        }
    }
    CHECK(found);
}
