#include "harness.hpp"
#include "../core/room_turn.hpp"
namespace {
mevr::SceneCam RoomCam() { mevr::SceneCam cam{}; cam.pos={100,200,160}; cam.fwd={1,0,0}; cam.right={0,1,0}; cam.up={0,0,1}; return cam; }
mevr::EyeFrame HeadFrame(mevr::Pose head, const mevr::RefTracker& ref) {
    mevr::EyeFrame eye{}; CHECK(mevr::EyeFrameInGame(RoomCam(),head,{ref.pos,ref.yaw},100,&eye)); return eye;
}
}
TEST(room_turn_right_90_uses_existing_reference_and_preserves_head_position) {
    mevr::RefTracker ref; ref.pos={0,1.6f,0}; ref.yaw=0; ref.valid=true;
    mevr::Pose head; head.p={0.5f,1.7f,-0.3f};
    auto before=HeadFrame(head,ref); mevr::RefTracker turned;
    CHECK(mevr::RoomTurnCandidate(ref,head,mevr::kPi/2,&turned)); auto after=HeadFrame(head,turned);
    CHECK_NEAR(after.pos.x,before.pos.x,1e-4); CHECK_NEAR(after.pos.y,before.pos.y,1e-4); CHECK_NEAR(after.pos.z,before.pos.z,1e-4);
    CHECK_NEAR(after.fwd.x,0,1e-5); CHECK_NEAR(after.fwd.y,1,1e-5);
    CHECK_NEAR(ref.yaw,0,0); CHECK_NEAR(ref.pos.x,0,0); // candidate does not mutate accepted state
}
TEST(room_turn_four_quarters_and_inverse_leave_no_offset) {
    mevr::RefTracker ref; ref.valid=true; ref.pos={0.2f,1.6f,0.1f}; ref.yaw=0.3f;
    mevr::Pose head; head.p={0.7f,1.75f,-0.2f}; auto before=HeadFrame(head,ref);
    for (int i=0;i<4;++i) { mevr::RefTracker next; CHECK(mevr::RoomTurnCandidate(ref,head,mevr::kPi/2,&next)); ref=next; }
    auto after=HeadFrame(head,ref); CHECK_NEAR(after.pos.x,before.pos.x,1e-3); CHECK_NEAR(after.pos.y,before.pos.y,1e-3);
    CHECK_NEAR(after.fwd.x,before.fwd.x,1e-5); CHECK_NEAR(after.fwd.y,before.fwd.y,1e-5);
    mevr::RefTracker a,b; CHECK(mevr::RoomTurnCandidate(ref,head,0.7f,&a)); CHECK(mevr::RoomTurnCandidate(a,head,-0.7f,&b));
    CHECK_NEAR(b.pos.x,ref.pos.x,1e-5); CHECK_NEAR(b.pos.z,ref.pos.z,1e-5);
}
TEST(room_turn_invalid_reference_never_mutates_output) {
    mevr::RefTracker ref,candidate; candidate.yaw=7; mevr::Pose head;
    CHECK(!mevr::RoomTurnCandidate(ref,head,0.3f,&candidate)); CHECK(candidate.yaw==7);
    ref.valid=true; CHECK(!mevr::RoomTurnCandidate(ref,head,NAN,&candidate)); CHECK(candidate.yaw==7);
    head.p.x=INFINITY; CHECK(!mevr::RoomTurnCandidate(ref,head,0.3f,&candidate)); CHECK(candidate.yaw==7);
}
