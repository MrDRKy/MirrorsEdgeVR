// Подкат не обрывается на краю (26.10): летим со скоростью подката, на посадке продолжаем, пока держим присед.
#include "harness.hpp"
#include "../core/drive_core.hpp"
#include "../core/trace_world.hpp"
namespace {
struct EdgeRun { bool slid = false, airSlide = false, landedSlide = false, ended = false; int why = 0; double minSpeed = 1e9, airMin = 1e9, airMax = 0; int edges = 0; };
EdgeRun Run(bool carry, int hz = 72, double crouchUntil = 3.0) {
    trav::World world; world.boxes.push_back({{-5, 0, -6}, {5, 2, 5}});   // платформа высотой 2 м, край на z=-6
    trav::Params p; if (!carry) trav::setParam(p, "slideEdgeCarry", 0);
    trav::Traversal t(p, &world); t.teleport(0, 2, 0); EdgeRun r; bool wasAir = false;
    for (int n = 0; n < hz * 4; ++n) {
        trav::Input in; in.dt = 1. / hz; in.crouch = n > 2 && n * 1. / hz < crouchUntil;
        if (n < 4) t.body.vz = -7;
        t.step(in);
        if (t.events.slideBegan) r.slid = true;
        if (r.slid && t.mode() == trav::Traversal::Mode::Slide) {
            r.minSpeed = std::min(r.minSpeed, std::hypot(t.body.vx, t.body.vz));
            if (!t.body.grounded) { r.airSlide = true; wasAir = true; const double sp = std::hypot(t.body.vx, t.body.vz); r.airMin = std::min(r.airMin, sp); r.airMax = std::max(r.airMax, sp); }
            else if (wasAir) r.landedSlide = true;
        }
        if (t.events.slideEnded) { r.ended = true; r.why = t.slideEndWhy; r.edges = t.slideDbgEdges; break; }
    }
    return r;
}
}
TEST(slide_edge_carry_keeps_sliding_through_drop_and_continues_on_landing) {
    const EdgeRun r = Run(true);
    CHECK(r.slid); CHECK(r.airSlide); CHECK(r.landedSlide);   // был полёт в режиме подката и посадка в подкат
    CHECK(r.edges >= 1);
    CHECK(r.airMax - r.airMin < 1e-6 && r.airMin > 5.0);   // скорость в полёте не гасится и не меняется
}
TEST(slide_edge_carry_off_still_ends_at_edge_like_before) {
    const EdgeRun r = Run(false);
    CHECK(r.slid); CHECK(!r.airSlide); CHECK(r.ended); CHECK(r.why == 2);
}
TEST(slide_edge_carry_ends_when_crouch_released_in_air_or_after_landing) {
    const EdgeRun r = Run(true, 72, 0.9);   // присед отпущен вскоре после схода с края
    CHECK(r.slid); CHECK(r.ended); CHECK(r.why == 4 || r.why == 3);
}
TEST(slide_edge_carry_caps_flight_time) {
    trav::World world; world.boxes.push_back({{-5, 0, -6}, {5, 40, 5}});   // 40 м вниз: падение дольше slideAirMax
    world.boxes.clear(); world.boxes.push_back({{-5, 30, -6}, {5, 32, 5}});
    trav::Params p; trav::Traversal t(p, &world); t.teleport(0, 32, 0); bool ended = false; int why = 0;
    for (int n = 0; n < 72 * 6 && !ended; ++n) { trav::Input in; in.dt = 1. / 72; in.crouch = n > 2; if (n < 4) t.body.vz = -7; t.step(in); if (t.events.slideEnded) { ended = true; why = t.slideEndWhy; } }
    CHECK(ended); CHECK(why == 6);   // выше slideAirMax слайд сдаётся, дальше обычное падение
}

namespace {
class DownhillTrace final : public mevr::TraceIf {
public:
    explicit DownhillTrace(double grade, double lip = 0) : grade_(grade), lip_(lip) {}

    double Height(double z) const { return z >= 0 ? lip_ : grade_ * std::max(z, -12.0); }
    // The ramp represents a surface explicitly marked as a downhill slide in ME.
    bool AllowsSlopeSlide(const trav::V3&, const trav::V3&, const mevr::TraceHit&) const override { return true; }

    mevr::TraceHit Trace(const trav::V3& a, const trav::V3& b, const trav::V3& half) const override {
        const auto at = [&](double t) { return trav::V3{a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t}; };
        const auto gap = [&](double t) { const auto p = at(t); return p.y - half.y - Height(p.z + half.z); };
        constexpr double tolerance = 1e-7;
        const double start = gap(0), end = gap(1);
        if (start < -tolerance) return end <= start + tolerance ? mevr::TraceHit{true, a, {}} : mevr::TraceHit{};
        if (end >= -tolerance) return {};
        double lo = 0, hi = 1;
        for (int i = 0; i < 40; ++i) {
            const double mid = (lo + hi) * .5;
            if (gap(mid) >= -tolerance) lo = mid;
            else hi = mid;
        }
        const auto hit = at(lo);
        const double z = hit.z + half.z;
        const double grade = z < 0 && z > -12 ? grade_ : 0;
        const double norm = std::hypot(1.0, grade);
        return {true, hit, {0, 1 / norm, -grade / norm}};
    }

private:
    double grade_, lip_;
};

trav::Input DownhillInput() {
    trav::Input input;
    input.dt = 1. / 72;
    return input;
}
}

