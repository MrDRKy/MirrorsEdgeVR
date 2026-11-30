#include "harness.hpp"
#include "../core/vr_menu.hpp"
using namespace mevr;
static MenuItem SavedStepper() { MenuItem i;i.kind=MenuKind::Stepper;i.min=0;i.max=10;i.step=.5;i.value=3.5;return i; }
TEST(menu_stored_invalid_numbers_preserve_previous_value) {
    for(const char* v:{"","  ","nan","NaN","inf","-inf","1e999","oops","3oops","2 4"}) {
        auto it=SavedStepper();CHECK(!VrMenu::ApplyStoredValue(it,v));CHECK(it.value==3.5);
    }
}
TEST(menu_stored_numbers_comments_bounds_and_toggles) {
    auto it=SavedStepper();CHECK(VrMenu::ApplyStoredValue(it," 4.24 # note\r"));CHECK(it.value==4);
    CHECK(VrMenu::ApplyStoredValue(it,"999"));CHECK(it.value==10);
    CHECK(VrMenu::ApplyStoredValue(it,"-2"));CHECK(it.value==0);
    it.kind=MenuKind::Toggle;
    CHECK(VrMenu::ApplyStoredValue(it,"true # on"));CHECK(it.value==1);
    CHECK(VrMenu::ApplyStoredValue(it,"false"));CHECK(it.value==0);
    CHECK(VrMenu::ApplyStoredValue(it,"0.6"));CHECK(it.value==1);
    CHECK(!VrMenu::ApplyStoredValue(it,"nan"));CHECK(it.value==1);
}
TEST(menu_stored_does_not_assign_noneditable_items) {
    for(auto kind:{MenuKind::Label,MenuKind::Button}){auto it=SavedStepper();it.kind=kind;
        CHECK(!VrMenu::ApplyStoredValue(it,"1"));CHECK(it.value==3.5);
    }
}
