#include "harness.hpp"
#include "../core/drive_core.hpp"
using namespace mevr;

// GRAB 30.11: при старте граба скорость тела должна быть нулём в тот же тик — все способы входа.
// Дефект (лог 30.11 01:25, [speed-drop]/[armlag]): фикс 29.11 гасил только vx/vz, тиком ПОЗЖЕ входа
// (фронт climbing читался до trv_.step), vy не гасился вовсе; на тике входа o.vel ещё несёт скорость
// полёта -> drive_service пишет её в pawn (перенос «рывок 85-88 uu» в каждом хвате), pawn летит в стену,
// расхождение рвёт хват. Перекладина гасит скорость сама (drive_core: тело=0 в режиме свинга) — фиксируем тестом.
// Бросок/перенос скорости бега при отпускании (climbCarryTime) не трогаем — проверяем отдельным тестом.
namespace {
DriveIn Idle() {
    DriveIn in; in.head.p = {0, 1.7f, 0}; in.head.q = {0, 0, 0, 1};
    in.hand[0].p = {-0.25f, 1.2f, -0.3f}; in.hand[1].p = {0.25f, 1.2f, -0.3f};
    in.hand[0].q = in.hand[1].q = {0, 0, 0, 1};
    in.aim[0] = in.aim[1] = {0, 0, -1};
    return in;
}
DriveObs ObsOf(const DriveOut& o) { DriveObs b; b.valid = true; b.x = o.feet.x; b.feet = o.feet.y; b.z = o.feet.z; b.vx = o.vel.x; b.vy = o.vel.y; b.vz = o.vel.z; return b; }
struct Sim {
    trav::World w; trav::BoxWorld bw{&w}; DriveCore core{&bw}; DriveObs obs; DriveOut out;
    Sim() { obs.valid = true; obs.x = 0; obs.feet = 0; obs.z = 0; }
    void Run(const DriveIn& in, int n) { for (int i = 0; i < n; ++i) { out = core.step(in, obs); obs = ObsOf(out); } }
};
// стена-уступ: грань z=-1.0..-1.6, верх (кромка) на topY; кисть чуть выше кромки и 0.08 м перед гранью
// (геометрия test_grip_window, доказавшая хват). Шагаем до входа в climbing, отдаём тик входа и следующий.
struct GrabResult { bool entered = false; int tick = -1; double entryV = -1, nextV = -1, preV = -1; };
GrabResult GrabLedge(double topY, double feet, double vx, double vy, double vz) {
    Sim s; s.w.boxes.push_back({{-2, 0, -1.6}, {2, topY, -1.0}});
    s.obs.feet = feet; s.obs.vx = vx; s.obs.vy = vy; s.obs.vz = vz;
    auto in = Idle(); in.hand[1].p = {0.25f, (float)(topY - feet + 0.05), -0.92f}; in.aim[1] = {0, 0, -1};
    in.grip[1] = true;
    GrabResult r;
    for (int k = 0; k < 90; ++k) {
        const double v = std::hypot(std::hypot(s.obs.vx, s.obs.vz), s.obs.vy);
        s.out = s.core.step(in, s.obs); s.obs = ObsOf(s.out);
        if (!r.entered && s.core.trv().body.climbing) { r.entered = true; r.tick = k; r.preV = v; }
        if (r.entered && r.tick == k) r.entryV = std::hypot(std::hypot(s.out.vel.x, s.out.vel.z), s.out.vel.y);
        if (r.entered && k == r.tick + 1) { r.nextV = std::hypot(std::hypot(s.out.vel.x, s.out.vel.z), s.out.vel.y); break; }
    }
    return r;
}
}

TEST(grab_ledge_from_fall_zeroes_velocity_same_tick) {
    const GrabResult r = GrabLedge(1.6, 0.5, 2.0, -6.0, -4.0);   // падение с боковым сносом
    CHECK(r.entered);
    CHECK(r.preV > 3.0);                    // до входа скорость была
    CHECK(r.entryV < 0.05);                 // тик входа: 0
    CHECK(r.nextV < 0.5);                   // следующий тик: выноса полёта нет (допуск на подтяжку к якорю)
}

