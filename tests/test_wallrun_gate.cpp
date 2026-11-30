#include "harness.hpp"
#include "../src/shared/gestures/traversal.hpp"
// Фидбек 16.11 (T-4EF43132): «один раз предположительно неверно отпрыгнул с wallrun» сразу после упора в стену на земле.
// Предохранитель: свежий наземный упор (wallRunBlockGate с) запрещает вход в воллран — прыжок остаётся прыжком.
TEST(wallrun_not_entered_right_after_ground_block) {
    trav::World w; trav::Params P; P.wallJumpEnabled = false; P.diveEnabled = false;
    w.boxes.push_back({{1.0, 0, -80}, {2.0, 2.4, 80}});   // стена с нормалью -x
    trav::Traversal t(P, &w);
    t.teleport(0.1, 0, 0);
    trav::Input i; i.dt = 1.0 / 72; i.moveIntent = 1; i.fx = 0; i.fz = 1;
    // разгон вдоль стены
    for (int k = 0; k < 10; ++k) { if (!t.ownsVelocity()) { t.body.vx = 0; t.body.vz = 6; } t.step(i); }
    CHECK(t.body.grounded);
    // наземный упор в стену
    for (int k = 0; k < 20; ++k) { if (!t.ownsVelocity()) { t.body.vx = 4; t.body.vz = 6; } t.step(i); }
    CHECK(t.groundBlocked());
    // сразу прыжок вдоль стены
    bool began = false;
    for (int k = 0; k < 90; ++k) { i.jump = (k < 3); if (!t.ownsVelocity()) { t.body.vx = 1.6; t.body.vz = 6; } t.step(i); began |= t.events.wallRunBegan; }
    CHECK(!began);   // сейчас: воллран берётся и «отпрыгивает» игрока
}
TEST(wallrun_entered_normally_without_recent_block) {
    trav::World w; trav::Params P; P.wallJumpEnabled = false; P.diveEnabled = false;
    w.boxes.push_back({{1.0, 0, -80}, {2.0, 2.4, 80}});
    trav::Traversal t(P, &w);
    t.teleport(0.1, 0, 0);
    trav::Input i; i.dt = 1.0 / 72; i.moveIntent = 1; i.fx = 0; i.fz = 1;
    for (int k = 0; k < 10; ++k) { if (!t.ownsVelocity()) { t.body.vx = 0; t.body.vz = 6; } t.step(i); }
    bool began = false;
    for (int k = 0; k < 90; ++k) { i.jump = (k < 3); if (!t.ownsVelocity()) { t.body.vx = 1.6; t.body.vz = 6; } t.step(i); began |= t.events.wallRunBegan; }
    CHECK(began);   // гейт не ломает штатный вход с чистого разгона
}
