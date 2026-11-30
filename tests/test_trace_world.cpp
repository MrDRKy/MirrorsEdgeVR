#include "harness.hpp"
#include "../core/trace_world.hpp"
#include "../core/drive_core.hpp"
using namespace trav;
TEST(trace_world_ladder_permission_requires_marked_overlap) {
    mevr::TraceWorld q(nullptr); const Aabb near{{0,0,-.2},{.6,2,.2}},far{{5,0,5},{6,2,6}};
    CHECK(!q.ladderAt(near));
    std::vector<Box> bars={Box{{.4,0,-.1},{.5,3,.1},false,true}};q.setBars(&bars);
    CHECK(q.ladderAt(near));CHECK(!q.ladderAt(far));
    bars[0].bar=false;CHECK(!q.ladderAt(near));
}
namespace {
// Эмулятор MovementTrace поверх списка AABB (пол y=0): свип бокса = луч против расширенных боксов; семантика — как измерено в игре.
struct FakeTrace : mevr::TraceIf {
    explicit FakeTrace(const World* w, bool shortBug = false) : w_(w), shortBug_(shortBug) {}
    mevr::TraceHit Trace(const V3& s, const V3& e, const V3& h) const override {
        mevr::TraceHit r = Raw(s, e, h);
        const double L = std::sqrt((e.x - s.x) * (e.x - s.x) + (e.y - s.y) * (e.y - s.y) + (e.z - s.z) * (e.z - s.z));
        if (shortBug_ && r.hit && L > 1e-9 && L < 3.99) { r.loc.x = s.x + (e.x - s.x) * 0.9; r.loc.y = s.y + (e.y - s.y) * 0.9; r.loc.z = s.z + (e.z - s.z) * 0.9; }   // как измерено в ME для коротких трасс
        return r;
    }
    bool shortBug_ = false;
    mevr::TraceHit Raw(const V3& s, const V3& e, const V3& h) const {
        mevr::TraceHit best; double bestT = 2.0;
        const double d[3] = {e.x - s.x, e.y - s.y, e.z - s.z}, o[3] = {s.x, s.y, s.z}, hh[3] = {h.x, h.y, h.z};
        const bool zero = std::fabs(d[0]) + std::fabs(d[1]) + std::fabs(d[2]) < 1e-12;
        auto one = [&](const Box& b) {
            const double lo[3] = {b.min.x - hh[0], b.min.y - hh[1], b.min.z - hh[2]}, hi[3] = {b.max.x + hh[0], b.max.y + hh[1], b.max.z + hh[2]};
            const bool inside = o[0] > lo[0] + 1e-9 && o[0] < hi[0] - 1e-9 && o[1] > lo[1] + 1e-9 && o[1] < hi[1] - 1e-9 && o[2] > lo[2] + 1e-9 && o[2] < hi[2] - 1e-9;
            if (inside) {
                if (zero) { if (0.0 < bestT) { bestT = 0; best = {true, s, {0, 0, 0}}; } return; }
                int k = 0; double pd[6] = {o[0] - lo[0], hi[0] - o[0], o[1] - lo[1], hi[1] - o[1], o[2] - lo[2], hi[2] - o[2]};
                for (int j = 1; j < 6; ++j) if (pd[j] < pd[k]) k = j;
                const double sgn = (k % 2 == 0) ? -1.0 : 1.0; const int ax = k / 2;
                const double nrm[3] = {ax == 0 ? sgn : 0, ax == 1 ? sgn : 0, ax == 2 ? sgn : 0};
                if (d[0] * nrm[0] + d[1] * nrm[1] + d[2] * nrm[2] < 0 && 0.0 < bestT) { bestT = 0; best = {true, s, {nrm[0], nrm[1], nrm[2]}}; }
                return;
            }
            if (zero) return;
            double t0 = 0, t1 = 1; int axis = -1; double sg = 0; bool miss = false;
            for (int i = 0; i < 3 && !miss; ++i) {
                if (std::fabs(d[i]) < 1e-12) { if (o[i] <= lo[i] + 1e-9 || o[i] >= hi[i] - 1e-9) miss = true; continue; }
                double ta = (lo[i] - o[i]) / d[i], tb = (hi[i] - o[i]) / d[i], q = -1;
                if (ta > tb) { std::swap(ta, tb); q = 1; }
                if (ta > t0 - 1e-12 && ta > -1e-12) { t0 = std::max(t0, ta); axis = i; sg = q; }
                t1 = std::min(t1, tb);
                if (t0 > t1) miss = true;
            }
            if (miss || axis < 0 || t0 >= bestT || t0 > 1.0) return;
            bestT = t0;
            best = {true, {o[0] + d[0] * t0, o[1] + d[1] * t0, o[2] + d[2] * t0}, {axis == 0 ? sg : 0, axis == 1 ? sg : 0, axis == 2 ? sg : 0}};
        };
        one(Box{{-1e6, -1e6, -1e6}, {1e6, 0.0, 1e6}});
        for (const Box& b : w_->boxes) one(b);
        return best;
    }
    const World* w_;
};
Input Frame(int i) {
    Input in; in.dt = 1.0 / 72; in.head = {0, 1.7, 0}; in.fx = 0; in.fz = -1;
    in.stickY = 1.0; in.moveIntent = 1.0;
    if (i == 40 || i == 140) in.jump = true;
    for (int h = 0; h < 2; ++h) in.hand[h].pos = {h ? 0.25 : -0.25, 1.2, -0.3};
    return in;
}
}
TEST(trace_world_basic_queries_match_box_world) {
    World w;
    w.boxes.push_back({{-1, 0, -4}, {1, 1.0, -3}});
    FakeTrace ft(&w); mevr::TraceWorld tw(&ft); BoxWorld bw(&w);
    const Aabb stand{{-0.3, 0.0, -0.3}, {0.3, 1.8, 0.3}};
    CHECK(tw.fits(stand) == bw.fits(stand));
    const Aabb inwall{{-0.3, 0.0, -3.5}, {0.3, 1.8, -2.9}};
    CHECK(tw.fits(inwall) == bw.fits(inwall)); CHECK(!tw.fits(inwall));
    for (int ax = 0; ax < 3; ++ax)
        for (double d : {-2.0, -0.5, 0.5, 2.0}) {
            const double a = tw.sweepAxis(stand, ax, d), b = bw.sweepAxis(stand, ax, d);
            CHECK_NEAR(a, b, 1e-6);
        }
    const Aabb nearWall{{-0.3, 0.0, -2.9}, {0.3, 1.8, -2.3}};
    CHECK_NEAR(tw.sweepAxis(nearWall, 2, -3.0), bw.sweepAxis(nearWall, 2, -3.0), 1e-6);
    CHECK_NEAR(tw.surfaceBelow({{-0.3, 1.2, -3.8}, {0.3, 3.0, -3.2}}), 1.0, 1e-6);   // над уступом
    CHECK_NEAR(tw.groundTop(0.0, -3.5, 0.3, 5.0), 1.0, 1e-6);
    CHECK_NEAR(tw.groundTop(0.0, 0.0, 0.3, 5.0), 0.0, 1e-6);
    V3 wp, wn;
    CHECK(tw.rayFirst({0, 0.5, 0}, {0, 0.5, -5}, wp, wn));
    CHECK_NEAR(wp.z, -3.0, 0.011); CHECK_NEAR(wn.z, 1.0, 1e-9);
    CHECK(!tw.rayFirst({0, 0.5, -3.5}, {0, 0.5, -6}, wp, wn));   // начало внутри блока — как у BoxWorld
    V3 fp;
    CHECK(tw.findFlatAbove({0, 0.95, -3.5}, 0.3, 0.5, fp)); CHECK_NEAR(fp.y, 1.0, 1e-6);
    CHECK(tw.plateFree({0, 2.0, 0}, 0.05, 0.001, 0.05)); CHECK(!tw.plateFree({0, 0.5, -3.5}, 0.05, 0.001, 0.05));
}

