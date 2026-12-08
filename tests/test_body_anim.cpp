#include "harness.hpp"
#include "../core/body_anim.hpp"
#include <string_view>

TEST(body_slope_landing_uses_native_slope_clips_without_hard_landing_or_run) {
    mevr::BodyAnim body;
    mevr::BodyAnimIn input;
    input.dt = 1.0 / 72;
    input.grounded = false;
    for (int i = 0; i < 35; ++i) body.Step(input);
    input.grounded = input.landed = input.slideBegan = input.sliding = input.slopeSliding = true;
    input.fallHeight = 12;
    bool entry = false, loop = false, hard = false;
    for (int i = 0; i < 180; ++i) {
        const auto out = body.Step(input);
        for (int j = 0; j < out.n; ++j) {
            const auto& command = out.cmd[j];
            if (command.stop) continue;
            const auto& def = mevr::ClipDef(command.clip);
            entry |= i == 0 && std::string_view(def.name) == "crouchslideintoend45";
            loop |= def.loop && std::string_view(def.name) == "crouchslideend45";
            hard |= command.clip == mevr::BodyClip::LandHard;
        }
        input.landed = input.slideBegan = false;
    }
    CHECK(entry && loop && !hard);
}
using namespace mevr;
namespace {
struct Seen { bool play[(int)BodyClip::Count] = {}; bool stop2 = false, stop3 = false; int plays = 0; };
void Take(Seen& s, const AnimOut& o) {
    for (int i = 0; i < o.n; ++i) { const AnimCmd& c = o.cmd[i]; if (c.stop) { (c.slot == 2 ? s.stop2 : s.stop3) = true; } else { s.play[(int)c.clip] = true; ++s.plays; } }
}
// Прогон: n кадров по 1/90 с с одним и тем же входом (события только в первом кадре).
Seen Run(BodyAnim& a, BodyAnimIn in, int n, bool keepEvents = false) {
    Seen s; in.dt = 1.0 / 90.0;
    for (int i = 0; i < n; ++i) { Take(s, a.Step(in)); if (!keepEvents) { in.jumped = in.landed = in.rolled = in.slideBegan = in.slideEnded = in.wallKicked = in.wallJumped = in.zipEntered = in.zipReleased = in.tuckBegan = in.tuckEnded = in.strikeAir = in.strikeSlide = in.strikeLow = false; } }
    return s;
}
bool P(const Seen& s, BodyClip c) { return s.play[(int)c]; }
}
TEST(anim_ground_jump_picks_clip_by_speed_and_goes_to_air_loop) {   // нативный TdMove_Jump: JumpStill / JumpSlow / JumpFast слотом 3, затем JumpAir
    for (int k = 0; k < 3; ++k) {
        BodyAnim a; BodyAnimIn in; in.grounded = true; Run(a, in, 5);
        in.grounded = false; in.jumped = true; in.speed = k == 0 ? 0.0 : k == 1 ? 2.0 : 6.0;
        const Seen s = Run(a, in, 3);
        CHECK(P(s, k == 0 ? BodyClip::JumpStill : k == 1 ? BodyClip::JumpSlow : BodyClip::JumpFast));
        const Seen s2 = Run(a, in, 90 * 2);   // 2 с в воздухе: клип прыжка закончился, должен играть цикл полёта
        CHECK(P(s2, BodyClip::JumpAir));
    }
}
TEST(anim_air_loop_replaces_legs_running_when_walking_off_ledge) {   // без прыжка: ноги в воздухе не бегают -> JumpAir через 0.12 с
    BodyAnim a; BodyAnimIn in; in.grounded = true; in.speed = 4; Run(a, in, 5);
    in.grounded = false; const Seen s0 = Run(a, in, 5); CHECK(!P(s0, BodyClip::JumpAir));
    const Seen s1 = Run(a, in, 20); CHECK(P(s1, BodyClip::JumpAir));
}
TEST(anim_landing_stops_air_slot_so_jump_clip_does_not_replay) {   // «после воллрана приземление выглядит как прыжок»: слот 3 обязан остановиться на посадке
    BodyAnim a; BodyAnimIn in; in.grounded = false; in.wallRun = true; in.speed = 7; Run(a, in, 60, true);
    in.wallRun = false; in.jumped = true; in.wallJumped = true; const Seen sj = Run(a, in, 2); CHECK(P(sj, BodyClip::WallJumpR) || P(sj, BodyClip::WallJumpL));
    Run(a, in, 20);
    in.grounded = true; in.landed = true; const Seen sl = Run(a, in, 3); CHECK(sl.stop3);
}
TEST(anim_wallrun_start_loop_and_stop) {
    BodyAnim a; BodyAnimIn in; in.grounded = false; in.wallRun = true; in.wallRunRight = false;
    const Seen s = Run(a, in, 60, true); CHECK(P(s, BodyClip::WallRunStartL)); CHECK(P(s, BodyClip::WallRunLoopL)); CHECK(!P(s, BodyClip::WallRunStartR));
    in.wallRun = false; const Seen e = Run(a, in, 2); CHECK(e.stop2);
}
TEST(anim_zipline_start_loop_release) {
    BodyAnim a; BodyAnimIn in; in.grounded = false; in.zip = true; in.zipEntered = true;
    const Seen s = Run(a, in, 140); CHECK(P(s, BodyClip::ZipStart)); CHECK(P(s, BodyClip::ZipLoop));
    in.zipReleased = true; const Seen r = Run(a, in, 2); CHECK(P(r, BodyClip::ZipOff));
}
TEST(anim_hang_pose_on_grab_and_stop_on_release_and_toggle) {
    BodyAnim a; BodyAnimIn in; in.grounded = false; in.climbing = true;
    const Seen s = Run(a, in, 5); CHECK(P(s, BodyClip::HangFree)); CHECK(a.hanging());
    in.climbing = false; const Seen r = Run(a, in, 2); CHECK(r.stop2);
    BodyAnim b; in.climbing = true; in.hangAnim = false; CHECK(Run(b, in, 5).plays == 0);   // выключатель: вис остаётся на родном дереве
    BodyAnim c; BodyAnimIn pi; pi.grounded = false; pi.climbing = true; pi.onPipe = true; CHECK(P(Run(c, pi, 3), BodyClip::PipeHang));
}
TEST(anim_roll_rate_matches_our_spin_duration) {
    BodyAnim a; BodyAnimIn in; in.grounded = true; in.rolled = true; in.rollDur = 0.6; in.dt = 1.0 / 90;
    const AnimOut o = a.Step(in); bool found = false;
    for (int i = 0; i < o.n; ++i) if (!o.cmd[i].stop && o.cmd[i].clip == BodyClip::Roll) { found = true; CHECK_NEAR(o.cmd[i].rate, 1.27 / 0.6, 0.01); }
    CHECK(found);
}
TEST(anim_strikes_have_clips) {
    BodyAnim a; BodyAnimIn in; in.grounded = false; in.strikeAir = true; in.speed = 5; CHECK(P(Run(a, in, 1), BodyClip::MeleeAir));
    BodyAnim b; in.speed = 0; in.strikeAir = true; CHECK(P(Run(b, in, 1), BodyClip::MeleeAirStill));
    BodyAnim c; BodyAnimIn s; s.strikeSlide = true; CHECK(P(Run(c, s, 1), BodyClip::MeleeSlide));
    BodyAnim d; BodyAnimIn l; l.strikeLow = true; CHECK(P(Run(d, l, 1), BodyClip::MeleeLow));
}
TEST(anim_balance_walk_and_still) {
    BodyAnim a; BodyAnimIn in; in.balance = true; in.grounded = true; in.speed = 0;
    CHECK(P(Run(a, in, 2), BodyClip::BalanceStill)); in.speed = 0.8; CHECK(P(Run(a, in, 2), BodyClip::BalanceFwd));
    in.balance = false; CHECK(Run(a, in, 2).stop2);
}
TEST(anim_vault_detected_over_obstacle_when_tucked_at_speed) {   // поверхность под ногами выше точки отрыва на 0.5 м, ноги поджаты
    BodyAnim a; BodyAnimIn in; in.grounded = true; in.feetY = 10; Run(a, in, 5);
    in.grounded = false; in.jumped = true; in.speed = 6; in.tucked = true; in.feetY = 10.0; in.surfaceBelow = 0.0; Run(a, in, 1);
    in.jumped = false; in.feetY = 10.9; in.surfaceBelow = 0.3;   // поверхность на 10.6 — выше отрыва на 0.6
    const Seen s = Run(a, in, 3, true); CHECK(P(s, BodyClip::VaultOver) || P(s, BodyClip::VaultOverHigh));
    BodyAnim b; BodyAnimIn flat; flat.grounded = true; flat.feetY = 10; Run(b, flat, 5);
    flat.grounded = false; flat.jumped = true; flat.speed = 6; flat.tucked = true; flat.feetY = 10.0; flat.surfaceBelow = 0.0; Run(b, flat, 1); flat.jumped = false; flat.feetY = 10.6; flat.surfaceBelow = 0.6;
    const Seen n = Run(b, flat, 3, true); CHECK(!P(n, BodyClip::VaultOver) && !P(n, BodyClip::VaultOverHigh));   // прыжок над ровным полом — не волт
}
TEST(anim_hard_landing_clip_only_without_roll) {
    BodyAnim a; BodyAnimIn in; in.grounded = false; Run(a, in, 30);
    in.grounded = true; in.landed = true; in.fallHeight = 5; CHECK(P(Run(a, in, 14), BodyClip::LandHard));   // с задержкой 0.1 с: ждём возможный кувырок
    BodyAnim b; BodyAnimIn r; r.grounded = false; Run(b, r, 30);
    r.grounded = true; r.landed = true; r.rolled = true; r.fallHeight = 5; CHECK(!P(Run(b, r, 2), BodyClip::LandHard));
    BodyAnim c; BodyAnimIn l; l.grounded = false; Run(c, l, 30);   // кувырок приходит кадром позже посадки (лог 25.10)
    l.grounded = true; l.landed = true; l.fallHeight = 5; Seen s1 = Run(c, l, 1); l.rolled = true; Seen s2 = Run(c, l, 14);
    CHECK(!P(s1, BodyClip::LandHard) && !P(s2, BodyClip::LandHard));
}
TEST(anim_inactive_stops_slots_once) {
    BodyAnim a; BodyAnimIn in; in.grounded = false; Run(a, in, 30);
    in.active = false; const Seen s = Run(a, in, 1); CHECK(s.stop2 && s.stop3);
    CHECK(!Run(a, in, 3).stop2);
}
TEST(anim_jump_does_not_coil_unless_tucked_later_in_air_or_in_wire_zone) {
    BodyAnim a; BodyAnimIn in; in.grounded = true; Run(a, in, 5);
    in.grounded = false; in.jumped = true; in.tuckBegan = true; in.tucked = true; in.speed = 5;
    CHECK(!P(Run(a, in, 3), BodyClip::Coil) && !a.coiling());                       // присед жеста прыжка в момент отрыва
    BodyAnimIn late; late.grounded = false; late.tucked = true; late.airCrouch = true; late.speed = 5;
    Run(a, in, 1); in.tuckBegan = false; in.jumped = false; Run(a, in, 40);          // 0.45 с в воздухе
    CHECK(P(Run(a, late, 1), BodyClip::Coil));                                       // осознанное поджатие позже
    BodyAnim z; BodyAnimIn zi; zi.grounded = false; zi.tucked = true; zi.coilZone = true; CHECK(P(Run(z, zi, 1), BodyClip::Coil));   // колючка: сразу
}
TEST(anim_springboard_bounce_is_a_jump_not_a_vault) {
    BodyAnim a; BodyAnimIn in; in.grounded = true; in.dt = 1.0 / 90; Run(a, in, 5);
    in.grounded = false; in.jumped = true; in.tucked = true; in.speed = 7; in.feetY = 0; in.surfaceBelow = 0.2; Run(a, in, 1);
    in.jumped = false; in.feetY = 1.0; in.surfaceBelow = 0.3;       // поверхность под ногами выше отрыва на 0.7 м
    in.bounced = true; const Seen s = Run(a, in, 1); in.bounced = false;
    CHECK(!a.vaultNow() && !P(s, BodyClip::VaultOver));
    CHECK(!P(Run(a, in, 20), BodyClip::VaultOver) && !a.vaultNow());   // и дальше не волт
}
TEST(anim_air_loop_is_reasserted_every_second) {
    BodyAnim a; BodyAnimIn in; in.grounded = false; int n = 0; in.dt = 1.0 / 90;
    for (int i = 0; i < 90 * 4; ++i) { const AnimOut o = a.Step(in); for (int k = 0; k < o.n; ++k) if (!o.cmd[k].stop && o.cmd[k].clip == BodyClip::JumpAir) ++n; }
    CHECK(n >= 3);
}

