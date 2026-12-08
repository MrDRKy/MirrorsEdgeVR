#pragma once
// Проба «оружие в руке игрока» (docs/specs/ME_WEAPONS_PLAN_2026_10_25.md, фаза W0/W1). Только по команде из файла
// %LOCALAPPDATA%\MeVR\weapon_probe.ini; без файла ничего не делает. Строки key=value:
//   id=<число>      выполнить команду заново, когда id изменился (повторное чтение того же id игнорируется)
//   cmd=list        лог всех классов TdWeapon* и живых оружий/пикапов (откуда взять класс пистолета)
//   cmd=state       лог оружия игрока: класс, патроны, Mesh1p, позиции сокетов WeaponSocket/MuzzleFlashSocket, кисти игрока
//   cmd=give        выдать оружие class=<имя класса> игроку: InvManager.CreateInventory(class,true) + SetCurrentWeapon, затем state
//   cmd=pickup      InvManager.TryToPickUpWeapon (подбор ближайшего TdPickup штатной логикой)
//   cmd=autodrop=0  bAutoDrop=false у оружия игрока (иначе пустое оружие выбрасывается через 1.5 с)
//   cmd=mesh        диагностика видимости/крепления: Pawn.Mesh vs Mesh1p/3p, флаги и SkeletalMesh мешей оружия, сокет WeaponSocket на Mesh1p игрока
//   autogive=<класс> (отдельная строка ini, без id): каждые 3 с, пока у игрока нет оружия (до 5 попыток на пешку), выдаёт класс и ставит bAutoDrop=false — для проверки в шлеме без команд
//   cmd=fire        Weapon.StartFire(0) + StopFire(0) — проверка штатного выстрела, лог StartTrace/направления до и после
// Результат — строки [weapon-probe] в mevr.log. Ничего не пишет в калибровку рук и params_live.txt.
// Постоянная часть (не зависит от ini), когда у игрока в руке оружие (Pawn.Weapon): выстрел по триггеру правой руки (StartFire/StopFire, хаптика по
// факту выстрела), поза пальцев пистолета (core/weapon_hold.hpp; читает skel-hook через sHeldMask/sFing), смещение меша оружия относительно сокета
// кисти из params_live `weapon.<Класс>.offX_cm|offY_cm|offZ_cm|pitch_deg|yaw_deg|roll_deg` (значения по умолчанию 0; hands.* не трогаются),
// файл-запросы хоста weapon.give (выдать пистолет) и weapon.drop (бросить оружие: Pawn.DropWeapon).
// Подбор оружия с пола (пока в руках ничего нет): свободная кисть у пикапа оружия + грип. Зона кисти, окно памяти и выбор ближайшего —
// core/weapon_pickup.hpp; ключи params_live: weapon.pickupRadius (база зоны, uu, 0 — выкл.), weapon.pickup.wide|low|lag|memory|hold.
#include <windows.h>
#include "../core/throw_pending.hpp"
#include "../core/weapon_pickup.hpp"
#include "../core/weapon_slide.hpp"
#include "scope_pub.hpp"
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <map>
#include <set>
#include <unordered_map>
#include <vector>
#include <atomic>
#include <cmath>
#include <algorithm>
#include "engine.hpp"
#include "haptic_out.hpp"
#include "menu_state.hpp"
#include "sniper_laser.hpp"
#include "../core/weapon_hold.hpp"
#include "../core/weapon_aim.hpp"
#include "pe_hook.hpp"
#include "weapon_shape.hpp"

void MevrGameLog(const char* fmt, ...);

namespace mevr_game {
class WeaponProbe {
public:
    // Игровой поток, после штатного подбора. 0 — подтверждена левая кость, 1 — штатная правая,
    // -1 — штатное крепление ещё ожидается или перестановку не удалось подтвердить.
    int AttachLeadHand(EngineLink& eng, uint32_t pawn, uint32_t weapon, int preferred) {
        if (preferred != 0 || !Alive(eng, pawn) || !Alive(eng, weapon) ||
            Ptr(eng, pawn, "Pawn", "Weapon") != weapon) return 1;

        const uint32_t arms = Ptr(eng, pawn, "TdPawn", "Mesh1p");
        const uint32_t mesh = Ptr(eng, weapon, "TdWeapon", "Mesh1p");
        if (!Alive(eng, arms) || !Alive(eng, mesh)) return 1;

        auto& rf = eng.refl();
        if (!attachmentNames_[0] || !attachmentNames_[1] || !attachmentNames_[2]) {
            const char* names[] = {"LeftWeapon", "RightWeapon", "WeaponSocket"};
            rf.FindNameIndices(names, attachmentNames_, 3);
        }
        const uint32_t left = attachmentNames_[0], right = attachmentNames_[1], stock = attachmentNames_[2];
        if (!left || !right || !stock) return 1;

        const auto attachedTo = [&](uint32_t bone) {
            const Res result = Call(eng, arms, "IsComponentAttached", {{"Component", mesh, 4}, {"BoneName", bone, 8}});
            return result.ok && result.par.count("ReturnValue") ? int((result.ret & 0xff) != 0) : -1;
        };
        const int onLeft = attachedTo(left), onRight = attachedTo(right);
        if (onLeft == 1) return onRight == 0 ? 0 : -1;
        if (onLeft == 0 && onRight == 0) return -1;
        if (onLeft != 0 || onRight != 1) return 1;

        const Res bone = Call(eng, arms, "MatchRefBone", {{"BoneName", left, 8}});
        const Res stockSocket = Call(eng, arms, "GetSocketByName", {{"InSocketName", stock, 8}});
        const uint32_t socket = static_cast<uint32_t>(stockSocket.ret);
        uint64_t socketBone = 0;
        float location[3] = {}, scale[3] = {};
        int rotation[3] = {};
        const uint32_t socketClass = rf.FindClass("SkeletalMeshSocket");
        const auto readSocketField = [&](const char* field, void* out, int size) {
            const int offset = socketClass ? rf.PropOffset(socketClass, field) : -1;
            return offset >= 0 && rf.ReadBytes(socket + offset, out, size);
        };
        if (!bone.ok || !bone.par.count("ReturnValue") || static_cast<int32_t>(bone.ret) < 0 ||
            !stockSocket.ok || !Alive(eng, socket) ||
            !readSocketField("BoneName", &socketBone, sizeof socketBone) || socketBone != right ||
            !readSocketField("RelativeLocation", location, sizeof location) ||
            !readSocketField("RelativeRotation", rotation, sizeof rotation) ||
            !readSocketField("RelativeScale", scale, sizeof scale) ||
            !rf.FindFunction(rf.ClassOf(arms), "AttachComponentToSocket")) return 1;
        for (int axis = 0; axis < 3; ++axis)
            if (!std::isfinite(location[axis]) || !std::isfinite(scale[axis]) || scale[axis] <= 0.f) return 1;

        const auto detach = [&] { return Call(eng, arms, "DetachComponent", {{"Component", mesh, 4}}).ok; };
        if (detach() && attachedTo(0) == 0) {
            Call(eng, arms, "AttachComponent", {{"Component", mesh, 4}, {"BoneName", left, 8},
                 {"RelativeLocation", 0, sizeof location, location}, {"RelativeRotation", 0, sizeof rotation, rotation},
                 {"RelativeScale", 0, sizeof scale, scale}});
            if (attachedTo(left) == 1 && attachedTo(right) == 0) {
                MevrGameLog("[weapon-attach] weapon=%08X mesh=%08X native_bone=LeftWeapon", weapon, mesh);
                return 0;
            }
        }

        // Штатный сокет восстанавливает исходное крепление этого экземпляра без правок общего ассета.
        bool restored = attachedTo(right) == 1 && attachedTo(left) == 0;
        if (!restored) {
            if (attachedTo(0) == 1) detach();
            if (attachedTo(0) == 0)
                Call(eng, arms, "AttachComponentToSocket", {{"Component", mesh, 4}, {"SocketName", stock, 8}});
            restored = attachedTo(right) == 1 && attachedTo(left) == 0;
        }
        MevrGameLog("[weapon-attach] weapon=%08X mesh=%08X left_attach_failed right_restored=%d", weapon, mesh, int(restored));
        return restored ? 1 : -1;
    }

