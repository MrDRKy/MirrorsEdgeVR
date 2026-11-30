#include "harness.hpp"
#include "../core/vr_menu.hpp"
using namespace mevr;
TEST(shared_hands_migrate_left_for_both_and_canonical_zero_wins) {
    for(const auto text:{"handL.offF_cm=-5.5\nhandR.offF_cm=-4\nhandL.scale_pct=120\n",
                          "handR.offF_cm=-4\nhandL.scale_pct=120\nhandL.offF_cm=-5.5\n"}) {
        const auto p=ParseHandCalibration(text);
        for(int h=0;h<2;++h){CHECK_NEAR(p.hand[h].value[0],-5.5,1e-6);CHECK_NEAR(p.hand[h].value[6],120,1e-6);}
    }
    const auto p=ParseHandCalibration("hands.offF_cm=0\nhandL.offF_cm=8\nhandOffF_cm=3\nhands.roll_deg=35\n");
    for(int h=0;h<2;++h){CHECK_NEAR(p.hand[h].value[0],0,1e-6);CHECK_NEAR(p.hand[h].value[5],35,1e-6);}
}
TEST(shared_hands_menu_is_one_group_and_roundtrips_to_both) {
    auto m=VrMenu::Default();m.LoadHandProfile("handL.offF_cm=-5.5\nhandL.scale_pct=120\nhandR.offF_cm=-4\n");
    CHECK(m.Find("handL.offF_cm")==nullptr);CHECK(m.Find("handR.offF_cm")==nullptr);
    auto* item=m.Find("hands.offF_cm");CHECK(item!=nullptr);if(!item)return;
    CHECK_NEAR(item->value,-5.5,1e-6);CHECK_NEAR(m.Find("hands.scale_pct")->value,120,1e-6);
    const auto p=ParseHandCalibration(m.SerializeParams());
    for(int h=0;h<2;++h)CHECK_NEAR(p.hand[h].value[0],-5.5,1e-6);
}
TEST(shared_hands_right_controller_frame_is_mirrored) {
    using namespace arm;HandCalibration p;p.value[0]=-6.5;p.value[1]=-4.5;p.value[2]=1;p.value[3]=20;p.value[4]=10;p.value[5]=-10;
    V3 l{20,120,-30},lf{0,0,-1},ln{1,0,0},r{-20,120,-30},rf{0,0,-1},rn{-1,0,0};
    CHECK(CalibrateHand(p,l,lf,ln));
    CHECK(CalibrateHand(p,r,rf,rn,1));
    CHECK_NEAR(r.x,-l.x,1e-5);CHECK_NEAR(r.y,l.y,1e-5);CHECK_NEAR(r.z,l.z,1e-5);
    CHECK_NEAR(rf.x,-lf.x,1e-5);CHECK_NEAR(rf.y,lf.y,1e-5);CHECK_NEAR(rf.z,lf.z,1e-5);
    CHECK_NEAR(rn.x,-ln.x,1e-5);CHECK_NEAR(rn.y,ln.y,1e-5);CHECK_NEAR(rn.z,ln.z,1e-5);
}
TEST(arm_length_menu_has_explicit_opt_in_and_persists) {
    auto m=VrMenu::Default();auto* length=m.Find("arms.length_pct");CHECK(length);if(!length)return;
    CHECK_NEAR(length->value,100,1e-6);CHECK_NEAR(length->min,100,1e-6);CHECK_NEAR(length->max,140,1e-6);
    length->value=125;auto restored=VrMenu::Default();restored.LoadHandProfile(m.SerializeParams());
    CHECK_NEAR(restored.Find("arms.length_pct")->value,125,1e-5);
    CHECK_NEAR(ParseHandCalibration(m.SerializeParams()).armLengthScale,1.25,1e-6);
    CHECK_NEAR(ParseHandCalibration("arms.length_pct=nan\n").armLengthScale,1,1e-6);
    CHECK_NEAR(ParseHandCalibration("arms.length_pct=200\n").armLengthScale,1.4,1e-6);
}
TEST(arm_shoulder_height_and_ik_speed_are_shared_persistent_controls) {
    auto menu=VrMenu::Default();
    auto* height=menu.Find("arms.shoulderHeight_cm");auto* speed=menu.Find("arms.ikSpeed_pct");
    CHECK(height&&speed);if(!height||!speed)return;
    CHECK_NEAR(height->def,0,1e-6);CHECK_NEAR(height->min,-15,1e-6);CHECK_NEAR(height->max,15,1e-6);
    CHECK_NEAR(speed->def,100,1e-6);CHECK_NEAR(speed->min,25,1e-6);CHECK_NEAR(speed->max,300,1e-6);
    height->value=7;speed->value=175;
    auto restored=VrMenu::Default();restored.LoadHandProfile(menu.SerializeParams());
    CHECK_NEAR(restored.Find("arms.shoulderHeight_cm")->value,7,1e-6);
    CHECK_NEAR(restored.Find("arms.ikSpeed_pct")->value,175,1e-6);
}
