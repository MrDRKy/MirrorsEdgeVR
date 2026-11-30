#include "harness.hpp"
#include "../core/arm_ik.hpp"
#include <limits>
#include <filesystem>
#include <fstream>
#include <sstream>
using namespace mevr;
namespace {
float Len(Vec3 a) { return std::sqrt(a.x * a.x + a.y * a.y + a.z * a.z); }
float Dot(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
bool Finite(Vec3 a) { return std::isfinite(a.x) && std::isfinite(a.y) && std::isfinite(a.z); }
const float U = 0.2457f, F = 0.2580f;   // длины верхней руки и предплечья оригинального рига ME, м
}
TEST(arm_ik_reachable_keeps_segment_lengths_and_hits_target) {
    const Vec3 sh{0, 0, 1.4f}, tg{0.25f, 0.25f, 1.2f};
    const ArmIkOut o = SolveArm(sh, tg, {1, 0, -0.5f}, U, F);
    CHECK(o.reached);
    CHECK_NEAR(Len(o.elbow - sh), U, 1e-4);
    CHECK_NEAR(Len(o.hand - o.elbow), F, 1e-4);
    CHECK_NEAR(Len(o.hand - tg), 0.0, 1e-4);
}
TEST(arm_ik_out_of_reach_stretches_toward_target) {
    const Vec3 sh{0, 0, 1.4f}, tg{0, 1.5f, 1.4f};
    const ArmIkOut o = SolveArm(sh, tg, {1, 0, 0}, U, F);
    CHECK(!o.reached);
    CHECK_NEAR(Len(o.hand - sh), U + F, 1e-3);
    CHECK(o.hand.y > 0.4f && std::fabs(o.hand.x) < 1e-3 && std::fabs(o.hand.z - 1.4f) < 1e-3);
    CHECK(o.stretch > 0.5f);
}
TEST(arm_ik_elbow_bends_toward_pole) {
    const Vec3 sh{0, 0, 1.4f}, tg{0, 0.3f, 1.4f};
    const ArmIkOut a = SolveArm(sh, tg, {1, 0, 0}, U, F), b = SolveArm(sh, tg, {-1, 0, 0}, U, F), c = SolveArm(sh, tg, {0, 0, -1}, U, F);
    CHECK(a.elbow.x > 0.05f); CHECK(b.elbow.x < -0.05f); CHECK(c.elbow.z < 1.4f - 0.05f);
}
TEST(arm_ik_degenerate_inputs_stay_finite) {
    const Vec3 sh{0, 0, 1.4f};
    ArmIkOut o = SolveArm(sh, sh, {1, 0, 0}, U, F);                 // кисть в плече
    CHECK(Finite(o.elbow) && Finite(o.hand));
    o = SolveArm(sh, {0, 0.3f, 1.4f}, {0, 1, 0}, U, F);             // полюс вдоль оси руки
    CHECK(Finite(o.elbow) && Finite(o.hand));
    o = SolveArm(sh, {0, 0.3f, 1.4f}, {0, 0, 0}, U, F);             // нулевой полюс
    CHECK(Finite(o.elbow) && Finite(o.hand));
    o = SolveArm(sh, {NAN, 0, 0}, {1, 0, 0}, U, F);                 // мусор на входе
    CHECK(Finite(o.elbow) && Finite(o.hand));
}
TEST(arm_ik_continuous_sweep_has_no_elbow_flip) {
    const Vec3 sh{0, 0, 1.4f}; Vec3 prev{};
    float worst = 0;
    for (int k = 0; k <= 200; ++k) {
        const float a = -1.5f + 3.0f * k / 200;   // дуга кисти перед телом
        const Vec3 tg{0.35f * std::sin(a), 0.35f * std::cos(a), 1.3f};
        const ArmIkOut o = SolveArm(sh, tg, DefaultElbowPole(0, +1), U, F);
        if (k) worst = std::max(worst, Len(o.elbow - prev));
        prev = o.elbow;
    }
    CHECK(worst < 0.05f);
}
TEST(arm_ik_shoulder_estimate_follows_head_yaw_and_side) {
    const Vec3 head{1, 2, 1.7f};
    const Vec3 r = EstimateShoulder(head, 0, +1, 0.36f, 0.20f), l = EstimateShoulder(head, 0, -1, 0.36f, 0.20f);
    CHECK_NEAR(Len(r - l), 0.36, 1e-4);
    CHECK_NEAR(r.z, 1.5, 1e-4);
    CHECK_NEAR((r.x + l.x) * 0.5f, 1.0, 1e-4);
    // yaw 0 = взгляд по +Y (как у UE→мод), правое плечо на +X; поворот на 90° влево переносит правое плечо на +Y
    const Vec3 r90 = EstimateShoulder(head, 1.5707963f, +1, 0.36f, 0.20f);
    CHECK(r.x > head.x + 0.1f);
    CHECK_NEAR(r90.x, head.x, 1e-4);
    CHECK_NEAR(r90.y, head.y + 0.18f, 1e-4);
    CHECK_NEAR(r90.z, head.z - 0.20f, 1e-4);
}
TEST(arm_ik_default_pole_points_outward_and_down) {
    const Vec3 pr = DefaultElbowPole(0, +1), pl = DefaultElbowPole(0, -1);
    CHECK(pr.x > 0.2f && pl.x < -0.2f);
    CHECK(pr.z < 0 && pl.z < 0);
}

TEST(arm_ik_too_close_target_is_not_reached_and_preserves_lengths) {
    const Vec3 shoulder{0, 0, 1.4f};
    for (float distance : {0.0f, 0.001f, 0.012f}) {
        const auto o = SolveArm(shoulder, shoulder + Vec3{0, distance, 0}, {1, 0, 0}, U, F);
        CHECK(!o.reached);
        CHECK(Finite(o.elbow) && Finite(o.hand));
        CHECK_NEAR(Len(o.elbow - shoulder), U, 1e-4);
        CHECK_NEAR(Len(o.hand - o.elbow), F, 1e-4);
        CHECK(o.stretch == 0);
    }
}
TEST(arm_ik_invalid_lengths_return_finite_failure) {
    const Vec3 shoulder{1, 2, 3};
    for (float bad : {std::numeric_limits<float>::infinity(), -std::numeric_limits<float>::infinity(),
                      std::numeric_limits<float>::quiet_NaN(), std::numeric_limits<float>::max(), 0.0f, -1.0f}) {
        for (int side = 0; side < 2; ++side) {
            const auto o = SolveArm(shoulder, {1, 2.3f, 3}, {1, 0, 0}, side ? U : bad, side ? bad : F);
            CHECK(!o.reached);
            CHECK(Finite(o.elbow) && Finite(o.hand) && std::isfinite(o.stretch));
            CHECK_NEAR(Len(o.hand - shoulder), 0, 1e-6);
        }
    }
}
TEST(arm_ik_stretch_is_nonnegative_at_outer_reach_boundary) {
    const Vec3 shoulder{};
    for (float scale : {0.9998f, 0.9999f, 0.99995f, 1.0f, 1.0001f, 2.0f}) {
        const auto o = SolveArm(shoulder, {0, (U + F) * scale, 0}, {1, 0, 0}, U, F);
        CHECK(o.stretch >= 0);
        CHECK_NEAR(o.stretch, std::max(0.0f, (U + F) * scale - (U + F)), 1e-6);
        CHECK_NEAR(Len(o.elbow - shoulder), U, 1e-4);
        CHECK_NEAR(Len(o.hand - o.elbow), F, 1e-4);
    }
}
TEST(arm_ik_numerically_unsafe_reach_returns_finite_failure) {
    const Vec3 shoulder{1, 2, 3};
    const auto o = SolveArm(shoulder, {std::numeric_limits<float>::max(), 0, 0}, {1, 0, 0}, U, F);
    CHECK(!o.reached);
    CHECK(Finite(o.elbow) && Finite(o.hand) && std::isfinite(o.stretch));
}
TEST(arm_ik_matches_frozen_python_contact_planner_after_axis_conversion) {
    const auto path=std::filesystem::path(__FILE__).parent_path() / "data/arm_ik_contact.csv";
    std::ifstream stream(path); CHECK(stream.good());
    std::string line; std::getline(stream,line); int rows=0;
    while(std::getline(stream,line)) {
        for(char& c:line) if(c==',') c=' ';
        std::istringstream values(line); float upper,fore; Vec3 shoulder,target,pole,elbow;
        CHECK(bool(values >> upper >> fore >> shoulder.x >> shoulder.y >> shoulder.z >> target.x >> target.y >> target.z
                         >> pole.x >> pole.y >> pole.z >> elbow.x >> elbow.y >> elbow.z));
        const auto out=SolveArm(shoulder,target,pole,upper,fore);
        CHECK(out.reached);
        CHECK_NEAR(Len(out.elbow-elbow),0,2e-5);
        CHECK_NEAR(Len(out.hand-target),0,1e-6);
        ++rows;
    }
    CHECK(rows==18);
}
TEST(arm_ik_pole_magnitude_does_not_change_segment_lengths) {
    for(float magnitude : {1e-20f,1.0f,1e20f}) {
        const auto out=SolveArm({}, {0,.3f,0}, {magnitude,0,0}, U,F);
        CHECK(out.reached);
        CHECK(Finite(out.elbow) && Finite(out.hand));
        CHECK_NEAR(Len(out.elbow),U,1e-4);
        CHECK_NEAR(Len(out.hand-out.elbow),F,1e-4);
        CHECK(out.elbow.x>.1f);
    }
}
TEST(arm_ik_unsafe_cosine_numerator_returns_finite_failure) {
    const auto out=SolveArm({}, {0,1.8e19f,0}, {1,0,0},1.7e19f,3e18f);
    CHECK(!out.reached);
    CHECK(Finite(out.elbow) && Finite(out.hand) && std::isfinite(out.stretch));
}
TEST(arm_ik_body_variant_works_in_y_up_frame) {
    const Vec3 head{0, 1.7f, 0}, right{1, 0, 0}, up{0, 1, 0};
    const Vec3 hand{0.30f, 1.35f, -0.35f};   // правая кисть впереди и справа
    const ArmIkOut o = SolveArmBody(head, right, up, hand, +1, 0.36f, 0.20f, U, F);
    const Vec3 sh{0.18f, 1.5f, 0};
    CHECK(o.reached);
    CHECK_NEAR(Len(o.elbow - sh), U, 1e-4);
    CHECK_NEAR(Len(o.hand - o.elbow), F, 1e-4);
    CHECK(o.elbow.y < sh.y);   // локоть ниже плеча
    const ArmIkOut l = SolveArmBody(head, right, up, {-0.30f, 1.35f, -0.35f}, -1, 0.36f, 0.20f, U, F);
    CHECK(l.elbow.x < o.elbow.x);   // левый локоть левее правого
}