    // hand[h][3]: мировая позиция кисти игрока (uu), h=0 левая, 1 правая; handOk — позиция известна
    // Состояние для skel-hook (тот же игровой поток): бит h — в руке h оружие; sFing — доля кулака по цепочкам пальцев
    static inline std::atomic<int> sHeldMask{0};
    static inline std::atomic<bool> sLeftyDefault{false};   // 07.12 input.swapSticks (левша): оружие, взятое не рукой с пола (выдача/отбор), ведёт левая
    static inline std::atomic<unsigned> sDropSeq{0};   // +1 на каждый бросок оружия (DropNow): по нему туториал шлёт ETE_WeaponDropped
    static inline std::atomic<uint32_t> sWMesh{0};        // Mesh1p оружия в руке: DriveService::OnPose двигает кость затвора
    static inline std::atomic<int> sBoneSlide{-1}, sBoneFlash{-1}, sBoneRoot{-1}; static inline std::atomic<float> sSlideOff{0.f}; static inline std::atomic<bool> sSlideOn{true}; static inline std::atomic<float> sSlideTravel{3.2f};
    static inline std::atomic<int> sPickNear{0};          // биты рук рядом с пикапом оружия на полу: хват за поверхности подавлен (подбор приоритетнее клаймба)
    mevr::PickupSpeed pickSpeed_;                        // скорость пешки (uu/с) — из неё запас зоны подбора на отставание кисти
    static inline std::atomic<float> sPickRadius{45.f};   // uu от центра оружия до кисти: база зоны подбора (по высоте как есть, по горизонтали × pickup.wide); 0 — выкл.
    // core/weapon_pickup.hpp PickupTune: по горизонтали ×wide; в приседе и подкате ×low; запас на скорость = uu/с × lag (с); окно памяти, с; hold — зажатый заранее грип тоже берёт
    static inline std::atomic<float> sPickupWide{1.5f}, sPickupLow{1.5f}, sPickupLag{0.12f}, sPickupMemory{0.2f}; static inline std::atomic<bool> sPickupHold{true};
    static inline std::atomic<float> sFing[5] = {};
    // Настройки оружия по классу (из params_live; выставляет DriveService::PollLiveParams).
    // sOffs — сдвиг/поворот КИСТИ вместе с оружием (дельта к калибровке руки: F,N,S см; pitch,yaw,roll °): пистолет лежит в руке как лежал, двигается рука целиком.
    // sMeshOffs — сдвиг меша оружия относительно кисти (ключи mOffX_cm.. mRoll_deg), по умолчанию нули.
    static inline std::map<std::string, mevr::WeaponOffset> sOffs, sMeshOffs;
    static inline std::map<std::string, unsigned> sHandOffsetMask;
    static inline std::atomic<float> sHandDelta[6] = {};   // дельта для держащей руки (из sOffs текущего оружия, нули без оружия)
    static inline std::atomic<float> sFitRot[3] = {};      // подгонка ствола под луч контроллера: вектор поворота в осях кисти (рад)
    static inline std::atomic<int> sFitState{0};           // 0 выкл, 1 замер (дельта руки не применяется), 2 готово
    static inline std::atomic<float> sBarrel[3] = {};      // направление ствола (UE-мир), последний замер
    static inline std::atomic<int> sBarrelStamp{0};
    static inline std::atomic<float> sBarrelUp[3] = {};    // верх оружия (UE-мир), последний замер; sBarrelUpOk — известен
    static inline std::atomic<bool> sBarrelUpOk{false};
    static inline std::atomic<bool> sDropOnRelease{true}, sAimBarrel{true}, sAutoFit{false}, sForceZoom{false}, sZoomShot{true};   // sForceZoom: проба 29.11 — со снайперкой в руке держим штатный зум игры (как зажатая ПКМ), чтобы проверить, исчезает ли «стреляет мимо»
    // ИК указательного на спуске (core/finger_ik.hpp): включён по умолчанию; точка спуска = кончик при сгибе (a0,b0) + смещение (вдоль пальца, к ладони, вбок), ход назад travel с наклоном tilt
    static inline std::atomic<bool> sIkOn{true};
    static inline std::atomic<float> sIkOff[3] = {0.f, -2.4f, 1.6f}, sIkA0{0.4f}, sIkB0{0.45f}, sIkTravel{2.f}, sIkTilt{15.f};   // подобрано пользователем в шлеме 30.10
    static inline std::atomic<int> sFingerMode{0};         // пальцы с оружием: 0 — оригинальная поза игры (трогаем только указательный на спуске и большой по настройке), 1 — своя поза
    static inline std::atomic<float> sIdxCurl{0.35f}, sThumbCurl{-0.05f}, sIdxW{0.f}, sIdxBase{0.4f}, sThrowScale{1.f}, sSpinScale{0.5f};   // sIdxBase: доля сгиба у основания указательного (остальное — средний сустав и кончик); sThrowScale: множитель скорости руки при броске   // сгиб указательного на спуске, сгиб большого (<0 — оригинал), вес указательного (0 — оригинал .. 1 — полный сгиб)
    static inline std::atomic<int> sBarrelAxis{-1};
    // Перехват ProcessEvent (game/pe_hook.hpp): на время StartFire и RefireCheckTimer оружия игрока подменяем кадр камеры (начало и направление луча) по стволу.
    // Так стреляет и автомат: следующие выстрелы приходят из таймера игры, а не из нашего вызова.
    static inline WeaponProbe* sInst = nullptr; static inline EngineLink* sEngP = nullptr;
    static inline std::atomic<uint32_t> sHeldPtr{0}, sPawnPtr{0};
    static inline uint32_t sNameIds[2] = {}; static inline int sSwapSaved[9] = {}; static inline bool sInSwap = false;
    static bool HookPre(void* self, void* fn) {
        if (!sInst || !sEngP || sInSwap || !fn || static_cast<uint32_t>(reinterpret_cast<uintptr_t>(self)) != sHeldPtr.load() || !sAimBarrel.load()) return false;
        const uint32_t nm = *reinterpret_cast<uint32_t*>(reinterpret_cast<uintptr_t>(fn) + 0x2C);   // UObject.Name.Index
        if (!sNameIds[0] || (nm != sNameIds[0] && nm != sNameIds[1])) return false;
        sInSwap = true; if (sInst->AimShot(*sEngP, sPawnPtr.load(), sHeldPtr.load(), sSwapSaved)) return true;
        sInSwap = false; return false;
    }
    static void HookPost() { sInst->RestoreAim(*sEngP, sSwapSaved); sInSwap = false; }        // ось ствола в сокете дула: -1 авто, 0=+X 1=-X 2=+Y 3=-Y 4=+Z 5=-Z
    static void ResetParams() { mevr_game::WeaponShape::RestoreDefaults(); sOffs.clear(); sMeshOffs.clear(); sHandOffsetMask.clear();
        { mevr::WeaponOffset& h = sOffs["TdWeapon_Pistol_Colt1911"]; h.pos[0] = 0.5; h.pos[1] = 0.25; h.pos[2] = 1; h.rotDeg[0] = 16; h.rotDeg[1] = 8; h.rotDeg[2] = -4;   // кисть+пистолет: хват, принятый пользователем 27.10
          mevr::WeaponOffset& m = sMeshOffs["TdWeapon_Pistol_Colt1911"]; m.pos[0] = 0.75; m.pos[1] = -0.25; m.pos[2] = 0.25; m.rotDeg[1] = -3; }   // пистолет относительно кисти
        sPickRadius = 45.f; { const mevr::PickupTune d; sPickupWide = d.wide; sPickupLow = d.low; sPickupLag = d.lag; sPickupMemory = d.memory; sPickupHold = d.hold; } sSlideOn = true; sSlideTravel = 3.2f; sIdxBase = 0.4f; sThrowScale = 1.f; sSpinScale = 0.5f; sIkOn = true; sIkOff[0] = 0.f; sIkOff[1] = -2.4f; sIkOff[2] = 1.6f; sIkA0 = 0.4f; sIkB0 = 0.45f; sIkTravel = 2.f; sIkTilt = 15.f; sDropOnRelease = true; sAimBarrel = true; sAutoFit = false; sBarrelAxis = -1; sFingerMode = 0; sIdxCurl = 0.35f; sThumbCurl = -0.05f; }
    // Разбор строки «weapon.<Класс>.<имя> = значение» и общих «weapon.<имя>»: true, если строка наша
    static bool ParseParam(const std::string& line) {
        if (line.compare(0, 7, "weapon.") != 0) return false; const size_t eq = line.find('='); if (eq == std::string::npos) return true;
        std::string key = line.substr(7, eq - 7); while (!key.empty() && key.back() == ' ') key.pop_back();
        double v; { const char* t = line.c_str() + eq + 1; while (*t == ' ' || *t == '	') ++t;   // меню пишет переключатели как true/false — strtod дал бы 0 (30.10: из-за этого вес, отдача и вторая рука оказались выключены)
            if (!_strnicmp(t, "true", 4) || !_strnicmp(t, "on", 2) || !_strnicmp(t, "yes", 3)) v = 1.0; else if (!_strnicmp(t, "false", 5) || !_strnicmp(t, "off", 3) || !_strnicmp(t, "no", 2)) v = 0.0; else v = std::strtod(t, nullptr); }
        if (!std::isfinite(v)) return true;
        if (mevr_game::WeaponShape::ParseKey(key, v)) return true;
        if (key == "zoomShot") { sZoomShot = v > 0.5; return true; } if (key == "forceZoom") { sForceZoom = v > 0.5; return true; } if (key == "scope.back") { g_scopeTune.back = float(std::clamp(v, 20.0, 200.0)); return true; } if (key == "scope.up") { g_scopeTune.up = float(std::clamp(v, -20.0, 40.0)); return true; } if (key == "scope.fov") { g_scopeTune.halfFov = float(std::clamp(v, 0.5, 15.0)); return true; }
        if (key == "dropOnRelease") { sDropOnRelease = v > 0.5; return true; } if (key == "aimBarrel") { sAimBarrel = v > 0.5; return true; }
        if (key == "indexIk.on") { sIkOn = v > 0.5; return true; } if (key == "indexIk.fwd") { sIkOff[0] = float(std::clamp(v, -6.0, 6.0)); return true; } if (key == "indexIk.palm") { sIkOff[1] = float(std::clamp(v, -6.0, 6.0)); return true; } if (key == "indexIk.side") { sIkOff[2] = float(std::clamp(v, -6.0, 6.0)); return true; }
        if (key == "indexIk.a0") { sIkA0 = float(std::clamp(v, 0.0, 1.0)); return true; } if (key == "indexIk.b0") { sIkB0 = float(std::clamp(v, 0.0, 1.0)); return true; } if (key == "indexIk.travel") { sIkTravel = float(std::clamp(v, 0.0, 4.0)); return true; } if (key == "indexIk.tilt") { sIkTilt = float(std::clamp(v, -60.0, 60.0)); return true; }
        if (key == "slide.on") { sSlideOn = v > 0.5; return true; } if (key == "slide.travel") { sSlideTravel = float(std::clamp(v, 0.0, 10.0)); return true; } if (key == "pickupRadius") { sPickRadius = float(std::clamp(v, 0.0, 150.0)); return true; }
        if (key == "pickup.wide") { sPickupWide = float(std::clamp(v, 1.0, 3.0)); return true; } if (key == "pickup.low") { sPickupLow = float(std::clamp(v, 1.0, 3.0)); return true; } if (key == "pickup.lag") { sPickupLag = float(std::clamp(v, 0.0, 0.3)); return true; } if (key == "pickup.memory") { sPickupMemory = float(std::clamp(v, 0.0, 1.0)); return true; } if (key == "pickup.hold") { sPickupHold = v > 0.5; return true; }if (key == "fingerMode") { sFingerMode = v > 0.5 ? 1 : 0; return true; } if (key == "indexBase") { sIdxBase = float(std::clamp(v, 0.0, 1.0)); return true; } if (key == "spinScale") { sSpinScale = float(std::clamp(v, 0.0, 2.0)); return true; } if (key == "throwScale") { sThrowScale = float(std::clamp(v, 0.0, 3.0)); return true; }
        if (key == "indexCurl") { sIdxCurl = float(std::clamp(v, 0.0, 1.0)); return true; } if (key == "thumbCurl") { sThumbCurl = float(std::clamp(v, -1.0, 1.0)); return true; }
        if (key == "autoFit") { sAutoFit = v > 0.5; return true; } if (key == "barrelAxis") { sBarrelAxis = int(std::clamp(std::lround(v), -1L, 5L)); return true; }
        const size_t dot = key.rfind('.'); if (dot == std::string::npos) return true;
        const std::string cls = key.substr(0, dot), nm = key.substr(dot + 1);
        const bool mesh = nm.compare(0, 4, "mOff") == 0 || nm == "mPitch_deg" || nm == "mYaw_deg" || nm == "mRoll_deg";
        mevr::WeaponOffset& o = mesh ? sMeshOffs[cls] : sOffs[cls]; const std::string n2 = mesh ? (nm[1] == 'O' ? std::string("o") + nm.substr(2) : std::string(1, char(std::tolower(nm[1]))) + nm.substr(2)) : nm;
        if (n2 == "offX_cm") o.pos[0] = std::clamp(v, -50.0, 50.0); else if (n2 == "offY_cm") o.pos[1] = std::clamp(v, -50.0, 50.0); else if (n2 == "offZ_cm") o.pos[2] = std::clamp(v, -50.0, 50.0);
        else if (n2 == "pitch_deg") o.rotDeg[0] = std::clamp(v, -180.0, 180.0); else if (n2 == "yaw_deg") o.rotDeg[1] = std::clamp(v, -180.0, 180.0); else if (n2 == "roll_deg") o.rotDeg[2] = std::clamp(v, -180.0, 180.0);
        if (!mesh) {
            static const char* fields[] = {"offX_cm", "offY_cm", "offZ_cm", "pitch_deg", "yaw_deg", "roll_deg"};
            for (unsigned i = 0; i < 6; ++i) if (n2 == fields[i]) sHandOffsetMask[cls] |= 1u << i;
        }
        return true;
    }
    // Подгонка ствола: вызывается из цикла калибровки рук (игровой поток) каждый кадр, пока оружие в руке. a — луч контроллера до калибровки,
    // f, n — оси кисти после калибровки без дельты и подгонки (UE-мир). Набирает усреднённый поворот, потом фиксирует его в sFitRot.
    // cu — неподписанный «верх» контроллера (Norm(Cross(луч, ладонь до калибровки))); если верх оружия известен, подгоняется и крен (кадр оружия -> кадр контроллера).
    static void FitSample(const float a[3], const float f[3], const float n[3], const float cu[3] = nullptr) {
        if (!sHeldMask.load() || sFitState.load() != 1) return;
        const int st = sBarrelStamp.load(); if (st == sLastStamp_) return; sLastStamp_ = st;
        using V = mevr::arm::V3;
        const bool full = cu && sBarrelUpOk.load();
        if (full) fit2_.Add(V{sBarrel[0].load(), sBarrel[1].load(), sBarrel[2].load()}, V{sBarrelUp[0].load(), sBarrelUp[1].load(), sBarrelUp[2].load()}, V{a[0], a[1], a[2]}, V{cu[0], cu[1], cu[2]}, V{f[0], f[1], f[2]}, V{n[0], n[1], n[2]}, V{0.f, 0.f, 1.f});
        else fit_.Add(V{sBarrel[0].load(), sBarrel[1].load(), sBarrel[2].load()}, V{a[0], a[1], a[2]}, V{f[0], f[1], f[2]}, V{n[0], n[1], n[2]});
        if ((full ? fit2_.n : fit_.n) >= 45) { float r[3]; if (full) fit2_.Result(r); else fit_.Result(r); for (int k = 0; k < 3; ++k) sFitRot[k].store(r[k]); sFitState.store(2);
            MevrGameLog("[weapon] подгонка ствола%s под контроллер готова (%d замеров): поворот в осях кисти F=%.1f N=%.1f S=%.1f°", full ? " и крена" : "", full ? fit2_.n : fit_.n, r[0] * 57.2958f, r[1] * 57.2958f, r[2] * 57.2958f); }
    }
    void Tick(EngineLink& eng, uint32_t pawn, const float (*hand)[3], const bool* handOk, const bool* trigger, const float* trigA, const float* gripA, double dt, unsigned busyHands = 0, int stance = 0) {
        for (int h = 0; h < 2; ++h) { ok_[h] = handOk && handOk[h]; for (int k = 0; k < 3; ++k) hand_[h][k] = (hand && ok_[h]) ? hand[h][k] : 0.f; }
        Frame(eng, pawn, trigger, trigA, gripA, dt, busyHands, stance);
        const DWORD nw = GetTickCount(); if (nw - lastPoll_ < 500u) return; lastPoll_ = nw;
        if (pawn) PublishWeapons(eng);
        { std::string ag; if (Ini("autogive", ag) && !ag.empty()) {
            if (pawn != autoPawn_) { autoPawn_ = pawn; autoTries_ = 0; }
            const uint32_t w = Ptr(eng, pawn, "Pawn", "Weapon");
            if ((!w || !Alive(eng, w)) && autoTries_ < 5 && nw - lastAuto_ > 3000u) { lastAuto_ = nw; ++autoTries_; MevrGameLog("[weapon-probe] autogive %s (попытка %d)", ag.c_str(), autoTries_); Give(eng, pawn, ag); AutoDrop(eng, pawn); } } }
        std::string v; if (!Ini("id", v) || v.empty()) return; const long id = atol(v.c_str()); if (lastId_ == -1) { lastId_ = id; return; } if (id == lastId_) return; lastId_ = id;   // id, оставшийся в ini с прошлого запуска игры, не исполняем
        std::string cmd, cls; Ini("cmd", cmd); Ini("class", cls);
        for (int h = 0; h < 2; ++h) { ok_[h] = handOk && handOk[h]; for (int k = 0; k < 3; ++k) hand_[h][k] = (hand && ok_[h]) ? hand[h][k] : 0.f; }
        MevrGameLog("[weapon-probe] id=%ld cmd=%s class=%s", id, cmd.c_str(), cls.c_str());
        if (cmd == "list") List(eng);
        else if (cmd == "state") State(eng, pawn);
        else if (cmd == "give") { Give(eng, pawn, cls); State(eng, pawn); }
        else if (cmd == "pickup") { PickUp(eng, pawn); State(eng, pawn); }
        else if (cmd == "autodrop") AutoDrop(eng, pawn);
        else if (cmd == "mesh") MeshDiag(eng, pawn);
        else if (cmd == "fire") Fire(eng, pawn);
        else MevrGameLog("[weapon-probe] неизвестная команда");
    }

private:
    uint32_t attachmentNames_[3] = {};
    mevr::WeaponTrigger trig_; mevr::PistolFingers fing_; uint32_t heldW_ = 0, pickupW_ = 0, trackedPawn_ = 0; int leadHand_ = 1, pickupHand_ = 1; mevr::WeaponOffset applied_; bool appliedKnown_ = false;
    SniperLaserTick laser_;   // лазерный прицел снайперки (game/sniper_laser.hpp)
    DWORD lastMenuChk_ = 0, lastOffChk_ = 0, lastReq_ = 0; bool menuOpen_ = false; int shotLogs_ = 0;
    std::set<std::string> probedBones_, probedCtl_;
    bool hookTried_ = false; int aimLogs_ = 0; bool gripSeen_ = false, autoFitPrev_ = false, prevOk_ = false; uint32_t camRot_ = 0, camLoc_ = 0, lastPawn_ = 0; float prevH_[3] = {}, velH_[3] = {}, peakV_[3] = {}; double lowT_ = 0; int warm_ = 0, axisAuto_ = -1; DWORD fitStart_ = 0; std::string cls_; std::map<std::string, uint32_t> nameIds_;
    static inline mevr::BarrelFit fit_; static inline mevr::FrameFit fit2_; static inline int sLastStamp_ = 0;
    DWORD lastPoll_ = 0, lastAuto_ = 0; uint32_t autoPawn_ = 0; int autoTries_ = 0; long lastId_ = -1; float hand_[2][3] = {}; bool ok_[2] = {false, false};

