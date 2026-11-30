#pragma once
// Почтовые записи для режима «марионетка»: Present (поток рендера) -> игровой поток (ввод), игровой поток -> Present (риг глаз).
#include <cstdint>
#include "drive_core.hpp"
#include "rig_eye.hpp"
#include "hand_calibration.hpp"
namespace mevr {
struct DriveInMail {
    DriveIn in;
    uint32_t jump_seq = 0;
    bool gameplay = false;       // стерео-кадр, не катсцена, камера сцены принята
    uint64_t stamp_ms = 0;       // время записи (GetTickCount64) для отсева протухшего ввода
    uint64_t source_frame = 0;
};
struct RigMail {
    RigPose rig;
    bool active = false;
    uint64_t stamp_ms = 0;
    uint64_t arm_epoch=0,tick=0,source_frame=0;
    uint32_t pawn=0;
    // Горизонтальная скорость рига (м/с) и QPC-метка тика (мкс): Present сдвигает риг к моменту показа,
    // иначе камера и руки движутся только ступенями по тикам игры (14-30 мс при 72 Гц).
    float vx=0,vz=0;uint64_t qpc_us=0;
};
// Экстраполяция начала рига на возраст тика; maxAge ограничивает перелёт при долгом тике.
inline void ExtrapolateRig(RigPose& rig,float vx,float vz,double ageSec,double maxAge=0.035){
    if(!(ageSec>0))return;if(ageSec>maxAge)ageSec=maxAge;
    rig.ox+=double(vx)*ageSec;rig.oz+=double(vz)*ageSec;
}
// The visual hands use exactly the rig and raw XR sample latched for the eyes.
struct ArmRenderMail {
    RigPose rig;DriveIn in;
    uint64_t stamp_ms=0,source_frame=0,rig_tick=0,rig_source_frame=0,epoch=0;
    uint32_t pawn=0;bool active=false;
};
// Latest CPU pose candidate, NOT an assertion that the renderer consumed this pose.
struct ArmPoseWitness {
    ArmRenderMail render;HandCalibrationProfile calibration;
    Vec3 targetUE[2]{},solvedUE[2]{};
    uint64_t seq=0,stamp_ms=0;uint32_t mesh=0;bool solved[2]={false,false};
};
}  // namespace mevr
