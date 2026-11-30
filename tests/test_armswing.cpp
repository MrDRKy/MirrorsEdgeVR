#include "harness.hpp"
#include "../core/armswing.hpp"
namespace {
float RunSwing(float amplitude, bool stick) {
    mevr::Armswing recognizer; mevr::ArmswingIn in; in.grounded=false; in.dt_s=1.f/72; in.stick={stick?0.8f:0.f,0};
    float max_speed=0;
    for (int f=0;f<216;++f) {
        float z=amplitude*std::sin(f*in.dt_s*2*mevr::kPi*1.5f);
        in.hand_relative_m[0]={-0.25f,-0.4f,z}; in.hand_relative_m[1]={0.25f,-0.4f,-z};
        auto out=recognizer.Update(in); max_speed=std::max(max_speed,out.run_speed_m_s); CHECK(!out.jump);
    }
    return max_speed;
}
}
TEST(armswing_run_requires_stick_and_amplitude_controls_speed) {
    CHECK_NEAR(RunSwing(0.25f,false),0,0);
    float small=RunSwing(0.05f,true),big=RunSwing(0.25f,true);
    CHECK(small>0); CHECK(big>small); CHECK(big<=6); CHECK_NEAR(RunSwing(0.001f,true),0,0);
}
TEST(armswing_upward_physical_swing_jumps_up_not_pull_down) {
    mevr::Armswing r; mevr::ArmswingIn in; in.dt_s=0.02f;
    in.hand_relative_m[0]=in.hand_relative_m[1]={0,-0.5f,0}; r.Update(in);
    // TRS stores (prev-current)/dt; this component uses (current-prev)/dt.
    CHECK_NEAR((-0.5f-(-0.44f))/in.dt_s,-3,1e-5);
    bool jumped=false;
    for (int f=1;f<=5;++f) {
        in.hand_relative_m[0].y=in.hand_relative_m[1].y=-0.5f+0.06f*f;
        auto o=r.Update(in); if(o.jump) { CHECK(!jumped); jumped=true; CHECK(o.jump_up_m_s>0); CHECK_NEAR(o.jump_up_m_s,3,1e-5); }
    }
    CHECK(jumped);
    for (int f=0;f<40;++f) CHECK(!r.Update(in).jump);
}
TEST(armswing_downward_one_hand_airborne_and_grab_do_not_jump) {
    for (int mode=0;mode<4;++mode) {
        mevr::Armswing r; mevr::ArmswingIn in; in.dt_s=0.02f; in.grounded=mode!=2; in.grabbing=mode==3;
        r.Update(in);
        for (int f=1;f<=5;++f) {
            in.hand_relative_m[0].y=(mode==0?-1:1)*0.06f*f;
            in.hand_relative_m[1].y=mode==1?0:in.hand_relative_m[0].y;
            CHECK(!r.Update(in).jump);
        }
    }
}
TEST(armswing_loss_of_tracking_neutralizes_and_rebases) {
    mevr::Armswing r; mevr::ArmswingIn in; in.stick={1,0}; r.Update(in);
    in.tracked=false; in.hand_relative_m[0].y=3; auto o=r.Update(in);
    CHECK(!o.jump); CHECK(o.run_speed_m_s==0);
    in.tracked=true; CHECK(!r.Update(in).jump);
    in.dt_s=NAN; CHECK(r.Update(in).run_speed_m_s==0);
    in.dt_s=0.02f; in.hand_relative_m[0].y=NAN; CHECK(!r.Update(in).jump);
}
TEST(armswing_jump_rearm_cooldown_and_stick_release) {
    mevr::Armswing r; mevr::ArmswingIn in; in.dt_s=0.02f; in.stick={1,0}; r.Update(in);
    int jumps=0;
    for (int cycle=0;cycle<2;++cycle) {
        for(int f=0;f<30;++f) { in.hand_relative_m[0].y=in.hand_relative_m[1].y=0; jumps+=r.Update(in).jump; }
        bool recognized=false;
        for(int f=1;f<=5;++f) { in.hand_relative_m[0].y=in.hand_relative_m[1].y=0.06f*f; auto o=r.Update(in); jumps+=o.jump; recognized=recognized||o.jump; if(recognized) CHECK(o.run_speed_m_s==0); }
    }
    CHECK(jumps==2); in.stick={}; CHECK(r.Update(in).run_speed_m_s==0);
}
