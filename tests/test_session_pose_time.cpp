#include "harness.hpp"
#include "../core/session_record.hpp"
#include "../tools/replay_motion.hpp"
using namespace mevr;
TEST(session_pose_time_roundtrip_preserves_exact_nanoseconds_and_arrival) {
    SessionRow r;r.t_ms=443690707;r.pose_time={12345678901234567ll,true};
    SessionRow out;CHECK(DecodeSessionRow(EncodeSessionRow(r),out));
    CHECK(out.t_ms==r.t_ms);CHECK(out.pose_time.known);CHECK(out.pose_time.ns==r.pose_time.ns);
    CHECK_NEAR(out.input.time,double(r.pose_time.ns)*1e-9,1e-9);
}
TEST(session_pose_motion_uses_sample_interval_and_resets_on_domain_switch) {
    ReplayMotion m;SessionRow r;r.t_ms=1000;r.pose_time={1000000000,true};r.input.head_tracked=true;m.Step(r);
    r.t_ms=1001;r.pose_time.ns+=20000000;r.input.head.p.x=.1f;
    auto o=m.Step(r);CHECK(o.valid[0]);CHECK_NEAR(o.speed[0],5,1e-5);
    r.t_ms+=27;r.pose_time.known=false;r.pose_time.ns=0;CHECK(!m.Step(r).valid[0]);
}
TEST(session_pose_time_old_versions_keep_arrival_time_and_bad_metadata_is_rejected) {
    SessionRow r,out;r.t_ms=12345;auto text=EncodeSessionRow(r);
    for(int i=0;i<2;++i)text.resize(text.rfind(','));text[0]='2';
    CHECK(DecodeSessionRow(text,out,2));CHECK(!out.pose_time.known);CHECK_NEAR(out.input.time,12.345,1e-10);
    for(int i=0;i<3;++i)text.resize(text.rfind(','));text[0]='1';
    CHECK(DecodeSessionRow(text,out,1));CHECK(!out.pose_time.known);CHECK_NEAR(out.input.time,12.345,1e-10);
    out.t_ms=42;r.pose_time={7,false};CHECK(!DecodeSessionRow(EncodeSessionRow(r),out));CHECK(out.t_ms==42);
}
