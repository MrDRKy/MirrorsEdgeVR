#include "harness.hpp"
#include "../core/drive_core.hpp"
using namespace mevr;
namespace {
struct SwingScene {
    trav::World world;
    trav::BoxWorld query{&world};
    DriveCore core{&query};
    DriveIn in;
    DriveObs obs;
    DriveOut out;
    explicit SwingScene(double gap = 0, double side = 0, double rise = 0, bool faceBack = false) {
        obs.valid = true; obs.feet = 20;
        in.head.p = {0,1.7f,0}; in.head.q = {0,0,0,1};
        if (faceBack) in.head.q = {0,1,0,0};   // лицом по +z: прежний знак размаха брался из взгляда при хвате
        in.hand[0].p = {-.25f,2,-.3f}; in.hand[1].p = {.25f,2,-.3f};
        in.hand[0].q = in.hand[1].q = {0,0,0,1};
        core.swingBars.resize(gap > 0 ? 2 : 1);
        core.swingBars[0].Set(0,-.3,1,0,-.74,.74,22);
        if (gap > 0) core.swingBars[1].Set(side,-.3-gap,1,0,-.74,.74,22+rise);
        in.grip[0] = in.grip[1] = true;
        step(32);
    }
    void step(int n = 1) {
        for(int k=0;k<n;++k) {
            out=core.step(in,obs); obs.valid=true;
            obs.x=out.feet.x; obs.feet=out.feet.y; obs.z=out.feet.z;
            obs.vx=out.vel.x; obs.vy=out.vel.y; obs.vz=out.vel.z;
        }
    }
    void thrust() { // 3 m/s корпуса вперёд, не искусственный jump-action
        for(int k=0;k<8;++k) { in.head.p.z-=float(3*in.dt); step(); if(out.swingReleased) break; }
    }
    void release() {
        if(!out.swingActive) return; // сохранить событие прежнего ошибочного автопрыжка
        in.grip[0]=in.grip[1]=false;
        for(int k=0;k<20 && !out.swingReleased;++k) step();
    }
    bool catchNext(int ticks = 100) {
        in.grip[0]=in.grip[1]=true;
        for(int k=0;k<ticks;++k) { step(); if(out.swingEntered) return core.swBar_==1; }
        return false;
    }
};
}
TEST(swing_chain_hold_never_auto_launches_and_plain_release_drops) {
    SwingScene s; CHECK(s.out.swingActive);
    s.thrust(); CHECK(s.out.swingActive); CHECK(!s.out.swingReleased);
    s.step(72); // старый взмах не должен навсегда вооружать бросок
    s.release(); CHECK(s.out.swingReleased); CHECK(!s.out.swingThrown);
    CHECK(std::hypot(s.out.vel.x,s.out.vel.z)<.05); CHECK(s.out.vel.y<=0);
}
TEST(swing_chain_recent_thrust_release_jumps_but_one_hand_keeps_holding) {
    SwingScene s; s.thrust();
    s.in.grip[0]=false; s.step(15); CHECK(s.out.swingActive);
    s.thrust(); s.release();
    CHECK(s.out.swingReleased); CHECK(s.out.swingThrown); CHECK(s.out.vel.z < -5);
}
TEST(swing_chain_stormdrain_both_gaps_are_reachable_with_physical_grip) {
    // Реальные интервалы/высоты и смещение вдоль оси из скана Stormdrain.
    for(double hz : {72.,90.,120.}) {
        SwingScene s(5.28,0,.04); s.in.dt=1/hz;
        s.thrust(); s.release(); CHECK(s.out.swingThrown);
        CHECK(s.catchNext(int(1.5*hz))); CHECK(s.out.swingActive);
        // Новый хват должен по-прежнему привязать кисть к оси, не отдалённо.
        s.step(int(.3*hz));
        CHECK(std::fabs(s.core.handWorld[1].y-22.04)<.02);
        s.core.swingBars.push_back(SwingBar{});
        s.core.swingBars[2].Set(.32,-.3-5.28-4.64,1,0,-.74,.74,22.04);
        s.step(int(.3*hz)); s.thrust(); s.release(); CHECK(s.out.swingThrown);
        s.in.grip[0]=s.in.grip[1]=true; bool third=false;
        for(int k=0;k<int(1.5*hz);++k){s.step();if(s.out.swingEntered){third=s.core.swBar_==2;break;}}
        CHECK(third);
    }
}
TEST(swing_chain_short_transfer_can_grab_next_before_old_bar_cooldown) {
    SwingScene s(3.5); s.thrust(); s.release();
    int frames=0; s.in.grip[0]=s.in.grip[1]=true; bool caught=false;
    for(;frames<50;++frames){s.step();if(s.out.swingEntered){caught=s.core.swBar_==1;break;}}
    CHECK(caught); CHECK(frames*s.in.dt < .7);
}
TEST(swing_chain_plain_drop_does_not_regrab_old_bar_and_reset_keeps_global_guard) {
    SwingScene s(3.5); s.release(); CHECK(!s.out.swingThrown);
    s.in.grip[0]=s.in.grip[1]=true;
    bool entered=false;for(int k=0;k<20;++k){s.step();entered|=s.out.swingEntered;}
    CHECK(!entered);
    SwingScene r(3.5); r.core.Reset(); r.step(20); CHECK(!r.out.swingEntered); CHECK(!r.out.swingActive);
}
TEST(swing_chain_no_target_or_target_behind_keeps_normal_jump_not_global_boost) {
    SwingScene s; s.thrust(); s.release(); CHECK(s.out.swingThrown);
    CHECK_NEAR(std::hypot(s.out.vel.x,s.out.vel.z),s.core.swingParams.launchFwd,.01);
    CHECK_NEAR(s.out.vel.y,s.core.swingParams.launchUp,.01);
    SwingScene b(5.28); b.core.swingBars[1].pz=5;
    b.thrust(); b.release(); CHECK_NEAR(b.out.vel.y,b.core.swingParams.launchUp,.01);
}
TEST(swing_chain_wall_between_bars_is_not_bypassed) {
    SwingScene s(5.28);
    s.world.boxes.push_back({{-3,18,-3},{3,30,-2.7}});
    s.thrust(); s.release(); s.in.grip[0]=s.in.grip[1]=true;
    bool caught=false;double farthest=0;
    for(int k=0;k<90;++k){s.step();farthest=std::min(farthest,s.out.feet.z);caught|=s.out.swingEntered&&s.core.swBar_==1;}
    CHECK(!caught); CHECK(farthest>-3);
}
TEST(swing_chain_tracking_loss_never_turns_recent_thrust_into_jump) {
    SwingScene s; s.thrust(); s.in.handOk[0]=s.in.handOk[1]=false;
    bool thrown=false;for(int k=0;k<60;++k){s.step();thrown|=s.out.swingThrown;}
    CHECK(!thrown); CHECK(!s.out.swingActive);
}
TEST(swing_chain_thrust_after_calm_release_does_not_arm_delayed_jump) {
    SwingScene s; s.in.grip[0]=s.in.grip[1]=false;
    for(int k=0;k<12 && !s.out.swingReleased;++k){s.in.head.p.z-=float(4*s.in.dt);s.step();}
    CHECK(s.out.swingReleased); CHECK(!s.out.swingThrown);
}
TEST(swing_chain_thrust_from_opposite_facing_grab_counts_in_both_directions) {
    // 17.11 HMD (лог 19:52): знак размаха выбирался по взгляду/подлёту при хвате и взмах «не туда»
    // не засчитывался вовсе — 3 из 4 отпусканий улетели в спокойный сброс. Взмах должен считаться
    // в обе стороны, вылет — по фактическому направлению движения, а не по взгляду при хвате.
    SwingScene s(5.28, 0, .04, true);
    CHECK(s.out.swingActive);
    s.thrust();   // взмах по -z, к следующей перекладине
    s.release();
    CHECK(s.out.swingReleased); CHECK(s.out.swingThrown);
    CHECK(s.out.vel.z < -5);
    CHECK(s.catchNext());
}
TEST(swing_chain_release_at_swing_peak_inside_buffer_still_jumps) {
    // 17.11 HMD: отпускание на пике маятника — движение уже кончилось, буфер после взмаха
    // должен ждать отпускание (0.18 с не хватало)
    SwingScene s(5.28);
    s.thrust();
    for(int k=0;k<(int)(0.3/s.in.dt);++k) s.step();   // пик: движение кончилось, буфер ещё жив
    s.release();
    CHECK(s.out.swingThrown); CHECK(s.catchNext());
}
TEST(swing_chain_pull_gesture_launches_toward_body_swing_not_raw_hand_motion) {
    // 17.11 HMD (20:2x): жест — кисти тянутся назад (в комнате), виртуальное тело качается вперёд.
    // Вылет должен следовать размаху ТЕЛА (что видит игрок), а не сырой скорости кистей: она инвертирована.
    SwingScene s(5.28);
    for(int k=0;k<10;++k){ s.in.hand[0].p.z+=float(3*s.in.dt); s.in.hand[1].p.z+=float(3*s.in.dt); s.step(); }   // подтягивание: кисти назад (+z), тело идёт к следующей перекладине (-z)
    s.release();
    CHECK(s.out.swingReleased); CHECK(s.out.swingThrown);
    CHECK(s.out.vel.z < -5);   // к следующей перекладине, не назад
    CHECK(s.catchNext());
}
TEST(swing_chain_single_hand_tracking_flicker_does_not_arm_throw) {
    // 17.11, ревью DeepSeek: пропадание ОДНОЙ кисти из трекинга скачком меняло среднее
    // положение рук (кисти на разных n-смещениях) и армировало бросок; спокойное
    // отпускание после такого фликера не должно становиться прыжком
    SwingScene s(5.28);
    s.in.hand[0].p.z = -.1f; s.in.hand[1].p.z = -.5f;   // кисти на разных смещениях вдоль размаха (обе в радиусе хвата)
    s.step(72);                                          // спокойно висим, любой взмах давно истёк
    s.in.handOk[1] = false; s.step();                    // одна кисть вышла из трекинга на кадр
    s.in.handOk[1] = true;
    s.release();
    CHECK(s.out.swingReleased); CHECK(!s.out.swingThrown);
    CHECK(std::hypot(s.out.vel.x, s.out.vel.z) < .05); CHECK(s.out.vel.y <= 0);
}
TEST(swing_chain_scoped_impulse_cancels_on_steering_reset_invalid_pose_or_disable) {
    for(int reason=0;reason<5;++reason) {
        SwingScene s(5.28); s.thrust(); s.release(); CHECK(s.core.swFlightT_>0);
        if(reason==0) s.in.stickL[0]=1;
        if(reason==1) s.core.Reset();
        if(reason==2) s.in.head.p.x=NAN;
        if(reason==3) s.core.swingOff=true;
        if(reason==4) s.core.swingBars.clear();
        s.step(); CHECK_NEAR(s.core.swFlightT_,0,1e-9);
    }
}
TEST(swing_chain_target_does_not_auto_catch_without_grip) {
    SwingScene s(5.28); s.thrust(); s.release();
    bool entered=false;for(int k=0;k<110;++k){s.step();entered|=s.out.swingEntered;}
    CHECK(!entered); CHECK(!s.out.swingActive); CHECK_NEAR(s.core.swFlightT_,0,1e-9);
}
TEST(swing_chain_slow_motion_uses_physics_time_and_actual_gravity) {
    SwingScene s(5.28); s.in.timeScale=.25;
    auto p=s.core.trv().params();p.gravity=15; s.core.trv().setParams(p);
    s.thrust(); s.release(); CHECK(s.out.swingThrown);
    CHECK(s.catchNext(360));
}
TEST(swing_chain_invalid_hand_positions_cannot_launch_from_recent_thrust) {
    SwingScene s; s.thrust();
    // Входные флаги tracking живы, но координаты обеих кистей испорчены.
    s.in.hand[0].p.x=s.in.hand[1].p.x=NAN;
    s.release(); CHECK(s.out.swingReleased); CHECK(!s.out.swingThrown);
}
TEST(swing_chain_brief_release_then_regrip_cancels_pending_launch) {
    SwingScene s; s.thrust(); s.in.grip[0]=s.in.grip[1]=false; s.step(4);
    CHECK(s.out.swingActive); s.in.grip[0]=s.in.grip[1]=true; s.step(50);
    CHECK(s.out.swingActive); s.release(); CHECK(!s.out.swingThrown);
}
TEST(swing_chain_one_hand_transfer_does_not_aim_from_free_hand_at_waist) {
    SwingScene s(5.28); s.in.grip[1]=false; s.in.hand[1].p.y=1; s.step(30);
    s.thrust(); s.release(); CHECK(s.out.swingThrown); CHECK(s.catchNext());
}
TEST(swing_chain_debounce_hand_motion_does_not_rewrite_launch_intent) {
    SwingScene still(5.28),moving(5.28);
    still.thrust(); moving.thrust();
    still.release(); CHECK(still.out.swingThrown);
    moving.in.grip[0]=moving.in.grip[1]=false;
    moving.step(); // момент отпускания: исходная поза та же, что в контроле
    for(int k=0;k<20 && !moving.out.swingReleased;++k) {
        moving.in.hand[0].p.y-=.04f;moving.in.hand[1].p.y-=.04f;moving.step();
    }
    CHECK(moving.out.swingThrown);
    CHECK_NEAR(moving.out.vel.x,still.out.vel.x,.02);
    CHECK_NEAR(moving.out.vel.y,still.out.vel.y,.02);
    CHECK_NEAR(moving.out.vel.z,still.out.vel.z,.02);
    moving.in.hand[0].p.y=moving.in.hand[1].p.y=2;
    CHECK(moving.catchNext()); // поднятые для следующего хвата руки не перелетают ось
}
