#include "harness.hpp"
#include "../src/shared/gestures/traversal.hpp"
using namespace trav;
namespace {
// Обёртка-счётчик: все запросы идут в BoxWorld, но через внешний интерфейс (как будет с трассами игры).
struct Counting : WorldQuery {
    explicit Counting(const World* w) : in(w) {}
    BoxWorld in; mutable long n = 0;
    bool fits(const Aabb& a) const override { ++n; return in.fits(a); }
    double sweepAxis(const Aabb& a, int ax, double d) const override { ++n; return in.sweepAxis(a, ax, d); }
    double groundTop(double x, double z, double r, double y) const override { ++n; return in.groundTop(x, z, r, y); }
    double surfaceBelow(const Aabb& a) const override { ++n; return in.surfaceBelow(a); }
    bool sphereSweep(const V3& a, const V3& b, double r, Hit& h) const override { ++n; return in.sphereSweep(a, b, r, h); }
    bool findFlatAbove(const V3& s, double sh, double fs, V3& fp) const override { ++n; return in.findFlatAbove(s, sh, fs, fp); }
    bool rayFirst(const V3& A, const V3& B, V3& wp, V3& wn) const override { ++n; return in.rayFirst(A, B, wp, wn); }
    bool plateFree(const V3& c, double hx, double hy, double hz) const override { ++n; return in.plateFree(c, hx, hy, hz); }
    bool barPoint(const V3& P, const V3& D, double m, V3& a) const override { ++n; return in.barPoint(P, D, m, a); }
    WallHit scanWall(const Aabb& a, double d) const override { ++n; return in.scanWall(a, d); }
    const std::vector<HookPoint>* hooks() const override { return in.hooks(); }
};
Input Frame(int i) {
    Input in; in.dt = 1.0 / 72; in.head = {0, 1.7, 0}; in.fx = 0; in.fz = -1;
    in.stickY = 1.0; in.moveIntent = 1.0;
    if (i == 40 || i == 140) in.jump = true;
    for (int h = 0; h < 2; ++h) { in.hand[h].pos = {h ? 0.25 : -0.25, 1.2, -0.3}; }
    return in;
}
}
TEST(world_query_external_backend_matches_builtin_box_world_frame_by_frame) {
    World w;
    w.boxes.push_back({{-2, 0, -6}, {2, 0.6, -5}});          // ступенька-уступ на пути
    w.boxes.push_back({{-2, 0, -12}, {2, 2.0, -11}});        // стена
    Traversal a(Params{}, &w), b(Params{}, &w);
    Counting c(&w);
    b.useQuery(&c);
    a.teleport(0, 0, 0); b.teleport(0, 0, 0);
    double maxd = 0;
    for (int i = 0; i < 400; ++i) {
        Input in = Frame(i);
        if (!a.ownsVelocity()) { a.body.vx = 0; a.body.vz = -3.0; }
        if (!b.ownsVelocity()) { b.body.vx = 0; b.body.vz = -3.0; }
        a.step(in); b.step(in);
        maxd = std::fmax(maxd, std::fabs(a.body.x - b.body.x) + std::fabs(a.body.c - b.body.c) + std::fabs(a.body.z - b.body.z));
        CHECK(a.body.grounded == b.body.grounded);
    }
    CHECK_NEAR(maxd, 0.0, 1e-12);
    CHECK(c.n > 0);   // запросы действительно шли через внешний интерфейс
    std::printf("[world_query] запросов на шаг: %.1f\n", (double)c.n / 400.0);
}
TEST(world_query_without_world_still_has_floor) {
    Traversal t(Params{}, nullptr);
    t.teleport(0, 0, 0);
    for (int i = 0; i < 20; ++i) { Input in = Frame(i); t.body.vx = 0; t.body.vz = 0; t.step(in); }
    CHECK(t.body.grounded);
}
