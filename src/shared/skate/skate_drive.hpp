#pragma once
// SkateDrive v0: «электроскейт» — газ по глубине стика, накат, тормоз, боковое трение доски, курс из положения рук,
// гравитация по склону, самовыравнивание доски. Чистая логика без зависимостей от игры/движка (переносимая):
// запись скорости в pawn и поза визуальной доски — в тонких адаптерах. Спека: docs/specs/ME_SKATE_MECHANIC.md (4f).
#include <cmath>
namespace mevr {
struct SkateIn {
    float stick_y = 0;                    // газ: + вперёд, − назад, −1..1
    float lx = 0, ly = 0, rx = 0, ry = 0; // горизонтальные позиции рук, м; оси UE: X вперёд, Y вправо
    float aim_yaw_ue = 0;                 // куда смотрит игрок, рад
    float nx = 0, ny = 0, nz = 1;         // нормаль поверхности под доской
    float height = 0, vz = 0;             // высота доски над землёй (м), вертикальная скорость
    float meas_vx = 0, meas_vy = 0; bool meas_valid = false;   // реальная горизонтальная скорость pawn
    float dt = 0.014f;
    bool riding = false, allow = false, grounded = true;
};
struct SkateOut { bool write = false; float vx = 0, vy = 0, board_yaw = 0, upright = 0; bool hands_valid = false; };
class SkateDrive {
public:
    float max_speed = 450.f, accel = 400.f, coast_decel = 60.f, brake_decel = 600.f;
    float lat_decel = 3000.f;               // боковое трение при выровненной доске, uu/с²
    float slide_factor = 0.15f;             // доля трения при доске боком (скольжение)
    float gravity = 1000.f;                 // uu/с², для склона
    float overspeed = 1.5f, sync_margin = 40.f, comp = 1.f;
    float hand_dead_in = 0.10f, hand_dead_out = 0.14f;   // м, гистерезис мёртвой зоны рук
    float max_turn_rate = 9.42f;            // рад/с (≈540°/с)
    float right_height = 0.5f, right_time = 0.2f, unright_time = 0.1f, ground_right_time = 0.1f;
    SkateOut Update(const SkateIn& in) {
        SkateOut o;
        if (!in.allow || !in.riding || !Finite(in)) { Reset(); return o; }
        const float dt = (in.dt > 0 && in.dt < 0.25f) ? in.dt : 0.014f;
        // --- курс: ось доски = L−R, ось двунаправленная (mod π), гистерезис мёртвой зоны ---
        const float sx = in.lx - in.rx, sy = in.ly - in.ry, sep = std::sqrt(sx * sx + sy * sy);
        if (!dead_) { if (sep < hand_dead_in) dead_ = true; } else if (sep >= hand_dead_out) dead_ = false;
        o.hands_valid = !dead_;
        if (!dead_) {
            const float raw = std::atan2(sy, sx), delta = AxisDiff(raw, heading_);
            if (!snapped_) { heading_ += delta; snapped_ = true; }
            else { const float lim = max_turn_rate * dt; heading_ += delta > lim ? lim : (delta < -lim ? -lim : delta); }
        } else if (!snapped_) heading_ = in.aim_yaw_ue;
        o.board_yaw = heading_;
        const float ax = std::cos(heading_), ay = std::sin(heading_), lx = -ay, ly = ax;
        // --- самовыравнивание доски (вес «выровнять по земле») ---
        if (in.grounded) upright_ += dt / ground_right_time;
        else if (in.height < right_height && in.vz < 0) upright_ += dt / right_time;
        else upright_ -= dt / unright_time;
        upright_ = upright_ < 0 ? 0 : (upright_ > 1 ? 1 : upright_);
        o.upright = upright_;
        // --- скорость: подхват при входе и синхронизация с реальной ---
        if (!inited_) { vx_ = in.meas_valid ? in.meas_vx : 0; vy_ = in.meas_valid ? in.meas_vy : 0; inited_ = true; }
        else if (in.meas_valid) {
            const float mag = std::sqrt(vx_ * vx_ + vy_ * vy_), mm = std::sqrt(in.meas_vx * in.meas_vx + in.meas_vy * in.meas_vy);
            const float cap = mm + sync_margin;
            if (mag > cap && mag > 0) { vx_ *= cap / mag; vy_ *= cap / mag; }
        }
        if (in.grounded) {
            float u = vx_ * ax + vy_ * ay, w = vx_ * lx + vy_ * ly;
            const float speed = std::sqrt(vx_ * vx_ + vy_ * vy_);
            // направление езды по оси: по скорости, на малой скорости — по взгляду
            if (speed > 30.f) { if (u != 0) fwd_ = u > 0 ? 1.f : -1.f; }
            else { const float da = std::cos(in.aim_yaw_ue) * ax + std::sin(in.aim_yaw_ue) * ay; if (std::fabs(da) > 0.05f) fwd_ = da > 0 ? 1.f : -1.f; }
            float sf = u * fwd_;
            const float stick = in.stick_y > 1 ? 1 : (in.stick_y < -1 ? -1 : in.stick_y);
            const float target = stick > 0 ? stick * max_speed : 0;
            if (stick > 0 && sf < target) { sf += accel * dt; if (sf > target) sf = target; }   // газ
            else {                                                                                // накат / тормоз
                float dec = coast_decel; const float br = stick < 0 ? brake_decel * -stick : 0; if (br > dec) dec = br;
                dec *= dt; sf = sf > 0 ? (sf > dec ? sf - dec : 0) : (sf < -dec ? sf + dec : 0);
            }
            u = sf * fwd_;
            // гравитация по склону: горизонтальная составляющая = g·nz·(nx,ny)
            const float nl = std::sqrt(in.nx * in.nx + in.ny * in.ny + in.nz * in.nz);
            if (nl > 1e-4f && in.nz / nl > 0.05f) {
                const float nxn = in.nx / nl, nyn = in.ny / nl, nzn = in.nz / nl;
                u += gravity * nzn * (nxn * ax + nyn * ay) * dt;
            }
            // боковое трение: сильнее, когда доска выровнена со скоростью; боком — скольжение
            const float f = speed > 1e-3f ? std::fabs(vx_ * ax + vy_ * ay) / speed : 1.f;
            const float dw = lat_decel * (slide_factor + (1.f - slide_factor) * f) * dt;
            w = w > 0 ? (w > dw ? w - dw : 0) : (w < -dw ? w + dw : 0);
            const float cap = max_speed * overspeed; u = u > cap ? cap : (u < -cap ? -cap : u);
            vx_ = u * ax + w * lx; vy_ = u * ay + w * ly;
            o.write = true;
        }
        o.vx = vx_ * (o.write ? comp : 1.f); o.vy = vy_ * (o.write ? comp : 1.f);
        return o;
    }
private:
    static float AxisDiff(float a, float b) {   // разность углов по модулю π в (−π/2, π/2]
        const float PI = 3.14159265f; float d = std::fmod(a - b, PI);
        if (d > PI / 2) d -= PI; if (d <= -PI / 2) d += PI; return d;
    }
    static bool Finite(const SkateIn& i) {
        return std::isfinite(i.stick_y) && std::isfinite(i.lx) && std::isfinite(i.ly) && std::isfinite(i.rx) && std::isfinite(i.ry) &&
               std::isfinite(i.aim_yaw_ue) && std::isfinite(i.nx) && std::isfinite(i.ny) && std::isfinite(i.nz) &&
               std::isfinite(i.height) && std::isfinite(i.vz) && (!i.meas_valid || (std::isfinite(i.meas_vx) && std::isfinite(i.meas_vy)));
    }
    void Reset() { vx_ = vy_ = 0; inited_ = false; fwd_ = 1.f; heading_ = 0; snapped_ = false; dead_ = false; upright_ = 0; }
    float vx_ = 0, vy_ = 0, fwd_ = 1.f, heading_ = 0, upright_ = 0; bool inited_ = false, snapped_ = false, dead_ = false;
};
}  // namespace mevr
