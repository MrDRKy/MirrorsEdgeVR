#include "harness.hpp"
#include "../core/offhand_attach.hpp"
using namespace mevr::wpn;
// 30.10: на пистолете вторая рука крепится к ведущей намертво и не влияет на прицел.
TEST(offhand_attach_follows_main_hand_rigidly) {
    mevr::OffhandAttach a; const Q r0 = AxisAngle({0, 0, 1}, 0.3), l0 = AxisAngle({1, 0, 0}, 0.7); const V3 p0{10, 20, 30}, lp0{14, 18, 31};
    a.Capture(r0, p0, l0, lp0);
    Q lr; V3 lp; a.Place(r0, p0, &lr, &lp);                       // без движения ведущей — там же, где захватили
    CHECK(Len(lp - lp0) < 1e-9 && std::fabs(lr.w * l0.w + lr.x * l0.x + lr.y * l0.y + lr.z * l0.z) > 1 - 1e-9);
    const Q r1 = Mul(AxisAngle({0, 1, 0}, 1.1), r0); const V3 p1{-5, 7, 2};
    a.Place(r1, p1, &lr, &lp);                                      // ведущую повернули и сдвинули: опорная — тот же жёсткий оффсет
    CHECK(Len(Rotate(Conj(r1), lp - p1) - Rotate(Conj(r0), lp0 - p0)) < 1e-9);
}
TEST(offhand_attach_release_clears_state) {
    mevr::OffhandAttach a; CHECK(!a.active); a.Capture(Q{}, V3{}, Q{}, V3{1, 0, 0}); CHECK(a.active); a.Release(); CHECK(!a.active);
}
