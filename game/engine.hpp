#pragma once
// Связь прокси с движком ME внутри процесса: находит pawn игрока через GNames/GObjects (core/ue3_reflect.hpp).
// Вызывается из Present (игровой поток, между тиками UE3). Stage 1: только чтение и лог.
#include <windows.h>
#include <cstdint>
#include <cmath>
#include <cstring>
#include "../core/ue3_reflect.hpp"
namespace mevr_game {
struct InProcMem {
    bool Read(uint32_t a, void* d, uint32_t n) const {
        __try { std::memcpy(d, reinterpret_cast<const void*>(static_cast<uintptr_t>(a)), n); return true; }
        __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
    }
    bool Write(uint32_t a, const void* s, uint32_t n) const {
        __try { std::memcpy(reinterpret_cast<void*>(static_cast<uintptr_t>(a)), s, n); return true; }
        __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
    }
};
struct PawnState {
    bool valid = false;
    float loc[3] = {}, vel[3] = {}, rot[3] = {};   // rot: Pitch, Yaw, Roll (int32 UE units)
    uint8_t physics = 0, move = 0;
    float cyaw_deg = 0;   // yaw контроллера (UE, вправо +)
};
class EngineLink {
    friend struct DriveServiceArmTestAccess;
public:
    EngineLink() : refl_(mem_) {}
    bool ready() const { return ready_; }
    uint32_t pawn() const { return pawn_; }
    uint32_t ctrl() const { return ctrl_; }
    uint32_t cls() const { return cls_; }
    // Раз в кадр: дешёвая проверка pawn + чтение состояния. Поиск (дорогой) — не чаще раза в секунду.
    PawnState Update(DWORD now_ms) {
        PawnState s;
        if (ready_) refl_.Refresh();
        if (!ready_) {
            if (now_ms - last_try_ < 1000) return s;
            last_try_ = now_ms;
            if (!refl_.Init()) return s;
            cls_ = refl_.FindClass("TdPlayerPawn");
            if (!cls_) return s;
            o_loc_ = refl_.PropOffset(cls_, "Location"); o_vel_ = refl_.PropOffset(cls_, "Velocity");
            o_rot_ = refl_.PropOffset(cls_, "Rotation"); o_phys_ = refl_.PropOffset(cls_, "Physics");
            o_move_ = refl_.PropOffset(cls_, "MovementState");
            o_efh_ = refl_.PropOffset(cls_, "EnterFallingHeight"); o_hp_ = refl_.PropOffset(cls_, "Health"); o_ldt_ = refl_.PropOffset(cls_, "LastDamageTaken");
            if (o_loc_ < 0 || o_vel_ < 0 || o_phys_ < 0 || o_move_ < 0) return s;
            ccls_ = refl_.FindClass("TdPlayerController");
            if (ccls_) o_crot_ = refl_.PropOffset(ccls_, "Rotation");
            ready_ = true;
        }
        if (ccls_ && o_crot_ >= 0 && !ControllerAlive()) {
            ctrl_ = 0;
            if (now_ms - last_cfind_ > 1000) { last_cfind_ = now_ms; ctrl_ = refl_.FindInstanceDerived(ccls_); }
        }
        if (!PawnAlive()) {
            pawn_ = 0;
            if (now_ms - last_find_ < 1000) return s;
            last_find_ = now_ms;
            pawn_ = refl_.FindInstanceDerived(cls_);
            if (!pawn_) return s;
        }
        if (!refl_.ReadBytes(pawn_ + o_loc_, s.loc, 12) || !refl_.ReadBytes(pawn_ + o_vel_, s.vel, 12)) return s;
        refl_.ReadBytes(pawn_ + o_phys_, &s.physics, 1);
        refl_.ReadBytes(pawn_ + o_move_, &s.move, 1);
        if (o_rot_ >= 0) { int32_t r[3] = {}; if (refl_.ReadBytes(pawn_ + o_rot_, r, 12)) for (int i = 0; i < 3; ++i) s.rot[i] = r[i] * (360.f / 65536.f); }
        if (ControllerAlive()) { int32_t cy = 0; if (refl_.ReadBytes(ctrl_ + o_crot_ + 4, &cy, 4)) s.cyaw_deg = cy * (360.f / 65536.f); }
        s.valid = true;
        return s;
    }
    // Stage 2 (эксперименты): запись состояния pawn. Только из Present (между тиками игрового потока).
    bool SetVelocity(const float v[3]) { return pawn_ && mem_.Write(pawn_ + o_vel_, v, 12); }
    bool SetPhysics(uint8_t ph) { return pawn_ && mem_.Write(pawn_ + o_phys_, &ph, 1); }
    bool SetMoveState(uint8_t m) { return pawn_ && mem_.Write(pawn_ + o_move_, &m, 1); }
    // Сдвиг Location pawn по XY (UU). Нужен действующий pawn_; Z не трогаем (высоту ведёт движок).
    bool AddLocationXY(float dx, float dy) {
        float l[3];
        if (!pawn_ || !refl_.ReadBytes(pawn_ + o_loc_, l, 12)) return false;
        l[0] += dx; l[1] += dy;
        return mem_.Write(pawn_ + o_loc_, l, 8);
    }
    // Курс контроллера игрока (камера/движение ME строятся от его Rotation). yaw_ue_rad — UE yaw (вправо +), рад.
    bool SetControllerYaw(float yaw_ue_rad) {
        if (!ControllerAlive()) return false;
        const int32_t u = (int32_t)std::lround(yaw_ue_rad * (65536.f / 6.2831853f));
        return mem_.Write(ctrl_ + o_crot_ + 4, &u, 4);
    }
    // Наклон контроллера (UE pitch, вверх +, градусы): ME отсекает объекты по камере игрока. Вид VR наклон игры не использует (берёт голову),
    // поэтому пишем наклон головы — иначе при взгляде вниз отсечение считается по горизонтальной камере и объекты под ногами пропадают.
    bool SetControllerPitchDeg(float pitch_deg) {
        if (!ControllerAlive()) return false;
        const int32_t u = (int32_t)std::lround(pitch_deg * (65536.f / 360.f));
        return mem_.Write(ctrl_ + o_crot_, &u, 4);
    }
    // Rotation контроллера целиком (pitch,yaw,roll в единицах 65536/оборот): оружие целится по нему, см. game/weapon_probe.hpp
    bool ReadControllerRot(int32_t r[3]) { return ControllerAlive() && o_crot_ >= 0 && refl_.ReadBytes(ctrl_ + o_crot_, r, 12); }
    bool WriteControllerRot(const int32_t r[3]) { return ControllerAlive() && o_crot_ >= 0 && mem_.Write(ctrl_ + o_crot_, r, 12); }
    // Экранные эффекты движения ME (полосы скорости, падение) выключаем прямо в экземпляре TdHudEffectManager:
    // конфиг TdHudEffects.ini игра не подхватила (проверено чтением бит из живого процесса 2026-10-14).
    void SuppressScreenEffects(DWORD now_ms) {
        if (!ready_ || now_ms - last_fx_ < 1000) return;
        last_fx_ = now_ms;
        if (!hcls_) hcls_ = refl_.FindClass("TdHudEffectManager");
        if (!hcls_) return;
        if (!hud_ || refl_.ClassOf(hud_) != hcls_) hud_ = refl_.FindInstance("TdHudEffectManager");
        if (!hud_) return;
        static const char* kOff[] = {"bEnableStreakEffect", "bEnableUncontrolledFallingEffect"};
        for (const char* n : kOff) {
            uint32_t a = 0, m = 0, v = 0;
            if (refl_.BoolLoc(hud_, hcls_, n, &a, &m) && refl_.U32(a, &v) && (v & m)) { v &= ~m; mem_.Write(a, &v, 4); ++fx_cleared_; }
        }
    }
    // Подмена UFunction.Func нативной функции TdPlayerPawn (хук игрового потока): возвращает прежний exec или 0.
    uint32_t PatchPawnNative(const char* name, uint32_t newFn) {
        if (!ready_ || !cls_ || !newFn) return 0;
        const uint32_t fn = refl_.FindFunction(cls_, name);
        const uint32_t old = refl_.FuncPtr(fn);
        if (!fn || !old || old == newFn) return 0;
        if (!IsExecutable(old)) return 0;
        if (!mem_.Write(fn + 0xAC, &newFn, 4)) return 0;
        patched_fn_ = fn; patched_old_ = old;
        return old;
    }
    void UnpatchNative() { if (patched_fn_ && patched_old_) { mem_.Write(patched_fn_ + 0xAC, &patched_old_, 4); patched_fn_ = patched_old_ = 0; } }
    static bool IsExecutable(uint32_t a) {
        MEMORY_BASIC_INFORMATION mbi;
        if (!VirtualQuery(reinterpret_cast<void*>(static_cast<uintptr_t>(a)), &mbi, sizeof mbi)) return false;
        const DWORD p = mbi.Protect & 0xFF;
        return mbi.State == MEM_COMMIT && (p == PAGE_EXECUTE || p == PAGE_EXECUTE_READ || p == PAGE_EXECUTE_READWRITE || p == PAGE_EXECUTE_WRITECOPY);
    }
    int locOffset() const { return o_loc_; }
    // Явные варианты для игрового потока: pawn передаёт хук (не зависим от pawn_, который ведёт Present).
    bool ReadPawnBasic(uint32_t pawn, float loc[3], float vel[3], uint8_t* phys, uint8_t* move) {
        return o_vel_ >= 0 && refl_.ReadBytes(pawn + o_loc_, loc, 12) && refl_.ReadBytes(pawn + o_vel_, vel, 12) &&
               refl_.ReadBytes(pawn + o_phys_, phys, 1) && refl_.ReadBytes(pawn + o_move_, move, 1);
    }
    bool ReadControllerYawDeg(float* deg) { if (!ControllerAlive()) return false; int32_t cy = 0; if (!refl_.ReadBytes(ctrl_ + o_crot_ + 4, &cy, 4)) return false; *deg = cy * (360.f / 65536.f); return true; }
    // EnterFallingHeight: высота начала падения для урона от приземления (Landed -> TakeFallingDamage -> Stumble). Нашим прыжкам игра не следит — держим = текущей высоте.
    int efhOffset() const { return o_efh_; }
    int hpOffset() const { return o_hp_; }
    int ldtOffset() const { return o_ldt_; }
    bool ReadFloatAt(uint32_t a, float* f) { return refl_.ReadBytes(a, f, 4); }
    bool WriteHealth(uint32_t pawn, int32_t h) { return o_hp_ >= 0 && mem_.Write(pawn + o_hp_, &h, 4); }
    bool WriteEnterFallingHeight(uint32_t pawn, float z) { return o_efh_ >= 0 && mem_.Write(pawn + o_efh_, &z, 4); }
    bool WritePhysics(uint32_t pawn, uint8_t ph) { return mem_.Write(pawn + o_phys_, &ph, 1); }
    bool WriteVelocity(uint32_t pawn, const float v[3]) { return mem_.Write(pawn + o_vel_, v, 12); }
    bool WriteControllerYaw(float yaw_ue_rad) { return SetControllerYaw(yaw_ue_rad); }
    bool ReadVelocity(uint32_t pawn, float v[3]) { return o_vel_ >= 0 && refl_.ReadBytes(pawn + o_vel_, v, 12); }
    long fx_cleared() const { return fx_cleared_; }
    const InProcMem& mem() const { return mem_; }
    mevr::ue3::Reflect<InProcMem>& refl() { return refl_; }
    // Имя корневого пакета объекта (для pawn — карта: TDMainMenu и т.п.): идём по Outer до корня.
    std::string MapRoot(uint32_t obj) { uint32_t o = obj, last = obj; for (int i = 0; i < 12 && o; ++i) { last = o; o = refl_.Outer(o); } return last ? refl_.ObjName(last) : std::string(); }
private:
    // Pawn жив, если GObjects[Index] указывает на него и класс прежний (смена уровня освобождает объекты).
    bool PawnAlive() const {
        if (!pawn_) return false;
        uint32_t idx = 0;
        if (!refl_.U32(pawn_ + 4, &idx)) return false;
        return refl_.Obj(idx) == pawn_ && refl_.IsA(refl_.ClassOf(pawn_), cls_);
    }
    bool ControllerAlive() const {
        if (!ctrl_) return false;
        uint32_t idx = 0;
        return refl_.U32(ctrl_ + 4, &idx) && refl_.Obj(idx) == ctrl_ && refl_.IsA(refl_.ClassOf(ctrl_), ccls_);
    }
    InProcMem mem_;
    mevr::ue3::Reflect<InProcMem> refl_;
    bool ready_ = false;
    uint32_t cls_ = 0, pawn_ = 0, ccls_ = 0, ctrl_ = 0;
    int o_crot_ = -1;
    DWORD last_cfind_ = 0;
    int o_loc_ = -1, o_vel_ = -1, o_rot_ = -1, o_phys_ = -1, o_move_ = -1, o_efh_ = -1, o_hp_ = -1, o_ldt_ = -1;
    DWORD last_try_ = 0, last_find_ = 0, last_fx_ = 0;
    uint32_t hcls_ = 0, hud_ = 0;
    long fx_cleared_ = 0;
    uint32_t patched_fn_ = 0, patched_old_ = 0;
};
}  // namespace mevr_game
