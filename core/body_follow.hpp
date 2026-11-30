#pragma once
// Пункт 10 спеки: тело следует за головой. Камера всегда в физической позиции головы:
// camera = pawn(до хода) + lean, lean = остаток до головы, ограниченный lean_max.
#include <cmath>
#include "mevr_math.hpp"
namespace mevr {
struct BodyFollowIn {
    Vec2 head_room_m;     // голова в комнате (метры; x вперёд, y вправо)
    float room_yaw = 0;   // рыскание комнаты в мире (рад)
    Vec2 pawn_xy_uu;      // текущая позиция персонажа в мире
};
struct BodyFollowOut {
    Vec2 desired_move_uu;   // что попросить у игры (мировые оси)
    Vec2 camera_lean_uu;    // смещение камеры от персонажа
    bool blocked = false;   // остаток > lean_max два кадра подряд -> затемнение/блок
};
class BodyFollow {
public:
    BodyFollow(float uu_per_m, float lean_max_uu, float max_step_uu) : upm_(uu_per_m), lean_max_(lean_max_uu), max_step_(max_step_uu) {}
    void Recenter(Vec2 pawn_xy_uu, Vec2 head_room_m, float room_yaw) {
        yaw_ = room_yaw;
        Vec2 h = Rot(room_yaw, {head_room_m.x * upm_, head_room_m.y * upm_});
        anchor_ = {pawn_xy_uu.x - h.x, pawn_xy_uu.y - h.y};
        prev_exceeded_ = false;
    }
    void AddExternalMove(Vec2 d) { anchor_.x += d.x; anchor_.y += d.y; }  // стик/анимация двигали персонажа
    BodyFollowOut Update(const BodyFollowIn& in) {
        Vec2 hr{in.head_room_m.x * upm_, in.head_room_m.y * upm_};
        if (in.room_yaw != yaw_) {  // поворот вокруг головы
            Vec2 old = Rot(yaw_, hr), nw = Rot(in.room_yaw, hr);
            anchor_ = {anchor_.x + old.x - nw.x, anchor_.y + old.y - nw.y};
            yaw_ = in.room_yaw;
        }
        Vec2 h = Rot(yaw_, hr);
        Vec2 head_world{anchor_.x + h.x, anchor_.y + h.y};
        Vec2 res{head_world.x - in.pawn_xy_uu.x, head_world.y - in.pawn_xy_uu.y};
        float rl = std::hypot(res.x, res.y);
        BodyFollowOut o;
        float k = (rl > max_step_ && rl > 0) ? max_step_ / rl : 1.f;
        o.desired_move_uu = {res.x * k, res.y * k};
        float kl = (rl > lean_max_ && rl > 0) ? lean_max_ / rl : 1.f;
        o.camera_lean_uu = {res.x * kl, res.y * kl};
        bool exceeded = rl > lean_max_;
        o.blocked = exceeded && prev_exceeded_;
        prev_exceeded_ = exceeded;
        return o;
    }
private:
    static Vec2 Rot(float a, Vec2 v) { float c = std::cos(a), s = std::sin(a); return {c * v.x - s * v.y, s * v.x + c * v.y}; }
    float upm_, lean_max_, max_step_;
    Vec2 anchor_;
    float yaw_ = 0;
    bool prev_exceeded_ = false;
};
}  // namespace mevr
