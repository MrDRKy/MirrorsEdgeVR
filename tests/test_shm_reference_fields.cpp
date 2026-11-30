#include "harness.hpp"
#include "../core/shm_protocol.hpp"
#include <cstddef>
TEST(shm_reference_fields_roundtrip_and_wire_offsets) {
    mevr::SeqBlock<mevr::ViewsPayload> block{}; mevr::Init(&block);
    mevr::ViewsPayload in{}; in.frame_id=71; in.ref_pos={0.5f,1.6f,-0.2f}; in.ref_yaw=0.7f; in.ref_valid=1;
    mevr::Write(&block,in,1000); mevr::ViewsPayload out{};
    CHECK(mevr::Read(&block,&out,1010,50)==mevr::ReadStatus::Ok);
    CHECK(out.frame_id==71); CHECK(out.ref_valid==1); CHECK_NEAR(out.ref_pos.x,0.5,1e-6);
    CHECK_NEAR(out.ref_pos.y,1.6,1e-6); CHECK_NEAR(out.ref_pos.z,-0.2,1e-6); CHECK_NEAR(out.ref_yaw,0.7,1e-6);
    // Cross-bit ABI guards for the currently published layout.
    CHECK(offsetof(mevr::ViewsPayload,ref_pos)==240);
    CHECK(offsetof(mevr::ViewsPayload,ref_yaw)==252);
    CHECK(offsetof(mevr::ViewsPayload,ref_valid)==256); CHECK(offsetof(mevr::ViewsPayload,base_yaw)==260); CHECK(offsetof(mevr::ViewsPayload,base_valid)==264);
    // Версия протокола 2 (2026-10-15): добавлены поля режима «марионетка» после base_valid; прежние смещения не менялись.
    CHECK(offsetof(mevr::ViewsPayload,aim_dir)==268); CHECK(offsetof(mevr::ViewsPayload,run_intensity)==292); CHECK(offsetof(mevr::ViewsPayload,jump_seq)==296);
    CHECK(offsetof(mevr::ViewsPayload,gest_blocked)==300); CHECK(offsetof(mevr::ViewsPayload,aim_valid)==304);
    CHECK(sizeof(mevr::ViewsPayload)==336); CHECK(sizeof(block)==360); CHECK(mevr::kVersion==5);   // версия 3 добавила только FrameMeta::board; ViewsPayload не менялся
}
TEST(shm_reference_partial_write_keeps_previous_output_untouched) {
    mevr::SeqBlock<mevr::ViewsPayload> block{}; mevr::Init(&block);
    mevr::ViewsPayload in{}; in.ref_pos={1,2,3}; in.ref_yaw=0.2f; in.ref_valid=1;
    mevr::Write(&block,in,1000); block.seq|=1; block.payload.ref_pos.x=90;
    mevr::ViewsPayload out{}; out.ref_pos={4,5,6}; out.ref_yaw=7; out.ref_valid=9;
    CHECK(mevr::Read(&block,&out,1010,50)==mevr::ReadStatus::Busy);
    CHECK_NEAR(out.ref_pos.x,4,0); CHECK_NEAR(out.ref_yaw,7,0); CHECK(out.ref_valid==9);
}
