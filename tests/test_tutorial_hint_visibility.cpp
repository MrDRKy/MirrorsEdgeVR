#include "harness.hpp"
#include "../core/tutorial_hint_visibility.hpp"
#include <vector>
#include <functional>
#include <limits>
namespace {
mevr::TutorialHintView Hint(const char* key="ButtonTestJump"){
    mevr::TutorialHintView v;v.scene=10;v.widget[0]=20;v.widget[1]=30;v.valid=true;v.requireAccept=false;v.duration=100000000;v.key=key;return v;
}
struct HintSetter {
    std::vector<std::pair<uint32_t,bool>> calls;uint32_t fail=0;
    bool operator()(uint32_t id,bool visible){calls.emplace_back(id,visible);return id!=fail;}
};
}
TEST(tutorial_hint_scope_preserves_short_modal_unknown_objective_and_combat_messages){
    for(const char* key:{"ButtonTestJump","ButtonTestCrouch","VaultOver","Slide","Wallrun","ClimbUp"})CHECK(mevr::PersistentMovementHint(Hint(key)));
    for(const char* key:{"ButtonTestObj","LookAt","FrontDisarm","Unknown"})CHECK(!mevr::PersistentMovementHint(Hint(key)));
    auto v=Hint();v.duration=.01f;CHECK(!mevr::PersistentMovementHint(v));v.duration=100000000;v.requireAccept=true;CHECK(!mevr::PersistentMovementHint(v));
    v.requireAccept=false;v.duration=std::numeric_limits<float>::quiet_NaN();CHECK(!mevr::PersistentMovementHint(v));
}
TEST(tutorial_hint_failed_restore_can_retry_without_touching_already_visible_widget){
    mevr::TutorialHintVisibility owner;HintSetter setter;auto v=Hint();owner.Update(v,std::ref(setter));
    v.hidden[0]=v.hidden[1]=true;v.key="ButtonTestObj";setter.calls.clear();setter.fail=20;owner.Update(v,std::ref(setter));CHECK(setter.calls.size()==2);
    v.hidden[1]=false;setter.fail=0;setter.calls.clear();owner.Update(v,std::ref(setter));CHECK(setter.calls.size()==1);if(!setter.calls.empty())CHECK(setter.calls[0].first==20&&setter.calls[0].second);
}
TEST(tutorial_hint_restore_only_own_widgets_when_scene_reuses_for_other_message){
    mevr::TutorialHintVisibility owner;HintSetter setter;auto v=Hint();owner.Update(v,std::ref(setter));
    CHECK(setter.calls.size()==2);for(auto c:setter.calls)CHECK(!c.second);
    v.hidden[0]=v.hidden[1]=true;setter.calls.clear();owner.Update(v,std::ref(setter));CHECK(setter.calls.empty());
    v.key="ButtonTestObj";owner.Update(v,std::ref(setter));CHECK(setter.calls.size()==2);for(auto c:setter.calls)CHECK(c.second);
}
TEST(tutorial_hint_preserves_originally_hidden_foreign_widget){
    mevr::TutorialHintVisibility owner;HintSetter setter;auto v=Hint();v.hidden[0]=true;owner.Update(v,std::ref(setter));
    CHECK(setter.calls.size()==1);if(!setter.calls.empty())CHECK(setter.calls[0].first==30&&!setter.calls[0].second);
    setter.calls.clear();v.hidden[1]=true;v.key="LookAt";owner.Update(v,std::ref(setter));
    CHECK(setter.calls.size()==1);if(!setter.calls.empty())CHECK(setter.calls[0].first==30&&setter.calls[0].second);
}
TEST(tutorial_hint_invalid_or_changed_binding_never_writes_old_widget_addresses){
    mevr::TutorialHintVisibility owner;HintSetter setter;auto v=Hint();owner.Update(v,std::ref(setter));setter.calls.clear();
    v.valid=false;owner.Update(v,std::ref(setter));CHECK(setter.calls.empty());
    v.valid=true;v.scene=11;v.widget[0]=21;v.widget[1]=31;v.hidden[0]=v.hidden[1]=true;v.key="LookAt";owner.Update(v,std::ref(setter));CHECK(setter.calls.empty());
}
TEST(tutorial_hint_failed_hide_is_not_owned_and_already_visible_is_not_overwritten){
    mevr::TutorialHintVisibility owner;HintSetter setter;setter.fail=20;auto v=Hint();owner.Update(v,std::ref(setter));
    setter.calls.clear();v.hidden[0]=v.hidden[1]=true;v.key="LookAt";owner.Update(v,std::ref(setter));
    CHECK(setter.calls.size()==1);if(!setter.calls.empty())CHECK(setter.calls[0].first==30&&setter.calls[0].second);
    setter.calls.clear();v.hidden[0]=v.hidden[1]=false;owner.Update(v,std::ref(setter));CHECK(setter.calls.empty());
}
TEST(tutorial_hint_inactive_or_invalid_frame_releases_ownership_before_same_instance_reactivation){
    for(int gap=0;gap<3;++gap){
        mevr::TutorialHintVisibility owner;HintSetter setter;auto v=Hint();owner.Update(v,std::ref(setter));
        auto lost=v;if(gap==0)lost={};else if(gap==1)lost.valid=false;else lost.widget[1]=lost.widget[0];
        setter.calls.clear();owner.Update(lost,std::ref(setter));CHECK(setter.calls.empty());
        v.hidden[0]=v.hidden[1]=true;v.key="ButtonTestObj";
        owner.Update(v,std::ref(setter));CHECK(setter.calls.empty());
    }
}