TEST(downhill_slide_enters_without_crouch_and_exits_on_flat) {
    for (const double grade : {.7, 1.2}) {
        DownhillTrace trace(grade);
        mevr::TraceWorld world(&trace);
        mevr::DriveCore drive(&world);
        auto& t = drive.trv();
        t.teleport(0, trace.Height(-1 + t.params().standR), -1);
        t.body.grounded = true;
        t.body.vz = -4;
        auto input = DownhillInput();
        int starts = 0, ends = 0;
        for (int frame = 0; frame < 240; ++frame) {
            t.step(input);
            starts += t.events.slideBegan;
            ends += t.events.slideEnded;
            if (frame == 40) CHECK(t.slidingNow());
            if (ends) break;
        }
        CHECK(starts == 1);
        CHECK(ends == 1);
        CHECK(t.body.z < -11.5);
        CHECK(!t.slidingNow());
    }
}

TEST(downhill_slide_ignores_flat_shallow_and_uphill_movement) {
    for (const double grade : {0., .25, .8}) {
        DownhillTrace trace(grade);
        mevr::TraceWorld world(&trace);
        mevr::DriveCore drive(&world);
        auto& t = drive.trv();
        t.teleport(0, trace.Height(-4 + t.params().standR), -4);
        t.body.grounded = true;
        t.body.vz = grade == .8 ? 4 : -4;
        t.step(DownhillInput());
        CHECK(!t.events.slideBegan);
    }
}

TEST(downhill_slide_steers_both_ways_and_keeps_heading_on_jump) {
    for (const double side : {-1., 1.}) {
        DownhillTrace trace(.8);
        mevr::TraceWorld world(&trace);
        mevr::DriveCore drive(&world);
        auto& t = drive.trv();
        t.teleport(0, trace.Height(-1 + t.params().standR), -1);
        t.body.grounded = true;
        t.body.vz = -4;
        auto input = DownhillInput();
        input.stickX = side;
        for (int frame = 0; frame < 40; ++frame) t.step(input);
        CHECK(t.slidingNow() && t.body.grounded);
        CHECK(t.body.x * side > .25);
        input.jump = true;
        t.step(input);
        CHECK(t.events.jumped && t.events.slideEnded);
        CHECK(!t.body.grounded && t.body.vy > 0 && t.body.vz < 0);
        CHECK(t.body.vx * side > .5);
    }
}

TEST(downhill_slide_continues_when_manual_slide_lands_after_lip) {
    DownhillTrace trace(1.1, .8);
    mevr::TraceWorld world(&trace);
    mevr::DriveCore drive(&world);
    auto& t = drive.trv();
    t.teleport(0, .8, .3);
    t.body.grounded = true;
    t.body.vz = -5;
    auto input = DownhillInput();
    bool wentAirborne = false, landedSliding = false;
    for (int frame = 0; frame < 100 && !landedSliding; ++frame) {
        const double nextFeet = t.body.c - t.body.hh + (t.body.vy - t.params().gravity * input.dt) * input.dt;
        const double nextSupport = trace.Height(t.body.z + t.body.vz * input.dt + t.body.r);
        input.crouch = !(wentAirborne && nextFeet <= nextSupport);
        t.step(input);
        if (t.slidingNow() && !t.body.grounded) wentAirborne = true;
        landedSliding = wentAirborne && t.body.grounded && t.slidingNow();
    }
    CHECK(wentAirborne);
    CHECK(landedSliding);
}

TEST(downhill_landing_enters_slide_on_contact_without_standing_or_losing_momentum) {
    for (bool tuck : {false, true}) {
        DownhillTrace trace(.8);
        mevr::TraceWorld world(&trace);
        mevr::DriveCore drive(&world);
        auto& t = drive.trv();
        const double z = -4;
        t.teleport(0, trace.Height(z) + 12, z);
        bool landed = false;
        for (int frame = 0; frame < 160 && !landed; ++frame) {
            auto input = DownhillInput();
            input.crouch = tuck && frame == 0;
            const double previousRadius = t.body.r;
            t.step(input);
            if (!t.events.landed) continue;
            landed = true;
            if (tuck) CHECK_NEAR(previousRadius, t.params().tuckR, 1e-9);
            CHECK(t.slopeSlidingNow() && t.events.slideBegan && t.body.grounded);
            CHECK(t.softLanding() && t.lastFallHeight() > 10);
            CHECK_NEAR(t.body.hh, t.params().slideHH, 1e-9);
            CHECK(t.body.vz < -5 && t.body.vy == 0);
        }
        CHECK(landed);
    }
}

TEST(downhill_steering_reversal_preserves_inertia) {
    DownhillTrace trace(.8);
    mevr::TraceWorld world(&trace);
    mevr::DriveCore drive(&world);
    auto& t = drive.trv();
    t.teleport(0, trace.Height(-1 + t.params().standR), -1);
    t.body.grounded = true;
    t.body.vz = -4;
    auto input = DownhillInput();
    input.stickX = 1;
    for (int frame = 0; frame < 35; ++frame) t.step(input);
    CHECK(t.body.vx > 1);
    const double before = t.body.vx;
    input.stickX = -1;
    t.step(input);
    CHECK(t.body.vx > 0 && before - t.body.vx <= 2.2 * input.dt + 1e-6);
    for (int frame = 0; frame < 54; ++frame) t.step(input);
    CHECK(t.slopeSlidingNow() && t.body.vx < 0);
}
