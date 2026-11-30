#pragma once
// Прямое управление телом из прокси (Stage 2a): курс тела = курс взгляда (пишем Rotation.Yaw контроллера),
// физическое смещение головы в комнате переносится на Location pawn. Вызывается из Present после FrameOut::OnPresent.
#include <cmath>
#include "engine.hpp"
#include "stereo.hpp"
#include "../core/body_drive.hpp"
#include "../core/pawn_drive.hpp"
#include "../src/shared/skate/skate_rig.hpp"
#include "../core/eye_anchor.hpp"
namespace mevr_game {
struct BodyService {
    bool enabled = true;             // MEVR_BODY=0 выключает
    mevr::BodyDrive drive;
    mevr::PawnDrive pawnDrive;
    bool pawnEnabled = true;         // MEVR_PAWNDRIVE=0 выключает запись скорости
    long pawnWrites = 0;
    mevr::SkateRig skate;
    bool skateEnabled = false;       // MEVR_SKATE=1 включает доску (по умолчанию выкл); при езде она заменяет PawnDrive
    long skateWrites = 0; bool skateRiding = false;
    float dbgL = 1e9f, dbgR = 1e9f, minL = 1e9f, minR = 1e9f, dbgHl[3] = {0, 0, 0}, dbgHr[3] = {0, 0, 0}; bool dbgGripL = false, dbgGripR = false, dbgAllow = false;   // диагностика слота (лог [skate])
    bool anchorEnabled = true;       // MEVR_ANCHOR=0: глаза от камеры ME, а не от Location pawn
    float offF = 0, offR = 0; bool offValid = false;
    mevr::Vec3 prevHead; bool havePrev = false;
    float test_yaw_amp = 0.f, test_move_amp = 0.f, test_t = 0.f;   // MEVR_BODYTEST=<рад>
    float max_step_uu = 25.f;        // защита от скачков трекинга за кадр
    long applied = 0, skipped = 0; float lastTarget = 0; long fails = 0;
    static bool MoveOk(uint8_t m) { return m == 1 || m == 2 || m == 11 || m == 15 || m == 20; }   // Walking, Falling, Jump, Crouch, Landing

