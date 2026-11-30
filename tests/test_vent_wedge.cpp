#include "harness.hpp"
#include "../core/drive_core.hpp"
using namespace mevr;
// Лог 04.11 10:43-11:00 (вентиляция, 105-119 с): капсула r=0.18 зажата со всех сторон (зазоры 0.00/0.00/0.00/0.00), стик вперёд, скорость 0.
// unfold растил только высоту; радиус не сужался, когда над головой нет места. Щель уже поджатой капсулы, но шире squeezeR: должны пройти.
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
double Slot(double halfW) {
    Sim s;
    s.w.boxes.push_back({{-3, -1, -12}, {3, 0, 3}});            // пол
    s.w.boxes.push_back({{-3, 1.42, -12}, {3, 3, 3}});          // потолок 1.42 м
    s.w.boxes.push_back({{-3, 0, -12}, {-halfW, 1.42, -3}});    // левая стенка щели
    s.w.boxes.push_back({{halfW, 0, -12}, {3, 1.42, -3}});      // правая
    auto in = Idle(); s.Run(in, 20);
    in.crouchBtn = true; s.Run(in, 20);
    in.crouchBtn = false; s.Run(in, 40);
    in.stickL[1] = 1; in.runIntensity = 0.5f;
    s.Run(in, 72 * 8);
    return s.out.feet.z;
}
}
TEST(vent_slot_narrower_than_tuck_is_passable) {
    const double wide = Slot(0.30), narrow = Slot(0.15);   // щель 0.60 м и 0.30 м
    std::printf("VENT_WEDGE wide z=%.2f narrow(0.30) z=%.2f\n", wide, narrow);
    CHECK(wide < -5.0);
    CHECK(narrow < -5.0);   // r=0.18 (поджатая) не лезет, должна сузиться до <=0.15
}
