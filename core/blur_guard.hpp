#pragma once
#include <cstdint>
namespace mevr {
inline uint32_t ClearBlurBit(uint32_t value,uint32_t mask) { return value & ~mask; }
template<class ClearFlag,class ClearFloat>
void SuppressBlurEffects(uint32_t motion,uint32_t dof,uint32_t ui,ClearFlag flag,ClearFloat number) {
    if(motion) {
        flag(motion,"bShowInGame"); flag(motion,"TdMotionBlurEnabled"); flag(motion,"TdMotionBlurForce");
        number(motion,"TdMotionBlurAmount"); number(motion,"TdMotionBlurForcedAmount");
    }
    if(dof) {
        flag(dof,"bAutofocus"); number(dof,"MaxNearBlurAmount"); number(dof,"MaxFarBlurAmount");
    }
    if(ui) { flag(ui,"bShowInGame"); number(ui,"BlurAmount"); }
}
}