    void Tick(EngineLink& eng, Stereo& st, const PawnState& ps, float dt, float turn_stick) {
        st.drive = false; st.pawnDrive = false; st.anchorValid = false; st.board = mevr::BoardState();
        if (!enabled || !st.enabled || !st.c0recent() || !st.curValid || !st.refValid) { havePrev = false; return; }
        const bool gameplay = st.lastStereo && !st.scriptedNow() && ps.valid && MoveOk(ps.move);
        float wvx = ps.vel[0], wvy = ps.vel[1], addx = 0, addy = 0;   // скорость и сдвиг Location, которые увидит следующий тик
        mevr::BodyDriveIn in;
        in.head_yaw = mevr::HeadYawXr(st.head.q); in.ref_yaw = st.ref.yaw;
        in.game_yaw = -std::atan2(st.cam.fwd.y, st.cam.fwd.x); in.game_valid = true;
        in.turn_stick = turn_stick; in.dt = dt; in.allow = gameplay;
        if (test_yaw_amp != 0.f || test_move_amp != 0.f) test_t += dt;
        if (test_yaw_amp != 0.f) { in.head_yaw += test_yaw_amp * std::sin(test_t * 1.5f); }   // диагностика без шлема: синтетический поворот головы
        const mevr::BodyDriveOut o = drive.Update(in);
        lastTarget = o.target;
        if (!o.write) { havePrev = false; ++skipped; return; }
        // курс: UE yaw (вправо +) = −E; если запись не удалась — управление не заявляем
        if (!eng.SetControllerYaw(-o.target)) { havePrev = false; return; }
        st.hostBase = o.base; st.hostBaseValid = true;
        st.drive = true;
        {   // Stage 3a: горизонтальная скорость по стику/взмахам — прокси (родная ходьба ME остаётся для земли/коллизий)
            bool skateOwns = false;
            if (skateEnabled) {   // доска: руки/грипы хоста → слот за спиной → FSM → драйв; при езде заменяет PawnDrive
                bool handsOk = true; mevr::SkateRigIn ri; const float upm = st.uu_per_m > 0 ? st.uu_per_m : 100.f;
                for (int h = 0; h < 2; ++h) {
                    const mevr::BodyFollowOut r = mevr::BodyFollow(st.hand[h].p.x - st.head.p.x, st.hand[h].p.z - st.head.p.z, st.ref.yaw, o.base, upm, 1e9f);
                    float* dst = h == 0 ? ri.hl : ri.hr;
                    dst[0] = r.dx / upm; dst[1] = r.dy / upm; dst[2] = st.hand[h].p.y - st.head.p.y;
                    if (!r.ok) handsOk = false;
                }
                const bool ok = ps.physics == 1 && ps.move == 1;
                ri.allow = pawnEnabled && gameplay && handsOk; ri.grounded = ok;
                ri.grip_l = st.gripHeld[0]; ri.grip_r = st.gripHeld[1];   // grab_l/r и нормаль/высота пока без мира ME (заглушки)
                ri.stick_y = st.moveStick[1]; ri.body_yaw = ri.aim_yaw = -o.target; ri.dt = dt;
                ri.height = ok ? 0.f : 1e3f; ri.vz = ps.vel[2] * 0.01f;
                ri.meas_vx = ps.vel[0]; ri.meas_vy = ps.vel[1]; ri.meas_valid = ok;
                const mevr::SkateRigOut so = skate.Update(ri);
                st.skateConsume[0] = so.board.consume_grip_l; st.skateConsume[1] = so.board.consume_grip_r;
                skateRiding = so.board.riding;
                dbgL = so.l_slot_dist; dbgR = so.r_slot_dist; if (dbgL < minL) minL = dbgL; if (dbgR < minR) minR = dbgR;
                for (int k = 0; k < 3; ++k) { dbgHl[k] = ri.hl[k]; dbgHr[k] = ri.hr[k]; } dbgGripL = ri.grip_l; dbgGripR = ri.grip_r; dbgAllow = ri.allow;
                if (so.board.board_visible) {
                    float dx = 0, dz = 0; mevr::BoardState bs;
                    bs.state = (unsigned)so.board.state; bs.hand = (unsigned)so.board.hand; bs.from_air = so.board.place_from_air ? 1u : 0u; bs.place_t = so.board.place_t;
                    if (mevr::StageDirFromWorld(std::cos(so.board.riding ? so.drive.board_yaw : ri.aim_yaw), std::sin(so.board.riding ? so.drive.board_yaw : ri.aim_yaw), st.ref.yaw, o.base, &dx, &dz)) { bs.dir_x = dx; bs.dir_z = dz; }
                    else { bs.dir_x = 0; bs.dir_z = 0; }   // хост возьмёт курс головы
                    st.board = bs;
                }
                if (so.write) { const float v[3] = {so.drive.vx, so.drive.vy, ps.vel[2]}; if (eng.SetVelocity(v)) { ++skateWrites; wvx = so.drive.vx; wvy = so.drive.vy; } }
                skateOwns = so.board.riding;
            }
            mevr::PawnDriveIn pi;
            pi.stick_x = st.moveStick[0]; pi.stick_y = st.moveStick[1]; pi.aim_yaw_ue = -o.target; pi.dt = dt;
            pi.walking = ps.physics == 1 && ps.move == 1; pi.allow = pawnEnabled && gameplay && !skateOwns;
            const mevr::PawnDriveOut po = pawnDrive.Update(pi);
            if (po.write) { const float v[3] = {po.vx, po.vy, ps.vel[2]}; if (eng.SetVelocity(v)) { st.pawnDrive = true; ++pawnWrites; wvx = po.vx; wvy = po.vy; } }
        }
        // перенос физического смещения головы (в той же системе, что и положение глаза)
        mevr::Vec3 hp = st.head.p;
        if (test_move_amp != 0.f) hp.z -= test_move_amp * std::sin(test_t * 1.5f);   // диагностика: шаги вперёд-назад
        if (havePrev) {
            const mevr::BodyFollowOut f = mevr::BodyFollow(hp.x - prevHead.x, hp.z - prevHead.z, st.ref.yaw, o.base, st.uu_per_m, max_step_uu);
            const bool moving = f.ok && (f.dx != 0.f || f.dy != 0.f);
            const bool wrote = moving && eng.AddLocationXY(f.dx, f.dy);
            if (moving && !wrote) ++fails;   // запись не удалась (pawn исчез): ref не двигаем
            if (wrote) {
                addx = f.dx; addy = f.dy;
                // ref_eff сдвигается ровно на применённый шаг (с учётом возможного ограничения шага)
                const mevr::BodyFollowOut full = mevr::BodyFollow(hp.x - prevHead.x, hp.z - prevHead.z, st.ref.yaw, o.base, st.uu_per_m, 1e9f);
                const float lf = std::sqrt(f.dx * f.dx + f.dy * f.dy), lu = std::sqrt(full.dx * full.dx + full.dy * full.dy);
                const float ratio = lu > 0.f ? lf / lu : 1.f;   // шаг мог быть ограничен: ref сдвигаем на ту же долю
                st.bodyOff.x += (hp.x - prevHead.x) * ratio; st.bodyOff.z += (hp.z - prevHead.z) * ratio;
                ++applied;
            }
        }
        prevHead = hp; havePrev = true;
        if (anchorEnabled) {   // Stage 3b: база глаз от pawn (камера ME отстаёт и покачивается)
            const float yawc = ps.cyaw_deg * 0.0174533f;
            if (mevr::EyeStill(ps.vel[0], ps.vel[1], 20.f)) {
                float f2 = 0, r2 = 0; mevr::EyeAnchorLocal(st.cam.pos.x, st.cam.pos.y, ps.loc[0], ps.loc[1], yawc, &f2, &r2);
                if (std::isfinite(f2) && std::isfinite(r2) && std::fabs(f2) < 60.f && std::fabs(r2) < 60.f) { offF = offValid ? offF + 0.2f * (f2 - offF) : f2; offR = offValid ? offR + 0.2f * (r2 - offR) : r2; offValid = true; }
            }
            float ex = 0, ey = 0;
            if (offValid && mevr::EyeAnchorWorld(ps.loc[0] + addx, ps.loc[1] + addy, wvx, wvy, dt, offF, offR, -o.target, &ex, &ey)) { st.anchorX = ex; st.anchorY = ey; st.anchorValid = true; }
        }
    }
};
}  // namespace mevr_game
