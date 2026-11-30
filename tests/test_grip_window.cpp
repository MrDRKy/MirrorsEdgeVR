#include "harness.hpp"
#include "../src/shared/gestures/traversal.hpp"
using namespace trav;

// HMD 26.11 (видео 08:52–09:22): «клайм должен перестать искать через 3 с после зажатия грипа; держу дольше — это просто кулак».
// Стена x 1.0..1.6, кромка y=0.2 (как в test_grip_ladder). Рука сжата вдали от стены, затем, не отпуская грип, подносится к кромке.
namespace {
struct WinCase {
    World w; BoxWorld bw{&w}; Params p; Traversal t;
    explicit WinCase(double window) : p([&] { Params q; q.gripSearchWindow = window; return q; }()), t(p, &w) {
        w.boxes.push_back({{1.0, -1.0, -1.0}, {1.6, 0.2, 1.0}});
        t.useQuery(&bw);
    }
    // n тиков 72 Гц с рукой в точке (hx, hy) и заданным грипом; true — если за это время вошли в лазание
    bool Hold(double sec, double hx, double hy, bool grip) {
        const int n = int(sec * 72.0 + 0.5);
        for (int k = 0; k < n; ++k) {
            Input in; in.dt = 1. / 72;
            in.hand[1].pos = {hx, hy, 0}; in.hand[1].grip = grip; in.hand[1].dir = {1, 0, 0};
            t.step(in);
            if (t.body.climbing) return true;
        }
        return false;
    }
};
}

TEST(grip_window_default_is_3s) { Params p; CHECK(p.gripSearchWindow > 2.99 && p.gripSearchWindow < 3.01); }

TEST(grip_search_works_inside_window) {   // сжал вдали, через 1 с поднёс к кромке — хват есть
    WinCase c(3.0);
    CHECK(!c.Hold(1.0, 0.3, 0.25, true));
    CHECK(c.Hold(0.5, 0.92, 0.25, true));
}

TEST(grip_held_longer_than_window_is_just_fist) {   // сжал вдали, держит 3.5 с, поднёс к кромке — поиска нет
    WinCase c(3.0);
    CHECK(!c.Hold(3.5, 0.3, 0.25, true));
    CHECK(!c.Hold(1.0, 0.92, 0.25, true));
}

TEST(grip_repress_reopens_window) {   // отпустил и сжал снова у кромки — хват снова ищется
    WinCase c(3.0);
    CHECK(!c.Hold(3.5, 0.3, 0.25, true));
    CHECK(!c.Hold(0.2, 0.92, 0.25, false));
    CHECK(c.Hold(0.5, 0.92, 0.25, true));
}

TEST(grip_window_zero_keeps_old_unlimited_search) {   // 0 — окно выключено (прежнее поведение)
    WinCase c(0.0);
    CHECK(!c.Hold(3.5, 0.3, 0.25, true));
    CHECK(c.Hold(0.5, 0.92, 0.25, true));
}
