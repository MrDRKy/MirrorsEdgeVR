#pragma once
// Пункт 9 спеки: стик, поворот, кнопки.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include "mevr_math.hpp"
#include "config.hpp"
namespace mevr {
namespace btn { enum : uint32_t { A = 1, B = 2, X = 4, Y = 8, LStick = 16, RStick = 32, LGrip = 64, RGrip = 128, LTrig = 256, RTrig = 512, PhysA = 1024 }; }
namespace act { enum : uint32_t { Jump = 1, Slide = 2, Interact = 4, Reload = 8, Menu = 16, Recenter = 32, SlowMo = 64 }; }
struct PadIn { float lx = 0, ly = 0, rx = 0, ry = 0; uint32_t buttons = 0; };
struct MoveOut {
    Vec2 move;           // x вперёд, y вправо, [-1..1] после deadzone
    float turn_rad = 0;  // вправо = положительный
    uint32_t pressed = 0, held = 0, released = 0;
};
class InputMapper {
public:
    explicit InputMapper(const Config& c) : cfg_(c) {}
    MoveOut Update(const PadIn& p, float dt_s) {
        MoveOut o;
        const float dz = cfg_.stick_deadzone;
        float m = std::hypot(p.lx, p.ly);
        if (m > dz) {
            float s = std::min(1.f, (m - dz) / (1.f - dz));
            o.move = {p.ly / m * s, p.lx / m * s};
        }
        if (cfg_.snap_turn) {
            float ax = std::fabs(p.rx);
            if (ax < 0.3f) armed_ = true;
            else if (ax > 0.7f && armed_) {
                armed_ = false;
                o.turn_rad = (p.rx > 0 ? 1.f : -1.f) * cfg_.snap_angle_deg * kPi / 180.f;
            }
        } else {
            float ax = std::fabs(p.rx);
            if (ax > dz) {
                float s = std::min(1.f, (ax - dz) / (1.f - dz));
                o.turn_rad = (p.rx > 0 ? 1.f : -1.f) * s * cfg_.smooth_turn_deg_s * dt_s * kPi / 180.f;
            }
        }
        uint32_t held = 0;
        if (p.buttons & btn::A) held |= act::Jump;
        if (p.buttons & btn::B) held |= act::Slide;
        if (p.buttons & btn::X) held |= act::Interact;
        if (p.buttons & btn::RTrig) held |= act::Reload;
        if (p.buttons & btn::Y) held |= act::Menu;
        if (p.buttons & btn::PhysA) held |= act::SlowMo;   // A на контроллере = замедление времени (ReactionTime); btn::A — прыжок по жесту
        o.held = held;
        o.pressed = held & ~prev_held_;
        o.released = prev_held_ & ~held;
        prev_held_ = held;
        return o;
    }
private:
    Config cfg_;
    bool armed_ = true;
    uint32_t prev_held_ = 0;
};
}  // namespace mevr
