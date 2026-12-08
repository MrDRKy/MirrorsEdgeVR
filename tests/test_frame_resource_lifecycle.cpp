#include "harness.hpp"
#include "../core/frame_resource_lifecycle.hpp"
using namespace mevr;
TEST(frame_resource_lifecycle_invalidates_and_retires_old_handles) {
    FrameResourceLifecycle life;
    const uint32_t first[4]={1,2,3,4}, second[4]={5,6,7,8};
    CHECK(life.Accept(false,0,nullptr)==FrameResourceAction::Keep);
    CHECK(life.Accept(true,1,first)==FrameResourceAction::Replace);
    CHECK(life.Accept(true,2,first)==FrameResourceAction::Keep);
    CHECK(life.Accept(false,0,nullptr)==FrameResourceAction::Keep);
    CHECK(life.Accept(true,0,nullptr)==FrameResourceAction::Invalidate);
    CHECK(life.Accept(true,0,nullptr)==FrameResourceAction::Keep);
    CHECK(life.Accept(true,3,first)==FrameResourceAction::Replace);
    CHECK(life.Accept(true,4,second)==FrameResourceAction::Replace);
}
