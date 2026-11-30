// Видео 22.10 (1:11–3:13): «перекат идёт по диагонали, а должен прямо». Направление кувырка — по взгляду (rollByGaze), выключатель — прежнее по скорости.
#include "../src/shared/gestures/traversal.hpp"
#include "harness.hpp"
namespace {
// бег вдоль +x, взгляд вдоль +z; падение с 5 м, присед на посадке; возвращает направление скорости в конце кувырка
void RollDir(bool byGaze, double& vx, double& vz) {
    trav::World w; trav::Params p; if (!byGaze) trav::setParam(p, "rollByGaze", 0);
    trav::Traversal t(p, &w); t.teleport(0, 5, 0);
    bool landed = false; int after = 0; vx = vz = 0;
    for (int k = 0; k < 600; ++k) {
        trav::Input i; i.dt = 1. / 90; i.fx = 0; i.fz = 1;
        if (!t.body.grounded) t.body.vx = 6.0;
        i.crouch = !landed || after < 30;
        t.step(i);
        if (t.events.landed) landed = true;
        if (t.events.rolled) { vx = t.body.vx; vz = t.body.vz; return; }
        if (landed) ++after;
    }
}
}
TEST(roll_goes_along_gaze_by_default_and_along_velocity_when_disabled) {
    double vx, vz;
    RollDir(true, vx, vz);  CHECK(std::fabs(vz) > 3.0 && std::fabs(vx) < 1.0);   // по взгляду (+z)
    RollDir(false, vx, vz); CHECK(std::fabs(vx) > 3.0 && std::fabs(vz) < 1.0);   // по скорости (+x)
}

namespace {
// Как RollDir, но скорость вдоль +x и взгляд (gx,gz) задаются; возвращает скорость в начале кувырка.
bool RollAt(bool byGaze, double runX, double gx, double gz, double& vx, double& vz) {
    trav::World w; trav::Params p; if (!byGaze) trav::setParam(p, "rollByGaze", 0);
    trav::Traversal t(p, &w); t.teleport(0, 5, 0);
    bool landed = false; int after = 0; vx = vz = 0;
    for (int k = 0; k < 600; ++k) {
        trav::Input i; i.dt = 1. / 90; i.fx = gx; i.fz = gz;
        if (!t.body.grounded) t.body.vx = runX;
        i.crouch = !landed || after < 30;
        t.step(i);
        if (t.events.landed) landed = true;
        if (t.events.rolled) { vx = t.body.vx; vz = t.body.vz; return true; }
        if (landed) ++after;
    }
    return false;
}
}
// D36 (аудит 29.10, дыра 1): почти без скорости и rollByGaze=false направление берётся по взгляду, скорость не ниже rollMinSpeed.
TEST(roll_slow_entry_without_gaze_mode_falls_back_to_gaze_with_min_speed) {
    double vx, vz;
    CHECK(RollAt(false, 0.0, 0, 1, vx, vz));
    CHECK(vz > 0 && std::fabs(vx) < 0.5);
    CHECK(std::hypot(vx, vz) >= 1.9);
}
// D36 (дыра 2): взгляд против движения. По умолчанию — по взгляду (-x), величина скорости сохраняется; при выключенном режиме — по скорости (+x).
TEST(roll_gaze_opposite_to_motion_follows_gaze_and_keeps_speed) {
    double vx, vz;
    CHECK(RollAt(true, 6.0, -1, 0, vx, vz));
    CHECK(vx < -3.0 && std::fabs(vz) < 1.0);
    CHECK(RollAt(false, 6.0, -1, 0, vx, vz));
    CHECK(vx > 3.0);
}
