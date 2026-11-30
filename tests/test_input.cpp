#include <cmath>
#include "../core/input_map.hpp"
#include "harness.hpp"
using namespace mevr;

static PadIn Stick(float lx, float ly, float rx = 0, float ry = 0, uint32_t b = 0) { PadIn p; p.lx = lx; p.ly = ly; p.rx = rx; p.ry = ry; p.buttons = b; return p; }

TEST(input_deadzone_swallows_small_values) {
    InputMapper m{Config{}};
    auto o = m.Update(Stick(0.1f, 0.1f), 0.016f);
    CHECK_NEAR(o.move.x, 0, 1e-6); CHECK_NEAR(o.move.y, 0, 1e-6);
}
TEST(input_forward_and_right_axes) {
    InputMapper m{Config{}};
    auto f = m.Update(Stick(0, 1), 0.016f);
    CHECK_NEAR(f.move.x, 1, 1e-4); CHECK_NEAR(f.move.y, 0, 1e-4);
    auto r = m.Update(Stick(1, 0), 0.016f);
    CHECK_NEAR(r.move.x, 0, 1e-4); CHECK_NEAR(r.move.y, 1, 1e-4);
}
TEST(input_deadzone_rescales_from_zero) {
    InputMapper m{Config{}};
    auto o = m.Update(Stick(0, 0.575f), 0.016f);   // (0.575-0.15)/(1-0.15) = 0.5
    CHECK_NEAR(o.move.x, 0.5, 1e-3);
}
TEST(input_diagonal_is_clamped_to_unit_length) {
    InputMapper m{Config{}};
    auto o = m.Update(Stick(1, 1), 0.016f);
    CHECK_NEAR(std::hypot(o.move.x, o.move.y), 1, 1e-4);
}
TEST(input_smooth_turn_rate) {
    InputMapper m{Config{}};
    auto o = m.Update(Stick(0, 0, 1, 0), 0.5f);
    CHECK_NEAR(o.turn_rad, 120.0 * 0.5 * kPi / 180.0, 1e-3);   // вправо = положительный поворот
    auto l = m.Update(Stick(0, 0, -1, 0), 0.5f);
    CHECK(l.turn_rad < 0);
}
TEST(input_snap_turn_edge_triggered_with_rearm) {
    Config c; c.snap_turn = true; c.snap_angle_deg = 30;
    InputMapper m{c};
    float a = 30.f * kPi / 180.f;
    CHECK_NEAR(m.Update(Stick(0, 0, 1, 0), 0.016f).turn_rad, a, 1e-4);
    CHECK_NEAR(m.Update(Stick(0, 0, 1, 0), 0.016f).turn_rad, 0, 1e-6);   // удержание: не повторяется
    CHECK_NEAR(m.Update(Stick(0, 0, 0.5f, 0), 0.016f).turn_rad, 0, 1e-6); // ещё выше порога перевзвода 0.3
    CHECK_NEAR(m.Update(Stick(0, 0, 0, 0), 0.016f).turn_rad, 0, 1e-6);
    CHECK_NEAR(m.Update(Stick(0, 0, -1, 0), 0.016f).turn_rad, -a, 1e-4);
}
TEST(input_button_edges_jump_slide) {
    InputMapper m{Config{}};
    auto a = m.Update(Stick(0, 0, 0, 0, btn::A), 0.016f);
    CHECK(a.pressed & act::Jump); CHECK(a.held & act::Jump); CHECK(!(a.released & act::Jump));
    auto b = m.Update(Stick(0, 0, 0, 0, btn::A), 0.016f);
    CHECK(!(b.pressed & act::Jump)); CHECK(b.held & act::Jump);
    auto c = m.Update(Stick(0, 0, 0, 0, 0), 0.016f);
    CHECK(c.released & act::Jump); CHECK(!(c.held & act::Jump));
    auto d = m.Update(Stick(0, 0, 0, 0, btn::B), 0.016f);
    CHECK(d.pressed & act::Slide);
}
