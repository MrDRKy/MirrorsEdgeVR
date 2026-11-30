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
// Бег вперёд по ровному / ступенчатому подъёму / спуску (ступень 0.25 м в длину, высота h): скорость через 4 с и сколько тиков не на земле
double RunCase(const char* name, double h) {
    Sim s; const double d = 0.25; const int n = 120;
    const double top = h > 0 ? 0 : -h * n;   // для спуска старт на верхней площадке
    s.w.boxes.push_back({{-3, top - 1, -2}, {3, top, 8}});
    for (int i = 0; i < n; ++i) s.w.boxes.push_back({{-3, -3, -2 - (i + 1) * d}, {3, top + h * (i + 1), -2 - i * d}});
    s.obs.feet = (float)top; auto in = Idle(); s.Run(in, 20); in.stickL[1] = 1; in.runIntensity = 1;
    int air = 0; double vmax = 0;
    for (int k = 0; k < 72 * 4; ++k) { s.Run(in, 1); if (!s.out.grounded) ++air; vmax = std::max(vmax, std::hypot(s.out.vel.x, s.out.vel.z)); }
    std::printf("SLOPE %s h=%.2f: v через 4 с=%.2f, макс=%.2f, не на земле %d тиков, z=%.1f feet.y=%.2f\n", name, h, std::hypot(s.out.vel.x, s.out.vel.z), vmax, air, s.out.feet.z, s.out.feet.y);
    return std::hypot(s.out.vel.x, s.out.vel.z);
}
}
TEST(slope_speed_report_flat_up_down) {
    // цепочка Loco+Traversal не должна терять скорость на ступенчатом склоне (жалоба 02.11 на торможение на склоне - причина не здесь, а на стороне игры/следования pawn)
    for (double h : {0.0, 0.05, 0.10, -0.05, -0.10}) CHECK(RunCase(h > 0 ? "вверх" : (h < 0 ? "вниз" : "плоско"), h) > 7.0);
}