// 07.12 «поджатие должно выигрывать» (спека ME_LEG_CLAMP_SWING_2026_12_07): Coil глушит слот полёта и держит кадр.
TEST(anim_coil_wins_over_air_loop_and_holds_last_frame) {
    BodyAnim a; BodyAnimIn in; in.grounded = true; Run(a, in, 5);
    in.grounded = false; in.jumped = true; in.speed = 5; Run(a, in, 1); in.jumped = false;
    CHECK(P(Run(a, in, 150), BodyClip::JumpAir));                     // обычный полёт
    in.tucked = true; in.airCrouch = true; in.dt = 1.0 / 90;
    const AnimOut first = a.Step(in); bool coil = false, stop3 = false; float out = 1;
    for (int i = 0; i < first.n; ++i) { if (first.cmd[i].stop && first.cmd[i].slot == 3) stop3 = true; if (!first.cmd[i].stop && first.cmd[i].clip == BodyClip::Coil) { coil = true; out = first.cmd[i].out; } }
    CHECK(coil && stop3 && out < 0);                                  // слот 3 погашен, JumpCoil держит последний кадр
    const Seen hold = Run(a, in, 300);                                // 3.3 с поджатия
    CHECK(!P(hold, BodyClip::JumpAir) && !hold.stop2 && a.coiling());
    in.tucked = false; in.airCrouch = false; in.tuckEnded = true;
    const Seen rel = Run(a, in, 120);
    CHECK(P(rel, BodyClip::CoilEnd) && P(rel, BodyClip::JumpAir));    // отпустил — выход и снова полёт
}
TEST(anim_coil_landing_clears_slot2) {
    BodyAnim a; BodyAnimIn in; in.grounded = true; Run(a, in, 5);
    in.grounded = false; in.jumped = true; in.speed = 5; Run(a, in, 1); in.jumped = false; Run(a, in, 40);
    in.tucked = true; in.airCrouch = true; Run(a, in, 30); CHECK(a.coiling());
    in.grounded = true; in.landed = true; in.fallHeight = 0.5;
    const Seen land = Run(a, in, 2);
    CHECK(land.stop2 && !a.coiling());
}
TEST(anim_roll_with_mesh_spin_holds_tuck_and_skips_standup) {   // 07.12: при вращении меша тело в группировке до конца кувырка, без CrouchSlideToCrouch
    BodyAnim a; BodyAnimIn in; in.grounded = true; Run(a, in, 5);
    in.rolled = true; in.landed = true; in.fallHeight = 8; in.rollMesh = true; in.rollDur = 0.6;
    const Seen r = Run(a, in, 2);
    CHECK(P(r, BodyClip::Coil)); CHECK(!P(r, BodyClip::Roll));
    in.rolled = in.landed = false;   // Run гасит события только в своей копии
    const Seen mid = Run(a, in, 45);   // 0.5 с кувырка: группировку никто не снял
    CHECK(!mid.stop2); CHECK(!P(mid, BodyClip::SlideEnd));
    in.slideEnded = true; const Seen end = Run(a, in, 2); in.slideEnded = false;
    CHECK(end.stop2); CHECK(!P(end, BodyClip::SlideEnd));
    in.slideEnded = true; const Seen later = Run(a, in, 2);   // следующий обычный конец подката — снова родной клип
    CHECK(P(later, BodyClip::SlideEnd));
}
