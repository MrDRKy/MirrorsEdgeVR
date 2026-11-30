// Витнес [fpsdist] (спека ME_FPS_PHASELOCK_2026_11_22): распределение интервалов Present
// и числа публикаций views хоста между Present'ами за окно. Чистая логика без Windows.
#include "harness.hpp"
#include "../core/fps_dist.hpp"

using namespace mevr;

TEST(fpsdist_empty_snapshot) {
    FpsDist d;
    const auto s = d.Take();
    CHECK(s.empty());
    CHECK(s.n == 0);
}

TEST(fpsdist_single_sample) {
    FpsDist d;
    d.Add(13.9, 1);
    const auto s = d.Take();
    CHECK(s.n == 1);
    CHECK_NEAR(s.p50, 13.9, 1e-9);
    CHECK_NEAR(s.p95, 13.9, 1e-9);
    CHECK_NEAR(s.max, 13.9, 1e-9);
}

TEST(fpsdist_percentiles_known_set) {
    FpsDist d;
    d.Add(40, 1); d.Add(10, 1); d.Add(30, 1); d.Add(20, 1);
    const auto s = d.Take();
    CHECK(s.n == 4);
    CHECK_NEAR(s.p50, 20, 1e-9);   // nearest-rank ceil(4*0.5)-1 = 1
    CHECK_NEAR(s.p95, 40, 1e-9);   // ceil(4*0.95)-1 = 3
    CHECK_NEAR(s.max, 40, 1e-9);
}

TEST(fpsdist_pubs_between_counts) {
    FpsDist d;
    d.Add(13.9, 0);   // хост не успел опубликовать -> хост повторит кадр
    d.Add(13.9, 1);   // идеальный 1:1
    d.Add(13.9, 5);   // волна: игра отстала
    d.Add(13.9, 1);
    const auto s = d.Take();
    CHECK(s.n == 4);
    CHECK(s.pub0 == 1);
    CHECK(s.pub1 == 2);
    CHECK(s.pub2 == 1);
    CHECK(s.pubMax == 5);
}

TEST(fpsdist_take_resets_window) {
    FpsDist d;
    d.Add(13.9, 1); d.Add(28, 2);
    CHECK(!d.Take().empty());
    const auto s2 = d.Take();
    CHECK(s2.empty());
    CHECK(s2.pub0 == 0 && s2.pub1 == 0 && s2.pub2 == 0 && s2.pubMax == 0);
}

TEST(fpsdist_ring_keeps_latest) {
    FpsDist d;
    for (int i = 0; i < FpsDist::kCap; ++i) d.Add(10, 1);
    for (int i = 0; i < 7; ++i) d.Add(100, 2);   // перезаполнили кольцо: остались последние 7
    const auto s = d.Take();
    CHECK(s.n == FpsDist::kCap);
    CHECK_NEAR(s.max, 100, 1e-9);
    CHECK_NEAR(s.p50, 10, 1e-9);      // 505 из 512 — старые по 10
    CHECK(s.pub2 == 7);
    CHECK(s.pub1 == FpsDist::kCap);
}

TEST(fpsdist_unsorted_input_order_irrelevant) {
    FpsDist d;
    const double iv[6] = {15, 12, 20, 13, 14, 90};
    for (double v : iv) d.Add(v, 1);
    const auto s = d.Take();
    CHECK(s.n == 6);
    CHECK_NEAR(s.p50, 14, 1e-9);    // sorted: 12 13 14 15 20 90, nearest-rank ceil(6/2)-1 = 2 -> 14
    CHECK_NEAR(s.max, 90, 1e-9);
}
