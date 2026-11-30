// 29.11: перенос ядра вместе с движущейся опорой (поезд): за тик тело проходит ровно сдвиг опоры, а не вдвое больше.
#include <cstdio>
#include "harness.hpp"
#include "../core/drive_core.hpp"
using namespace mevr;
namespace {
DriveIn IdleT() {
    DriveIn in; in.head.p = {0, 1.7f, 0}; in.head.q = {0, 0, 0, 1};
    in.hand[0].p = {-0.25f, 1.2f, -0.3f}; in.hand[1].p = {0.25f, 1.2f, -0.3f};
    in.hand[0].q = in.hand[1].q = {0, 0, 0, 1};
    return in;
}
}
TEST(train_carry_frame_moves_body_once_per_tick) {
    trav::World w; w.boxes.push_back({{-5, -1, -500}, {5, 0, 500}});   // длинная крыша
    trav::BoxWorld bw{&w}; DriveCore core{&bw}; DriveObs obs; obs.valid = true; obs.x = 0; obs.feet = 0; obs.z = 0;
    DriveIn in = IdleT(); DriveOut out;
    for (int i = 0; i < 30; ++i) { out = core.step(in, obs); obs.x = out.feet.x; obs.feet = out.feet.y; obs.z = out.feet.z; obs.vx = out.vel.x; obs.vy = out.vel.y; obs.vz = out.vel.z; }
    const double z0 = out.feet.z; const double carry = 0.78;   // м за тик вдоль -Z, поезд едет
    for (int i = 0; i < 20; ++i) {
        out = core.step(in, obs);
        core.carryFrame(0.0, 0.0, -carry);
        // pawn достигает цели: цель = ноги + сдвиг опоры
        obs.x = out.feet.x; obs.feet = out.feet.y; obs.z = out.feet.z - carry;
        obs.vx = out.vel.x; obs.vy = out.vel.y; obs.vz = out.vel.z - carry / 0.014;
    }
    out = core.step(in, obs);
    const double advanced = z0 - out.feet.z;   // 21 шаг от z0 (первый step сразу после калибровки + 20 carry)
    { FILE* f = fopen("C:/Projects/VRMods/tmp_train_carry.txt","w"); if (f) { fprintf(f,"advanced=%.3f expected=%.3f velz=%.3f\n", advanced, 21*carry, out.vel.z); fclose(f); } }
    CHECK(advanced > 20 * carry * 0.9);
    CHECK(advanced < 21 * carry * 1.1);        // не вдвое больше (было 2x в игре)
    CHECK(std::fabs(out.vel.z) < 0.5);         // собственная скорость не набирает скорость поезда
}
// 29.11: relocate выносит тело в заданную точку без вытягивания рига обратно (автовыход из зажима в вентиляции).
TEST(core_relocate_moves_body_to_point) {
    trav::World w; w.boxes.push_back({{-50, -1, -50}, {50, 0, 50}});
    trav::BoxWorld bw{&w}; DriveCore core{&bw}; DriveObs obs; obs.valid = true; obs.x = 0; obs.feet = 0; obs.z = 0;
    DriveIn in = IdleT(); DriveOut out;
    for (int i = 0; i < 20; ++i) { out = core.step(in, obs); obs.x = out.feet.x; obs.feet = out.feet.y; obs.z = out.feet.z; }
    core.relocate(5.0, 0.0, -3.0);
    out = core.step(in, obs);   // pawn (obs) ещё на старом месте: ядро не должно вернуть тело назад по расхождению
    CHECK(std::fabs(out.feet.x - 5.0) < 0.3); CHECK(std::fabs(out.feet.z + 3.0) < 0.3);
}
