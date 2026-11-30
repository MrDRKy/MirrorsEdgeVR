// Видео 22.10 00:52 (1:43): «боком влепился в стену и побежал наверх — я должен смотреть на стену». Отпрыг вверх цепляется только лицом к стене.
#include "../src/shared/gestures/traversal.hpp"
#include "harness.hpp"
namespace {
struct Kick { bool kicked = false, jumped = false; };
Kick Run(double fx, double fz, bool needFacing, bool air = false) {
    trav::World w; trav::Box b; b.min = {1.0, 0, -3}; b.max = {2.0, 10, 3}; w.boxes.push_back(b);
    trav::Params p; if (!needFacing) trav::setParam(p, "wallKickNeedFacing", 0);
    trav::Traversal t(p, &w); t.teleport(0.0, 0, 0);
    trav::Input i; i.dt = 1. / 90; i.fx = fx; i.fz = fz;
    for (int k = 0; k < 5; ++k) t.step(i);
    t.body.vx = 5.0; i.jump = true;
    Kick out; for (int k = 0; k < (air ? 20 : 1); ++k) { t.step(i); out.kicked |= t.events.wallKicked; out.jumped |= t.events.jumped; i.jump = false; if (air) t.body.vx = std::max(t.body.vx, 5.0); }
    return out;
}
}
TEST(wall_kick_requires_facing_the_wall) {
    CHECK(Run(1, 0, true).kicked);            // лицом к стене: отпрыг
    CHECK(!Run(0, 1, true).kicked);           // бег на стену боком, взгляд вдоль неё: нет
    CHECK(Run(0, 1, false).kicked);           // прежнее поведение (выключатель): по скорости цеплялось
}
