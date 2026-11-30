#pragma once
// Прямое управление телом из прокси (замена стик-RX и BodyTurn): курс тела = курс взгляда E = B + (голова − ref), и перенос
// физического смещения головы на pawn. Чистая логика: движок и запись в память — в game/engine.hpp.
// Углы: «влево» положительный (как yaw головы XR); UE yaw (вправо +) = −E.
#include <cmath>
#include "mevr_math.hpp"
#include "vr_view.hpp"
namespace mevr {
struct BodyDriveIn {
    float head_yaw = 0, ref_yaw = 0;     // yaw головы XR и опорный (рад, влево +)
    float game_yaw = 0; bool game_valid = false;   // курс игровой камеры сейчас
    float turn_stick = 0;                // правый стик X (-1..1): вправо — повернуть вправо
    float dt = 0.014f;
    bool allow = false;                  // геймплей, не скрипт/меню, нормальное состояние движения
};
struct BodyDriveOut { float base = 0, target = 0; bool write = false; };
class BodyDrive {
public:
    float turn_rate_dps = 120.f, stick_dead = 0.2f;
    BodyDriveOut Update(const BodyDriveIn& in) {
        BodyDriveOut o;
        const float dt = (std::isfinite(in.dt) && in.dt > 0 && in.dt < 0.25f) ? in.dt : 0.014f;
        const float rel = Wrap(in.head_yaw - in.ref_yaw);
        const bool ok = in.allow && in.game_valid && std::isfinite(in.game_yaw) && std::isfinite(rel);
        if (!ok) {   // не пишем; база следует за игрой, чтобы при возврате взгляд не прыгнул
            if (in.game_valid && std::isfinite(in.game_yaw) && std::isfinite(rel)) { base_ = Wrap(in.game_yaw - rel); have_ = true; }
            active_ = false; o.base = base_; o.target = in.game_yaw; return o;
        }
        if (!active_ || !have_) { base_ = Wrap(in.game_yaw - rel); have_ = true; }
        else if (std::fabs(Wrap(in.ref_yaw - last_ref_)) > 1e-4f) base_ = Wrap(prev_target_ - rel);   // рекалибровка: мировой курс не меняется
        active_ = true; last_ref_ = in.ref_yaw;
        if (std::fabs(in.turn_stick) > stick_dead) base_ = Wrap(base_ - in.turn_stick * turn_rate_dps * 0.0174533f * dt);
        o.base = base_; o.target = Wrap(base_ + rel); o.write = true; prev_target_ = o.target;
        return o;
    }
    bool active() const { return active_; }
private:
    static float Wrap(float a) { while (a > kPi) a -= 2 * kPi; while (a < -kPi) a += 2 * kPi; return a; }
    float base_ = 0, last_ref_ = 0, prev_target_ = 0; bool active_ = false, have_ = false;
};

// Смещение головы в комнате (STAGE, м) -> смещение pawn в мире (UU), в том же отображении, что и положение глаза (EyeFrameInGame).
// base — курс базы B (рад, влево +): вперёд мира = (cos(-B), sin(-B)) в осях UE (yaw вправо +).
struct BodyFollowOut { float dx = 0, dy = 0; bool ok = false; };
inline BodyFollowOut BodyFollow(float dpx, float dpz, float ref_yaw, float base, float uu_per_m, float max_uu) {
    BodyFollowOut o;
    if (!std::isfinite(dpx) || !std::isfinite(dpz) || !std::isfinite(ref_yaw) || !std::isfinite(base)) return o;
    const Vec3 local = vrdetail::RotYaw({dpx, 0, dpz}, -ref_yaw);          // как в EyeFrameInGame: RotYaw(d, -ref.yaw)
    const float psi = -base, cs = std::cos(psi), sn = std::sin(psi);
    const float fx = cs, fy = sn, rx = -sn, ry = cs;             // Fh, Rh в осях мира
    float wx = (rx * local.x + fx * (-local.z)) * uu_per_m, wy = (ry * local.x + fy * (-local.z)) * uu_per_m;
    const float len = std::sqrt(wx * wx + wy * wy);
    if (len > max_uu && len > 0) { wx *= max_uu / len; wy *= max_uu / len; }
    o.dx = wx; o.dy = wy; o.ok = true;
    return o;
}
// Обратное к BodyFollow для направления: мировой горизонтальный вектор (UE, X вперёд/Y вправо) -> смещение в STAGE (x, z), единичной длины.
inline bool StageDirFromWorld(float wx, float wy, float ref_yaw, float base, float* dpx, float* dpz) {
    if (!std::isfinite(wx) || !std::isfinite(wy) || !std::isfinite(ref_yaw) || !std::isfinite(base)) return false;
    const float l = std::sqrt(wx * wx + wy * wy); if (l < 1e-6f) return false;
    wx /= l; wy /= l;
    const float psi = -base, cs = std::cos(psi), sn = std::sin(psi);
    const float lx = (-sn) * wx + cs * wy, lz = -(cs * wx + sn * wy);   // local.x = r·w, local.z = −(f·w)
    const Vec3 d = vrdetail::RotYaw({lx, 0, lz}, ref_yaw);
    *dpx = d.x; *dpz = d.z; return true;
}
}  // namespace mevr
