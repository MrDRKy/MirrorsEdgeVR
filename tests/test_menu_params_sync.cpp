// Ревью 22–23.10 (D55): ключи и значения по умолчанию пунктов меню не сверялись с trav::Params — опечатка в ключе молча выключала пункт.
#include "../core/vr_menu.hpp"
#include "../src/shared/gestures/traversal_params.hpp"
#include "harness.hpp"
#include <cstdio>
#include <set>
#include <string>
using namespace mevr;
TEST(menu_traversal_keys_exist_in_params_and_defaults_match) {
    const VrMenu m = VrMenu::Default(); const trav::Params p;
    // ключи drive-слоя / хоста (не trav::Params): список явный, любой другой ключ без пары в Params — опечатка
    const std::set<std::string> driveKeys = {"armPin_cm","armSlack","bodyBack_cm","dmgFx","hangBody","meshBack_cm","slideFx"};
    // осознанно отличаются от Params (профиль пользователя, WORKLOG 23.10: «wallKickMinWall остаётся 2,2»)
    const std::set<std::string> intentional = {"wallKickMinWall"};
    int checked = 0;
    for (const MenuTab& t : m.tabs) for (const MenuItem& it : t.items) {
        if ((it.kind != MenuKind::Stepper && it.kind != MenuKind::Toggle) || !it.IsTravParam()) continue;
        double d = 0;
        if (!trav::getParam(p, it.key, d)) {
            if (it.key.find('.') != std::string::npos || driveKeys.count(it.key)) continue;
            char b[200]; std::snprintf(b, sizeof b, "ключ меню нет в Params (опечатка?): %s (вкладка %s)", it.key.c_str(), t.name.c_str()); th::Fail(__FILE__, __LINE__, b); continue;
        }
        ++checked;
        if (!intentional.count(it.key) && std::fabs(d - it.def) > 1e-9) { char b[200]; std::snprintf(b, sizeof b, "default mismatch %s: меню %g, Params %g", it.key.c_str(), it.def, d); th::Fail(__FILE__, __LINE__, b); }
    }
    CHECK(checked > 10);
}