    // файл-запрос от хоста (VR-меню): читает первую строку и удаляет файл
    static bool TakeFile(const wchar_t* rel, std::string& out) {
        wchar_t p[MAX_PATH]; if (!GetEnvironmentVariableW(L"LOCALAPPDATA", p, MAX_PATH)) return false; wcscat_s(p, rel);
        FILE* f = nullptr; if (_wfopen_s(&f, p, L"r") != 0 || !f) return false; char ln[128] = {}; if (fgets(ln, sizeof ln, f)) out = ln; fclose(f); DeleteFileW(p);
        while (!out.empty() && (out.back() == '\n' || out.back() == '\r' || out.back() == ' ')) out.pop_back(); return true;
    }
    static bool Ini(const char* key, std::string& out) {
        wchar_t p[MAX_PATH]; if (!GetEnvironmentVariableW(L"LOCALAPPDATA", p, MAX_PATH)) return false; wcscat_s(p, L"\\MeVR\\weapon_probe.ini");
        FILE* f = nullptr; if (_wfopen_s(&f, p, L"r") != 0 || !f) return false; char ln[256]; bool ok = false; const size_t kl = strlen(key);
        while (fgets(ln, sizeof ln, f)) if (strncmp(ln, key, kl) == 0 && ln[kl] == '=') { out = ln + kl + 1; while (!out.empty() && (out.back() == '\n' || out.back() == '\r' || out.back() == ' ')) out.pop_back(); ok = true; break; }
        fclose(f); return ok;
    }
    static bool Raw(uint32_t pe, uint32_t obj, uint32_t fn, void* buf) {
        using PE = void(__thiscall*)(void*, void*, void*, void*);
        __try { reinterpret_cast<PE>(static_cast<uintptr_t>(pe))(reinterpret_cast<void*>(static_cast<uintptr_t>(obj)), reinterpret_cast<void*>(static_cast<uintptr_t>(fn)), buf, nullptr); return true; }
        __except (SehNote(GetExceptionInformation())) { return false; }
    }
    // Диагностика 30.10: код, адрес и (для AV) тип/адрес обращения последнего исключения в ProcessEvent — чтобы отличить сбой хука от сбоя вызываемой функции.
    static inline unsigned sSehCode = 0; static inline uintptr_t sSehAddr = 0, sSehInfo[2] = {};
    static int SehNote(EXCEPTION_POINTERS* ep) { const EXCEPTION_RECORD* r = ep->ExceptionRecord; sSehCode = r->ExceptionCode; sSehAddr = reinterpret_cast<uintptr_t>(r->ExceptionAddress);
        sSehInfo[0] = r->NumberParameters > 0 ? r->ExceptionInformation[0] : 0; sSehInfo[1] = r->NumberParameters > 1 ? r->ExceptionInformation[1] : 0; return EXCEPTION_EXECUTE_HANDLER; }
    struct Arg { const char* name; uint64_t v; int sz; const void* p = nullptr; };   // p: передать sz байт по указателю (vector/rotator, 12 байт)
    struct Res { unsigned char buf[160] = {}; std::map<std::string, std::pair<int, int>> par; uint64_t ret = 0; bool ok = false; };
    // Вызов UFunction через ProcessEvent (тот же приём, что DriveService::CallNamed), но с доступом ко всем out-параметрам
    Res Call(EngineLink& eng, uint32_t obj, const char* fname, std::initializer_list<Arg> args) {
        Res r; auto& rf = eng.refl(); const uint32_t fn = obj ? rf.FindFunction(rf.ClassOf(obj), fname) : 0;
        if (!fn) { MevrGameLog("[weapon-probe] %s: функция не найдена", fname); return r; }
        uint32_t vt = 0, pe = 0; rf.U32(obj, &vt); rf.U32(vt + 61 * 4, &pe); if (!pe) return r;
        uint32_t head = 0; rf.U32(fn + 0x4C, &head); int bound = 0;
        for (uint32_t c = head, n = 0; c && n < 16; ++n) {
            if (rf.ClassName(c).find("Property") == std::string::npos) break;
            const std::string nm = rf.ObjName(c); uint32_t off = 0, es = 0; rf.U32(c + 0x64, &off); rf.U32(c + 0x48, &es);
            if (off + es > sizeof r.buf) return r;
            r.par[nm] = {(int)off, (int)es};
            for (const Arg& a : args) if (nm == a.name) { if (a.p) std::memcpy(r.buf + off, a.p, a.sz < 16 ? a.sz : 16); else std::memcpy(r.buf + off, &a.v, a.sz < 8 ? a.sz : 8); ++bound; }
            uint32_t nx = 0; if (!rf.U32(c + 0x40, &nx)) break; c = nx; }
        if (bound < (int)args.size()) { MevrGameLog("[weapon-probe] %s: нашёл %d из %d параметров", fname, bound, (int)args.size()); return r; }
        r.ok = Raw(pe, obj, fn, r.buf);
        auto it = r.par.find("ReturnValue"); if (r.ok && it != r.par.end()) std::memcpy(&r.ret, r.buf + it->second.first, it->second.second < 8 ? it->second.second : 8);
        if (!r.ok) MevrGameLog("[weapon-probe] %s: исключение в ProcessEvent код=%08X адрес=%08X вид=%u обращение=%08X хук=%d", fname, sSehCode, (unsigned)sSehAddr, (unsigned)sSehInfo[0], (unsigned)sSehInfo[1], (int)PeHook::installed);
        return r;
    }
    static bool Out(const Res& r, const char* nm, void* dst, int n) { auto it = r.par.find(nm); if (it == r.par.end() || it->second.second < n) return false; std::memcpy(dst, r.buf + it->second.first, n); return true; }
    static uint32_t Ptr(EngineLink& eng, uint32_t obj, const char* cls, const char* prop) {
        auto& rf = eng.refl(); const uint32_t c = rf.FindClass(cls); const int o = c ? rf.PropOffset(c, prop) : -1; uint32_t v = 0;
        if (o < 0 || !obj || !rf.U32(obj + o, &v)) return 0; return v;
    }
    static bool Alive(EngineLink& eng, uint32_t p) { auto& rf = eng.refl(); uint32_t i = 0; return p >= 0x10000 && rf.U32(p + 4, &i) && i < rf.NumObjects() && rf.Obj(i) == p; }

