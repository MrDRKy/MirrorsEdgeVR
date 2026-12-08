#pragma once
#include <cstdint>
namespace mevr {
enum class FrameResourceAction { Keep, Replace, Invalidate };
class FrameResourceLifecycle {
    bool valid_=false; uint32_t handles_[4]={};
public:
    FrameResourceAction Accept(bool readable,uint64_t frameId,const uint32_t* handles) {
        if(!readable) return FrameResourceAction::Keep;
        if(!frameId) { if(!valid_) return FrameResourceAction::Keep; valid_=false; return FrameResourceAction::Invalidate; }
        if(!handles) return FrameResourceAction::Keep;
        bool changed=!valid_;
        for(unsigned i=0;i<4;++i) if(handles_[i]!=handles[i]) changed=true;
        if(!changed) return FrameResourceAction::Keep;
        for(unsigned i=0;i<4;++i) handles_[i]=handles[i];
        valid_=true; return FrameResourceAction::Replace;
    }
};
}
