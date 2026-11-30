#include "harness.hpp"
#include "../core/drive_core.hpp"
using namespace mevr;
// Видео/лог 26.11 (feedback-20261126, 354.0-369.7 с): короткий хват в воздухе (h 90->20->35), отпускание, падение 5.2 м,
// посадка — и 15 с капсула остаётся сжатой (hh=35, prof=Tuck) на ровном месте: над головой 1 м, fits=1, play=1, присед не нажат.
// «Почему я маленький? Подпрыгнуть не получается». На земле, где стоя помещаемся и присед не удержан, обязаны встать <= 0.3 с.
namespace {
DriveIn IdleST() {
    DriveIn in; in.head.p = {0, 1.7f, 0}; in.head.q = {0, 0, 0, 1};
    in.hand[0].p = {-0.25f, 1.2f, -0.3f}; in.hand[1].p = {0.25f, 1.2f, -0.3f};
    in.hand[0].q = in.hand[1].q = {0, 0, 0, 1};
    return in;
}
DriveObs ObsOfST(const DriveOut& o) { DriveObs b; b.valid = true; b.x = o.feet.x; b.feet = o.feet.y; b.z = o.feet.z; b.vx = o.vel.x; b.vy = o.vel.y; b.vz = o.vel.z; return b; }
struct SimST {
    trav::World w; trav::BoxWorld bw{&w}; DriveCore core{&bw}; DriveObs obs; DriveOut out;
    SimST(double feet) { obs.valid = true; obs.x = 0; obs.feet = feet; obs.z = 0; }
    void Run(const DriveIn& in, int n) { for (int i = 0; i < n; ++i) { out = core.step(in, obs); obs = ObsOfST(out); } }
};
void Dump(const char* tag, SimST& s) {
    const auto vi = s.core.trv().ventInfo();
    std::printf("STUCK %s hh=%.2f prof=%d grounded=%d climbing=%d mode=%d fits=%d play=%d room=%d stuckLow=%.2f jumped=%d feet=%.2f\n", tag, vi.hh, vi.prof, (int)vi.grounded,
                (int)s.core.trv().body.climbing, vi.mode, (int)vi.standFits, (int)vi.standPlayOk, (int)vi.standRoomSweep, vi.stuckLowT, (int)vi.jumped, s.out.feet.y);
}
}
TEST(stuck_tuck_after_air_grab_release_stands_up_on_open_ground) {
    SimST s(0.0);
    s.w.boxes.push_back({{-20, -1, -20}, {20, 0, 20}});            // пол
    s.w.boxes.push_back({{-3, 0, -3}, {3, 2.2, -0.45}});           // стена с верхом 2.2 м перед лицом
    auto in = IdleST();
    s.Run(in, 20); Dump("start", s);
    in.jump = true; s.Run(in, 1); in.jump = false; s.Run(in, 14); Dump("air", s);
    // руки на верх стены, хват на 6 кадров (как в логе: 0.08 с), затем отпускание
    in.hand[0].p = {-0.2f, 1.75f, -0.6f}; in.hand[1].p = {0.2f, 1.75f, -0.6f};
    in.grip[0] = in.grip[1] = true; s.Run(in, 6); Dump("grab", s);
    in.grip[0] = in.grip[1] = false; in.hand[0].p = {-0.25f, 1.2f, -0.3f}; in.hand[1].p = {0.25f, 1.2f, -0.3f};
    double hhMin = 9; int landed = -1;
    for (int k = 0; k < 216; ++k) { s.Run(in, 1); if (landed < 0 && s.core.trv().body.grounded) landed = k; if (landed >= 0 && k - landed >= 22) hhMin = std::min(hhMin, s.core.trv().body.hh); }
    Dump("after", s);
    CHECK(landed >= 0);
    CHECK(hhMin > 0.89);                                   // стоим не позже 0.3 с после посадки и дальше
    CHECK(s.core.trv().ventInfo().freeExit == 3);          // свидетель: freeStep вышел по ветке «стоя»
    in.jump = true; s.Run(in, 1); in.jump = false; double peak = 0; for (int k = 0; k < 72; ++k) { s.Run(in, 1); peak = std::max(peak, s.out.feet.y); }
    CHECK(peak > 0.3);                                     // прыжок из этого состояния работает
}
// Страж не должен вставать под низким потолком (вентиляция) и при удержанном приседе.
TEST(stuck_tuck_guard_keeps_vent_and_held_crouch_compressed) {
    {
        SimST s(0.0);
        s.w.boxes.push_back({{-20, -1, -20}, {20, 0, 20}});
        s.w.boxes.push_back({{-20, 1.2, -20}, {20, 3, 20}});   // потолок 1.2 м: стоя (1.8) не помещается
        auto in = IdleST(); in.head.p.y = 1.0f; in.crouchBtn = true; s.Run(in, 20);
        in.crouchBtn = false; s.Run(in, 144); Dump("vent", s);
        CHECK(s.core.trv().body.hh < 0.89);
    }
    {
        SimST s(0.0);
        s.w.boxes.push_back({{-20, -1, -20}, {20, 0, 20}});
        auto in = IdleST(); s.Run(in, 10); in.crouchBtn = true; in.head.p.y = 1.3f; s.Run(in, 72); Dump("crouch", s);
        CHECK(s.core.trv().body.hh < 0.89);                // сознательный присед держится дольше 0.3 с
        CHECK(s.core.trv().ventInfo().guardFixes == 0);
        in.crouchBtn = false; in.head.p.y = 1.7f; s.Run(in, 22);
        CHECK(s.core.trv().body.hh > 0.89);                // отпустил — встал
    }
}
// 27.11 (видео 22:42, лог 433-472 с): hh=35, над=1.00 room=1, fits(стоя)=0 — узкое место: страж молчал, игрок «маленький» 25 с.
// Теперь страж встаёт через standAt (сдвиг от стены / узкий радиус).
TEST(stuck_tuck_guard_stands_in_narrow_gap_with_reduced_radius) {
    SimST s(0.0);
    s.w.boxes.push_back({{-20, -1, -20}, {20, 0, 20}});
    s.w.boxes.push_back({{-3, 0, -3}, {-0.28, 2.5, 3}});   // стены по бокам: просвет 0.56 м < 2*standR
    s.w.boxes.push_back({{0.28, 0, -3}, {3, 2.5, 3}});
    auto in = IdleST(); s.Run(in, 10); in.crouchBtn = true; in.head.p.y = 1.3f; s.Run(in, 30);
    in.crouchBtn = false; in.head.p.y = 1.7f; s.Run(in, 90); Dump("narrow", s);
    CHECK(s.core.trv().body.hh > 0.89);
}
// 28.11 (видео 13:07, лог 590-612 с): присед физически (голова 1.25), в ту же секунду игра переносит pawn на старт следующего этапа обучения (рывок 50+ uu, +~1 м вверх),
// голова поднимается (1.6), а капсула остаётся сжатой (hh=35, «выход freeStep=присед») 22 с — «маленький». Должны встать <= 1 с после подъёма головы.
TEST(stuck_tuck_after_teleport_during_crouch_stands_up) {
    SimST s(0.0);
    s.w.boxes.push_back({{-40, -1, -40}, {40, 0, 40}});
    auto in = IdleST();
    s.Run(in, 20);
    in.head.p.y = 1.25f; in.crouchBtn = true; s.Run(in, 40);
    s.obs.feet += 0.5; s.obs.z -= 3.0; s.obs.x += 0.4;   // перенос игрой
    s.Run(in, 30);
    in.head.p.y = 1.62f; in.crouchBtn = false;
    s.Run(in, 72);
    Dump("after-teleport-stand", s);
    CHECK(s.core.trv().body.hh > 0.85);
}
// 28.11: страж — если присед «залип» (кнопка true при голове 1.6 м на земле), через <=1 с капсула стоит и страж сообщил диагностику.
TEST(stuck_crouch_watchdog_releases_when_head_is_upright_but_crouch_signal_stays) {
    SimST s(0.0);
    s.w.boxes.push_back({{-40, -1, -40}, {40, 0, 40}});
    auto in = IdleST();
    s.Run(in, 20);
    in.head.p.y = 1.25f; in.crouchBtn = true; s.Run(in, 40);
    CHECK(s.core.trv().body.hh < 0.5);
    in.head.p.y = 1.62f;   // голова поднялась, а сигнал приседа «залип»
    bool fired = false;
    for (int k = 0; k < 120; ++k) { s.Run(in, 1); fired = fired || s.out.crouchWatchdog; }
    CHECK(fired);
    CHECK(s.core.trv().body.hh > 0.85);
}