    static bool FileExistsRel(const wchar_t* rel) {
        wchar_t p[MAX_PATH]; if (!GetEnvironmentVariableW(L"LOCALAPPDATA", p, MAX_PATH)) return false; wcscat_s(p, rel); return GetFileAttributesW(p) != INVALID_FILE_ATTRIBUTES;
    }
    static int AmmoOf(EngineLink& eng, uint32_t w) {
        static int oA = -2; auto& rf = eng.refl(); if (oA == -2) { const uint32_t c = rf.FindClass("TdWeapon"); oA = c ? rf.PropOffset(c, "AmmoCount") : -1; }
        int a = -1; if (oA >= 0) rf.ReadBytes(w + oA, &a, 4); return a;
    }
    // Мировая позиция/поворот сокета на Mesh1p оружия (имя сокета у Colt1911 — "Muzzleflash")
    bool SocketWorld(EngineLink& eng, uint32_t w, const char* name, float* loc, int* rot, bool* found = nullptr) {
        auto& rf = eng.refl(); auto it = nameIds_.find(name);
        if (it == nameIds_.end()) { const char* nm[1] = {name}; uint32_t id[1] = {}; rf.FindNameIndices(nm, id, 1); it = nameIds_.emplace(name, id[0]).first; }
        const uint32_t m = Ptr(eng, w, "TdWeapon", "Mesh1p"); if (!m || !it->second) return false;
        Res r = Call(eng, m, "GetSocketWorldLocationAndRotation", {{"InSocketName", (uint64_t)it->second, 8}}); if (!r.ok || !Out(r, "OutLocation", loc, 12)) return false; if (found) *found = (r.ret & 0xFF) != 0; Out(r, "OutRotation", rot, 12); return true;
    }
    bool MuzzleWorld(EngineLink& eng, uint32_t w, float* loc, int* rot) { return SocketWorld(eng, w, "Muzzleflash", loc, rot); }
    // Направление ствола (UE-мир, единичный вектор) и позиция дула. Ось ствола в сокете: параметр barrelAxis или (авто) ось, ближайшая к направлению «кисть -> дуло»
    bool BarrelNow(EngineLink& eng, uint32_t w, float* b, float* muz) {
        int rot[3] = {}; if (!MuzzleWorld(eng, w, muz, rot)) return false;
        const mevr::RotAxes ax = mevr::RotatorAxes(rot[0], rot[1], rot[2]); int axis = sBarrelAxis.load();
        if (axis < 0) {
            if (axisAuto_ < 0 && ok_[leadHand_]) { const mevr::arm::V3 d{muz[0] - hand_[leadHand_][0], muz[1] - hand_[leadHand_][1], muz[2] - hand_[leadHand_][2]};
                if (mevr::arm::Len(d) > 2.f) { axisAuto_ = mevr::NearestAxis(ax, d); MevrGameLog("[weapon] ось ствола в сокете дула определена автоматически: %d (0=+X 1=-X 2=+Y 3=-Y 4=+Z 5=-Z), кисть->дуло=(%.0f,%.0f,%.0f)", axisAuto_, d.x, d.y, d.z); } }
            axis = axisAuto_ >= 0 ? axisAuto_ : 0; }
        const mevr::arm::V3 v = mevr::BarrelDirection(ax, axis); b[0] = v.x; b[1] = v.y; b[2] = v.z;
        // «верх» оружия: ось сокета, не совпадающая со стволом, что смотрит вверх, пока оружие держат прямо; выбирается один раз при взятии и дальше едет вместе с оружием
        // 30.11 HMD (2): ни «по повороту при подборе» (оси 4/2/3 у одной Barrett), ни «+Z по модели» (линза на 90° вправо) не работают. Верх оружия берём из геометрии хвата: рука держит рукоять НИЖЕ линии ствола, значит перпендикуляр от кисти к оси ствола смотрит вверх по оружию. Рука жёстко связана с оружием, поэтому ось сокета, ближайшая к этому перпендикуляру, одна и та же при любом повороте руки.
        if (upAxis_ < 0 && ok_[leadHand_]) {
            const mevr::arm::V3 d{muz[0] - hand_[leadHand_][0], muz[1] - hand_[leadHand_][1], muz[2] - hand_[leadHand_][2]}; const mevr::arm::V3 bv{b[0], b[1], b[2]};
            const mevr::arm::V3 perp = d - bv * mevr::arm::Dot(d, bv); const float L = mevr::arm::Len(perp);
            if (L > 4.f) { const mevr::arm::V3 pu = perp * (1.f / L); int best = -1; float bd = 0.75f; for (int i = 0; i < 6; ++i) { if (i / 2 == axis / 2) continue; const float c = mevr::arm::Dot(mevr::BarrelDirection(ax, i), pu); if (c > bd) { bd = c; best = i; } }
                if (best >= 0) { upAxis_ = best; MevrGameLog("[weapon] верх оружия для линзы: ось сокета %d (0=+X 1=-X 2=+Y 3=-Y 4=+Z 5=-Z) по перпендикуляру кисть->ствол %.1f см, косинус %.2f", best, L, bd); }
                else if (upLogs_++ < 3) MevrGameLog("[weapon] верх оружия: перпендикуляр кисть->ствол %.1f см не совпал ни с одной осью сокета (макс. косинус <0.75)", L); }
        }
        if (upAxis_ >= 0) { const mevr::arm::V3 u = mevr::BarrelDirection(ax, upAxis_); upNow_[0] = u.x; upNow_[1] = u.y; upNow_[2] = u.z; upOk_ = true; } else upOk_ = false;
        return true;
    }
    bool zoomOn_ = false; DWORD zoomT_ = 0; int zoomLogs_ = 0;
    // Двуручный выстрел без разброса: игра при зуме стреляет ровно по линии прицела (HMD 29.11: чередование зум/не зум дало 0.00° против 8-14° расхождения GetAdjustedAim).
    // Зум — родное состояние оружия (ToggleZoom/ZoomOut без камеры и FOV); включаем на время StartFire и возвращаем.
    uint32_t zsW_ = 0; int zsLogs_ = 0;
    bool WeaponZoomed(EngineLink& eng, uint32_t w) { Res z = Call(eng, w, "IsZoomingOrZoomed", {}); uint32_t rv = 0; return z.ok && Out(z, "ReturnValue", &rv, 4) && (rv & 1u); }
    void TwoHandShotOn(EngineLink& eng, uint32_t w) {
        zsW_ = 0; if (!sZoomShot.load() || mevr_game::WeaponShape::SupportWeight() <= 0.5f) return;
        const bool was = WeaponZoomed(eng, w); if (was) return;
        Res t = Call(eng, w, "ToggleZoom", {}); const bool now = t.ok && WeaponZoomed(eng, w);
        if (zsLogs_++ < 6) MevrGameLog("[weapon] выстрел двумя руками: ToggleZoom вызов=%d, оружие в зуме после=%d", (int)t.ok, (int)now);
        if (now) zsW_ = w; else if (t.ok) Call(eng, w, "ZoomOut", {});
    }
    void TwoHandShotOff(EngineLink& eng) { if (!zsW_) return; const uint32_t w = zsW_; zsW_ = 0; Call(eng, w, "ZoomOut", {}); if (zsLogs_ < 8) MevrGameLog("[weapon] выстрел двумя руками: ZoomOut, в зуме=%d", (int)WeaponZoomed(eng, w)); }
    void StopForcedZoom(EngineLink& eng, uint32_t pawn) {
        if (!zoomOn_) return; zoomOn_ = false; const uint32_t ctl = pawn ? Ptr(eng, pawn, "Pawn", "Controller") : 0;
        Res r = ctl ? Call(eng, ctl, "UnZoom", {}) : Res{}; MevrGameLog("[weapon] проба зума: UnZoom вызов=%d", (int)r.ok);
    }
    int upLogs_ = 0; int upAxis_ = -1; float upNow_[3] = {0.f, 0.f, 1.f}; bool upOk_ = false;
    // Выстрел из ствола, а не по взгляду: игра целится по Controller.Rotation из глаза (GetWeaponStartTraceLocation). Находим точку, куда
    // упирается луч дула, и на время StartFire поворачиваем контроллер так, чтобы луч из глаза прошёл через эту точку. saved — прежний Rotation.
    bool AimShot(EngineLink& eng, uint32_t pawn, uint32_t w, int* saved) {
        float b[3], m[3]; if (!BarrelNow(eng, w, b, m)) return false;
        {   // 30.11: лазер нашёл скрытое препятствие у дула — старт пули за ним (свежая точка ≤0.5 с, не дальше 5 м от дула)
            const unsigned long long t = mevr_game::g_laserShotStart.at.load();
            if (t && GetTickCount64() - t < 500) { float q[3]; double d2 = 0; for (int k = 0; k < 3; ++k) { q[k] = mevr_game::g_laserShotStart.p[k].load(); d2 += double(q[k] - m[k]) * (q[k] - m[k]); }
                if (d2 < 500.0 * 500.0) { static int sl = 0; if (sl++ < 6) MevrGameLog("[weapon] старт выстрела за скрытым препятствием: сдвиг %.0f см", std::sqrt(d2)); for (int k = 0; k < 3; ++k) m[k] = q[k]; } }
        }
        auto& rf = eng.refl(); lastPawn_ = pawn; camRot_ = 0; for (int k = 0; k < 9; ++k) saved[k] = 0;
        // По логу 27.10: сдвиг Location pawn начало луча НЕ меняет — GetWeaponStartTraceLocation возвращает глаз камеры. Игра берёт и начало, и направление
        // из кадра камеры игрока (Camera.CameraCache.POV; FTPOV: Location 12, Rotation 12, FOV; перед ним TimeStamp 4 байта), поэтому подменяем оба на время StartFire.
        const uint32_t ctl = Ptr(eng, pawn, "Pawn", "Controller"), cam = ctl ? Ptr(eng, ctl, "PlayerController", "PlayerCamera") : 0, cc = rf.FindClass("Camera");
        const int oc = cc ? rf.PropOffset(cc, "CameraCache") : -1;
        float cl[3] = {}; int cr[3] = {};
        if (!cam || oc < 0 || !rf.ReadBytes(cam + oc + 4, cl, 12) || !rf.ReadBytes(cam + oc + 16, cr, 12) || !eng.ReadControllerRot(saved)) { if (aimLogs_ < 12) MevrGameLog("[weapon] камера: PlayerCamera=%08X CameraCache offset=%d — подмена невозможна", (unsigned)cam, oc); return false; }
        std::memcpy(saved + 3, cr, 12); std::memcpy(saved + 6, cl, 12); camRot_ = cam + oc + 16; camLoc_ = cam + oc + 4;
        TwoHandShotOn(eng, w);
        StickyOff(eng, w);   // ME: bStickyAim + StickyActor подменяют прицел на врага (GetAdjustedAim) — рядом с Целестой выстрел шёл по взгляду, а не по стволу
        int rot[3]; mevr::DirToRotatorUnits(mevr::arm::V3{b[0], b[1], b[2]}, rot);
        eng.WriteControllerRot(rot); eng.mem().Write(camRot_, rot, 12); eng.mem().Write(camLoc_, m, 12);
        float e2[3] = {}; Res r2 = Call(eng, pawn, "GetWeaponStartTraceLocation", {}); const bool got = r2.ok && Out(r2, "ReturnValue", e2, 12);
        const bool okS = got && std::fabs(e2[0] - m[0]) + std::fabs(e2[1] - m[1]) + std::fabs(e2[2] - m[2]) < 3.f;
        if (!okS && got) {   // запасной путь: начало луча осталось в глазу — целимся из глаза через точку на оси ствола (6000 uu)
            eng.mem().Write(camLoc_, cl, 12);
            const mevr::arm::V3 d{m[0] + b[0] * 6000.f - e2[0], m[1] + b[1] * 6000.f - e2[1], m[2] + b[2] * 6000.f - e2[2]}; mevr::DirToRotatorUnits(d, rot);
            eng.WriteControllerRot(rot); eng.mem().Write(camRot_, rot, 12); camLoc_ = 0; }
        {   // 29.11 (HMD: Barrett «стреляет влево от точки лазера»): читаем то, что игра реально возьмёт за направление (GetAdjustedAim), и сравниваем с нашим стволом; систематическое отклонение (липкий прицел/смещение) гасим одной поправкой
            Res ga = Call(eng, w, "GetAdjustedAim", {{"StartFireLoc", 0, 12, m}}); int ar[3] = {}; const bool gotA = ga.ok && Out(ga, "ReturnValue", ar, 12);
            auto wrap = [](int v) { return ((v + 32768) & 65535) - 32768; };
            if (gotA) {
                const int dp = wrap(rot[0] - ar[0]), dy = wrap(rot[1] - ar[1]);
                const bool bad = std::abs(dp) > 45 || std::abs(dy) > 45;
                if (aimLogs_ < 16) MevrGameLog("[weapon] GetAdjustedAim после подмены: p=%d y=%d, наш ствол p=%d y=%d, расхождение %.2f°/%.2f° (тангаж/курс)%s", ar[0], ar[1], rot[0], rot[1], dp * 360.0 / 65536.0, dy * 360.0 / 65536.0, bad ? " -> поправка" : "");
                (void)bad;   // поправка по пробному вызову убрана: каждый вызов GetAdjustedAim тянет новый случайный разброс, компенсация только добавляла шум
            } else if (aimLogs_ < 16) MevrGameLog("[weapon] GetAdjustedAim: не прочитан (ok=%d)", (int)ga.ok);
        }
        if (aimLogs_++ < 12) MevrGameLog("[weapon] выстрел из дула=(%.0f,%.0f,%.0f) ствол=(%.2f,%.2f,%.2f): камера loc было (%.0f,%.0f,%.0f), старт луча после подмены %s (%.0f,%.0f,%.0f) -> Rotation p=%d y=%d (контроллер был p=%d y=%d)",
            m[0], m[1], m[2], b[0], b[1], b[2], cl[0], cl[1], cl[2], okS ? "= дуло" : "НЕ дуло", e2[0], e2[1], e2[2], rot[0], rot[1], saved[0], saved[1]);
        return true;
    }
    uint32_t stkA_ = 0, stkM_ = 0, stkW_ = 0, stkActor_ = 0; int stkOff_ = -1; bool stkWas_ = false; int stkLogs_ = 0;
    void StickyOff(EngineLink& eng, uint32_t w) {
        stkW_ = 0; stkWas_ = false; auto& rf = eng.refl(); const uint32_t wc = rf.FindClass("TdWeapon"); if (!w || !wc) return;
        uint32_t a = 0, mk = 0, dw = 0; if (rf.BoolLoc(w, wc, "bStickyAim", &a, &mk) && rf.U32(a, &dw) && (dw & mk)) { stkA_ = a; stkM_ = mk; stkWas_ = true; dw &= ~mk; eng.mem().Write(a, &dw, 4); }
        const int o = rf.PropOffset(wc, "StickyActor"); uint32_t act = 0; stkOff_ = o; stkActor_ = 0;
        if (o >= 0 && rf.U32(w + o, &act) && act) { stkActor_ = act; const uint32_t z = 0; eng.mem().Write(w + o, &z, 4); }
        // 29.11 (HMD 17:51, GetAdjustedAim расходился со стволом до 14°): AddSpread даёт случайный разброс по Weapon.Spread[режим]. Двуручный Barrett должен бить в точку лазера — обнуляем массив на время выстрела (старые значения вернёт StickyOn).
        spPtr_ = 0; spN_ = 0; if (mevr_game::WeaponShape::SupportWeight() > 0.5f) { const uint32_t bc = rf.FindClass("Weapon"); const int so = bc ? rf.PropOffset(bc, "Spread") : -1; uint32_t dp = 0, dn = 0;
            if (so >= 0 && rf.U32(w + so, &dp) && rf.U32(w + so + 4, &dn) && dp && dn > 0 && dn <= 4) { spN_ = (int)dn; spPtr_ = dp; const float z = 0.f; bool any = false;
                for (int k = 0; k < spN_; ++k) { float v = 0.f; if (eng.mem().Read(dp + 4 * k, &v, 4)) { spOld_[k] = v; if (v != 0.f) any = true; eng.mem().Write(dp + 4 * k, &z, 4); } }
                if (any && spLogs_++ < 4) MevrGameLog("[weapon] разброс обнулён на выстрел: Spread[0..%d]=%.3f,%.3f,%.3f,%.3f", spN_ - 1, spOld_[0], spN_ > 1 ? spOld_[1] : 0.f, spN_ > 2 ? spOld_[2] : 0.f, spN_ > 3 ? spOld_[3] : 0.f); } }
        stkW_ = w; if ((stkWas_ || stkActor_) && stkLogs_++ < 6) MevrGameLog("[weapon] прицел-залипание отключено на выстрел: bStickyAim было=%d StickyActor было=%08X", (int)stkWas_, stkActor_);
    }
    uint32_t spPtr_ = 0; int spN_ = 0, spLogs_ = 0; float spOld_[4] = {};
    void StickyOn(EngineLink& eng) {
        TwoHandShotOff(eng);
        if (spPtr_ && spN_ > 0) { for (int k = 0; k < spN_; ++k) eng.mem().Write(spPtr_ + 4 * k, &spOld_[k], 4); spPtr_ = 0; spN_ = 0; }
        if (!stkW_) return; if (stkWas_) { uint32_t dw = 0; if (eng.refl().U32(stkA_, &dw)) { dw |= stkM_; eng.mem().Write(stkA_, &dw, 4); } }
        if (stkActor_ && stkOff_ >= 0) { uint32_t cur = 0; if (eng.refl().U32(stkW_ + stkOff_, &cur) && !cur) eng.mem().Write(stkW_ + stkOff_, &stkActor_, 4); } stkW_ = 0;
    }
    void RestoreAim(EngineLink& eng, const int* saved) { StickyOn(eng); eng.WriteControllerRot(saved); if (camRot_) eng.mem().Write(camRot_, saved + 3, 12); if (camLoc_) eng.mem().Write(camLoc_, saved + 6, 12); camRot_ = camLoc_ = 0; }
    // Бросок без задержки: штатный DropWeapon играет «throwaway» и убирает оружие таймером на длину анимации (~0.7 с); сразу вызываем то, что делает таймер
    bool DropNow(EngineLink& eng, uint32_t pawn) { sDropSeq.fetch_add(1); lastDropMs_ = GetTickCount64(); pickup_.RequireRelease(3); std::set<uint32_t> before = Pickups(eng); preDrop_ = before; lastDropCls_ = cls_; Res d = Call(eng, pawn, "DropWeapon", {}); Res r = Call(eng, pawn, "RemoveWeaponAfterDrop", {}); ThrowBoost(eng, before); return d.ok && r.ok; }
    static std::set<uint32_t> Pickups(EngineLink& eng) { std::set<uint32_t> out; auto& rf = eng.refl();
        for (uint32_t i = 0; i < rf.NumObjects(); ++i) { const uint32_t p = rf.Obj(i); if (!p) continue; const uint32_t c = rf.ClassOf(p); if (!c) continue; if (rf.ObjName(c).rfind("TdPickup", 0) == 0 && rf.ObjName(p).rfind("Default__", 0) != 0) out.insert(p); }
        return out; }
    // Перебор всех объектов (Pickups) за раз стоит ~20 мс на игровом потоке — при вызове каждые 0.4 с это рывок каждые 0.4 с.
    // PickupsStep читает порцию объектов за тик; true, когда очередной полный круг закончен и pkDone_ свежий.
    bool PickupsStep(EngineLink& eng) {
        auto& rf = eng.refl(); const uint32_t total = rf.NumObjects(); if (pkIdx_ >= total) pkIdx_ = 0;
        const uint32_t end = std::min<uint32_t>(total, pkIdx_ + 3000u);
        for (uint32_t i = pkIdx_; i < end; ++i) { const uint32_t p = rf.Obj(i); if (!p) continue; const uint32_t c = rf.ClassOf(p); if (!c) continue;
            auto it = pkCls_.find(c); if (it == pkCls_.end()) it = pkCls_.emplace(c, rf.ObjName(c).rfind("TdPickup", 0) == 0).first;
            if (it->second && rf.ObjName(p).rfind("Default__", 0) != 0) pkAcc_.insert(p); }
        pkIdx_ = end; if (pkIdx_ < total) return false;
        pkDone_.swap(pkAcc_); pkAcc_.clear(); pkIdx_ = 0; return true;
    }
    uint32_t pkIdx_ = 0; std::set<uint32_t> pkAcc_, pkDone_; std::unordered_map<uint32_t, bool> pkCls_;
    // Штатный бросок слабый и быстро гаснет: добавляем выпавшему оружию скорость руки (сглаженную) * weapon.throwScale. Выпавший пикап — ближайший TdPickup к кисти
    void ThrowBoost(EngineLink& eng, const std::set<uint32_t>& before) {
        const float sc = sThrowScale.load(); float v[3] = {peakV_[0] * sc, peakV_[1] * sc, peakV_[2] * sc}; const float sp = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
        if (sc <= 0.f || !ok_[leadHand_] || sp < 120.f) { MevrGameLog("[weapon] бросок без взмаха (рука %.0f uu/с, множитель %.2f) — штатный бросок игры", sp, sc); return; }
        if (sp > 1800.f) for (int k = 0; k < 3; ++k) v[k] *= 1800.f / sp;
        float w[3] = {}; mevr_game::WeaponShape::SpinPeak(w); const float ss = sSpinScale.load(); for (int k = 0; k < 3; ++k) w[k] *= ss;   // вращение кисти (рад/с, мир) * weapon.spinScale
        const float sw = std::sqrt(w[0] * w[0] + w[1] * w[1] + w[2] * w[2]); if (sw > 25.f) for (int k = 0; k < 3; ++k) w[k] *= 25.f / sw;
        std::set<uint32_t> now = Pickups(eng); uint32_t best = 0; int nNew = 0; for (uint32_t p : now) if (!before.count(p)) { best = p; ++nNew; }
        if (!best) { pend_.Arm(before, v, GetTickCount64(), w); MevrGameLog("[weapon] бросок: новый пикап пока не появился (было %d, стало %d) — жду до %llu мс", (int)before.size(), (int)now.size(), (unsigned long long)pend_.timeoutMs); return; }
        ApplyThrow(eng, best, v, w);
    }
    static bool VecProp(EngineLink& eng, uint32_t obj, const char* cls, const char* prop, float out[3]) {
        auto& rf = eng.refl(); const uint32_t c = rf.FindClass(cls); const int o = c ? rf.PropOffset(c, prop) : -1; if (o < 0 || !obj) return false; return eng.mem().Read(obj + o, out, 12); }
    void ApplyThrow(EngineLink& eng, uint32_t best, const float v[3], const float w[3]) {
        const uint32_t cc = Ptr(eng, best, "Actor", "CollisionComponent"); if (!cc) return;
        const float sw = std::sqrt(w[0] * w[0] + w[1] * w[1] + w[2] * w[2]); int rs = -1;
        if (sw > 0.05f) { Res a = Call(eng, cc, "SetRBAngularVelocity", {{"NewAngVel", 0, 12, const_cast<float*>(w)}, {"bAddToCurrent", 0, 4}}); rs = a.ok ? 1 : 0; }   // вращение первым: линейная скорость ставится последней
        Res r = Call(eng, cc, "SetRBLinearVelocity", {{"NewVel", 0, 12, const_cast<float*>(v)}, {"bAddToCurrent", 0, 4}});   // заменяем штатную боковую скорость на скорость взмаха
        MevrGameLog("[weapon] бросок: скорость по взмаху руки %.0f uu/с (штатная заменена), вращение %.1f рад/с (вызов=%d) (пикап %08X, SetRBLinearVelocity=%d)", std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]), sw, rs, (unsigned)best, (int)r.ok);
        trk_ = ThrowTrack{}; trk_.pk = best; trk_.t0 = GetTickCount64(); for (int k = 0; k < 3; ++k) trk_.v[k] = v[k]; trk_.have0 = VecProp(eng, best, "Actor", "Location", trk_.p0);
    }
    // Слежение за брошенным пикапом (диагностика 30.10: «не улетает далеко»): скорость и смещение через 60/150/300/600 мс; если на 60 мс скорость упала вдвое — повторяем линейную скорость
    struct ThrowTrack { uint32_t pk = 0; uint64_t t0 = 0; int stage = 0; float v[3] = {}, p0[3] = {}; bool have0 = false; };
    ThrowTrack trk_;
    void TrackThrow(EngineLink& eng) {
        if (!trk_.pk) return; static const uint64_t at[4] = {60, 150, 300, 600}; const uint64_t el = GetTickCount64() - trk_.t0; if (el < at[trk_.stage]) return;
        if (!Alive(eng, trk_.pk)) { MevrGameLog("[weapon] бросок+%llu мс: пикап %08X уже не существует", (unsigned long long)el, (unsigned)trk_.pk); trk_.pk = 0; return; }
        float vel[3] = {}, loc[3] = {}; const bool okv = VecProp(eng, trk_.pk, "Actor", "Velocity", vel), okl = VecProp(eng, trk_.pk, "Actor", "Location", loc);
        const float sv = std::sqrt(vel[0] * vel[0] + vel[1] * vel[1] + vel[2] * vel[2]), s0 = std::sqrt(trk_.v[0] * trk_.v[0] + trk_.v[1] * trk_.v[1] + trk_.v[2] * trk_.v[2]);
        const float dx = okl && trk_.have0 ? loc[0] - trk_.p0[0] : 0, dy = okl && trk_.have0 ? loc[1] - trk_.p0[1] : 0, dz = okl && trk_.have0 ? loc[2] - trk_.p0[2] : 0;
        MevrGameLog("[weapon] бросок+%llu мс: скорость пикапа %.0f uu/с (задавали %.0f) %s, смещение (%.0f,%.0f,%.0f) = %.0f uu", (unsigned long long)el, sv, s0, okv ? "" : "[не прочитана]", dx, dy, dz, std::sqrt(dx * dx + dy * dy + dz * dz));
        if (trk_.stage == 0 && okv && sv < 0.5f * s0) { const uint32_t cc = Ptr(eng, trk_.pk, "Actor", "CollisionComponent"); if (cc) { Res r = Call(eng, cc, "SetRBLinearVelocity", {{"NewVel", 0, 12, trk_.v}, {"bAddToCurrent", 0, 4}}); MevrGameLog("[weapon] бросок: скорость упала вдвое — повторяем (вызов=%d)", (int)r.ok); } }
        if (++trk_.stage >= 4) trk_.pk = 0;
    }
    // Отложенная добавка: пикап выпавшего оружия появляется не в тот же такт (30.10: из-за этого оставался штатный бросок вбок)
    void PollThrow(EngineLink& eng) {
        TrackThrow(eng);
        const uint64_t now = GetTickCount64(); if (!pend_.Due(now)) return;
        uint32_t best = 0; const auto res = pend_.Poll(now, Pickups(eng), &best);
        if (res == mevr::ThrowPending::Found) { const float v[3] = {pend_.v[0], pend_.v[1], pend_.v[2]}, w[3] = {pend_.w[0], pend_.w[1], pend_.w[2]}; ApplyThrow(eng, best, v, w); }
        else if (res == mevr::ThrowPending::Expired) MevrGameLog("[weapon] бросок: пикап так и не появился за %llu мс — остался штатный бросок", (unsigned long long)pend_.timeoutMs);
    }
    // Подбор оружия с пола: свободная кисть у пикапа оружия (InventoryClass — наследник TdWeapon) и грип -> выдача класса и удаление пикапа.
    // Зона кисти (шире по горизонтали, больше в приседе/подкате и на скорости), окно памяти «грип нажат чуть раньше или позже, чем кисть прошла
    // у оружия» и выбор ближайшего ствола — core/weapon_pickup.hpp. Пока рука у такого пикапа, хват за поверхности подавлен (sPickNear читает
    // DriveService), поэтому подбор приоритетнее клаймба. stance: 0 стоя, 1 присед, 2 подкат.
    void PickupFromFloor(EngineLink& eng, uint32_t pawn, unsigned pressed, unsigned busyHands, bool enabled, int stance, double dt) {
        auto& rf = eng.refl(); const uint64_t nw = GetTickCount64(); const float R0 = sPickRadius.load();
        if (R0 <= 0.f || !enabled || !pawn) { sPickNear.store(0); pickup_.Reset(); return; }
        // 30.11 (HMD): «оружие хватается, только когда почти встал» — поза кисти берётся из кадра XR с запаздыванием, на бегу расхождение с пикапом
        // больше радиуса. Запас зоны = скорость пешки (по смещению между вызовами) × weapon.pickup.lag. Прежде добавка была не больше 60 uu —
        // хватало только до 500 uu/с, а подкат идёт 600..900 uu/с.
        float pl[3] = {}; const float speed = pickSpeed_.Step(nw, eng.mem().Read(pawn + eng.locOffset(), pl, 12) ? pl : nullptr);
        mevr::PickupTune tune; tune.wide = sPickupWide.load(); tune.low = sPickupLow.load(); tune.lag = sPickupLag.load(); tune.memory = sPickupMemory.load(); tune.hold = sPickupHold.load();
        const mevr::PickupReach reach = mevr::PickupZone(R0, tune, stance != 0, speed), nearZone = mevr::PickupNearZone(R0, tune, stance != 0);
        {   // диагностика действующей зоны (не чаще 2 раз в с и только когда она заметно изменилась) — сверка живых настроек по логу
            if (nw - pickZoneT_ > 500u && std::fabs(reach.horiz - pickZoneH_) > 0.15f * pickZoneH_) { pickZoneT_ = nw; pickZoneH_ = reach.horiz;
                MevrGameLog("[weapon] зона подбора: %.0f x %.0f uu (стойка %d: 0 стоя, 1 присед, 2 подкат; скорость %.0f uu/с, запас %.0f uu; память %.2f с, грип заранее %d)", reach.horiz, reach.vert, stance, speed, mevr::PickupZone(R0, tune, false, speed).horiz - mevr::PickupZone(R0, tune, false, 0.f).horiz, tune.memory, int(tune.hold)); } }
        if (PickupsStep(eng)) { pkScan_ = nw; pk_.clear(); const uint32_t base = rf.FindClass("TdWeapon");
            const auto& all = pkDone_; int nAll = 0;
            for (uint32_t p : all) { ++nAll; const uint32_t ic = Ptr(eng, p, "Pickup", "InventoryClass"), inst = Ptr(eng, p, "Pickup", "Inventory");
                const bool byCls = ic && base && rf.IsA(ic, base), byInst = inst && base && rf.IsA(rf.ClassOf(inst), base);
                bool byDrop = dropCls_.count(p) > 0;
                if (!byCls && !byInst && !byDrop && !lastDropCls_.empty() && !preDrop_.count(p) && nw - lastDropMs_ < 15000u) { dropCls_[p] = lastDropCls_; byDrop = true; }   // выпавшее нами оружие: у такого TdPickup поля класса пусты
                if (!byCls && !byInst && !byDrop && !ic && !inst && rf.ClassName(p) == "TdPickup") byDrop = true;   // выпавшее у противника: пикап класса TdPickup с пустыми InventoryClass/Inventory (лог 01.11 327 с), оружие несёт сам пикап — отдаём родным GiveTo
                if (byCls || byInst || byDrop) pk_.push_back(p);
                if (pkLogged_.insert(p).second) { float l[3] = {}; eng.mem().Read(p + eng.locOffset(), l, 12);
                    MevrGameLog("[weapon] пикап %s класс %s InventoryClass=%s Inventory=%s оружейный=%d loc=(%.0f,%.0f,%.0f)", rf.ObjName(p).c_str(), rf.ClassName(p).c_str(), ic ? rf.ObjName(ic).c_str() : "-", inst ? rf.ClassName(inst).c_str() : "-", (int)(byCls || byInst || byDrop), l[0], l[1], l[2]); } }
            pkAll_ = nAll; }
        pkId_.clear(); pkLoc_.clear();
        for (uint32_t p : pk_) { if (!Alive(eng, p)) continue; float l[3]; if (!eng.mem().Read(p + eng.locOffset(), l, 12)) continue;
            pkId_.push_back(p); pkLoc_.insert(pkLoc_.end(), l, l + 3); }
        mevr::WeaponPickup::Hand hands[2];
        for (int h = 0; h < 2; ++h) { mevr::WeaponPickup::Hand& hd = hands[h]; hd.ok = ok_[h]; hd.busy = (busyHands >> h) & 1u; hd.press = (pressed >> h) & 1u; hd.down = pickupEdges_.held[h];
            hd.now = hand_[h]; hd.prev = pickPrevOk_[h] && nw - pickPrevMs_ < 100u ? pickPrev_[h] : nullptr;   // отрезок движения кисти — только между соседними кадрами
            for (int k = 0; k < 3; ++k) pickPrev_[h][k] = hand_[h][k]; pickPrevOk_[h] = ok_[h]; }
        pickPrevMs_ = nw;
        unsigned nearMask = 0;
        const mevr::WeaponPickup::Pick pick = pickup_.Step(hands, pkLoc_.empty() ? nullptr : pkLoc_.data(), (int)pkId_.size(), reach, nearZone, float(dt), tune, &nearMask);
        sPickNear.store(nearMask);
        const bool justDropped = nw - lastDropMs_ < 700u;   // сразу после броска оружие не возвращается в руку
        if (pick.hand < 0 || justDropped) { if (justDropped) pickup_.Reset(); return; }
        const uint32_t bestP = pkId_[size_t(pick.weapon)]; const int bestH = pick.hand;
        uint32_t ic = Ptr(eng, bestP, "Pickup", "InventoryClass"); if (!ic) { const uint32_t inst = Ptr(eng, bestP, "Pickup", "Inventory"); if (inst) ic = rf.ClassOf(inst); }
        std::string cn = ic ? rf.ObjName(ic) : std::string(); if (cn.empty()) { auto it = dropCls_.find(bestP); if (it != dropCls_.end()) cn = it->second; }
        MevrGameLog("[weapon] подбор с пола: %s рукой %d, кисть в %.0f%% зоны (%.0f x %.0f uu), стойка %d, грип зажат %d", cn.empty() ? "(класс неизвестен — выпало у противника)" : cn.c_str(), bestH, pick.gap * 100.f, reach.horiz, reach.vert, stance, int(pickupEdges_.held[bestH]));
        // Сначала родной путь: сам пикап отдаёт предмет игроку (переносит тот же экземпляр оружия, с патронами). Если не вышло — выдаём новый экземпляр.
        Res g = Call(eng, bestP, "GiveTo", {{"Other", pawn, 4}}); uint32_t nw1 = Ptr(eng, pawn, "Pawn", "Weapon");
        MevrGameLog("[weapon] подбор: Pickup.GiveTo вызов=%d оружие в руке после=%08X", (int)g.ok, (unsigned)nw1);
        if (!(g.ok && nw1 && Alive(eng, nw1))) {
            if (!cn.empty()) { MevrGameLog("[weapon] подбор: родной путь не дал оружия — выдаю новый экземпляр %s", cn.c_str()); Give(eng, pawn, cn); }
            else { MevrGameLog("[weapon] подбор: GiveTo не дал оружия, класса нет — пробую TryToPickUpWeapon"); PickUp(eng, pawn); const uint32_t w2 = Ptr(eng, pawn, "Pawn", "Weapon"); MevrGameLog("[weapon] подбор: оружие в руке после TryToPickUpWeapon=%08X", (unsigned)w2); if (!(w2 && Alive(eng, w2))) return; } }
        const uint32_t acquired = Ptr(eng, pawn, "Pawn", "Weapon");
        if (!acquired || !Alive(eng, acquired)) return;
        pickupW_ = acquired;
        pickupHand_ = bestH;
        AutoDrop(eng, pawn);
        if (Alive(eng, bestP)) { Call(eng, bestP, "Destroy", {}); }
        if (Alive(eng, bestP)) { // Destroy не убрал: прячем и выключаем столкновения, чтобы не торчал копией
            Call(eng, bestP, "SetHidden", {{"bNewHidden", 1, 4}}); Call(eng, bestP, "SetCollision", {{"bNewColl", 0, 4}, {"bNewBlock", 0, 4}});
            const float far3[3] = {0.f, 0.f, -100000.f}; Call(eng, bestP, "SetLocation", {{"NewLocation", 0, 12, far3}}); }
        MevrGameLog("[weapon] подбор: пикап после действий %s", Alive(eng, bestP) ? "ещё есть (спрятан)" : "удалён");
        pk_.erase(std::remove(pk_.begin(), pk_.end(), bestP), pk_.end());
        pickup_.Reset();
    }
    std::set<uint32_t> preDrop_; std::map<uint32_t, std::string> dropCls_; std::string lastDropCls_;
    std::set<uint32_t> pkLogged_; int pkAll_ = 0; uint64_t pkDiagT_ = 0;
    std::vector<uint32_t> pk_; uint64_t pkScan_ = 0, lastDropMs_ = 0; mevr::WeaponGripEdges pickupEdges_;
    mevr::WeaponPickup pickup_; std::vector<uint32_t> pkId_; std::vector<float> pkLoc_;   // решение подбора; pkId_/pkLoc_ — живые пикапы оружия и их позиции (по 3 float) на текущий кадр
    float pickPrev_[2][3] = {}; bool pickPrevOk_[2] = {false, false}; uint64_t pickPrevMs_ = 0, pickZoneT_ = 0; float pickZoneH_ = 0.f;   // кисть в прошлом кадре (отрезок движения) и диагностика зоны
    mevr::ThrowPending pend_; bool twoHandLogged_ = false;
    // 30.11: длинные стволы подгоняются всегда (ствол + крен по оружию): общая дельта пистолета Colt им не подходила — оружие сидело в руке под разным углом.
    bool IsLongGunCls() const { return cls_.find("AssaultRifle_") != std::string::npos || cls_.find("Machinegun_") != std::string::npos || cls_.find("Shotgun_") != std::string::npos || cls_.find("Sniper_") != std::string::npos || cls_.find("SMG_") != std::string::npos; }
    bool FitWanted() const { return sAutoFit.load() || IsLongGunCls(); }
    void RestartFit() { fit_.Reset(); fit2_.Reset(); for (int k = 0; k < 3; ++k) sFitRot[k].store(0.f); warm_ = 0; fitStart_ = GetTickCount(); autoFitPrev_ = FitWanted(); sFitState.store(autoFitPrev_ ? 1 : 0); }
    void ClearHold() { for (int k = 0; k < 6; ++k) sHandDelta[k].store(0.f); for (int k = 0; k < 3; ++k) sFitRot[k].store(0.f); sFitState.store(0); gripSeen_ = false; lowT_ = 0; mevr_game::WeaponShape::Reset(); }
    // Каждый кадр игрового потока: состояние «оружие в руке», выстрел по триггеру, пальцы, смещение хвата, запросы меню.
    // trigger[h]/trigA[h]: триггер (bool и аналог), gripA[h]: аналог грипа; dt — секунды кадра; stance — 0 стоя, 1 присед, 2 подкат (зона подбора с пола)
    void Frame(EngineLink& eng, uint32_t pawn, const bool* trigger, const float* trigA, const float* gripA, double dt, unsigned busyHands, int stance) {
        PollThrow(eng);
        if (trackedPawn_ != pawn) { trackedPawn_ = pawn; pickupW_ = 0; heldW_ = 0; }
        auto& rf = eng.refl(); static int oWeap = -2; if (oWeap == -2) { const uint32_t c = rf.FindClass("Pawn"); oWeap = c ? rf.PropOffset(c, "Weapon") : -1; }
        uint32_t w = 0; if (oWeap >= 0 && pawn) rf.U32(pawn + oWeap, &w);
        const DWORD nw = GetTickCount(); bool refit = false;
        if (nw - lastReq_ > 200u) { lastReq_ = nw;
            std::string gv; if (TakeFile(L"\\MeVR\\weapon.give", gv)) { if (gv.empty()) gv = "TdWeapon_Pistol_Colt1911"; MevrGameLog("[weapon] кнопка меню: выдать %s", gv.c_str()); Give(eng, pawn, gv); AutoDrop(eng, pawn); }
            if (TakeFile(L"\\MeVR\\weapon.drop", gv)) { const bool ok = DropNow(eng, pawn); MevrGameLog("[weapon] кнопка меню: бросить оружие, вызов=%d", (int)ok); }
            if (TakeFile(L"\\MeVR\\weapon.refit", gv)) { refit = true; MevrGameLog("[weapon] кнопка меню: подогнать ствол заново"); } }
        if (nw - lastMenuChk_ > 100u) { lastMenuChk_ = nw; menuOpen_ = FileExistsRel(L"\\MeVR\\menu.open") || g_menuMap.load() || (g_nativeModal.load() && GetTickCount64() - g_nativeModalStamp.load() < 500); }
        const unsigned pressed = pickupEdges_.Update(gripA, busyHands);
        if (oWeap >= 0 && pawn) rf.U32(pawn + oWeap, &w);
        if (!w || !Alive(eng, w)) {
            PickupFromFloor(eng, pawn, pressed, busyHands, !menuOpen_, stance, dt);
            if (oWeap >= 0 && pawn) rf.U32(pawn + oWeap, &w);
        } else { sPickNear.store(0); pickup_.Reset(); }   // оружие в руках: решение подбора не копим, чтобы после броска оно не сработало от старого состояния
        if (!w || !Alive(eng, w)) { if (heldW_) MevrGameLog("[weapon] оружие снято/сброшено"); heldW_ = 0; sWMesh.store(0); sSlideOff.store(0.f); sHeldPtr.store(0); appliedKnown_ = false; sHeldMask.store(0); trig_.Reset(); fing_.Reset(); ClearHold(); laser_.Off("оружие убрано"); StopForcedZoom(eng, pawn); return; }
        if (w != heldW_) {
            const int chosen = mevr::WeaponAcquireLeadHand(pickupW_ == w, pickupHand_, sLeftyDefault.load());
            const int attached = chosen == 0 ? AttachLeadHand(eng, pawn, w, chosen) : 1;
            if (attached < 0) { sHeldPtr.store(0); sHeldMask.store(0); return; }
            pickupW_ = 0;
            leadHand_ = attached;
            prevOk_ = false;
            for (int k = 0; k < 3; ++k) velH_[k] = peakV_[k] = 0.f;
            twoHandLogged_ = false;
            shotLogs_ = 0;
            heldW_ = w; trig_.Reset(); fing_.Reset(); appliedKnown_ = false; cls_ = rf.ClassName(w); mevr_game::WeaponShape::Reset(); mevr_game::WeaponShape::SetWeaponClass(cls_); gripSeen_ = false; lowT_ = 0; axisAuto_ = -1; upAxis_ = -1; refit = true; MevrGameLog("[weapon] в руке %s (%08X), ведущая=%d запрос=%d", cls_.c_str(), (unsigned)w, leadHand_, chosen); /* ProbeBones отключён 29.10: данные получены (Wep_Root=0 Wep_Trigger=2 Wep_Slide=5 Wep_Mag=7), после неё SetTranslation/SetRotation падали в ProcessEvent и игра вылетала */ ProbeSkelControls(eng, w); slide_.Reset(); ResolveSlide(eng, w); if (AmmoOf(eng, w) <= 0) slide_.Lock(); }
        // 28.11 (плейтест 13:07, MP5K «ничего не изменилось»): у только что выданного оружия имя класса бывает пустым («[weapon] в руке  (…)»),
        // тогда профиль хвата MP5K не выбирался и опорная кисть вставала по общим умолчаниям (along 0.45, расстояние до настоящей левой 20 см).
        // Имя дочитываем, пока оно не появится, и сообщаем классу хвата — опорная кисть пересаживается сама (подпись параметров хвата изменилась).
        if (cls_.empty() && w == heldW_) {
            const std::string late = rf.ClassName(w);
            if (!late.empty()) { cls_ = late; mevr_game::WeaponShape::SetWeaponClass(cls_); MevrGameLog("[weapon] класс оружия определён позже: %s (%08X)", cls_.c_str(), (unsigned)w); }
        }
        if (refit || FitWanted() != autoFitPrev_) RestartFit();
        sInst = this; sEngP = &eng; sHeldPtr.store(w); sPawnPtr.store(pawn);
        if (!hookTried_) { hookTried_ = true;
            static const char* nm[2] = {"StartFire", "RefireCheckTimer"}; rf.FindNameIndices(nm, sNameIds, 2);
            const uint32_t pe = uint32_t(reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr))) + (0x0114AB80u - 0x400000u);   // ядро ProcessEvent (FUN_0114ab80); vtable[61] — лишь обёртка над ним (00B8E5D0), её пролог для патча не годится
            const bool ok = PeHook::Install(pe, &HookPre, &HookPost);
            MevrGameLog("[weapon] перехват ProcessEvent для прицела из дула: %s (ProcessEvent=%08X, имена StartFire=%u RefireCheckTimer=%u)", ok ? "установлен" : "НЕ установлен, подмена камеры только вокруг нашего StartFire", (unsigned)pe, sNameIds[0], sNameIds[1]); }
        const int lead = leadHand_, support = 1 - lead;
        const unsigned leadMask = 1u << lead;
        const bool supportBusy = (busyHands & (1u << support)) != 0;
        sHeldMask.store(leadMask);
        if (ok_[lead]) { if (prevOk_ && dt > 1e-4) for (int k = 0; k < 3; ++k) velH_[k] = velH_[k] * 0.6f + float((hand_[lead][k] - prevH_[k]) / dt) * 0.4f; for (int k = 0; k < 3; ++k) prevH_[k] = hand_[lead][k]; prevOk_ = true;
            { const float sv = std::sqrt(velH_[0] * velH_[0] + velH_[1] * velH_[1] + velH_[2] * velH_[2]), sp = std::sqrt(peakV_[0] * peakV_[0] + peakV_[1] * peakV_[1] + peakV_[2] * peakV_[2]);   // пик скорости руки за последние ~0.15 с: отпускание грипа запаздывает за взмахом
              if (sv >= sp) for (int k = 0; k < 3; ++k) peakV_[k] = velH_[k]; else { const float f = std::max(0.f, 1.f - float(dt) / 0.15f); for (int k = 0; k < 3; ++k) peakV_[k] *= f; } } } else { prevOk_ = false; velH_[0] = velH_[1] = velH_[2] = peakV_[0] = peakV_[1] = peakV_[2] = 0.f; }
        {
            float muzzle[3] = {}; int rot[3] = {}; bool found = false;
            const bool eligible = mevr_game::WeaponShape::sSupportOn.load() && !menuOpen_ && cls_.find("Pistol") == std::string::npos;
            const bool ok = eligible && SocketWorld(eng, w, "Muzzleflash", muzzle, rot, &found) && found;
            mevr_game::WeaponShape::SetMuzzle(ok, muzzle);
            const float lg = gripA ? gripA[support] : 0.f;
            mevr_game::WeaponShape::SetSupport(ok_[support] && !menuOpen_, hand_[support], lg, supportBusy);
            static const bool supportProbe = std::getenv("MEVR_WEAPON_SUPPORT_PROBE") != nullptr; static DWORD lastSupportProbe = 0;
            if (supportProbe && eligible && nw - lastSupportProbe >= 500) { lastSupportProbe = nw;
                MevrGameLog("[weapon-support] muzzle=%d (%.1f,%.1f,%.1f) support=%d (%.1f,%.1f,%.1f) lead=%d (%.1f,%.1f,%.1f) grip=%.2f busy=%d weight=%.2f curl=%.2f aim=%.1f",
                    int(ok), muzzle[0], muzzle[1], muzzle[2], int(ok_[support]), hand_[support][0], hand_[support][1], hand_[support][2], int(ok_[lead]), hand_[lead][0], hand_[lead][1], hand_[lead][2], lg, int(supportBusy), mevr_game::WeaponShape::SupportWeight(), mevr_game::WeaponShape::OffhandWeight(), mevr_game::WeaponShape::SupportAimAngleDeg()); }
        }
        { const bool two = mevr_game::WeaponShape::SupportWeight() > 0.5f; if (two != twoHandLogged_) { twoHandLogged_ = two; MevrGameLog("[weapon] вторая рука %s (опорная кисть %s), сжатие пальцев при хвате %.2f, смещение (%.2f,%.2f,%.2f) см", two ? "взяла оружие" : "отпустила оружие", ok_[support] ? "есть" : "не отслежена", mevr_game::WeaponShape::sOffCurl.load(), mevr_game::WeaponShape::sOffPos[0].load(), mevr_game::WeaponShape::sOffPos[1].load(), mevr_game::WeaponShape::sOffPos[2].load()); } }
        const bool trig = trigger && trigger[lead], enabled = !menuOpen_;
        const float ta = trigA ? trigA[lead] : (trig ? 1.f : 0.f), ga = gripA ? gripA[lead] : 0.f;
        // дельта руки вместе с оружием (настройки хвата в меню)
        { mevr::WeaponOffset d; auto it = sOffs.find(cls_); if (it != sOffs.end()) d = it->second;
          const bool longGun = cls_.find("AssaultRifle_") != std::string::npos || cls_.find("Machinegun_") != std::string::npos || cls_.find("Shotgun_") != std::string::npos || cls_.find("Sniper_") != std::string::npos;
          if (longGun) { auto base = sOffs.find("TdWeapon_Pistol_Colt1911"); if (base != sOffs.end()) d = mevr::MergeWeaponHandOffsets(base->second, d, sHandOffsetMask[cls_]); }
          if (longGun && FitWanted()) for (int i = 0; i < 3; ++i) d.rotDeg[i] = 0;   // 30.11: поворот хвата даёт подгонка по оружию (ствол+крен), а не дельта пистолета
          if (longGun) { auto adj = sOffs.find("LongGunAdjustment"); if (adj != sOffs.end()) for (int i = 0; i < 3; ++i) { d.pos[i] += adj->second.pos[i]; d.rotDeg[i] += adj->second.rotDeg[i]; } }
          for (int k = 0; k < 3; ++k) { sHandDelta[k].store(float(d.pos[k])); sHandDelta[3 + k].store(float(d.rotDeg[k])); } }
        // подгонка ствола: пока идёт замер, обновляем направление ствола (после прогрева, чтобы меш уже встал в руку)
        if (sFitState.load() == 1) {
            if (nw - fitStart_ > 6000u) { MevrGameLog("[weapon] подгонка ствола не набрала замеров за 6 с — отключена (замеров %d)", fit_.n); sFitState.store(0); }
            else if (++warm_ > 12) { float b[3], m[3]; if (BarrelNow(eng, w, b, m)) { for (int k = 0; k < 3; ++k) sBarrel[k].store(b[k]); sBarrelUpOk.store(upOk_); if (upOk_) for (int k = 0; k < 3; ++k) sBarrelUp[k].store(upNow_[k]); sBarrelStamp.fetch_add(1); } } }
        // бросок отпусканием грипа: оружие держится, пока грип зажат (после того как его зажали хоть раз)
        if (ga > 0.6f) gripSeen_ = true;
        if (sDropOnRelease.load() && gripSeen_ && enabled && ga < 0.5f) {
            lowT_ += dt;
            if (lowT_ > 0.02) { const bool ok = DropNow(eng, pawn); MevrGameLog("[weapon] грип отпущен — бросок оружия, вызов=%d", (int)ok); gripSeen_ = false; lowT_ = 0; return; }
        } else lowT_ = 0;
        const auto e = trig_.Step(dt, trig, enabled);
        fing_.indexPull = sFingerMode.load() ? sIdxCurl.load() : 0.85f;   // в своей позе предел сгиба — настройка; в оригинальной вес считается от полного хода
        fing_.StepA(dt, ga, enabled ? ta : 0.f); sIdxW.store(std::clamp((fing_.chain[3] - fing_.indexRest) / (0.85f - fing_.indexRest), 0.f, 1.f)); for (int k = 0; k < 5; ++k) sFing[k].store(fing_.chain[k]);
        if (e.release) Call(eng, w, "StopFire", {{"FireModeNum", 0, 1}});
        if (e.press) {
            int saved[9] = {}; const bool redir = sAimBarrel.load() && !PeHook::installed && AimShot(eng, pawn, w, saved);   // с перехватом подмену делает он сам
            const int before = AmmoOf(eng, w); Res a = Call(eng, w, "StartFire", {{"FireModeNum", 0, 1}}); const int after = AmmoOf(eng, w);
            if (redir) RestoreAim(eng, saved);
            if (after < before) mevr_game::WeaponShape::OnShot(cls_);
            if (after < before) slide_.Shot(after <= 0);
            if (after < before) HapticOut::Fire(leadMask, 1.0f, 45.f); else HapticOut::Fire(leadMask, 0.25f, 18.f);   // выстрел — короткий сильный импульс; пусто — слабый щелчок
            if (shotLogs_ < 8) { ++shotLogs_; float loc[3] = {}; int rot[3] = {}; const bool mz = MuzzleWorld(eng, w, loc, rot);
                MevrGameLog("[weapon] спуск: StartFire вызов=%d патроны %d->%d по стволу=%d | дуло %s(%.0f,%.0f,%.0f) rot(p,y,r)=(%d,%d,%d) | ведущая кисть=(%.0f,%.0f,%.0f)", (int)a.ok, before, after, (int)redir, mz ? "" : "[не прочитано] ", loc[0], loc[1], loc[2], rot[0], rot[1], rot[2], hand_[lead][0], hand_[lead][1], hand_[lead][2]); } }
        if (nw - slideAmmoT_ > 200u) { slideAmmoT_ = nw; slide_.SetAmmo(AmmoOf(eng, w)); }
        slide_.travel = sSlideTravel.load(); slide_.Step(dt); sSlideOff.store(sSlideOn.load() ? float(slide_.Offset()) : 0.f);
        if (nw - lastOffChk_ > 100u) { lastOffChk_ = nw; ApplyOffset(eng, w); }
        // Лазерный прицел снайперки (spec п.1): луч от дула вдоль ствола до первого попадания.
        // Включён только для *Sniper_*; выключается в меню и катсцене (рендер дополнительно гасит его вне стерео-кадра).
        {   // проба: штатный зум игры на время удержания снайперки (идемпотентно: ZoomWeapon сам не включает зум повторно)
            const bool wz = sForceZoom.load() && !menuOpen_ && !g_cineNow.load() && mevr::HasSniperForend(cls_);
            if (wz && nw - zoomT_ > 1500u) { zoomT_ = nw; const uint32_t ctl = Ptr(eng, pawn, "Pawn", "Controller"); Res zr = ctl ? Call(eng, ctl, "ZoomWeapon", {}) : Res{};
                if (!zoomOn_ || zoomLogs_ < 3) { ++zoomLogs_; MevrGameLog("[weapon] проба зума: ZoomWeapon контроллера %08X вызов=%d (снайперка в руке)", (unsigned)ctl, (int)zr.ok); } zoomOn_ = zoomOn_ || zr.ok; }
            if (!wz && zoomOn_) StopForcedZoom(eng, pawn); }
        { const bool want = !menuOpen_ && !g_cineNow.load() && mevr::HasSniperForend(cls_);
          if (want) { float b[3] = {}, m[3] = {}; if (BarrelNow(eng, w, b, m)) laser_.Tick(eng, true, pawn, m, b, upOk_ ? upNow_ : nullptr); else laser_.Off("нет дула/ствола"); }
          else laser_.Off(menuOpen_ ? "меню" : g_cineNow.load() ? "катсцена" : "не снайперка"); }
    }
    // Одноразовая проба: какие кости есть в меше оружия (затвор/магазин/прицел для будущих механик). Только лог, один раз на класс.
    void ProbeBones(EngineLink& eng, uint32_t w) {
        if (probedBones_.count(cls_)) return; probedBones_.insert(cls_);
        static const char* const names[] = {"Wep_Root", "Root", "Slide", "Wep_Slide", "Slider", "Hammer", "Trigger", "Wep_Trigger", "Magazine", "Mag", "Wep_Mag", "Clip", "Wep_Clip", "Bullet", "Sight", "Wep_Sight", "FrontSight", "RearSight", "Barrel", "Wep_Barrel", "Bolt", "Safety"};
        const uint32_t m = Ptr(eng, w, "TdWeapon", "Mesh1p"); if (!m) return; auto& rf = eng.refl(); std::string found, miss;
        if (!rf.FindFunction(rf.ClassOf(m), "MatchRefBone")) { MevrGameLog("[weapon-probe] кости меша %s: у Mesh1p нет функции MatchRefBone — проба пропущена", cls_.c_str()); return; }
        for (const char* n : names) { const char* a[1] = {n}; uint32_t id[1] = {}; rf.FindNameIndices(a, id, 1); if (!id[0]) { miss += n; miss += ' '; continue; }
            Res r = Call(eng, m, "MatchRefBone", {{"BoneName", (uint64_t)id[0], 8}}); int idx = -2; if (r.ok) std::memcpy(&idx, &r.ret, 4);
            char b[64]; snprintf(b, sizeof b, "%s=%d ", n, idx); found += b; }
        MevrGameLog("[weapon-probe] кости меша %s (MatchRefBone, -1 нет, -2 вызов не удался; имя не в таблице имён: %s): %s", cls_.c_str(), miss.empty() ? "-" : miss.c_str(), found.c_str());
    }
    // Проба привязки костей (по MEVR_BONE_PROBE=1, по умолчанию выключена): есть ли у меша оружия контроллеры костей (FindSkelControl) — без них затвор/магазин двигать нечем.
    // Только чтение: ничего не пишем в меш. Один раз на класс.
    void ProbeSkelControls(EngineLink& eng, uint32_t w) {
        static const bool on = std::getenv("MEVR_BONE_PROBE") != nullptr; if (!on) return;
        if (probedCtl_.count(cls_)) return; probedCtl_.insert(cls_);
        static const char* const names[] = {"Wep_Slide", "Slide", "Wep_Mag", "Mag", "Wep_Trigger", "Trigger", "SlideControl", "MagControl", "Slider"};
        const uint32_t m = Ptr(eng, w, "TdWeapon", "Mesh1p"); if (!m) return; auto& rf = eng.refl(); std::string res;
        if (!rf.FindFunction(rf.ClassOf(m), "FindSkelControl")) { MevrGameLog("[weapon-probe] контроллеры %s: у Mesh1p нет FindSkelControl", cls_.c_str()); return; }
        for (const char* n : names) { const char* a[1] = {n}; uint32_t id[1] = {}; rf.FindNameIndices(a, id, 1); if (!id[0]) { res += n; res += "=нет_имени "; continue; }
            Res r = Call(eng, m, "FindSkelControl", {{"InControlName", (uint64_t)id[0], 8}}); uint32_t p = 0; if (r.ok) std::memcpy(&p, &r.ret, 4);
            char b[64]; snprintf(b, sizeof b, "%s=%s%08X ", n, r.ok ? "" : "ошибка_", (unsigned)p); res += b; }
        MevrGameLog("[weapon-probe] контроллеры костей %s (FindSkelControl, 0 = нет): %s", cls_.c_str(), res.c_str());
    }
    // Смещение/поворот меша оружия относительно сокета: PrimitiveComponent.SetTranslation/SetRotation на Mesh1p (нули не пишем, пока ни разу не менялось)
    void ApplyOffset(EngineLink& eng, uint32_t w) {
        auto& rf = eng.refl(); const std::string cls = rf.ClassName(w); mevr::WeaponOffset want; auto it = sMeshOffs.find(cls); if (it != sMeshOffs.end()) want = it->second;
        const bool need = appliedKnown_ ? !want.Same(applied_) : !want.IsZero(); if (!need) return;
        const uint32_t m = Ptr(eng, w, "TdWeapon", "Mesh1p"); if (!m) return;
        float tr[3] = {float(want.pos[0]), float(want.pos[1]), float(want.pos[2])}; int ro[3] = {mevr::WeaponOffset::Units(want.rotDeg[0]), mevr::WeaponOffset::Units(want.rotDeg[1]), mevr::WeaponOffset::Units(want.rotDeg[2])};
        Res a = Call(eng, m, "SetTranslation", {{"NewTranslation", 0, 12, tr}}); Res b = Call(eng, m, "SetRotation", {{"NewRotation", 0, 12, ro}});
        MevrGameLog("[weapon] смещение хвата %s: pos=(%.1f,%.1f,%.1f) см rot(p,y,r)=(%.0f,%.0f,%.0f)° | SetTranslation=%d SetRotation=%d", cls.c_str(), tr[0], tr[1], tr[2], want.rotDeg[0], want.rotDeg[1], want.rotDeg[2], (int)a.ok, (int)b.ok);
        applied_ = want; appliedKnown_ = true;
    }

    // Список классов оружия, которые можно выдать: все загруженные наследники TdWeapon -> %LOCALAPPDATA%/MeVR/weapons.list (по строке на класс); хост строит из него вкладку «Выдать»
    void PublishWeapons(EngineLink& eng) {
        const DWORD nw = GetTickCount(); if (nw - lastPub_ < (pubBody_.empty() ? 8000u : 180000u)) return; lastPub_ = nw;   // полный обход объектов (десятки мс): после первой публикации список классов оружия не меняется
        auto& rf = eng.refl(); const uint32_t base = rf.FindClass("TdWeapon"); if (!base) return;
        std::set<std::string> names;
        for (uint32_t i = 0; i < rf.NumObjects(); ++i) { const uint32_t p = rf.Obj(i); if (!p) continue; const uint32_t c = rf.ClassOf(p); if (!c || rf.ObjName(c) != "Class") continue;
            const std::string n = rf.ObjName(p); if (p != base && rf.IsA(p, base) && n.rfind("Default__", 0) != 0 && n.rfind("TdWeapon_", 0) == 0) names.insert(n); }
        static const char* kKnown[] = {"TdWeapon_Pistol_Colt1911", "TdWeapon_Pistol_Glock18c", "TdWeapon_Pistol_BerettaM93R", "TdWeapon_Pistol_DE05", "TdWeapon_Pistol_Taser", "TdWeapon_Pistol_TaserContent",
            "TdWeapon_SMG_SteyrTMP", "TdWeapon_AssaultRifle_MP5K", "TdWeapon_AssaultRifle_HKG36", "TdWeapon_AssaultRifle_FNSCARL", "TdWeapon_Machinegun_FNMinimi", "TdWeapon_Shotgun_Remington870",
            "TdWeapon_Shotgun_Neostead", "TdWeapon_Sniper_BarretM95", "TdWeapon_SmokeGrenade", "TdWeapon_FlashbangGrenade"};   // имена из TdGame.u: часть классов может быть не загружена как объект, но находиться через FindClass
        for (const char* k : kKnown) names.insert(k);
        names.erase("TdWeapon_Light"); names.erase("TdWeapon_Heavy"); names.erase("TdWeapon_Grenade");   // базовые категории, не оружие
        std::string body; for (const auto& n : names) body += n + "\n";
        if (body == pubBody_) return;
        wchar_t pth[MAX_PATH]; if (!GetEnvironmentVariableW(L"LOCALAPPDATA", pth, MAX_PATH)) return; wcscat_s(pth, L"\\MeVR\\weapons.list");
        const std::wstring tmp = std::wstring(pth) + L".pending";   // атомарно: хост не должен увидеть обрезанный список
        FILE* f = nullptr; if (_wfopen_s(&f, tmp.c_str(), L"wb") != 0 || !f) return;
        const bool wrote = fwrite(body.data(), 1, body.size(), f) == body.size(); fclose(f);
        if (!wrote || !MoveFileExW(tmp.c_str(), pth, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) { DeleteFileW(tmp.c_str()); return; }   // pubBody_ не меняем: повтор через 8 с
        pubBody_ = body;
        MevrGameLog("[weapon] список оружия для меню: %d классов", (int)names.size()); for (const auto& n : names) MevrGameLog("[weapon]   %s", n.c_str());
    }
    DWORD lastPub_ = 0; std::string pubBody_;
    void List(EngineLink& eng) {
        auto& rf = eng.refl(); const uint32_t base = rf.FindClass("TdWeapon"); int nc = 0, ni = 0, np = 0;
        for (uint32_t i = 0; i < rf.NumObjects(); ++i) {
            const uint32_t p = rf.Obj(i); if (!p) continue; const uint32_t c = rf.ClassOf(p); if (!c) continue;
            const std::string cn = rf.ObjName(c), on = rf.ObjName(p);
            if (cn == "Class" && base && rf.IsA(p, base)) { ++nc; MevrGameLog("[weapon-probe] класс %s (%08X)", on.c_str(), (unsigned)p); }
            else if (base && rf.IsA(c, base) && on.rfind("Default__", 0) != 0) {
                ++ni; uint32_t m1 = Ptr(eng, p, "TdWeapon", "Mesh1p"), m3 = Ptr(eng, p, "TdWeapon", "Mesh3p"), ow = Ptr(eng, p, "Inventory", "Owner");
                MevrGameLog("[weapon-probe] экземпляр %s класс %s (%08X) владелец=%08X Mesh1p=%08X Mesh3p=%08X", on.c_str(), cn.c_str(), (unsigned)p, (unsigned)ow, (unsigned)m1, (unsigned)m3); }
            else if (cn.rfind("TdPickup", 0) == 0 && on.rfind("Default__", 0) != 0) {
                ++np; const uint32_t ic = Ptr(eng, p, "Pickup", "InventoryClass"); MevrGameLog("[weapon-probe] пикап %s (%08X) InventoryClass=%s", on.c_str(), (unsigned)p, ic ? rf.ObjName(ic).c_str() : "-"); }
        }
        MevrGameLog("[weapon-probe] список: классов=%d живых оружий=%d пикапов=%d", nc, ni, np);
    }
    void State(EngineLink& eng, uint32_t pawn) {
        auto& rf = eng.refl(); const uint32_t w = Ptr(eng, pawn, "Pawn", "Weapon");
        if (!w || !Alive(eng, w)) { MevrGameLog("[weapon-probe] state: у игрока нет оружия (Pawn.Weapon=%08X)", (unsigned)w); return; }
        int ammo = -1, clip = -1; const uint32_t wc = rf.FindClass("TdWeapon"); const int oA = wc ? rf.PropOffset(wc, "AmmoCount") : -1, oC = wc ? rf.PropOffset(wc, "ClipCount") : -1;
        if (oA >= 0) rf.ReadBytes(w + oA, &ammo, 4); if (oC >= 0) rf.ReadBytes(w + oC, &clip, 4);
        const uint32_t m1 = Ptr(eng, w, "TdWeapon", "Mesh1p"), m3 = Ptr(eng, w, "TdWeapon", "Mesh3p");
        MevrGameLog("[weapon-probe] state: оружие %s (%08X) AmmoCount=%d ClipCount=%d Mesh1p=%08X Mesh3p=%08X", rf.ClassName(w).c_str(), (unsigned)w, ammo, clip, (unsigned)m1, (unsigned)m3);
        if (ok_[0] || ok_[1]) MevrGameLog("[weapon-probe]   кисти игрока: L=(%.0f,%.0f,%.0f) R=(%.0f,%.0f,%.0f)", hand_[0][0], hand_[0][1], hand_[0][2], hand_[1][0], hand_[1][1], hand_[1][2]);
        static const char* sk[2] = {"WeaponSocket", "Muzzleflash"}; static uint32_t si[2] = {}; static bool st = false; if (!st) { st = true; rf.FindNameIndices(sk, si, 2); }
        for (const uint32_t mesh : {m1, m3}) { if (!mesh) continue;
            for (int k = 0; k < 2; ++k) { if (!si[k]) continue; Res r = Call(eng, mesh, "GetSocketWorldLocationAndRotation", {{"InSocketName", (uint64_t)si[k], 8}}); float loc[3] = {}; int rot[3] = {};
                if (r.ok && Out(r, "OutLocation", loc, 12)) { Out(r, "OutRotation", rot, 12);
                    MevrGameLog("[weapon-probe]   %s на %s(%08X): pos=(%.0f,%.0f,%.0f) rot(p,y,r)=(%d,%d,%d) ret=%d", sk[k], mesh == m1 ? "Mesh1p" : "Mesh3p", (unsigned)mesh, loc[0], loc[1], loc[2], rot[0], rot[1], rot[2], (int)(r.ret & 0xFF)); }
                else MevrGameLog("[weapon-probe]   %s на %s: вызов не удался", sk[k], mesh == m1 ? "Mesh1p" : "Mesh3p"); } }
    }
    // Object.DynamicLoadObject("TdSharedContent.<Класс>", Class): подгружает класс оружия, которого ещё нет в памяти уровня
    uint32_t LoadWeaponClass(EngineLink& eng, uint32_t pawn, const std::string& cls) {
        auto& rf = eng.refl(); const uint32_t clsClass = rf.FindClass("Class"); if (!clsClass || !pawn) return 0;
        const std::wstring full = L"TdSharedContent." + std::wstring(cls.begin(), cls.end());
        struct { const wchar_t* d; int num, mx; } fs = {full.c_str(), (int)full.size() + 1, (int)full.size() + 1};
        Res r = Call(eng, pawn, "DynamicLoadObject", {{"ObjectName", 0, 12, &fs}, {"ObjectClass", clsClass, 4}});
        uint32_t o = (uint32_t)r.ret; if (!o) o = rf.FindClass(cls);
        MevrGameLog("[weapon-probe] DynamicLoadObject(%s): вызов=%d результат=%08X", cls.c_str(), (int)r.ok, (unsigned)o); return o;
    }
    void Give(EngineLink& eng, uint32_t pawn, const std::string& cls) {
        auto& rf = eng.refl(); uint32_t wc = cls.empty() ? 0 : rf.FindClass(cls);
        if (!wc && !cls.empty()) wc = LoadWeaponClass(eng, pawn, cls);   // классы оружия лежат в TdSharedContent и грузятся по требованию
        const uint32_t inv = Ptr(eng, pawn, "Pawn", "InvManager");
        if (!wc || !inv) { MevrGameLog("[weapon-probe] give: класс=%08X InvManager=%08X — нечего выдавать (сначала cmd=list)", (unsigned)wc, (unsigned)inv); return; }
        Res a = Call(eng, inv, "CreateInventory", {{"NewInventoryItemClass", wc, 4}, {"bDoNotActivate", 0, 4}});
        if (!a.ok) a = Call(eng, inv, "CreateInventory", {{"InventoryClass", wc, 4}, {"bDoNotActivate", 0, 4}});
        const uint32_t w = (uint32_t)a.ret; MevrGameLog("[weapon-probe] CreateInventory(%s): вызов=%d оружие=%08X", cls.c_str(), (int)a.ok, (unsigned)w);
        if (!w) return;
        Res b = Call(eng, inv, "SetCurrentWeapon", {{"DesiredWeapon", w, 4}}); MevrGameLog("[weapon-probe] SetCurrentWeapon: вызов=%d", (int)b.ok);
    }
    // Кости меша оружия для затвора: Wep_Slide (двигаем), Wep_Flash (направление ствола), Wep_Root
    int BoneIdx(EngineLink& eng, uint32_t mesh, const char* n) {
        auto& rf = eng.refl(); const char* a[1] = {n}; uint32_t id[1] = {}; rf.FindNameIndices(a, id, 1); if (!id[0]) return -1;
        Res r = Call(eng, mesh, "MatchRefBone", {{"BoneName", (uint64_t)id[0], 8}}); int idx = -1; if (r.ok) std::memcpy(&idx, &r.ret, 4); return idx; }
    void ResolveSlide(EngineLink& eng, uint32_t w) {
        const uint32_t m = Ptr(eng, w, "TdWeapon", "Mesh1p"); sWMesh.store(0); sSlideOff.store(0.f); if (!m) return;
        sBoneSlide.store(BoneIdx(eng, m, "Wep_Slide")); sBoneFlash.store(BoneIdx(eng, m, "Wep_Flash")); sBoneRoot.store(BoneIdx(eng, m, "Wep_Root"));
        MevrGameLog("[weapon] затвор: Mesh1p=%08X кости Wep_Slide=%d Wep_Flash=%d Wep_Root=%d", (unsigned)m, sBoneSlide.load(), sBoneFlash.load(), sBoneRoot.load());
        if (sBoneSlide.load() >= 0 && sBoneFlash.load() >= 0) sWMesh.store(m);
    }
    mevr::WeaponSlide slide_; DWORD slideAmmoT_ = 0;
    void PickUp(EngineLink& eng, uint32_t pawn) {
        const uint32_t inv = Ptr(eng, pawn, "Pawn", "InvManager"); if (!inv) { MevrGameLog("[weapon-probe] pickup: нет InvManager"); return; }
        Res r = Call(eng, inv, "TryToPickUpWeapon", {}); MevrGameLog("[weapon-probe] TryToPickUpWeapon: вызов=%d", (int)r.ok);
    }
    void AutoDrop(EngineLink& eng, uint32_t pawn) {
        auto& rf = eng.refl(); const uint32_t w = Ptr(eng, pawn, "Pawn", "Weapon"); if (!w) { MevrGameLog("[weapon-probe] autodrop: нет оружия"); return; }
        uint32_t m = 0, bm = 0; if (!rf.BoolLoc(w, rf.FindClass("TdWeapon"), "bAutoDrop", &m, &bm)) { MevrGameLog("[weapon-probe] autodrop: bAutoDrop не найден"); return; }
        uint32_t cur = 0; rf.U32(m, &cur); cur &= ~bm; eng.mem().Write(m, &cur, 4); MevrGameLog("[weapon-probe] bAutoDrop=false");
    }
    void MeshDiag(EngineLink& eng, uint32_t pawn) {
        auto& rf = eng.refl(); const uint32_t w = Ptr(eng, pawn, "Pawn", "Weapon");
        const uint32_t pm = Ptr(eng, pawn, "Pawn", "Mesh"), p1 = Ptr(eng, pawn, "TdPawn", "Mesh1p"), p3 = Ptr(eng, pawn, "TdPawn", "Mesh3p");
        MevrGameLog("[weapon-probe] mesh: Pawn.Mesh=%08X Pawn.Mesh1p=%08X Pawn.Mesh3p=%08X (Mesh==Mesh1p: %d)", (unsigned)pm, (unsigned)p1, (unsigned)p3, int(pm == p1));
        auto flags = [&](uint32_t m, const char* tag) {
            if (!m) return; const uint32_t c = rf.ClassOf(m); const char* names[4] = {"HiddenGame", "bOwnerNoSee", "bOnlyOwnerSee", "bAttached"}; int v[4] = {-1, -1, -1, -1};
            for (int k = 0; k < 4; ++k) { uint32_t a = 0, mk = 0, dw = 0; if (rf.BoolLoc(m, c, names[k], &a, &mk) && rf.U32(a, &dw)) v[k] = (dw & mk) ? 1 : 0; }
            const uint32_t sm = Ptr(eng, m, "SkeletalMeshComponent", "SkeletalMesh");
            MevrGameLog("[weapon-probe]   %s %08X: HiddenGame=%d bOwnerNoSee=%d bOnlyOwnerSee=%d bAttached=%d SkeletalMesh=%08X (%s)", tag, (unsigned)m, v[0], v[1], v[2], v[3], (unsigned)sm, sm ? rf.ObjName(sm).c_str() : "-"); };
        flags(p1, "Pawn.Mesh1p"); if (w) { flags(Ptr(eng, w, "TdWeapon", "Mesh1p"), "Weapon.Mesh1p"); flags(Ptr(eng, w, "TdWeapon", "Mesh3p"), "Weapon.Mesh3p"); }
        if (w) {
        for (const uint32_t m : {Ptr(eng, w, "TdWeapon", "Mesh1p")}) { if (!m) continue; const uint32_t sm = Ptr(eng, m, "SkeletalMeshComponent", "SkeletalMesh"); const uint32_t sc = rf.FindClass("SkeletalMesh"); const int oS = sc ? rf.PropOffset(sc, "Sockets") : -1; uint32_t data = 0, num = 0;
            if (sm && oS >= 0 && rf.U32(sm + oS, &data) && rf.U32(sm + oS + 4, &num)) { MevrGameLog("[weapon-probe]   SkeletalMesh.Sockets: %u шт.", (unsigned)num);
                const uint32_t ssc = rf.FindClass("SkeletalMeshSocket"); const int oN = ssc ? rf.PropOffset(ssc, "SocketName") : -1, oB = ssc ? rf.PropOffset(ssc, "BoneName") : -1;
                for (uint32_t k = 0; k < num && k < 16 && data; ++k) { uint32_t so = 0; if (!rf.U32(data + 4 * k, &so) || !so) continue; uint32_t ni = 0, bi = 0; if (oN >= 0) rf.U32(so + oN, &ni); if (oB >= 0) rf.U32(so + oB, &bi);
                    MevrGameLog("[weapon-probe]     сокет %s -> кость %s", rf.Name(ni).c_str(), rf.Name(bi).c_str()); } } else MevrGameLog("[weapon-probe]   Sockets не прочитан (SkeletalMesh=%08X смещение=%d)", (unsigned)sm, oS); }
        }
        static const char* sk[3] = {"WeaponSocket", "LeftWeapon", "RightWeapon"}; static uint32_t si[3] = {}; static bool st = false; if (!st) { st = true; rf.FindNameIndices(sk, si, 3); }
        for (int k = 0; k < 3; ++k) { if (!p1 || !si[k]) continue; Res r = Call(eng, p1, "GetSocketWorldLocationAndRotation", {{"InSocketName", (uint64_t)si[k], 8}}); float loc[3] = {};
            if (r.ok && Out(r, "OutLocation", loc, 12)) MevrGameLog("[weapon-probe]   Pawn.Mesh1p сокет %s: pos=(%.0f,%.0f,%.0f) ret=%d", sk[k], loc[0], loc[1], loc[2], (int)(r.ret & 0xFF)); }
        if (ok_[0] || ok_[1]) MevrGameLog("[weapon-probe]   кисти игрока: L=(%.0f,%.0f,%.0f) R=(%.0f,%.0f,%.0f)", hand_[0][0], hand_[0][1], hand_[0][2], hand_[1][0], hand_[1][1], hand_[1][2]);
    }
    void Fire(EngineLink& eng, uint32_t pawn) {
        const uint32_t w = Ptr(eng, pawn, "Pawn", "Weapon"); if (!w) { MevrGameLog("[weapon-probe] fire: нет оружия"); return; }
        Res a = Call(eng, w, "StartFire", {{"FireModeNum", 0, 1}}); Res b = Call(eng, w, "StopFire", {{"FireModeNum", 0, 1}});
        MevrGameLog("[weapon-probe] StartFire(0)=%d StopFire(0)=%d", (int)a.ok, (int)b.ok);
        State(eng, pawn);
    }
};
}  // namespace mevr_game
