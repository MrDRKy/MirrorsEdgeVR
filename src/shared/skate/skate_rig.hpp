#pragma once
// Склейка SkateBoardFsm + SkateDrive: слот за спиной от головы/курса тела → FSM → вход драйва. Чистая логика (переносимая).
// Все позиции — оси UE-мира (X вперёд, Y вправо, Z вверх), метры; руки — смещение от головы.
#include "skate_board_fsm.hpp"
#include "skate_drive.hpp"
namespace mevr {
struct SkateRigIn {
    bool allow = false, grounded = true, grip_l = false, grip_r = false, grab_l = false, grab_r = false, dismount = false;
    float stick_y = 0, hl[3] = {0, 0, 0}, hr[3] = {0, 0, 0}, body_yaw = 0, aim_yaw = 0;
    float nx = 0, ny = 0, nz = 1, height = 0, vz = 0, meas_vx = 0, meas_vy = 0; bool meas_valid = false;
    float dt = 0.014f;
};
struct SkateRigOut { SkateOut drive; SkateBoardOut board; float l_slot_dist = 0, r_slot_dist = 0; bool write = false; };
class SkateRig {
public:
    SkateBoardFsm fsm; SkateDrive drive;
    float slot_back = 0.20f, slot_down = 0.30f, slot_side = 0.20f;   // слот: позади головы, ниже, в сторону руки
    SkateRigOut Update(const SkateRigIn& in) {
        SkateRigOut o;
        const float c = std::cos(in.body_yaw), s = std::sin(in.body_yaw);   // вперёд (c,s), вправо (−s,c)
        // слоты за спиной: f = −slot_back вдоль взгляда тела, r = ∓slot_side вбок (левый слот слева), z = −slot_down
        auto Dist = [&](const float* h, float side) {
            const float f = -slot_back, r = side * slot_side;
            const float dx = h[0] - (f * c - r * s), dy = h[1] - (f * s + r * c), dz = h[2] + slot_down;
            return std::sqrt(dx * dx + dy * dy + dz * dz);
        };
        o.l_slot_dist = Dist(in.hl, -1.f); o.r_slot_dist = Dist(in.hr, 1.f);
        SkateBoardIn bi; bi.allow = in.allow; bi.grounded = in.grounded; bi.grip_l = in.grip_l; bi.grip_r = in.grip_r;
        bi.grab_available_l = in.grab_l; bi.grab_available_r = in.grab_r; bi.dismount = in.dismount;
        bi.l_slot_dist = o.l_slot_dist; bi.r_slot_dist = o.r_slot_dist; bi.dt = in.dt;
        o.board = fsm.Update(bi);
        SkateIn di; di.stick_y = in.stick_y; di.lx = in.hl[0]; di.ly = in.hl[1]; di.rx = in.hr[0]; di.ry = in.hr[1];
        di.aim_yaw_ue = in.aim_yaw; di.nx = in.nx; di.ny = in.ny; di.nz = in.nz; di.height = in.height; di.vz = in.vz;
        di.meas_vx = in.meas_vx; di.meas_vy = in.meas_vy; di.meas_valid = in.meas_valid; di.dt = in.dt;
        di.riding = o.board.riding; di.allow = in.allow; di.grounded = in.grounded;
        o.drive = drive.Update(di);
        o.write = o.drive.write && o.board.riding;
        return o;
    }
};
}  // namespace mevr
