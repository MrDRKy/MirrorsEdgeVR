#include "harness.hpp"
#include "../core/leg_level.hpp"

// F1 «ноги в камере»: закон уровня таза (спека docs/specs/ME_LEGS_IN_CAMERA_2026_11_21.md).
using namespace mevr;

namespace {
LegLevelIn Air(double gap, double corr = 0, double dt = 1.0 / 60.0) {
    LegLevelIn in; in.dt = dt; in.grounded = false; in.air = true; in.haveRef = true;
    in.gap = gap; in.refGap = 62; in.corr = corr; return in;
}
}  // namespace

TEST(leg_level_grounded_snaps_to_zero_even_from_big_correction) {
    LegLevelIn in = Air(40); in.grounded = true; in.corr = -70;   // выход на уступ: было -70
    const LegLevelOut o = LegLevelStep(in);
    CHECK(o.corr == 0.0);                                        // мгновенно: ноги пристёгнуты к полу
}

TEST(leg_level_quiet_decays_exponentially) {
    LegLevelIn in = Air(40, -60); in.air = false; in.haveRef = false;   // нет эталона/покой
    const double c0 = in.corr;
    in.corr = LegLevelStep(in).corr;   // один шаг: e^{-6/60}
    CHECK_NEAR(in.corr, c0 * std::exp(-6.0 / 60.0), 1e-9);
    CHECK(in.corr > c0);
    for (int i = 0; i < 400; ++i) { in.corr = LegLevelStep(in).corr; }
    CHECK(std::fabs(in.corr) < 1.0);
}

TEST(leg_level_air_converges_down_and_holds_reference) {
    LegLevelIn in = Air(50);   // таз на 18 uu ближе эталона: меш нужно вниз
    for (int i = 0; i < 120; ++i) in.corr = LegLevelStep(in).corr;   // ошибка постоянная (без модели объекта)
    CHECK(in.corr < -5.0);
    CHECK(in.corr >= -120.0);   // упёрлась в нижнюю границу, не глубже
    LegLevelIn up = Air(80, -50);   // таз слишком низко: меш вверх, но не быстрее 8/с
    const double before = up.corr;
    up.corr = LegLevelStep(up).corr;
    CHECK(up.corr > before && up.corr <= before + (80 - 62 - 6) * (1.0 / 60.0) * 8.0 + 1e-9);
}

TEST(leg_level_asymmetric_rate_fast_when_pelvis_too_close) {
    // большая отрицательная ошибка (-60): сходится быстрее, чем прежние фиксированные 8/с
    LegLevelIn fast = Air(62 + 6 - 60);   // err = -60
    const double stepFast = LegLevelStep(fast).corr;
    CHECK(stepFast <= -60 * (1.0 / 60.0) * 8.0);              // строго быстрее 8/с
    CHECK(stepFast <= -60 * (1.0 / 60.0) * 24.0 + 1e-6);      // как минимум rate 24
    // маленькая ошибка: почти базовая скорость (8 + 0.6*|err|)
    LegLevelIn slow = Air(62 + 6 - 5);   // err = -5
    const double stepSlow = LegLevelStep(slow).corr;
    CHECK_NEAR(stepSlow, -5 * (1.0 / 60.0) * (8.0 + 0.6 * 5.0), 1e-9);
}

TEST(leg_level_climbing_begin_seeds_target_in_one_step) {
    LegLevelIn in = Air(50, -3);   // было -3 (почти ноль), ошибка err = 50-62-6 = -18
    in.climbingBegan = true;
    const LegLevelOut o = LegLevelStep(in);
    CHECK(o.seeded);
    CHECK(o.corr <= -20.0 && o.corr >= -22.0);   // сразу целевая: corr_prev + err = -21
    // продолжение без seed идёт уже с нового значения вниз
    in.climbingBegan = false; in.corr = o.corr;
    const LegLevelOut o2 = LegLevelStep(in);
    CHECK(!o2.seeded && o2.corr < in.corr && o2.corr >= -120.0);
}

TEST(leg_level_seed_respects_bounds) {
    LegLevelIn in = Air(300);   // err = 300-68 = +232 → верхняя граница
    in.climbingBegan = true;
    CHECK(LegLevelStep(in).corr == 75.0);
    LegLevelIn dn = Air(-150);  // err = -218 → нижняя граница
    dn.climbingBegan = true;
    CHECK(LegLevelStep(dn).corr == -120.0);
    LegLevelIn clamped = Air(-60, -110);   // err = -128, corr -110 → не ниже -120
    clamped.air = true;
    CHECK(LegLevelStep(clamped).corr >= -120.0);
}

TEST(leg_level_no_reference_decays_even_in_air) {
    LegLevelIn in = Air(40, -40); in.haveRef = false;
    const LegLevelOut o = LegLevelStep(in);
    CHECK(o.corr > -40.0 && o.corr < 0.0);   // затухание, не погоня за эталоном
}

// 22.11: жёсткий пол «таз не выше глаз − 30» — вне rate-лимита (рывок перехвата уносит таз к глазам)
TEST(leg_level_hard_floor_adds_beyond_rate_limit) {
    LegLevelIn in = Air(10, -30);   // таз на 10 от глаз (выше плоскости 30), rate дал бы -27 за шаг
    const LegLevelOut o = LegLevelStep(in);
    CHECK(o.hardClamped);
    // rate: err=-54, rate=30 → -27; hard: gap-hardGap=-20 добавкой мгновенно → -30-27-20 = -77 (без клэмпа)
    CHECK(o.corr <= -70.0);
    CHECK(o.corr >= -120.0);
    // обычные ошибки не задеваются
    LegLevelIn calm = Air(50, -5);
    const LegLevelOut oc = LegLevelStep(calm);
    CHECK(!oc.hardClamped);
}
