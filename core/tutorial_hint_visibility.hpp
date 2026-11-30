#pragma once
#include <cstdint>
#include <string>
#include <cmath>
namespace mevr {
struct TutorialHintView {
    uint32_t scene=0,widget[2]{};bool hidden[2]{},valid=false,requireAccept=true;
    float duration=0;std::string key;
};
inline bool PersistentMovementHint(const TutorialHintView& v){
    if(!v.valid||v.requireAccept||!std::isfinite(v.duration)||v.duration<3600)return false;
    for(const char* key:{"AfterSpeedVault","Balance","Barge","ButtonTestCrouch","ButtonTestJump","ClimbOne","ClimbTwo","ClimbUp","CoilJump","FirstJump","JumpToGrab","LedgeWalk","PreShimmy","RollLanding","Shimmy","Slide","SoftLanding","SpeedVault","SpringBoard","Swing","SwingHint","VJumpGrab","VaultOver","WallClimb","Wallrun","ZipLine"})if(v.key==key)return true;
    return false;
}
class TutorialHintVisibility {
    uint32_t scene_=0,widget_[2]{};unsigned owned_=0;
public:
    void Reset(){scene_=0;widget_[0]=widget_[1]=0;owned_=0;}
    template<class Setter>void Update(const TutorialHintView& v,Setter set){
        if(!v.valid||!v.scene||!v.widget[0]||!v.widget[1]||v.widget[0]==v.widget[1]){Reset();return;}
        if(scene_!=v.scene||widget_[0]!=v.widget[0]||widget_[1]!=v.widget[1]){
            // Commands only address the presently validated active binding.
            // Never restore an inactive or replaced scene through saved pointers.
            scene_=v.scene;widget_[0]=v.widget[0];widget_[1]=v.widget[1];owned_=0;
        }
        const bool hide=PersistentMovementHint(v);
        for(int i=0;i<2;++i){const unsigned bit=1u<<i;
            if(hide){if(!v.hidden[i]&&set(widget_[i],false))owned_|=bit;}
            else if(owned_&bit){if(!v.hidden[i]||set(widget_[i],true))owned_&=~bit;}
        }
    }
};
}