namespace {
struct InclinedContactTrace : FakeTrace {
    explicit InclinedContactTrace(const World* world) : FakeTrace(world) {}
    bool materialAllows = false;
    double ny = .79;
    mevr::TraceHit Trace(const V3& start, const V3& end, const V3& half) const override {
        auto hit = FakeTrace::Trace(start, end, half);
        if (hit.hit && hit.n.y == 1 && half.x < .01 && end.y < start.y)
            hit.n = {std::sqrt(1 - ny * ny), ny, 0};
        return hit;
    }
    bool AllowsSlopeSlide(const V3&, const V3&, const mevr::TraceHit&) const override {
        return materialAllows;
    }
};

bool DropOntoSlope(Traversal& traversal) {
    traversal.teleport(0, 1.5, 0);
    for (int frame = 0; frame < 120; ++frame) {
        Input input;
        input.dt = 1. / 90;
        traversal.step(input);
        if (traversal.events.landed) return true;
    }
    return false;
}
}

TEST(me_trace_slope_requires_material_at_the_current_ground_contact) {
    World world;
    InclinedContactTrace trace(&world);
    mevr::TraceWorld query(&trace);
    mevr::DriveCore drive(&query);
    Traversal& traversal = drive.trv();

    CHECK(DropOntoSlope(traversal));
    CHECK(!traversal.slopeSlidingNow());

    trace.materialAllows = true;
    CHECK(DropOntoSlope(traversal));
    CHECK(traversal.slopeSlidingNow());

    trace.materialAllows = false;
    Input input;
    input.dt = 1. / 90;
    traversal.step(input);
    CHECK(!traversal.slopeSlidingNow());
    CHECK(traversal.events.slideEnded);

    trace.materialAllows = true;
    trace.ny = .9;
    CHECK(DropOntoSlope(traversal));
    CHECK(!traversal.slopeSlidingNow());

    trace.ny = .59;
    CHECK(DropOntoSlope(traversal));
    CHECK(!traversal.slopeSlidingNow());
}

