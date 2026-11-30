#include "harness.hpp"
#include "../core/vr_menu.hpp"
using namespace mevr;
TEST(hand_alignment_menu_has_shared_fine_adjustments) {
    auto m=VrMenu::Default();
    for(const char* side:{"hands."}) {
        for(const char* field:{"offF_cm","offN_cm","offS_cm","pitch_deg","yaw_deg","roll_deg","scale_pct"}) {
            const std::string key=std::string(side)+field;const auto* it=m.Find(key);
            CHECK(it!=nullptr);if(!it)continue;
            CHECK(it->enabled && it->kind==MenuKind::Stepper);
            if(key.find("_cm")!=std::string::npos)CHECK_NEAR(it->step,.5,1e-9);
            if(key.find("_deg")!=std::string::npos)CHECK_NEAR(it->step,5,1e-9);
        }
    }
}
TEST(hand_alignment_profile_keeps_shared_exact_half_cm) {
    auto m=VrMenu::Default();auto* value=m.Find("hands.offF_cm");CHECK(value);if(!value)return;
    value->value=2.5;const auto text=m.SerializeParams();CHECK(text.find("hands.offF_cm = 2.5\n")!=std::string::npos);
    auto restored=VrMenu::Default();restored.LoadHandProfile(text);
    CHECK_NEAR(restored.Find("hands.offF_cm")->value,2.5,1e-9);
    const auto game=ParseHandCalibration(text);for(int h=0;h<2;++h)CHECK_NEAR(game.hand[h].value[0],2.5,1e-9);
}
TEST(hand_alignment_reset_is_scoped_to_shared_hands) {
    auto m=VrMenu::Default();auto* value=m.Find("hands.offF_cm");CHECK(value);if(!value)return;value->value=2.5;
    auto* body=m.Find("meshBack_cm");CHECK(body);if(!body)return;body->value=26;
    bool found=false;
    for(size_t t=0;t<m.tabs.size();++t)for(size_t i=0;i<m.tabs[t].items.size();++i)
        if(m.tabs[t].items[i].action=="reset_hands") {
            found=true;MenuHit hit;hit.tab=(int)t;hit.item=(int)i;
            CHECK(m.Click(hit).kind==MenuEvent::Changed);
        }
    CHECK(found);CHECK_NEAR(value->value,0,1e-9);CHECK_NEAR(body->value,26,1e-9);
}
