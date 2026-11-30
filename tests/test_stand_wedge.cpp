#include "harness.hpp"
#include "../core/drive_core.hpp"
using namespace mevr;
// Лог 02.11 17:49 (133.5 с): после хвата игрок приземлился в проёме шириной ровно с капсулу (0.6x0.6 м, потолок +4 см): стоячая капсула
// «помещалась» впритык, зазоры по всем осям 0.00, ход заблокирован. Стоять надо только с люфтом >= 2 см по каждой оси, иначе оставаться сжатой.
namespace {
DriveIn Idle() {
    DriveIn in; in.head.p = {0, 1.7f, 0}; in.head.q = {0, 0, 0, 1};
    in.hand[0].p = {-0.25f, 1.2f, -0.3f}; in.hand[1].p = {0.25f, 1.2f, -0.3f};
    in.hand[0].q = in.hand[1].q = {0, 0, 0, 1};
    return in;
}
DriveObs ObsOf(const DriveOut& o) { DriveObs b; b.valid = true; b.x = o.feet.x; b.feet = o.feet.y; b.z = o.feet.z; b.vx = o.vel.x; b.vy = o.vel.y; b.vz = o.vel.z; return b; }
}
TEST(stand_in_exact_width_shaft_is_not_wedged) {
    trav::World w; trav::BoxWorld bw{&w}; DriveCore core{&bw}; DriveObs obs; obs.valid = true; obs.x = 0; obs.feet = 0; obs.z = 0; DriveOut out;
    w.boxes.push_back({{-3, -1, -3}, {3, 0, 3}});                 // пол
    w.boxes.push_back({{-3, 1.84, -3}, {3, 3, 3}});               // потолок: 1.80 м капсулы + 4 см
    w.boxes.push_back({{-1, 0, -3}, {-0.30, 3, 3}}); w.boxes.push_back({{0.30, 0, -3}, {1, 3, 3}});   // стены по x: проём 0.60
    w.boxes.push_back({{-3, 0, -1}, {3, 3, -0.30}}); w.boxes.push_back({{-3, 0, 0.30}, {3, 3, 1}});   // стены по z: 0.60
    auto in = Idle();
    for (int i = 0; i < 20; ++i) { out = core.step(in, obs); obs = ObsOf(out); }
    in.crouchBtn = true; for (int i = 0; i < 20; ++i) { out = core.step(in, obs); obs = ObsOf(out); }
    std::printf("WEDGE crouched hh=%.2f\n", core.trv().body.hh);
    in.crouchBtn = false; for (int i = 0; i < 80; ++i) { out = core.step(in, obs); obs = ObsOf(out); }
    const auto vi = core.trv().ventInfo();
    std::printf("WEDGE hh=%.2f r=%.2f gx=%.3f/%.3f\n", vi.hh, vi.r, vi.gx0, vi.gx1);
    const bool compressed = vi.hh < 0.89;
    CHECK(compressed || (vi.gx0 + vi.gx1 >= 0.02));
}
