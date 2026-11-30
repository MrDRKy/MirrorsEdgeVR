// Жест «часы»: кисть у лица под взглядом с удержанием -> одно срабатывание.
#include "../core/watch_gesture.hpp"
#include "harness.hpp"
using namespace mevr;
namespace {
Pose Head() { Pose h; h.p = {0, 1.7f, 0}; return h; }   // смотрит вперёд (0,0,-1)
Pose Hand(float x, float y, float z) { Pose h; h.p = {x, y, z}; return h; }
}
TEST(watch_fires_once_after_hold_under_gaze) {
    WatchGesture g; int fired = 0;
    for (int i = 0; i < 100; ++i) fired += g.Update(Head(), Hand(0, 1.55f, -0.30f), true, 0.014f);   // кисть перед лицом, 30 см, ниже на 15 см
    CHECK(fired == 1);
}
TEST(watch_not_when_hand_far_or_out_of_gaze_or_untracked) {
    WatchGesture g; int fired = 0;
    for (int i = 0; i < 120; ++i) fired += g.Update(Head(), Hand(0, 1.55f, -0.7f), true, 0.014f);    // далеко
    for (int i = 0; i < 120; ++i) fired += g.Update(Head(), Hand(0.35f, 1.6f, 0.0f), true, 0.014f);  // сбоку, вне взгляда
    for (int i = 0; i < 120; ++i) fired += g.Update(Head(), Hand(0, 1.55f, -0.3f), false, 0.014f);   // трекинг руки потерян
    CHECK(fired == 0);
}
TEST(watch_needs_hold_and_cooldown) {
    WatchGesture g; int fired = 0;
    for (int i = 0; i < 20; ++i) fired += g.Update(Head(), Hand(0, 1.55f, -0.3f), true, 0.014f);    // 0.28 с — рано
    CHECK(fired == 0);
    for (int k = 0; k < 3; ++k) { for (int i = 0; i < 100; ++i) fired += g.Update(Head(), Hand(0, 1.55f, -0.3f), true, 0.014f); g.Update(Head(), Hand(0, 0.5f, -0.3f), true, 0.014f); }
    CHECK(fired == 1);   // повторы блокирует cooldown (4 с), прошло ~4.2 с общим счётом -> допустим второй, но не третий
}
