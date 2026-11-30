#include "harness.hpp"
#include "../core/drive_core.hpp"
using namespace mevr;
namespace {
DriveIn Idle() {
    DriveIn in; in.head.p = {0, 1.7f, 0}; in.head.q = {0, 0, 0, 1};
    in.hand[0].p = {-0.25f, 1.2f, -0.3f}; in.hand[1].p = {0.25f, 1.2f, -0.3f};
    in.hand[0].q = in.hand[1].q = {0, 0, 0, 1};
    return in;
}
DriveObs ObsOf(const DriveOut& o) { DriveObs b; b.valid = true; b.x = o.feet.x; b.feet = o.feet.y; b.z = o.feet.z; b.vx = o.vel.x; b.vy = o.vel.y; b.vz = o.vel.z; return b; }
struct Sim {
    trav::World w; trav::BoxWorld bw{&w}; DriveCore core{&bw}; DriveObs obs; DriveOut out;
    Sim() { obs.valid = true; obs.x = 0; obs.feet = 0; obs.z = 0; }
    void Run(const DriveIn& in, int n) { for (int i = 0; i < n; ++i) { out = core.step(in, obs); obs = ObsOf(out); } }
};
}
TEST(drive_core_bad_required_pose_is_rejected_without_poisoning_rig) {
    for(int phase=0;phase<3;++phase)for(int fault=0;fault<12;++fault){
        Sim s;auto good=Idle();if(phase){s.Run(good,5);if(phase==2)s.core.Reset();}
        auto bad=good;auto obs=s.obs;
        if(fault==0)bad.head.p.x=NAN;if(fault==1)bad.head.p.y=INFINITY;
        if(fault==2)bad.head.q.x=NAN;if(fault==3)bad.head.q={0,0,0,0};
        if(fault==4)bad.dt=INFINITY;if(fault==5)bad.yShift=NAN;
        if(fault==6)obs.x=NAN;if(fault==7)obs.feet=INFINITY;if(fault==8)obs.vx=NAN;
        if(fault==9){obs.headingValid=true;obs.hx=NAN;}
        if(fault==10)bad.head.q={0,0,0,.5f};if(fault==11)bad.head.q={0,0,0,2};
        const auto rejected=s.core.step(bad,obs);CHECK(!rejected.active);
        const auto recovered=s.core.step(good,s.obs);CHECK(recovered.active);
        CHECK(std::isfinite(recovered.rigOrigin.x));CHECK(std::isfinite(recovered.rigOrigin.y));CHECK(std::isfinite(recovered.rigOrigin.z));
        CHECK(std::isfinite(recovered.yaw));CHECK(std::isfinite(recovered.feet.x));CHECK(std::isfinite(recovered.feet.y));CHECK(std::isfinite(recovered.feet.z));
    }
}
TEST(drive_visual_hands_share_camera_rig_during_smoothed_step) {
    Sim s;s.w.boxes.push_back({{-2,0,-2},{2,.20,-1}});
    auto in=Idle();s.Run(in,10);in.stickL[1]=1;
    double maxError=0;bool stepped=false;
    for(int tick=0;tick<110;++tick) {
        s.Run(in,1);stepped=stepped||s.out.feet.y>.1;
        const double c=std::cos(s.out.yaw),sn=std::sin(s.out.yaw);
        for(int h=0;h<2;++h) {
            const auto p=in.hand[h].p;const auto actual=s.core.handWorld[h];
            const double x=s.out.rigOrigin.x+c*p.x-sn*p.z;
            const double y=s.out.rigOrigin.y+p.y;
            const double z=s.out.rigOrigin.z+sn*p.x+c*p.z;
            maxError=std::max(maxError,std::sqrt((actual.x-x)*(actual.x-x)+(actual.y-y)*(actual.y-y)+(actual.z-z)*(actual.z-z)));
        }
    }
    CHECK(stepped);CHECK_NEAR(maxError,0,1e-5);
}
TEST(drive_core_stick_forward_walks_at_3_mps_along_head_facing) {
    Sim s; DriveIn in = Idle(); in.stickL[1] = 1;
    s.Run(in, 72 * 2);
    const double v = std::hypot(s.out.vel.x, s.out.vel.z);
    CHECK_NEAR(v, 3.0, 0.1);
    CHECK(s.out.feet.z < -4.0);                 // вперёд = −Z
    CHECK_NEAR(s.out.feet.x, 0.0, 0.01);
    CHECK(s.out.grounded);
}
TEST(drive_core_arm_swing_runs_up_to_7_mps) {
    Sim s; DriveIn in = Idle(); in.stickL[1] = 1; in.runIntensity = 1;
    s.Run(in, 72 * 4);
    CHECK_NEAR(std::hypot(s.out.vel.x, s.out.vel.z), 7.0, 0.3);
}
TEST(drive_core_wall_stops_body) {
    Sim s; s.w.boxes.push_back({{-5, 0, -12}, {5, 3, -11}});
    DriveIn in = Idle(); in.stickL[1] = 1; in.runIntensity = 1;
    s.Run(in, 72 * 6);
    CHECK(s.out.feet.z > -11.0 + 0.2);          // капсула r≈0.3 не проходит стену
    CHECK(s.out.feet.z < -9.5);
}
TEST(drive_core_jump_leaves_ground_and_lands) {
    Sim s; DriveIn in = Idle(); s.Run(in, 10);
    in.jump = true; s.Run(in, 1); in.jump = false;
    double peak = 0; bool air = false;
    for (int i = 0; i < 72 * 2; ++i) { s.Run(in, 1); peak = std::fmax(peak, s.out.feet.y); if (!s.out.grounded) air = true; }
    CHECK(air); CHECK(peak > 0.3); CHECK(s.out.grounded); CHECK_NEAR(s.out.feet.y, 0.0, 0.02);
}
TEST(drive_core_physical_head_step_moves_body_and_keeps_camera_on_body) {
    Sim s; DriveIn in = Idle(); s.Run(in, 5);
    for (int i = 0; i < 72; ++i) { in.head.p.x = 1.0f * (i + 1) / 72.0f; in.hand[0].p.x = in.head.p.x - 0.25f; in.hand[1].p.x = in.head.p.x + 0.25f; s.Run(in, 1); }
    CHECK_NEAR(s.out.feet.x, 1.0, 0.05);
    // глаз = R·head + rigOrigin должен стоять над телом
    const double ex = in.head.p.x + s.out.rigOrigin.x;
    CHECK_NEAR(ex, s.out.feet.x, 0.05);
}
TEST(drive_core_snap_turn_rotates_rig_and_keeps_head_in_place) {
    Sim s; DriveIn in = Idle(); in.head.p = {0.3f, 1.7f, 0.2f}; in.hand[0].p = {0.05f, 1.2f, -0.1f}; in.hand[1].p = {0.55f, 1.2f, -0.1f};
    s.Run(in, 20);
    const double ex0 = in.head.p.x * std::cos(s.out.yaw) - in.head.p.z * std::sin(s.out.yaw) + s.out.rigOrigin.x;
    const double ez0 = in.head.p.x * std::sin(s.out.yaw) + in.head.p.z * std::cos(s.out.yaw) + s.out.rigOrigin.z;
    in.stickR[0] = 1.0f; s.Run(in, 2); in.stickR[0] = 0; s.Run(in, 20);
    CHECK(std::fabs(s.out.yaw) > 0.4);          // ≈30°
    const double ex1 = in.head.p.x * std::cos(s.out.yaw) - in.head.p.z * std::sin(s.out.yaw) + s.out.rigOrigin.x;
    const double ez1 = in.head.p.x * std::sin(s.out.yaw) + in.head.p.z * std::cos(s.out.yaw) + s.out.rigOrigin.z;
    // Камера впереди капсулы на bodyBack вдоль курса: при повороте она обходит капсулу по дуге (как голова вокруг тела) — смещение не больше хорды дуги.
    const double tol = 2.0 * s.core.bodyBack * std::sin(std::fabs(s.out.yaw) / 2.0) + 0.02;
    CHECK_NEAR(ex1, ex0, tol); CHECK_NEAR(ez1, ez0, tol);
}
TEST(drive_core_turn_mode_change_waits_for_stick_release) {
    Sim s; auto in=Idle(); s.Run(in, 5);
    in.stickR[0]=1; s.Run(in,1); const double before=s.out.yaw;
    s.core.ApplyTurnProfile("turn.smooth = true\nturn.smoothSpeedDeg = 180\n");
    s.Run(in,5); CHECK_NEAR(s.out.yaw,before,1e-6);
    in.stickR[0]=0; s.Run(in,1);
    in.stickR[0]=1; s.Run(in,15); CHECK(std::fabs(s.out.yaw-before)>.05);
}
TEST(drive_core_masked_menu_stick_does_not_count_as_release) {
    Sim s; auto in=Idle(); s.Run(in,5);
    s.core.ApplyTurnProfile("turn.smooth = true\nturn.smoothSpeedDeg = 180\n");
    in.turnInputFrozen = true; s.Run(in,5);
    in.turnInputFrozen = false; in.stickR[0] = 1; const double before=s.out.yaw;
    s.Run(in,15); CHECK_NEAR(s.out.yaw,before,1e-6);
    in.stickR[0]=0; s.Run(in,1); in.stickR[0]=1; s.Run(in,15);
    CHECK(std::fabs(s.out.yaw-before)>.05);
}
TEST(drive_core_freezing_input_stops_smooth_turn_and_requires_release) {
    Sim s; auto in=Idle(); s.Run(in,5);
    s.core.ApplyTurnProfile("turn.smooth = true\n"); s.Run(in,1);
    in.stickR[0]=1; s.Run(in,15); const double before=s.out.yaw;
    in.turnInputFrozen=true; in.stickR[0]=0; s.Run(in,10);
    CHECK_NEAR(s.out.yaw,before,1e-6);
    in.turnInputFrozen=false; in.stickR[0]=1; s.Run(in,10);
    CHECK_NEAR(s.out.yaw,before,1e-6);
    in.stickR[0]=0; s.Run(in,1); in.stickR[0]=1; s.Run(in,15);
    CHECK(std::fabs(s.out.yaw-before)>.02);
}
TEST(drive_core_body_back_offsets_camera_forward_of_capsule_and_catches_up_slowly) {
    Sim s; DriveIn in = Idle(); in.head.p = {0, 1.7f, 0}; s.Run(in, 10);
    const double fx = -std::sin(s.out.yaw), fz = -std::cos(s.out.yaw);   // курс головы по умолчанию (−Z STAGE) в мире рига
    const double fwd = (in.head.p.x * std::cos(s.out.yaw) - in.head.p.z * std::sin(s.out.yaw) + s.out.rigOrigin.x - s.out.feet.x) * fx +
                       (in.head.p.x * std::sin(s.out.yaw) + in.head.p.z * std::cos(s.out.yaw) + s.out.rigOrigin.z - s.out.feet.z) * fz;
    CHECK_NEAR(fwd, s.core.bodyBack, 0.02);   // камера впереди капсулы на bodyBack
    Sim z; z.core.bodyBack = 0; z.Run(in, 10);
    const double fwd0 = (in.head.p.x * std::cos(z.out.yaw) - in.head.p.z * std::sin(z.out.yaw) + z.out.rigOrigin.x - z.out.feet.x) * fx +
                        (in.head.p.x * std::sin(z.out.yaw) + in.head.p.z * std::cos(z.out.yaw) + z.out.rigOrigin.z - z.out.feet.z) * fz;
    CHECK_NEAR(fwd0, 0.0, 0.02);
}
TEST(drive_core_turned_rig_walks_where_head_looks) {
    Sim s; DriveIn in = Idle(); s.Run(in, 5);
    in.stickR[0] = 1.0f; s.Run(in, 2); in.stickR[0] = 0; s.Run(in, 10);
    const double yaw = s.out.yaw; CHECK(std::fabs(yaw) > 0.4);
    in.stickL[1] = 1; s.Run(in, 72);
    // голова смотрит в −Z комнаты; в мире это (sin yaw, −cos yaw)
    const double dx = s.out.feet.x, dz = s.out.feet.z, l = std::hypot(dx, dz);
    CHECK(l > 2.0);
    CHECK_NEAR(dx / l, std::sin(yaw), 0.05); CHECK_NEAR(dz / l, -std::cos(yaw), 0.05);
}
TEST(drive_core_pawn_blocked_by_game_wall_does_not_detach_from_body) {
    Sim s; DriveIn in = Idle(); in.stickL[1] = 1; in.runIntensity = 1;
    for (int i = 0; i < 72 * 5; ++i) {
        s.out = s.core.step(in, s.obs);
        DriveObs b = ObsOf(s.out);
        if (b.z < -6.0) { b.z = -6.0; b.vz = 0; }   // стена только в ME (Traversal о ней не знает)
        s.obs = b;
    }
    CHECK(s.core.resets > 0);
    CHECK(s.out.feet.z > -6.8);                    // тело не ушло за стену дальше порога расхождения
    const double ex = in.head.p.x + s.out.rigOrigin.x, ez = in.head.p.z + s.out.rigOrigin.z;
    CHECK_NEAR(ex, s.out.feet.x, 0.3); CHECK_NEAR(ez, s.out.feet.z, 0.3);
}
TEST(drive_core_persistent_small_lag_resets_body_to_pawn) {
    // 17.10: застревание «между двух объектов»: pawn не доходит до цели на 0.5 м (< divergeReset 0.75) и так стоит — тело должно вернуться к факту
    Sim s; DriveIn in = Idle(); s.Run(in, 5);
    for (int i = 0; i < 72; ++i) { s.out = s.core.step(in, s.obs); s.obs = ObsOf(s.out); s.obs.feet -= 0.5; }
    CHECK(s.core.resets > 0);
}
TEST(drive_core_takeover_aligns_head_gaze_with_game_heading) {
    Sim s; s.obs.headingValid = true; s.obs.hx = 1; s.obs.hz = 0;   // игра смотрит в +X мира Traversal
    DriveIn in = Idle(); in.stickL[1] = 1;
    s.Run(in, 72);
    CHECK(s.out.feet.x > 1.0);                 // пошли вдоль курса игры
    CHECK_NEAR(s.out.feet.z, 0.0, 0.05);
}
TEST(drive_core_puppet_feet_follow_capsule_bottom_in_slide_not_standing_base) {
    Sim s; DriveIn in = Idle(); in.stickL[1] = 1; in.runIntensity = 1;
    s.Run(in, 72 * 3);                                  // разбег
    double minFeet = 1e9; bool slid = false;
    in.crouchBtn = true; s.Run(in, 1); in.crouchBtn = false;
    for (int i = 0; i < 72; ++i) { s.Run(in, 1); if (s.core.trv().mode() == trav::Traversal::Mode::Slide) { slid = true; minFeet = std::fmin(minFeet, s.out.feet.y); } }
    CHECK(slid);
    CHECK(minFeet > -0.02);                             // марионетка не уходит в пол: низ цилиндра = низ капсулы подката
}
TEST(drive_core_local_space_shift_keeps_standing_and_camera_height) {
    Sim s; DriveIn in = Idle(); in.yShift = 1.6;
    in.head.p.y = 0.1f; in.hand[0].p.y = in.hand[1].p.y = -0.4f;     // LOCAL: начало координат на уровне глаз, пол на −1.6
    s.Run(in, 72);
    CHECK(s.out.grounded); CHECK_NEAR(s.out.feet.y, 0.0, 0.02);
    CHECK_NEAR(in.head.p.y + s.out.rigOrigin.y, 1.7, 0.1);           // глаз в мире над полом на рост головы
}
TEST(drive_core_dynamic_hook_grabs_surface_under_aimed_hand) {
    Sim s; s.w.boxes.push_back({{-5, 0, -14}, {5, 10, -13}});
    s.core.dynamicHooks = true;
    DriveIn in = Idle(); in.handOk[1] = true;
    in.aim[1] = {0.f, 0.12f, -1.f}; in.trigger[1] = true;
    s.Run(in, 20);
    bool hooked = s.core.trv().hookState() != trav::Traversal::HookState::Idle;
    for (int i = 0; i < 30 && !hooked; ++i) { s.Run(in, 1); hooked = s.core.trv().hookState() != trav::Traversal::HookState::Idle; }
    CHECK(hooked);
    // без включения dynamicHooks хук не стартует (как раньше)
    Sim s2; s2.w.boxes.push_back({{-5, 0, -14}, {5, 10, -13}});
    s2.Run(in, 40);
    CHECK(s2.core.trv().hookState() == trav::Traversal::HookState::Idle);
}
TEST(drive_core_shoulder_world_is_below_head_and_symmetric) {
    Sim s; auto in = Idle(); in.handOk[0] = in.handOk[1] = true; s.Run(in, 5);
    CHECK(s.core.shoulderWorldOk[0]); CHECK(s.core.shoulderWorldOk[1]);
    const trav::V3 &l = s.core.shoulderWorld[0], &r = s.core.shoulderWorld[1];
    CHECK_NEAR(std::hypot(r.x - l.x, r.z - l.z), 0.36, 1e-3);   // ширина плеч
    CHECK_NEAR(r.y, l.y, 1e-6);
    // выше кистей (1.2 м над ногами при росте 1.7), но ниже головы на 0.20 м
    const double headY = s.core.trv().baseY() + in.head.p.y;
    CHECK_NEAR(l.y, headY - 0.20, 1e-3);
    // голова смотрит вперёд (−Z Traversal): плечи на 10 см позади головы, т.е. z больше
    CHECK(l.z > s.core.trv().body.z + 0.05);
}
TEST(drive_running_with_crouch_signal_is_limited_until_signal_releases){
    Sim s;auto in=Idle();s.Run(in,20);in.head.p.y=1.4f;in.crouchBtn=true;s.Run(in,20);
    in.stickL[1]=1;in.runIntensity=1;s.Run(in,72*5);
    CHECK(s.out.grounded);CHECK(!s.core.trv().body.climbing);CHECK(!s.core.trv().ownsVelocity());
    const double slow=std::hypot(s.out.vel.x,s.out.vel.z);CHECK_NEAR(slow,3.6,.05);
    in.crouchBtn=false;in.head.p.y=1.7f;s.Run(in,72*2);
    const double fast=std::hypot(s.out.vel.x,s.out.vel.z);CHECK_NEAR(fast,7.2,.05);
    std::printf("POST_CLIMB_RUN crouch_signal=%.3f released=%.3f\n",slow,fast);
}
TEST(drive_balance_rail_entry_does_not_teleport_and_lateral_room_motion_becomes_lean) {
    Sim s;s.w.boxes.push_back({{-6,-1,-20},{6,0,6}});
    s.core.rail.Set(0,0,0,-1,-1,10,0);                 // ось вдоль -z, +n = +x
    auto in=Idle();s.Run(in,20);
    CHECK(s.out.balActive);
    const double x0=s.out.feet.x,z0=s.out.feet.z;
    in.head.p.x+=0.3f;in.hand[0].p.x+=0.3f;in.hand[1].p.x+=0.3f;                      // комната: шаг в сторону на 30 см
    s.Run(in,30);
    CHECK(std::fabs(s.out.feet.x-x0)<0.08);CHECK(std::fabs(s.out.feet.z-z0)<0.08);   // тело на рельсе
    CHECK(s.out.balControl>0.5);                                                       // сдвиг +n = жест вправо по рельсе
    CHECK(s.out.balBF>0.0);                                                            // и модель его почувствовала
    in.head.p.x-=0.3f;in.hand[0].p.x-=0.3f;in.hand[1].p.x-=0.3f;s.Run(in,10);
    CHECK(std::fabs(s.out.feet.x-x0)<0.08);
}
TEST(drive_balance_rail_off_when_unset_or_off_beam_height) {
    Sim a;a.w.boxes.push_back({{-6,-1,-20},{6,0,6}});auto in=Idle();a.Run(in,20);CHECK(!a.out.balActive);   // рельса не задана
    Sim b;b.w.boxes.push_back({{-6,-1,-20},{6,0,6}});b.core.rail.Set(0,0,0,-1,-1,10,3.0);b.Run(in,20);CHECK(!b.out.balActive);   // высота пола не та
}
TEST(drive_swing_bar_grab_hangs_body_below_bar_and_release_detaches) {
    Sim s;s.core.swingBars.resize(1);s.core.swingBars[0].Set(0,-0.3,1,0,-2,2,2.0);   // ось вдоль x на высоте 2 м, размах вдоль z
    auto in=Idle();in.hand[0].p={-0.25f,2.0f,-0.3f};in.hand[1].p={0.25f,2.0f,-0.3f};s.Run(in,2);CHECK(!s.out.swingActive);   // без хвата ничего
    in.grip[0]=in.grip[1]=true;bool entered=false;for(int k=0;k<6;++k){s.Run(in,1);entered|=s.out.swingEntered;}
    CHECK(entered);CHECK(s.out.swingActive);
    double minC=1e9,maxC=-1e9;for(int k=0;k<72;++k){s.Run(in,1);minC=std::min(minC,s.out.feet.y);maxC=std::max(maxC,s.out.feet.y);CHECK(s.out.swingActive);CHECK(!s.out.grounded);}
    CHECK(maxC<2.0-0.9);                                                                 // ступни ниже оси хвата (центр висит ниже перекладины)
    in.grip[0]=in.grip[1]=false;bool rel=false;for(int k=0;k<20&&!rel;++k){s.Run(in,1);rel|=s.out.swingReleased;}
    CHECK(rel);CHECK(!s.out.swingActive);
    Sim t;t.core.swingBars.resize(1);t.core.swingBars[0].Set(0,-0.3,1,0,-2,2,2.0);t.core.swingOff=true;auto i2=Idle();i2.hand[0].p={-0.25f,2.0f,-0.3f};i2.hand[1].p={0.25f,2.0f,-0.3f};i2.grip[0]=i2.grip[1]=true;t.Run(i2,10);CHECK(!t.out.swingActive);   // выключатель
}
TEST(zip_ride_puts_eyes_below_rope_regardless_of_hand_reach) {   // 26.11 HMD: «держусь за зиплайн, который делает меня выше, чем надо»
    for (float hy : {1.9f, 2.3f}) {
        Sim s; s.core.zipLines.resize(1); s.core.zipLines[0].Set({{0,hy+0.1,-0.3},{0,hy-0.4,-0.3-40},{0,hy-0.9,-0.3-80}});   // трос у кисти, падает 1 м на 80 м
        auto in = Idle(); in.hand[0].p = {-0.25f, hy, -0.3f}; in.hand[1].p = {0.25f, hy, -0.3f}; s.Run(in, 2);
        in.grip[0] = in.grip[1] = true; for (int k = 0; k < 6; ++k) s.Run(in, 1); CHECK(s.out.zipActive);
        s.Run(in, 72); CHECK(s.out.zipActive);
        // ноги (пол трекинга) = высота троса под телом минус физическая высота кисти: кисть оказывается на тросе
        const double ropeY = hy + 0.1 - 0.0125 * (-s.out.feet.z - 0.3);
        CHECK_NEAR(s.out.feet.y + 1.7, ropeY - s.core.zipParams.eyeBelow, 0.12);   // глаза на eyeBelow под тросом при любой дотяжке
    }
}
TEST(drive_zipline_grab_rides_under_cable_and_releases_with_speed) {
    Sim s;s.core.zipLines.resize(1);s.core.zipLines[0].Set({{0,3.0,-0.3},{0,2.0,-0.3-40},{0,1.0,-0.3-80}});   // трос вдоль -z (взгляд Idle по -z), падает с 3 до 1 м
    auto in=Idle();in.hand[0].p={-0.25f,2.9f,-0.3f};in.hand[1].p={0.25f,2.9f,-0.3f};s.Run(in,2);CHECK(!s.out.zipActive);
    in.grip[0]=in.grip[1]=true;bool entered=false;for(int k=0;k<6;++k){s.Run(in,1);entered|=s.out.zipEntered;}CHECK(entered);CHECK(s.out.zipActive);
    const double z0=s.out.feet.z;s.Run(in,72);CHECK(s.out.zipActive);CHECK(s.out.feet.z<z0-2.5);CHECK(s.out.vel.z<-3.0);CHECK(s.out.feet.y<3.0-0.9);   // едет вперёд ≥3 м/с, под тросом
    in.grip[0]=in.grip[1]=false;bool rel=false;for(int k=0;k<40&&!rel;++k){s.Run(in,1);rel|=s.out.zipReleased;}CHECK(rel);CHECK(!s.out.zipActive);
    Sim t;t.core.zipLines.resize(1);t.core.zipLines[0].Set({{0,3.0,-0.3},{0,1.0,-80}});t.core.zipOff=true;auto i2=Idle();i2.hand[0].p={-0.25f,2.9f,-0.3f};i2.hand[1].p={0.25f,2.9f,-0.3f};i2.grip[0]=i2.grip[1]=true;t.Run(i2,10);CHECK(!t.out.zipActive);
}
TEST(drive_zipline_grab_covers_short_miss_below_cable_stormdrain) {
    // 17.11 Stormdrain_p: [zip-отказ] рука=0 до троса 0.44 м при допуске 0.35 (причина 1 «далеко») — прыжок v=4.2, грип зажат,
    // кисть прошла в 0.44 м от линии троса (SplineLocations+visUp) и не села. Допуск хвата должен покрывать такой промах.
    Sim s; s.core.zipLines.resize(1); s.core.zipLines[0].Set({{0,3.0,-0.3},{0,2.9,-20.3},{0,2.8,-40.3}});   // трос вдоль -z, слегка спадает
    auto in = Idle(); in.hand[0].p = {-0.60f,1.00f,-0.30f}; in.hand[1].p = {0.00f,2.56f,-0.30f};      // рука 1: 0.44 м под тросом, рука 0 низко/в стороне
    s.Run(in, 2); CHECK(!s.out.zipActive);
    in.grip[0] = in.grip[1] = true; bool entered = false;
    for (int k = 0; k < 6; ++k) { s.Run(in, 1); entered |= s.out.zipEntered; }
    CHECK(entered); CHECK(s.out.zipActive);
    s.Run(in, 72); CHECK(s.out.zipActive); CHECK(s.out.feet.z < -2.5);   // едет по тросу
}
TEST(drive_zipline_survives_short_grip_dropout_and_reports_reason) {
    Sim s;s.core.zipLines.resize(1);s.core.zipLines[0].Set({{0,3.0,-0.3},{0,2.0,-0.3-40},{0,1.0,-0.3-80}});
    auto in=Idle();in.hand[0].p={-0.25f,2.9f,-0.3f};in.hand[1].p={0.25f,2.9f,-0.3f};in.grip[0]=in.grip[1]=true;s.Run(in,6);CHECK(s.out.zipActive);
    in.grip[0]=in.grip[1]=false;s.Run(in,5);CHECK(s.out.zipActive);   // провал грипа ~0.07 с (1–5 тиков) не срывает с троса (допуск gripGrace 0.35 с)
    in.grip[0]=in.grip[1]=true;double dip=0;for(int k=0;k<3;++k){s.Run(in,1);dip=std::max(dip,s.out.zipDip);}CHECK(s.out.zipActive);CHECK(dip>0.05&&dip<0.1);
    in.grip[0]=in.grip[1]=false;bool rel=false;int why=0;for(int k=0;k<60&&!rel;++k){s.Run(in,1);rel|=s.out.zipReleased;if(rel)why=s.out.zipWhy;}CHECK(rel);CHECK(why==1);   // настоящее отпускание всё равно срывает
}
TEST(drive_zipline_midcourse_grip_noise_dip_03s_does_not_dump_rider) {
    // 25.11 Edge_p 523.875: «[zip] отпуск: причина=грип потерян» за ~3 м до посадки — допуска 0.1 с хватало
    // на шумовые провалы грипа 0.2–0.45 с, и едущего срывало с троса без явного отпускания. Езда «липкая»:
    // провал 0.31 с (< gripGrace 0.35) переживается, срыв — только по явному отпусканию (дольше допуска) или концу троса.
    Sim s;s.core.zipLines.resize(1);s.core.zipLines[0].Set({{0,3.0,-0.3},{0,2.0,-0.3-40},{0,1.0,-0.3-80}});
    auto in=Idle();in.hand[0].p={-0.25f,2.9f,-0.3f};in.hand[1].p={0.25f,2.9f,-0.3f};in.grip[0]=in.grip[1]=true;
    s.Run(in,6);CHECK(s.out.zipActive);CHECK(s.core.gripRideHold());   // едущий трос — рука защищена от срыва подбором оружия
    in.grip[0]=in.grip[1]=false;for(int k=0;k<22;++k){s.Run(in,1);CHECK(s.out.zipActive);}   // 22 тика = 0.31 с — не срыв
    in.grip[0]=in.grip[1]=true;double dip=0;for(int k=0;k<3;++k){s.Run(in,1);dip=std::max(dip,s.out.zipDip);}
    CHECK(s.out.zipActive);CHECK(dip>0.25);                            // провал пережит и доложен
    in.grip[0]=in.grip[1]=false;bool rel=false;int why=0,ticks=0;
    for(int k=0;k<60&&!rel;++k){s.Run(in,1);ticks=k+1;rel|=s.out.zipReleased;if(rel)why=s.out.zipWhy;}
    CHECK(rel);CHECK(!s.out.zipActive);CHECK(why==1);CHECK(ticks*in.dt>s.core.zipParams.gripGrace*0.8);   // отпускание срывает, но не мгновенно — держится до допуска
}
TEST(drive_zipline_hang_depth_is_zip_hang_not_hand_reach) {
    // 25.11: «я опять ниже, чем нужно» (Edge_p и другие) — глубина подвеса шла от кисти относительно головы
    // (физическая дотяжка игрока: хват кистью ~2.0 м при поджатой капсуле вешал центр на ~1.65 под тросом, голова ниже троса).
    // Теперь база тела всегда на ZipParams.hang под тросом (= нативный подвес: центр 0.90 при hh 0.35), голова на трос+0.45 —
    // одинаковая правильная поза езды на всех тросах, независимая от поджатия и дотяжки; кисть всё равно прицеплена к тросу при рендере.
    Sim a;a.core.zipLines.resize(1);a.core.zipLines[0].Set({{0,3.0,-0.3},{0,2.0,-0.3-40},{0,1.0,-0.3-80}});
    auto inA=Idle();inA.hand[0].p={-0.25f,2.90f,-0.3f};inA.hand[1].p={0.25f,2.90f,-0.3f};inA.grip[0]=inA.grip[1]=true;
    a.Run(inA,40);CHECK(a.out.zipActive);
    Sim b;b.core.zipLines.resize(1);b.core.zipLines[0].Set({{0,3.0,-0.3},{0,2.0,-0.3-40},{0,1.0,-0.3-80}});
    auto inB=Idle();inB.hand[0].p={-0.25f,2.55f,-0.3f};inB.hand[1].p={0.25f,2.55f,-0.3f};inB.grip[0]=inB.grip[1]=true;
    b.Run(inB,40);CHECK(b.out.zipActive);
    for (const Sim* s : {&a,&b}) {   // база тела (низ капсулы) на трос-hang независимо от hh; трос слегка спадает: y по текущему z
        const double cableY = 3.0 + (2.0-3.0)*((s->out.feet.z+0.3)/-40.0);
        CHECK_NEAR(s->out.cy - s->out.hh, cableY - (1.7 + s->core.zipParams.eyeBelow), 0.03);
    }
    CHECK_NEAR(a.out.cy, b.out.cy, 0.02);   // поза не зависит от того, насколько высоко игрок дотянулся
    CHECK_NEAR(a.out.feet.y, b.out.feet.y, 0.02);
}
TEST(drive_view_roll_is_balance_roll_plus_traversal_roll_and_zero_when_idle) {
    Sim s;auto in=Idle();s.Run(in,30);CHECK(std::fabs(s.out.viewRoll)<1e-9);CHECK(std::fabs(s.out.viewRoll-(s.out.balRoll+s.core.trv().roll()))<1e-12);
}
TEST(drive_zipline_sways_by_view_roll_around_hand_and_keeps_hands_on_cable) {
    Sim s;s.core.zipLines.resize(1);s.core.zipLines[0].Set({{0,3.0,-0.3},{0,2.0,-0.3-40},{0,1.0,-0.3-80}});
    auto in=Idle();in.hand[0].p={-0.25f,2.9f,-0.3f};in.hand[1].p={0.25f,2.9f,-0.3f};in.grip[0]=in.grip[1]=true;s.Run(in,6);CHECK(s.out.zipActive);
    double mx=0;double dev=0;for(int k=0;k<72*6;++k){s.Run(in,1);mx=std::max(mx,std::fabs(s.out.viewRoll));}
    CHECK(mx>0.03);CHECK(mx<0.35);   // качает кренем вида (кручение вокруг руки)
    in.grip[0]=in.grip[1]=false;for(int k=0;k<45;++k)s.Run(in,1);CHECK(!s.out.zipActive);CHECK(std::fabs(s.out.viewRoll)<1e-6);(void)dev;   // после схода крена нет
}
namespace {
// Хват троса вытянутой вбок рукой (тело в 0.8 м от троса по горизонтали): тело не прыгает в кадр хвата, отрисованная кисть (цель ИК рук) на тросе.
// 25.11: тело едет на нативном подвесе (база на hang под тросом, голова выше троса), кисть прицепляется к тросу снапом handWorld —
// поэтому «кисть на тросе» проверяем по handWorld (ИК-цель), а не по сырой руке: физическая дотяжка игрока выше/ниже троса на позу езды не влияет.
// Трос строится по направлению реального троса (dx,dy,dz) и его длине, проходит через точку кисти; игрок стоит в нуле лицом по -z.
// Высота троса над горизонтальной позицией кисти: кисть едет по горизонтальной трассе троса, вертикальную проекцию берём в плане (x,z) —
// сырой Nearest на крутых тросах уезжает по склону (25.11, проверка подвеса).
double ZipCableYUnderHand(const ZipLine& z, double handX, double handZ) {
    double bestD2 = 1e30, bestY = 0;
    for (size_t i = 1; i < z.p.size(); ++i) {
        const double ax = z.p[i - 1].x, az = z.p[i - 1].z, bx = z.p[i].x - ax, bz = z.p[i].z - az;
        const double l2 = bx * bx + bz * bz;
        double t = l2 > 1e-12 ? ((handX - ax) * bx + (handZ - az) * bz) / l2 : 0.0; t = std::clamp(t, 0.0, 1.0);
        const double dx = handX - ax - bx * t, dz = handZ - az - bz * t, d2 = dx * dx + dz * dz;
        if (d2 < bestD2) { bestD2 = d2; bestY = z.p[i - 1].y + (z.p[i].y - z.p[i - 1].y) * t; }
    }
    return bestY;
}
void ZipGrabNoDoubleShift(double dx, double dy, double dz, double len) {
    const double l = std::sqrt(dx * dx + dy * dy + dz * dz); dx /= l; dy /= l; dz /= l;
    const double px = 0.8, py = 2.3, pz = -0.3, a = len * 0.1, b = len * 0.9;
    Sim s; s.core.zipLines.resize(1); s.core.zipLines[0].Set({{px - dx * a, py - dy * a, pz - dz * a}, {px + dx * b, py + dy * b, pz + dz * b}});
    auto in = Idle(); in.hand[1].p = {(float)px, (float)py, (float)pz}; s.Run(in, 10); CHECK(!s.out.zipActive);
    in.grip[1] = true; bool entered = false; int since = 0; double jump = 0, devMax = 0, devLate = 0;
    for (int k = 0; k < 60; ++k) {
        const auto f0 = s.out.feet; s.Run(in, 1); if (s.out.zipEntered) entered = true; if (!entered) continue;
        jump = std::max(jump, std::sqrt(std::pow(s.out.feet.x - f0.x, 2) + std::pow(s.out.feet.y - f0.y, 2) + std::pow(s.out.feet.z - f0.z, 2)));
        double d = 0; s.core.zipLines[0].Nearest(s.core.handWorld[1].x, s.core.handWorld[1].y, s.core.handWorld[1].z, &d);
        devMax = std::max(devMax, d); if (since >= 22) devLate = std::max(devLate, d); ++since; }
    CHECK(entered); CHECK(s.out.zipActive);
    CHECK(jump < 0.12);                              // за один кадр тело не уходит дальше 12 см (двойной сдвиг давал ~0.7 м)
    CHECK(devMax <= s.core.zipParams.grab + 0.05);   // отрисованная кисть (ИК-цель) не дальше допуска хвата ни в один кадр
    CHECK(devLate < 0.06);                           // через 0.3 с отрисованная кисть на тросе
    const double cableY = ZipCableYUnderHand(s.core.zipLines[0], s.out.feet.x + (in.hand[1].p.x - in.head.p.x), s.out.feet.z + (in.hand[1].p.z - in.head.p.z));
    CHECK_NEAR(s.out.cy - s.out.hh, cableY - (1.7 + s.core.zipParams.eyeBelow), 0.08);   // база тела на hang под тросом (нативная поза езды)
}
}
// Жалоба 14.11 (Edge_p): «я на 0.5-1 м ниже троса»; 25.11: «я опять ниже, чем нужно». ВИДИМАЯ кисть — цель ИК рук
// (handWorld, прицепленная к тросу снапом при езде) должна лежать на тросе при любой дотяжке, а поза тела — нативный подвес:
// база на hang под тросом, голова выше троса. Трос крутой, как на Edge_p.
namespace {
double ZipVisibleHandOff(DriveCore& c, int h) { double d = 0; c.zipLines[0].Nearest(c.handWorld[h].x, c.handWorld[h].y, c.handWorld[h].z, &d); return d; }
}
TEST(drive_zipline_visible_hand_stays_on_steep_cable_with_hand_below_head) {
    Sim s; s.obs.feet = 60; s.core.zipLines.resize(1); s.core.zipLines[0].Set({{0.25, 61.6 + 0.3 * 0.8, 0.0}, {0.25, 61.6 - 40 * 0.8, -40.3}});   // наклон 0.8, проходит через кисть (0.25,1.6,-0.3); сцена на высоте 60 м — неявный пол y=0 не мешает спуску
    auto in = Idle(); in.hand[1].p = {0.25f, 1.6f, -0.3f}; s.Run(in, 1); in.grip[1] = true; s.Run(in, 8); CHECK(s.out.zipActive);
    s.Run(in, 72); CHECK(s.out.zipActive); double worst = 0; for (int k = 0; k < 36; ++k) { s.Run(in, 1); worst = std::max(worst, ZipVisibleHandOff(s.core, 1)); }
    CHECK(worst < 0.06);   // отрисованная кисть на тросе при любой дотяжке (снап handWorld)
    const double cableY = ZipCableYUnderHand(s.core.zipLines[0], s.out.feet.x + (in.hand[1].p.x - in.head.p.x), s.out.feet.z + (in.hand[1].p.z - in.head.p.z));
    CHECK_NEAR(s.out.cy - s.out.hh, cableY - (1.7 + s.core.zipParams.eyeBelow), 0.08);   // база тела на нативном подвесе, а не по дотяжке (раньше центр висел ~1.9 под тросом)
}
TEST(drive_zipline_visible_hand_stays_on_cable_after_player_shifts_in_room) {
    Sim s; s.obs.feet = 60; s.core.zipLines.resize(1); s.core.zipLines[0].Set({{0.25, 62.0 + 0.3 * 0.8, 0.0}, {0.25, 62.0 - 40 * 0.8, -40.3}});
    auto in = Idle(); in.hand[1].p = {0.25f, 2.0f, -0.3f}; s.Run(in, 1); in.grip[1] = true; s.Run(in, 8); CHECK(s.out.zipActive);
    s.Run(in, 36); for (int k = 0; k < 18; ++k) { in.head.p.x += 0.4f / 18; in.head.p.z += 0.3f / 18; in.hand[1].p.x += 0.4f / 18; in.hand[1].p.z += 0.3f / 18; s.Run(in, 1); }   // шаг в комнате на 0.5 м вместе с рукой
    s.Run(in, 54); CHECK(s.out.zipActive); double worst = 0; for (int k = 0; k < 36; ++k) { s.Run(in, 1); worst = std::max(worst, ZipVisibleHandOff(s.core, 1)); }
    CHECK(worst < 0.06);
}
TEST(drive_zipline_grab_from_side_keeps_hand_on_cable_without_body_jump_tutorial_cable) { ZipGrabNoDoubleShift(32.81, -15.21, -90.12, 97.1); }
TEST(drive_zipline_grab_from_side_keeps_hand_on_cable_without_body_jump_edge_cable) { ZipGrabNoDoubleShift(-6.05, -18.91, -44.21, 49.3); }   // Edge_p, зеркально по z (игрок лицом по -z)
TEST(drive_reset_releases_swing_bar_and_zipline) {
    Sim s;s.core.swingBars.resize(1);s.core.swingBars[0].Set(0,-0.3,1,0,-2,2,2.0);auto in=Idle();in.hand[0].p={-0.25f,2.0f,-0.3f};in.hand[1].p={0.25f,2.0f,-0.3f};in.grip[0]=in.grip[1]=true;s.Run(in,6);CHECK(s.out.swingActive);
    s.core.Reset();s.obs.x=5;s.obs.z=5;s.Run(in,3);CHECK(!s.out.swingActive);CHECK(std::fabs(s.out.feet.x-5)<0.5);                  // не утащило обратно к перекладине
}
TEST(drive_swing_and_zip_survive_lost_hands_nan_poses_and_regrab_cooldown) {
    Sim s;s.core.swingBars.resize(1);s.core.swingBars[0].Set(0,-0.3,1,0,-2,2,2.0);
    auto in=Idle();in.hand[0].p={-0.25f,2.0f,-0.3f};in.hand[1].p={0.25f,2.0f,-0.3f};in.grip[0]=in.grip[1]=true;s.Run(in,6);CHECK(s.out.swingActive);
    in.handOk[0]=in.handOk[1]=false;for(int k=0;k<50;++k){s.Run(in,1);CHECK(std::isfinite(s.out.feet.x+s.out.feet.y+s.out.feet.z));}   // кисти потеряны: хват держится по кнопке до 0.5 с, затем снимается, значения конечны
    CHECK(!s.out.swingActive);
    in.handOk[0]=in.handOk[1]=true;bool again=false;for(int k=0;k<20;++k){s.Run(in,1);again|=s.out.swingEntered;}CHECK(!again);   // кулдаун 0.7 с: сразу не схватить заново
    for(int k=0;k<72;++k)s.Run(in,1);CHECK(std::isfinite(s.out.vel.x+s.out.vel.y+s.out.vel.z));
    Sim z;z.core.zipLines.resize(1);z.core.zipLines[0].Set({{0,3.0,-0.3},{0,1.0,-60}});auto zi=Idle();zi.hand[0].p={-0.25f,2.9f,-0.3f};zi.hand[1].p={0.25f,2.9f,-0.3f};zi.grip[0]=zi.grip[1]=true;z.Run(zi,6);CHECK(z.out.zipActive);
    zi.hand[0].p.x=NAN;zi.handOk[0]=zi.handOk[1]=false;for(int k=0;k<75;++k){z.Run(zi,1);CHECK(std::isfinite(z.out.feet.x+z.out.feet.y+z.out.feet.z));}CHECK(!z.out.zipActive);
    bool end=false;Sim e;e.core.zipLines.resize(1);e.core.zipLines[0].Set({{0,3.0,-0.3},{0,1.5,-20}});auto ei=zi;ei.hand[0].p.x=-0.25f;ei.handOk[1]=true;ei.hand[1].p={0.25f,2.9f,-0.3f};e.Run(ei,6);
    for(int k=0;k<72*8&&!end;++k){e.Run(ei,1);end=e.out.zipReleased;}CHECK(end);CHECK(e.out.vel.z<0&&std::fabs(e.out.vel.z)<=e.core.zipParams.endSpeed+1e-6);   // доехал до посадочной полосы: сошёл на ≤4 м/с
}
TEST(drive_swing_holds_grip_through_short_tracking_loss_by_button) {
    Sim s;s.core.swingBars.resize(1);s.core.swingBars[0].Set(0,-0.3,1,0,-2,2,2.0);
    auto in=Idle();in.hand[0].p={-0.25f,2.0f,-0.3f};in.hand[1].p={0.25f,2.0f,-0.3f};in.grip[0]=in.grip[1]=true;s.Run(in,6);CHECK(s.out.swingActive);
    in.handOk[0]=in.handOk[1]=false;s.Run(in,20);CHECK(s.out.swingActive);   // 0.28 с без трекинга, кнопка держится — не отпускаем
    s.Run(in,40);CHECK(!s.out.swingActive);                                  // дольше 0.5 с — снимаем
}
TEST(drive_swing_hands_pinned_body_follows_hands_and_launch_is_fixed_regardless_of_thrust) {
    auto grabbed=[](Sim& s){s.core.swingBars.resize(1);s.core.swingBars[0].Set(0,-0.3,1,0,-2,2,2.0);auto in=Idle();in.hand[0].p={-0.25f,2.0f,-0.3f};in.hand[1].p={0.25f,2.0f,-0.3f};in.grip[0]=in.grip[1]=true;s.Run(in,30);return in;};
    Sim a;auto in=grabbed(a);CHECK(a.out.swingActive);
    const double z0=a.out.feet.z;for(int k=0;k<30;++k){in.hand[0].p.z-=0.01f;in.hand[1].p.z-=0.01f;a.Run(in,1);}CHECK(a.out.swingActive);   // руки ушли на 0.3 м вперёд (к -z) при прихваченной перекладине: тело сдвигается им навстречу
    CHECK(std::fabs(a.out.feet.z-z0)>0.2);
    // рывок головой вперёд с разной силой — вылет один и тот же
    double v[2]={0,0};for(int t=0;t<2;++t){Sim s;auto i2=grabbed(s);const float step=t?0.03f:0.07f;for(int k=0;k<40&&s.out.swingActive;++k){i2.head.p.z-=step;s.Run(i2,1);}
        i2.grip[0]=i2.grip[1]=false;for(int k=0;k<20&&s.out.swingActive;++k)s.Run(i2,1);v[t]=std::hypot(s.out.vel.x,s.out.vel.z);}
    CHECK(v[0]>5.5);CHECK(v[1]>5.5);CHECK(std::fabs(v[0]-v[1])<0.5);
}
TEST(drive_swing_calm_release_with_live_tracking_drops_without_launch) {
    Sim s;s.core.swingBars.resize(1);s.core.swingBars[0].Set(0,-0.3,1,0,-2,2,2.0);auto in=Idle();in.hand[0].p={-0.25f,2.0f,-0.3f};in.hand[1].p={0.25f,2.0f,-0.3f};in.grip[0]=in.grip[1]=true;s.Run(in,30);CHECK(s.out.swingActive);
    in.grip[0]=in.grip[1]=false;for(int k=0;k<20&&s.out.swingActive;++k)s.Run(in,1);
    CHECK(!s.out.swingActive);CHECK(!s.out.swingThrown);CHECK(std::hypot(s.out.vel.x,s.out.vel.z)<.05);CHECK(s.out.vel.y<=0);   // 17.11: спокойное отпускание — падение, не обязательный бросок
}
TEST(drive_core_time_scale_slows_walk_and_jump_like_game_time) {
    {   // ходьба: 8 с при 0.25 проходят примерно столько же, сколько 2 с при 1.0
        Sim a, b; DriveIn in = Idle(); in.stickL[1] = 1; a.Run(in, 72 * 2);
        DriveIn slow = in; slow.timeScale = 0.25; b.Run(slow, 72 * 8);
        CHECK_NEAR(b.out.feet.z, a.out.feet.z, std::fabs(a.out.feet.z) * 0.12);
        Sim c; c.Run(slow, 72 * 2); CHECK(std::fabs(c.out.feet.z) < std::fabs(a.out.feet.z) * 0.4);   // за то же реальное время — заметно меньше
    }
    auto airTicks = [](double ts) {   // длительность прыжка в тиках
        Sim s; DriveIn in = Idle(); in.timeScale = ts; s.Run(in, 20); in.jump = true; s.Run(in, 1); in.jump = false;
        int n = 0; while (n < 72 * 60) { s.Run(in, 1); ++n; if (s.out.grounded) break; } return n; };
    const int n1 = airTicks(1.0), n4 = airTicks(0.25);
    CHECK(n1 > 10); CHECK(n4 > n1 * 3.4); CHECK(n4 < n1 * 4.6);
}