TEST(me_trace_ordinary_surface_keeps_manual_slide) {
    World world;
    InclinedContactTrace trace(&world);
    mevr::TraceWorld query(&trace);
    mevr::DriveCore drive(&query);
    auto& traversal = drive.trv();
    CHECK(DropOntoSlope(traversal));
    traversal.body.vx = 6;
    Input input;
    input.dt = 1. / 90;
    input.crouch = true;
    traversal.step(input);
    CHECK(traversal.events.slideBegan);
    CHECK(traversal.slidingNow());
    CHECK(!traversal.slopeSlidingNow());
}
TEST(trace_world_scan_wall_finds_nearest_wall_axis_and_gap) {
    World w;
    w.boxes.push_back({{-1, 0, -4}, {1, 3.0, -3}});
    FakeTrace ft(&w); mevr::TraceWorld tw(&ft); BoxWorld bw(&w);
    const Aabb a{{-0.3, 0.5, -3.2}, {0.3, 2.3, -2.6}};   // зазор до стены (грань z=-3 против a.lo[2]=-3.2 => стена внутри?) — сдвинем
    const Aabb b{{-0.3, 0.5, -2.9}, {0.3, 2.3, -2.3}};
    const WallHit x = tw.scanWall(b, 0.3), y = bw.scanWall(b, 0.3);
    CHECK(x.found == y.found); CHECK(x.found);
    CHECK(x.axis == y.axis); CHECK(x.sign == y.sign);
    CHECK_NEAR(x.coord, y.coord, 1e-6); CHECK_NEAR(x.gap, y.gap, 1e-6);
    CHECK_NEAR(x.top, y.top, 0.011);
    (void)a;
    const WallHit far = tw.scanWall({{-0.3, 0.5, 1.0}, {0.3, 2.3, 1.6}}, 0.3);
    CHECK(!far.found);
}
TEST(trace_world_drives_traversal_like_box_world_in_a_scene) {
    World w;
    w.boxes.push_back({{-2, 0, -6}, {2, 0.6, -5}});
    w.boxes.push_back({{-2, 0, -12}, {2, 2.0, -11}});
    FakeTrace ft(&w); mevr::TraceWorld tw(&ft);
    Traversal a(Params{}, &w), b(Params{}, &w);
    b.useQuery(&tw);
    a.teleport(0, 0, 0); b.teleport(0, 0, 0);
    double maxd = 0; int gdiff = 0;
    for (int i = 0; i < 400; ++i) {
        Input in = Frame(i);
        if (!a.ownsVelocity()) { a.body.vx = 0; a.body.vz = -3.0; }
        if (!b.ownsVelocity()) { b.body.vx = 0; b.body.vz = -3.0; }
        a.step(in); b.step(in);
        maxd = std::fmax(maxd, std::fabs(a.body.x - b.body.x) + std::fabs(a.body.c - b.body.c) + std::fabs(a.body.z - b.body.z));
        if (a.body.grounded != b.body.grounded) ++gdiff;
    }
    std::printf("[trace_world] макс. расхождение %.4f м, расхождений grounded %d, запросов на шаг %.1f\n", maxd, gdiff, (double)tw.queries / 400.0);
    CHECK(maxd < 0.05);
    CHECK(gdiff <= 2);
}
TEST(trace_world_is_robust_to_inexact_short_traces_of_the_real_engine) {
    World w;
    w.boxes.push_back({{-1, 0, -4}, {1, 1.0, -3}});
    FakeTrace ft(&w, true); mevr::TraceWorld tw(&ft); BoxWorld bw(&w);
    const Aabb stand{{-0.3, 0.0, -0.3}, {0.3, 1.8, 0.3}}, nearWall{{-0.3, 0.0, -2.9}, {0.3, 1.8, -2.3}};
    for (double d : {-0.05, -0.3, -2.0}) {
        CHECK_NEAR(tw.sweepAxis(stand, 1, d), bw.sweepAxis(stand, 1, d), 1e-6);     // вниз на пол
        CHECK_NEAR(tw.sweepAxis(nearWall, 2, d), bw.sweepAxis(nearWall, 2, d), 1e-6);   // к стене
    }
    CHECK_NEAR(tw.surfaceBelow({{-0.3, 1.2, -3.8}, {0.3, 3.0, -3.2}}), 1.0, 1e-6);
}
TEST(trace_world_idle_standing_synced_from_game_stays_on_floor) {   // регресс из режима тени: тело не должно проваливаться, если ноги чуть ниже пола
    World w; w.boxes.push_back({{-50, -1, -50}, {50, 0.05, 50}});
    FakeTrace ft(&w); mevr::TraceWorld tw(&ft);
    World empty; Traversal t(Params{}, &empty); t.useQuery(&tw);
    for (double feet : {0.046, 0.05, 0.052}) {
        double worst = 0;
        for (int i = 0; i < 72; ++i) {
            t.syncFromGame(0, feet, 0, 0, 0, 0, true);
            Input in; in.dt = 1.0 / 72; in.head = {0, feet + 1.7, 0}; in.fx = 0; in.fz = -1;
            in.hand[0].pos = {-0.25, feet + 1.2, -0.3}; in.hand[1].pos = {0.25, feet + 1.2, -0.3};
            t.step(in);
            worst = std::fmax(worst, std::fabs(t.baseY() - feet));
            if (i > 2) CHECK(t.body.grounded);
        }
        CHECK(worst < 0.01);
    }
}
TEST(trace_world_climbing_matches_box_world_ledge_grab_and_pull) {
    World w; w.boxes.push_back({{0, 0, -2}, {2, 2.0, 2}});
    FakeTrace ft(&w); mevr::TraceWorld tw(&ft);
    Traversal a(Params{}, &w), b(Params{}, &w);
    b.useQuery(&tw); a.teleport(-0.5, 0.5, 0); b.teleport(-0.5, 0.5, 0);
    double maxd = 0; int cdiff = 0; bool everClimbed = false;
    for (int i = 0; i < 240; ++i) {
        Input in; in.dt = 1.0 / 72;
        in.hand[1].pos = {0.45, i < 120 ? 1.22 : 1.22 - (i - 120) * 0.012, 0}; in.hand[1].grip = i < 200; in.hand[1].dir = {1, 0, 0};
        a.step(in); b.step(in);
        maxd = std::fmax(maxd, std::fabs(a.body.x - b.body.x) + std::fabs(a.body.c - b.body.c) + std::fabs(a.body.z - b.body.z));
        if (a.body.climbing != b.body.climbing) ++cdiff;
        everClimbed |= a.body.climbing;
    }
    std::printf("[trace_world] лазание: макс. расхождение %.4f м, расхождений climbing %d, хват был=%d%c", maxd, cdiff, (int)everClimbed, 10);
    CHECK(everClimbed);
    CHECK(maxd < 0.10);   // лестница радиуса (22.11): TraceWorld свейпит боксом (углы ловятся щедрее евклидовой сферы BoxWorld) — на r=0.18 расхождение якоря до ~8 см; обе реализации хватают и лазают
    CHECK(cdiff <= 2);
}
TEST(trace_world_bars_give_grip_anchor_and_traversal_grabs_ladder) {
    World w; w.boxes.push_back({{0.5, -1, -3}, {2, 0, 3}});          // пол у лестницы не нужен для хвата, только как опора
    FakeTrace ft(&w); mevr::TraceWorld tw(&ft);
    std::vector<trav::Box> bars; trav::Box bar; bar.min = {0.45, 0.2, -0.35}; bar.max = {0.49, 3.0, 0.35}; bar.bar = true; bars.push_back(bar);
    tw.setBars(&bars);
    trav::V3 anchor{};
    CHECK(tw.barPoint({0.35, 1.2, 0.1}, {1, 0, 0}, 0.3, anchor));
    CHECK_NEAR(anchor.x, 0.45, 0.01); CHECK_NEAR(anchor.y, 1.2, 0.01);
    CHECK(!tw.barPoint({0.0, 1.2, 0.1}, {1, 0, 0}, 0.3, anchor));       // дальше 30 см — нет
    CHECK(!tw.barPoint({0.35, 4.0, 0.1}, {1, 0, 0}, 0.3, anchor));      // выше стержня — нет
    mevr::TraceWorld none(&ft);
    CHECK(!none.barPoint({0.35, 1.2, 0.1}, {1, 0, 0}, 0.3, anchor));     // без списка стержней — поведение прежнее
    // Traversal, ведомый TraceWorld со стержнем, берётся рукой за стержень и повисает
    World w2; w2.boxes.push_back({{-5, -1, -5}, {5, 0, 5}});
    FakeTrace ft2(&w2); mevr::TraceWorld tw2(&ft2); tw2.setBars(&bars);
    Traversal t(Params{}, &w2); t.useQuery(&tw2); t.teleport(0.0, 0.0, 0.0);
    bool climbed = false;
    for (int i = 0; i < 90; ++i) {
        Input in; in.dt = 1.0 / 72;
        in.hand[1].pos = {0.38, 1.3, 0.1}; in.hand[1].grip = true; in.hand[1].dir = {1, 0, 0};
        t.step(in); climbed |= t.body.climbing;
    }
    CHECK(climbed);
}
