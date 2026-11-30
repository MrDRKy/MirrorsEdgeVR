#include "harness.hpp"
#include "../core/session_record.hpp"
#include "../tools/replay_motion.hpp"
using namespace mevr;
TEST(session_hand_metadata_roundtrip_keeps_independent_hands) {
    SessionRow r;r.t_ms=1000;r.hand_tracking_known=true;r.hand_tracked[1]=true;r.input.hands_tracked=false;
    auto text=EncodeSessionRow(r);CHECK(text.rfind("3,",0)==0);
    SessionRow out;CHECK(DecodeSessionRow(text,out));CHECK(out.hand_tracking_known);CHECK(!out.hand_tracked[0]&&out.hand_tracked[1]);
}
TEST(session_hand_invalid_metadata_does_not_modify_output) {
    SessionRow r;r.hand_tracking_known=true;r.hand_tracked[0]=r.hand_tracked[1]=true;r.input.hands_tracked=false;
    SessionRow out;out.t_ms=987;CHECK(!DecodeSessionRow(EncodeSessionRow(r),out));CHECK(out.t_ms==987);
}
TEST(session_hand_unknown_legacy_is_not_inferred_from_aggregate) {
    SessionRow r;r.input.hands_tracked=true;auto text=EncodeSessionRow(r);
    if(text.rfind("3,",0)==0){for(int i=0;i<5;++i)text.resize(text.rfind(','));text[0]='1';}
    SessionRow out;CHECK(DecodeSessionRow(text,out));CHECK(!out.hand_tracking_known);CHECK(!out.hand_tracked[0]&&!out.hand_tracked[1]);CHECK(out.input.hands_tracked);
}
TEST(session_hand_motion_keeps_healthy_side_when_other_side_is_lost) {
    ReplayMotion m;SessionRow r;r.t_ms=1000;r.input.head_tracked=true;r.hand_tracking_known=true;r.hand_tracked[1]=true;
    m.Step(r);r.t_ms+=50;r.input.hand[1].p.x=.1f;
    auto v=m.Step(r);CHECK(!v.valid[1]&&v.valid[2]);CHECK_NEAR(v.speed[2],2,1e-5);
}
TEST(session_hand_versions_and_bad_boolean_are_not_silently_mixed) {
    SessionRow r,out;const auto text=EncodeSessionRow(r);out.t_ms=987;
    CHECK(SessionSchemaFromHeader(SessionHeaderV1())==1);CHECK(SessionSchemaFromHeader(SessionHeaderV2())==2);CHECK(SessionSchemaFromHeader(SessionHeader())==3);
    CHECK(SessionSchemaFromHeader("future,header")==0);
    CHECK(!DecodeSessionRow(text,out,1));CHECK(out.t_ms==987);
    auto bad=text;bad[bad.rfind(',',bad.rfind(',')-1)+1]='2';CHECK(!DecodeSessionRow(bad,out));CHECK(out.t_ms==987);
    r.hand_tracked[0]=true;CHECK(!DecodeSessionRow(EncodeSessionRow(r),out));CHECK(out.t_ms==987);
}
