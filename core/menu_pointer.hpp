#pragma once
// Фильтр указки меню (TF2VR: сглаживание луча 45 мс, курок с гистерезисом 0.55/0.35; docs/specs/ME_MAIN_MENU_WORLD_PANEL_2026_10_29.md).
// Геометрия панели (якорь, пересечение, UV) — в core/menu_panel.hpp (Codex N2); здесь только фильтрация направления и клика.
#include "weapon_math.hpp"
namespace mevr {

struct MenuPointerParams { double tau = 0.045, pressAt = 0.55, releaseAt = 0.35; };

class MenuPointerFilter {
public:
    MenuPointerParams p;
    // Сглаженное направление луча (экспоненциальный фильтр, не зависит от частоты кадров). Мусор — держим прошлое.
    wpn::V3 Dir(double dt, const wpn::V3& dir) {
        const wpn::V3 d = wpn::Norm(dir);
        if (!wpn::Finite(d) || wpn::Len(d) < 0.5 || !std::isfinite(dt)) return dir_;
        if (!have_ || dt <= 0 || !(p.tau > 1e-9)) { dir_ = d; have_ = true; return dir_; }
        const double a = 1.0 - std::exp(-dt / p.tau);
        dir_ = wpn::Norm(wpn::Lerp(dir_, d, a));
        return dir_;
    }
    // Курок -> состояние «нажат» с гистерезисом. lost (потеря трекинга/фокуса/выход за панель) отпускает нажатие: возвращает отмену.
    struct Click { bool down = false, pressed = false, released = false, cancelled = false; };
    Click Trigger(double value, bool lost = false) {
        Click c;
        if (lost) { c.cancelled = down_; down_ = false; c.down = false; return c; }
        const bool was = down_;
        if (!std::isfinite(value)) value = 0;
        down_ = value >= (was ? p.releaseAt : p.pressAt);
        c.down = down_; c.pressed = down_ && !was; c.released = !down_ && was; return c;
    }
    void Reset() { have_ = false; down_ = false; }
private:
    wpn::V3 dir_{1, 0, 0}; bool have_ = false, down_ = false;
};

}  // namespace mevr