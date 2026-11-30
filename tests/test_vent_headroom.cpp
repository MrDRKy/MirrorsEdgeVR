#include "harness.hpp"
#include "../core/drive_core.hpp"
using namespace mevr;
// Лог 02.11 13:48 (вход в вентиляцию, 189.7-191.4 с): капсула «вырастала» до потолка (зазор 0.02 м), и любой порожек пола выше 2 см
// останавливал ход (moveH не может подняться на ступеньку без места над головой) — игрок стоял, стик вперёд. Нужен запас над головой.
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
double Crawl(double bumpH) {
    Sim s;
    s.w.boxes.push_back({{-3, -1, -9}, {3, 0, 3}});            // пол
    s.w.boxes.push_back({{-3, 1.42, -9}, {3, 3, 3}});         // потолок вентиляции 1.42 м
    if (bumpH > 0) s.w.boxes.push_back({{-3, 0, -3.2}, {3, bumpH, -3.0}});   // порожек пола поперёк
    auto in = Idle(); s.Run(in, 20);
    in.crouchBtn = true; s.Run(in, 20);
    in.crouchBtn = false; s.Run(in, 40);                       // отпустили: под потолком встать нельзя — капсула растёт до максимума
    in.stickL[1] = 1; in.runIntensity = 0.5f;
    s.Run(in, 72 * 6);
    return s.out.feet.z;
}
}
TEST(vent_floor_bump_does_not_stop_crawl) {
    const double flat = Crawl(0), bump = Crawl(0.05);
    std::printf("VENT flat z=%.2f bump5cm z=%.2f\n", flat, bump);
    CHECK(flat < -3.5);          // по ровному полу проходим порожек (за 6 с)
    CHECK(bump < -3.4);          // порожек 5 см не должен останавливать
}
