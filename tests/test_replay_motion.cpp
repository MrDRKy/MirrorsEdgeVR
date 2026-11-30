#include "harness.hpp"
#include "../tools/replay_motion.hpp"
using namespace mevr;
static SessionRow MovingRow(uint64_t t) { SessionRow r;r.t_ms=t;r.input.head_tracked=r.input.hands_tracked=true;return r; }
TEST(replay_motion_linear_stages_are_meters_per_second) {
    ReplayMotion m;auto r=MovingRow(1000);CHECK(!m.Step(r).valid[0]);
    r.t_ms=1050;r.input.head.p={.1f,0,0};r.input.hand[0].p={0,.2f,0};r.input.hand[1].p={0,0,-.3f};
    auto v=m.Step(r);CHECK(v.valid[0]&&v.valid[1]&&v.valid[2]);
    CHECK_NEAR(v.velocity[0].x,2,1e-5);CHECK_NEAR(v.velocity[1].y,4,1e-5);CHECK_NEAR(v.velocity[2].z,-6,1e-5);
    CHECK_NEAR(v.speed[2],6,1e-5);
}
TEST(replay_motion_lost_hands_do_not_invent_recovery_velocity) {
    ReplayMotion m;auto r=MovingRow(100);m.Step(r);r.t_ms+=20;r.input.hands_tracked=false;
    auto v=m.Step(r);CHECK(v.valid[0]);CHECK(!v.valid[1]&&!v.valid[2]);
    r.t_ms+=20;r.input.hands_tracked=true;r.input.hand[0].p.x=5;v=m.Step(r);
    CHECK(v.valid[0]);CHECK(!v.valid[1]&&!v.valid[2]);r.t_ms+=20;v=m.Step(r);CHECK(v.valid[1]&&v.speed[1]==0);
}
TEST(replay_motion_discontinuities_reset_all_channels) {
    for(int cause=0;cause<5;++cause){ReplayMotion m;auto r=MovingRow(1000);m.Step(r);r.t_ms=1020;CHECK(m.Step(r).valid[0]);
        r.t_ms=1040;
        if(cause==0)r.reset=true;else if(cause==1)++r.input.origin_gen;else if(cause==2)r.t_ms+=101;else if(cause==3)r.t_ms=1019;else r.t_ms=1020;
        auto v=m.Step(r);CHECK(!v.valid[0]&&!v.valid[1]&&!v.valid[2]);
    }
}
TEST(replay_motion_nonfinite_channel_isolated_from_other_channels) {
    ReplayMotion m;auto r=MovingRow(1000);m.Step(r);r.t_ms+=20;r.input.hand[1].p.x=std::numeric_limits<float>::infinity();
    auto v=m.Step(r);CHECK(v.valid[0]&&v.valid[1]&&!v.valid[2]);
    r.t_ms+=20;r.input.hand[1].p={};v=m.Step(r);CHECK(!v.valid[2]);
}
TEST(replay_motion_duplicate_pose_keeps_derivative_baseline_and_tracking_loss_cancels) {
    ReplayMotion m;auto r=MovingRow(1000);m.Step(r);r.input.hand[0].p.x=1;m.Step(r);
    r.t_ms+=20;auto v=m.Step(r);CHECK(v.valid[1]);CHECK_NEAR(v.speed[1],50,1e-5);
    r.input.hands_tracked=false;m.Step(r);r.input.hands_tracked=true;m.Step(r);
    r.t_ms+=20;CHECK(!m.Step(r).valid[1]);r.t_ms+=20;CHECK(m.Step(r).valid[1]);
}
