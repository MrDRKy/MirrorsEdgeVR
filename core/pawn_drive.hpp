#pragma once
// Горизонтальная скорость pawn из стика (Stage 3a): прокси пишет Velocity.XY вместо виртуального геймпада.
// Чистая логика; запись в память — game/pawn_service.hpp. Курс aim_yaw_ue — UE yaw (вправо +), стик: x вправо, y вперёд.
#include <cmath>
namespace mevr {
struct PawnDriveIn {
    float stick_x = 0, stick_y = 0, aim_yaw_ue = 0, dt = 0.014f;
    bool walking = false, allow = false;
};
struct PawnDriveOut { bool write = false; float vx = 0, vy = 0; };
class PawnDrive {
public:
    float max_speed = 450.f;   // uu/с при стике 1 (бег)
    float accel = 4000.f;      // uu/с²
    float comp = 1.12f;        // ME теряет ~11% скорости на трение при записи полной Velocity (замер 300 -> 266)
    PawnDriveOut Update(const PawnDriveIn& in) {
        PawnDriveOut o;
        if (!in.allow || !in.walking || !std::isfinite(in.aim_yaw_ue) || !std::isfinite(in.stick_x) || !std::isfinite(in.stick_y)) { cx_ = cy_ = 0; return o; }
        const float dt = (std::isfinite(in.dt) && in.dt > 0 && in.dt < 0.25f) ? in.dt : 0.014f;
        float sx = in.stick_x, sy = in.stick_y; const float l = std::sqrt(sx * sx + sy * sy);
        if (l > 1.f) { sx /= l; sy /= l; }
        const float c = std::cos(in.aim_yaw_ue), s = std::sin(in.aim_yaw_ue);   // вперёд (c,s), вправо (-s,c)
        const float tx = (c * sy - s * sx) * max_speed, ty = (s * sy + c * sx) * max_speed;
        float dx = tx - cx_, dy = ty - cy_; const float dl = std::sqrt(dx * dx + dy * dy), lim = accel * dt;
        if (dl > lim && dl > 0) { dx *= lim / dl; dy *= lim / dl; }
        cx_ += dx; cy_ += dy;
        o.write = true; o.vx = cx_ * comp; o.vy = cy_ * comp;
        return o;
    }
private:
    float cx_ = 0, cy_ = 0;
};
}  // namespace mevr