TEST(grab_ledge_from_jump_zeroes_velocity_same_tick) {
    const GrabResult r = GrabLedge(1.6, 0.5, 1.5, 4.0, -3.0);    // восходящая часть прыжка
    CHECK(r.entered);
    CHECK(r.preV > 3.0);
    CHECK(r.entryV < 0.05);
    CHECK(r.nextV < 0.5);
}

TEST(grab_ledge_on_the_run_zeroes_velocity_same_tick) {
    const GrabResult r = GrabLedge(1.6, 0.0, 0.0, 0.0, -4.0);    // хват уступа с разбега
    CHECK(r.entered);
    CHECK(r.preV > 3.0);
    CHECK(r.entryV < 0.05);
    CHECK(r.nextV < 0.5);
}

TEST(grab_low_edge_ladder_style_zeroes_velocity_same_tick) {
    const GrabResult r = GrabLedge(0.2, 0.0, 0.0, 0.0, -4.0);    // низкая кромка 0.2 м — как труба/лестница (test_grip_window)
    CHECK(r.entered);
    CHECK(r.preV > 3.0);
    CHECK(r.entryV < 0.05);
    CHECK(r.nextV < 0.5);
}

TEST(grab_swing_bar_entry_zeroes_velocity_same_tick) {   // перекладина: скорость гасится в тик входа (блок свинга)
    Sim s; s.core.swingBars.resize(1); s.core.swingBars[0].Set(0, -0.3, 1, 0, -2, 2, 2.0);
    s.obs.vz = -4.0;
    auto in = Idle(); in.hand[0].p = {-0.25f, 2.0f, -0.3f}; in.hand[1].p = {0.25f, 2.0f, -0.3f};
    in.grip[0] = in.grip[1] = true;
    bool entered = false; double entryV = -1, preV = -1;
    for (int k = 0; k < 12; ++k) {
        preV = std::hypot(std::hypot(s.obs.vx, s.obs.vz), s.obs.vy);
        s.out = s.core.step(in, s.obs); s.obs = ObsOf(s.out);
        if (!entered && s.out.swingEntered) { entered = true; entryV = std::hypot(std::hypot(s.out.vel.x, s.out.vel.z), s.out.vel.y); }
        if (entered) break;
    }
    CHECK(entered);
    CHECK(preV > 3.0);
    CHECK(entryV < 0.05);
}

TEST(short_grab_release_restores_run_speed) {   // не ломать принятое: перенос разгона после короткого хвата (climbCarryTime)
    Sim s; s.w.boxes.push_back({{-2, 0, -1.6}, {2, 1.6, -1.0}});
    s.obs.vz = -5.0;
    auto in = Idle(); in.hand[1].p = {0.25f, 1.65f, -0.92f}; in.aim[1] = {0, 0, -1};
    in.grip[1] = true;
    bool entered = false;
    for (int k = 0; k < 90 && !entered; ++k) { s.out = s.core.step(in, s.obs); s.obs = ObsOf(s.out); entered = s.core.trv().body.climbing; }
    CHECK(entered);
    for (int k = 0; k < 21; ++k) { s.out = s.core.step(in, s.obs); s.obs = ObsOf(s.out); CHECK(s.core.trv().body.climbing); }   // ~0.3 с висим
    in.grip[1] = false;
    bool released = false; double relV = -1;
    for (int k = 0; k < 20 && !released; ++k) {
        s.out = s.core.step(in, s.obs); s.obs = ObsOf(s.out);
        released = s.core.trv().events.released;
        if (released) relV = std::hypot(s.out.vel.x, s.out.vel.z);
    }
    CHECK(released);
    CHECK(relV > 3.5);   // скорость бега с входа вернулась (5 м/с по Z), не обнулена фикс входа
}
