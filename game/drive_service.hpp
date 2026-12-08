#pragma once
// Марионетка (P3): движение игрока ведёт Traversal (vrtest), ME отдаёт трассы мира, коллизии цилиндра и триггеры.
// Tick() работает в игровом потоке (хук Update1pArms, ~72 Гц): читает ввод из ящика, считает DriveCore по трассам ME,
// пишет Physics=Flying + Velocity=(цель−Location)/dt, курс контроллера = курс головы; публикует риг для глаз.
// Включение: MEVR_PUPPET=1. Выход из режима (меню/катсцена/пропал ввод) возвращает Walking/Falling.
#include <windows.h>
#include <cmath>
#include <limits>
#include <cstdlib>
#include <cwchar>
#include <memory>
#include <vector>
#include <map>
#include <array>
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string>
#include "../core/run_witness_schedule.hpp"
#include "engine.hpp"
#include "menu_state.hpp"
#include "tutorial_trace.hpp"
#include "tutorial_touch.hpp"
#include "tutorial_hints.hpp"
#include "nav_arrow.hpp"
#include "../core/native_menu.hpp"
#include "../core/native_vr_settings.hpp"
#include "../core/cine_detect.hpp"
#include "../core/vr_view.hpp"
#include "ue_trace.hpp"
#include "../core/drive_mail.hpp"
#include "../core/leg_level.hpp"
#include "../core/leg_eye_clamp.hpp"
#include "../core/ladder_bar.hpp"
#include "../core/autoplay_route_protocol.hpp"
#include "../core/tutorial_travel.hpp"
#include "../core/fall_death.hpp"
#include "../core/cutscene_view.hpp"
#include "../core/hand_button.hpp"
#include "../core/valve_turn.hpp"
#include "../core/valve_zone.hpp"
#include "../core/moving_support.hpp"
#include "../core/roll_mesh.hpp"
#include "../core/mailbox.hpp"
#include "../core/move_sounds.hpp"
#include "../core/spawn_yaw.hpp"
#include "../core/scripted_detect.hpp"   // T-DB19AD4B: GameControl/ControlEdgeTag для CtrlEdgeTrace
#include <map>
#include <unordered_map>
#include "../core/tutorial_map.hpp"
#include "../core/tutorial_speedvault.hpp"
#include "../core/barge_strike.hpp"
#include "../core/barge_glass.hpp"
#include "../core/glass_break.hpp"
#include "../core/door_punch_policy.hpp"
#include "../core/fist_strike.hpp"
#include "../core/disarm_detect.hpp"
#include "../core/body_mode.hpp"
#include "../core/vault_kick.hpp"
#include "../core/target_pick.hpp"
#include "../core/roll_sounds.hpp"
#include "../core/body_anim.hpp"
#include "../core/head_wall.hpp"
#include "../core/balance_assist.hpp"
#include "../core/view_roll.hpp"
#include "../core/watch_gesture.hpp"
#include "../core/arm_solve.hpp"
#include "../core/arm_scale.hpp"
#include "../core/controller_arm.hpp"
#include "../core/hand_extrap.hpp"
#include "../core/shm_protocol.hpp"
#include "../core/pose_tracking.hpp"   // ReadViewsTracking: флаги трекинга из ViewsPayload (ME_HAND_POSE_FRESHNESS; тесты включают drive_service.hpp без stereo.hpp — заголовок должен быть самодостаточен)
#include "../core/pose_tracking.hpp"
#include "../core/hand_calibration.hpp"
#include "../core/me_arm_pose.hpp"
#include "../core/grip_pose.hpp"
#include "../core/pipe_grip.hpp"
#include "../core/visual_arm.hpp"
#include "../core/torso_heading.hpp"
#include "skel_hook.hpp"
#include "arm_transform_hook.hpp"
#include "haptic_out.hpp"
#include "damage_flash.hpp"
#include "weapon_probe.hpp"
#include "cine_scene_lookup.hpp"
#include "vis_keep.hpp"
void MevrGameLog(const char* fmt, ...);
namespace mevr_game {
class DriveService {
    friend struct DriveServiceArmTestAccess;
public:
    // Проба [armcam]: последние решённые S/E/W мировые (UE, см) по рукам; пишет игровой поток, читает Present (только чтение, не геймплей).
    static inline float sArmGeoWorld[2][9] = {};
    static inline ULONGLONG sArmGeoStamp[2] = {0, 0};
    bool enabled = false;
    mevr::Mailbox<mevr::DriveInMail> inMail;     // пишет Present
    mevr::Mailbox<mevr::RigMail> rigMail;        // пишет игровой поток
    static inline mevr::Mailbox<mevr::ArmRenderMail> armRenderMail; // Present latch -> visual pose
    static inline mevr::Mailbox<mevr::ArmPoseWitness> armPoseMail; // latest CPU candidate -> camera diagnostics
    // Свежесть поз кистей: OnPose читает последнюю ViewsPayload напрямую (маппит d3d9_proxy вместе с FrameOut),
    // латч прошлого Present остаётся резервом. sHandExtrap_ — довод до момента показа (выключатель MeVR\handextrap.off).
    static inline const mevr::SeqBlock<mevr::ViewsPayload>* sViews_ = nullptr;
    static inline mevr::PoseExtrapolator sHandExtrap_[3] = {};   // [0]=голова, [1]=левая кисть, [2]=правая кисть
    static inline bool sHandExtrapOn_ = true;
    TutorialTrace tutorialTrace_;
    TutorialTouch tutorialTouch_;
    NavArrowTick navArrow_;   // 07.12 стрелка «куда бежать» на B (game/nav_arrow.hpp)
    TutorialHints tutorialHints_;
    long ticks = 0, driven = 0, releases = 0, snaps = 0;
    void TickUi(EngineLink& eng) {
        static uint64_t last=0;const uint64_t now=GetTickCount64();if(now-last<50)return;last=now;
        RefreshNativeModal(eng);
        if(FileFlag(L"\\MeVR\\native_pause.toggle")){TogglePause(eng,true);RefreshNativeModal(eng);}
        else if(FileFlag(L"\\MeVR\\pause.toggle")){TogglePause(eng,false);RefreshNativeModal(eng);}
    }
    // Проба [spike]: сегмент тика дольше 4 мс получает строку в логе (только чтение, ищем причину просадок кадра).
    static void PSeg(const char* name) {
        static LARGE_INTEGER f{}, last{}; if (!f.QuadPart) QueryPerformanceFrequency(&f);
        LARGE_INTEGER n; QueryPerformanceCounter(&n); const double ms = last.QuadPart ? 1000.0 * double(n.QuadPart - last.QuadPart) / double(f.QuadPart) : 0;
        last = n; if (std::strcmp(name, "gap") && ms > 4.0 && ms < 500.0) MevrGameLog("[spike] %s %.1f мс", name, ms);
    }
    // Факт управления игры для EffectiveFovScripted (core/scripted_detect.hpp): ввод, камера, кинорежим. Только чтение, каждый тик.
    void PublishGameControl(EngineLink& eng, uint32_t pawn, bool nativeMove) {
        auto& rf = eng.refl(); const uint32_t ctl = eng.ctrl();
        static int oIg = -2, oPC = -2, oVT = -2;
        if (oIg == -2) { const uint32_t cp = rf.FindClass("PlayerController"), cc = rf.FindClass("Camera");
            oIg = cp ? rf.PropOffset(cp, "bIgnoreMoveInput") : -1; oPC = cp ? rf.PropOffset(cp, "PlayerCamera") : -1; oVT = cc ? rf.PropOffset(cc, "ViewTarget") : -1;
            MevrGameLog("[gamectl] смещения: bIgnoreMoveInput@%d PlayerCamera@%d ViewTarget@%d", oIg, oPC, oVT); }
        uint32_t packed = 0;
        if (ctl && pawn && oIg >= 0 && oPC >= 0 && oVT >= 0) {
            uint8_t ig = 0; uint32_t pcam = 0, vt = 0; int cn = 0;
            const bool okIg = rf.ReadBytes(ctl + oIg, &ig, 1), okVt = rf.U32(ctl + oPC, &pcam) && pcam && rf.U32(pcam + oVT, &vt);
            { uint32_t ca = 0, cm = 0, cb = 0; if (rf.BoolLoc(ctl, rf.ClassOf(ctl), "bCinematicMode", &ca, &cm) && ca && eng.mem().Read(ca, &cb, 1)) cn = (cb & cm) ? 2 : 1; }
            if (okIg && okVt) packed = 1u | (uint32_t(ig) << 1) | ((vt == pawn) ? (1u << 9) : 0u) | (uint32_t(cn) << 10) | (nativeMove ? (1u << 12) : 0u) | (g_menuMap.load() ? (1u << 13) : 0u);
        }
        g_gameCtl.store(packed); g_gameCtlStamp.store(GetTickCount64());
    }
    void Tick(EngineLink& eng, uint32_t pawn) {
        PSeg("gap"); tutorialTouch_.Tick(eng,pawn); PSeg("touch-Tick");
        tutorialTrace_.Tick(eng,pawn); PSeg("trace-Tick");
        TickUi(eng); PSeg("TickUi");
        PollLiveParams(); PSeg("PollLive");
        navArrow_.Tick(eng, pawn, g_menuMap.load()); PSeg("navArrow");
        { static const bool menuFovLock = [] { const char* e = std::getenv("MEVR_MENUFOVLOCK"); return e && e[0] == '1'; }();   // R2 08.12: куллинг уровня меню —
          if (menuFovLock && g_menuMap.load()) visKeep_.FovLockTick(eng, 140.f, true); }   // 08.12: действует на стартовой сцене; в главном меню матине пишет CameraActor.FOVAngle=70 каждый кадр — не помогает   // проба: штатный Camera.bLockedFOV=140 в меню (по умолч. выкл.), мерить [cam] fx   // 07.12 стрелка «куда бежать» на B (game/nav_arrow.hpp)
        if (pawn && FileFlag(L"\\MeVR\\press.now")) {   // проба без человека: нажать ближайшую кнопку TdTrigger_Dynamic штатным UsedBy
            auto& rf = eng.refl(); const uint32_t tc = rf.FindClass("TdTrigger_Dynamic"); float pl[3]; uint32_t best = 0; float bd = 1e30f;
            if (tc && ReadLoc(eng, pawn, pl)) for (uint32_t i = 0; i < rf.NumObjects(); ++i) { const uint32_t o = rf.Obj(i); if (!o || rf.ClassOf(o) != tc) continue; float q[3]; if (!ReadLoc(eng, o, q)) continue; const float d = (q[0]-pl[0])*(q[0]-pl[0])+(q[1]-pl[1])*(q[1]-pl[1])+(q[2]-pl[2])*(q[2]-pl[2]); if (d < bd) { bd = d; best = o; } }
            MevrGameLog("[press.now] ближайшая кнопка %08x расстояние=%.0f", best, std::sqrt(bd)); if (best && bd < 500.f * 500.f) DirectUse(eng, pawn, best, 0, std::sqrt(bd)); }
        lrPawn_ = pawn; if (pawn && FileFlag(L"\\MeVR\\rescue.now")) { lrForce_ = true; MevrGameLog("[lift-rescue] тестовый запуск"); } LiftRescue(eng);
        SwitchWatch(eng);   // пассивное слежение за лифтом работает и в плоской игре (без рук/VR): сравнение с оригиналом
        { static DWORD tq = 0; static bool first = true; const DWORD nq = GetTickCount();   // кнопка «Выйти из игры» в VR-меню: хост кладёт quit.req
          if (nq - tq > 500) { tq = nq; const bool req = FileFlag(L"\\MeVR\\quit.req"); if (req && !first) { MevrGameLog("[puppet] выход из игры по кнопке меню"); 
              EnumWindows([](HWND h, LPARAM) -> BOOL { DWORD pid = 0; GetWindowThreadProcessId(h, &pid); if (pid == GetCurrentProcessId() && IsWindowVisible(h)) PostMessageW(h, WM_CLOSE, 0, 0); return TRUE; }, 0);
              CreateThread(nullptr, 0, [](LPVOID) -> DWORD { Sleep(4000); TerminateProcess(GetCurrentProcess(), 0); return 0; }, nullptr, 0, nullptr); }
            first = false; } }
        if (!enabled || !pawn) {CancelArmPose();return;}
        ++ticks;
        float loc[3], vel[3]; uint8_t phys = 0, move = 0;
        if (!eng.ReadPawnBasic(pawn, loc, vel, &phys, &move)) {CancelArmPose();return;}
        const bool nativeMove = move == 93 || move == 39;   // Cutscene и Interact ведут pawn к заданной игре точке.
        PublishGameControl(eng, pawn, nativeMove); PSeg("gamectl");
        { static const bool valveProbe = std::getenv("MEVR_BUTTON_PROBE") != nullptr; if (valveProbe) ValveProbe(eng, pawn, loc, move); }
        if (!nativeMove) {
            if (ready_ && !tr_.Alive(eng, pawn)) { ready_ = false; if (driving_) Release(eng, pawn, phys, loc, "TdMove исчез"); MevrGameLog("[puppet] TdMove потерян — переинициализация"); }
            if (!ready_) { if (!Init(eng, pawn)) {CancelArmPose();return;} InitCylinder(eng); }
        }
        LARGE_INTEGER q, f; QueryPerformanceCounter(&q); QueryPerformanceFrequency(&f);
        double dt = last_ ? double(q.QuadPart - last_) / double(f.QuadPart) : 1.0 / 72; last_ = q.QuadPart;
        if (!(dt > 0.0005)) dt = 1.0 / 72;
        if (dt > 0.1) dt = 0.1;
        mevr::DriveInMail m;
        const bool runMailReadOk = inMail.Read(&m);
        const bool have = runMailReadOk && GetTickCount64() - m.stamp_ms < 250;
        // Диагностический кандидат: снимок до фильтров остаётся отдельно от эффективного ввода.
        static const bool runWitnessOn = [] { const char* e = std::getenv("MEVR_RUN_DIAG"); return e && e[0] == '1'; }();
        static mevr::RunWitnessSchedule runWitnessSchedule(100, 18000);
        static bool runWitnessLimited = false;
        const uint64_t runWitnessMs = GetTickCount64();
        const auto runWitnessAction = runWitnessOn ? runWitnessSchedule.Step(runWitnessMs) : mevr::RunWitnessAction::None;
        const bool runWitnessSample = runWitnessAction == mevr::RunWitnessAction::Sample;
        const uint64_t runWitnessFrame = m.source_frame;
        if (runWitnessAction == mevr::RunWitnessAction::Limit) { runWitnessLimited = true; MevrGameLog("[run-witness] limit=18000; further samples omitted"); }
        if (runWitnessSample) {
            const long long age = m.stamp_ms && runWitnessMs >= m.stamp_ms ? (long long)(runWitnessMs - m.stamp_ms) : -1;
            MevrGameLog("[run-witness-pre] ms=%llu tick=%llu pawn=%08x views_frame=%llu read_ok=%d have=%d age_ms=%lld gp=%d menu=%d driving=%d native=%d phys=%u move=%u dt=%.4f received=(%.3f,%.3f) run=%.3f crouch=%d head=%.3f",
                (unsigned long long)runWitnessMs, (unsigned long long)ticks, pawn, (unsigned long long)m.source_frame, (int)runMailReadOk, (int)have, age, (int)m.gameplay, (int)g_menuMap.load(), (int)driving_, (int)nativeMove, (unsigned)phys, (unsigned)move, dt, (double)m.in.stickL[0], (double)m.in.stickL[1], (double)m.in.runIntensity, (int)m.in.crouchBtn, m.in.head.p.y + m.in.yShift);
        }
        for (int i = 0; i < 3; ++i) { sPawnLocPrev_[i] = sPawnLoc_[i]; sPawnLoc_[i] = loc[i]; sPawnVel_[i] = vel[i]; }   // для сверки отставания LocalToWorld в OnPose
        const bool menuMap = g_menuMap.load();   // карта главного меню: тело ведём (правильный рост и курс с первой секунды), но ввод заморожен — ходить нельзя
        if (seenDrive_) ++sinceFirst_;
        if (menuMap) { m.in.turnInputFrozen = true; m.in.stickL[0] = m.in.stickL[1] = m.in.stickR[0] = m.in.stickR[1] = 0; m.in.stickClick = false; m.in.crouchBtn = false; m.in.runIntensity = 0; m.in.headTurnFast = false; m.in.grip[0] = m.in.grip[1] = m.in.trigger[0] = m.in.trigger[1] = false; m.gameplay = have; }
        {   // D30: игра сама отключила ввод движения (контакт Селесты, учебные катсцены: DISABLE_INPUT → bIgnoreMoveInput>0) — стоим, пока не вернёт; inputhold.off отключает
            auto& rf = eng.refl(); static int oIgn = -2; static uint8_t pIgn = 0; static bool holdOff = false; static DWORD tih = 0; static DWORD tIgnTry = 0; const DWORD nw = GetTickCount();
            if (oIgn == -2 || (oIgn < 0 && nw - tIgnTry > 5000)) { tIgnTry = nw; uint32_t c = rf.FindClass("PlayerController"); oIgn = c ? rf.PropOffset(c, "bIgnoreMoveInput") : -1; if (oIgn < 0) { c = rf.FindClass("Controller"); oIgn = c ? rf.PropOffset(c, "bIgnoreMoveInput") : -1; } MevrGameLog("[puppet] bIgnoreMoveInput@%d", oIgn); }
            if (nw - tih > 100) { tih = nw; holdOff = FileExists(L"\\MeVR\\inputhold.off"); }
            uint8_t ig = 0; const uint32_t ct = eng.ctrl(); if (oIgn >= 0 && ct) rf.ReadBytes(ct + oIgn, &ig, 1);
            if (ig != pIgn) { MevrGameLog("[puppet] игра %s ввод движения (bIgnoreMoveInput=%u)%s", ig ? "отключила" : "вернула", (unsigned)ig, holdOff ? " — удержание выключено inputhold.off" : ""); pIgn = ig; }
            if (ig > 0 && !holdOff && !menuMap) {
                // MOVE_Slide блокирует нативную ходьбу. На спуске боковой стик принадлежит VR-подкату.
                if (move != 16 || !core_ || !core_->trv().slopeSlidingNow()) m.in.stickL[0] = 0;
                m.in.stickL[1] = 0; m.in.runIntensity = 0;
            } }   // кнопки приседа/прыжка/хвата нужны обучению ButtonTest
        CineActorsProbe(eng, pawn);
        {   // [cineprobe] (только чтение, MEVR_CINEPROBE=1): что реально отличает катсцену — bCinematicMode, bIgnoreMoveInput, Physics/MovementState, ViewTarget и поза камеры (CameraCache.POV); пишется при смене набора и раз в 0.5 с, пока что-то из признаков активно, не более 800 строк
            static const bool on = [] { const char* e = std::getenv("MEVR_CINEPROBE"); return !(e && e[0] == '0'); }(); static int nLog = 0;   /* 27.11: по умолчанию ВКЛ (только чтение, <=800 строк): нужны bCinematicMode/phys/ignoreMove на настоящих катсценах vs блокировках — признак по времени пользователь отверг */ static DWORD tcp = 0; static uint64_t pSig = ~0ull;
            static mevr::CineDetect cdet;
            static mevr_game::CineSceneLookup cineLookup;
            static mevr::CineModes cineRules;
            static std::string previousCineKey;
            static ULONGLONG rulesChecked = 0;
            const auto rulesNow = GetTickCount64();
            if (!rulesChecked || rulesNow - rulesChecked >= 1000) {
                rulesChecked = rulesNow;
                cineRules.clear();
                mevr::ReadCineModes(
#include "../config/cine_modes.defaults.inc"
                    , cineRules);
                mevr::ReadCineModes(ReadFlagText(L"\\MeVR\\cine_modes.ini", 65536), cineRules);
            }
            static uint32_t cinePawn=0;static uint64_t cineEpoch=0;
            const auto epoch=mevr_game::g_cineEpoch.load();
            if(cinePawn!=pawn || cineEpoch!=epoch) {
                cinePawn=pawn;cineEpoch=epoch;cdet.reset();cineLookup.Reset();
                mevr_game::g_cineNow=false;
                mevr_game::g_cineSceneMode=mevr::CineInstalled;
                mevr_game::g_cineGrabWindow=false; cineSlowOn_=false;
            }
            if (!menuMap) cineLookup.Index(eng);
            {
                auto& rf = eng.refl(); const uint32_t ctl = eng.ctrl(); uint32_t pcam = 0; static int oPC = -2, oIg2 = -2, oVT = -2, oCC = -2;
                if (oPC == -2) { const uint32_t cp = rf.FindClass("PlayerController"), cc = rf.FindClass("Camera"); oPC = cp ? rf.PropOffset(cp, "PlayerCamera") : -1; oIg2 = cp ? rf.PropOffset(cp, "bIgnoreMoveInput") : -1; oVT = cc ? rf.PropOffset(cc, "ViewTarget") : -1; oCC = cc ? rf.PropOffset(cc, "CameraCache") : -1;
                    MevrGameLog("[cineprobe] смещения: PlayerController.PlayerCamera@%d bIgnoreMoveInput@%d Camera.ViewTarget@%d CameraCache@%d", oPC, oIg2, oVT, oCC); }
                if (ctl && oPC >= 0) rf.U32(ctl + oPC, &pcam);
                int cn = -1; { uint32_t ca = 0, cm = 0, cb = 0; if (ctl && rf.BoolLoc(ctl, rf.ClassOf(ctl), "bCinematicMode", &ca, &cm) && ca && eng.mem().Read(ca, &cb, 1)) cn = (cb & cm) ? 1 : 0; }
                uint8_t ig = 0; if (ctl && oIg2 >= 0) rf.ReadBytes(ctl + oIg2, &ig, 1);
                uint32_t vt = 0; std::string vtn = "-"; if (pcam && oVT >= 0 && rf.U32(pcam + oVT, &vt) && vt) vtn = rf.ClassName(vt);   // предположение: Target — первое поле TViewTarget (смещение 0); в геймплее должно совпасть с pawn
                float cl[3] = {}, pl[3] = {pawn ? loc[0] : 0.f, loc[1], loc[2]}; bool cok = pcam && oCC >= 0 && rf.ReadBytes(pcam + oCC + 4, cl, 12);
                const float dist = cok ? std::sqrt((cl[0] - pl[0]) * (cl[0] - pl[0]) + (cl[1] - pl[1]) * (cl[1] - pl[1]) + (cl[2] - pl[2]) * (cl[2] - pl[2])) : -1.f;
                const bool vtPawn = vt && vt == pawn;
                mevr_game::g_cineCamDriven.store(vt != 0 && !vtPawn);
                // Ropeburn охватывает всю сцену. Свободный реактивный хват — только окно разблокировки.
                static std::string pState = "-"; const uint32_t stObj = ctl ? StateOf(eng, ctl) : 0; const std::string stN = stObj ? rf.ObjName(stObj) : std::string("-");
                const bool ropeburn = stN == "Ropeburn";
                // 29.11 (HMD 20:43): в конце драки Фейт висит на трубе и камера смотрит вниз — «крутит», смотреть тяжело. После окна хвата ждём 22 с (конец боя, начало виса: лог 55.7 → вис с ~79 с) и даём свободный вид до конца состояния Ropeburn
                static DWORD ropeWinEndT_ = 0; static bool ropeWinWas_ = false;
                const bool winNow = !menuMap && mevr::RopeburnFreeLook(ropeburn, ig);
                if (!ropeburn) { ropeWinEndT_ = 0; ropeWinWas_ = false; }
                else { if (ropeWinWas_ && !winNow) ropeWinEndT_ = GetTickCount(); if (winNow) ropeWinEndT_ = 0; ropeWinWas_ = winNow; }
                // 29.11 (HMD 12:27): свободный вид на висе — через 15 с после окна (было 20); момент «стреляют в руку» = pawn резко падает с уровня виса (лог 123.7 с: z 6116→6054) — с него снова комфортный режим до конца сцены
                static float hangRefZ_ = -1e9f; static bool hangShot_ = false;
                if (!ropeburn) { hangRefZ_ = -1e9f; hangShot_ = false; }
                const bool hangRaw = !menuMap && ropeburn && ropeWinEndT_ && GetTickCount() - ropeWinEndT_ > 10000;
                if (hangRaw && !hangShot_ && pawn) { if (hangRefZ_ < -1e8f || pl[2] > hangRefZ_) hangRefZ_ = pl[2];
                    else if (pl[2] < hangRefZ_ - 20.f) { hangShot_ = true; MevrGameLog("[ropeburn] попадание в руку: pawn упал с %.0f до %.0f uu — возврат в комфортный режим", hangRefZ_, pl[2]); } }
                const bool hangFree = hangRaw && !hangShot_;
                const bool freeLook = winNow || hangFree;
                if (freeLook != mevr_game::g_cineGrabWindow.exchange(freeLook))
                    MevrGameLog("[cine-route] Ropeburn grip window=%d", int(freeLook));
                if (ropeburn) recWinT_ = GetTickCount();   // курс контроллера, который игра меняет в Ropeburn (до 1.5 с после), считается поводом довернуть взгляд (см. [recenter])
                ropeburnNow_ = ropeburn && !menuMap;   // 28.11 (решение пользователя): драка Ropeburn — целиком катсцена, игра засчитывает её сама; пешку не ведём (видео 17:42: puppet вёл тело после окна, камеру уносило)
                if (ropeburnNow_) {   // 29.11 (решение пользователя): драка засчитывается как успех. Нативно успех — TdPlayerController.bRopeburnDisarmSucceeded (ставит PressedSwitchWeapon в состоянии Ropeburn); BeginState сбрасывает флаг, поэтому пишем после входа в состояние
                    uint32_t ba = 0, bm = 0, bv = 0;
                    if (ctl && rf.BoolLoc(ctl, rf.ClassOf(ctl), "bRopeburnDisarmSucceeded", &ba, &bm) && ba && bm && eng.mem().Read(ba, &bv, 4) && !(bv & bm)) {
                        bv |= bm; eng.mem().Write(ba, &bv, 4);
                        static DWORD lg = 0; const DWORD n = GetTickCount(); if (n - lg > 3000) { lg = n; MevrGameLog("[ropeburn] bRopeburnDisarmSucceeded=1 записан (адрес %08x маска %08x)", ba, bm); }
                    }
                }
                if (stN != pState) { MevrGameLog("[ctlstate] состояние контроллера %s -> %s (ignoreMove=%u cine=%d viewTarget=%s phys=%u)", pState.c_str(), stN.c_str(), (unsigned)ig, cn, vtn.c_str(), (unsigned)phys); pState = stN; }
                const bool act = cn == 1 || ig > 0 || (cok && dist > 300.f) || (vt && !vtPawn);
                {   // HMD 26.11: тёмный экран (смерть / штатное затемнение камеры) -> рамку и виньетку катсцены не рисуем (frame_out.hpp)
                    static int oFade = -2; if (oFade == -2) { const uint32_t cc = rf.FindClass("Camera"); oFade = cc ? rf.PropOffset(cc, "FadeAmount") : -1; MevrGameLog("[screendark] Camera.FadeAmount@%d", oFade); }
                    float fa = 0.f; uint32_t fea = 0, fem = 0; uint8_t feb = 0;
                    const bool fk = pcam && oFade >= 0 && rf.BoolLoc(pcam, rf.ClassOf(pcam), "bEnableFading", &fea, &fem) && fea && eng.mem().Read(fea, &feb, 1) && rf.ReadBytes(pcam + oFade, &fa, 4) && std::isfinite(fa);
                    const bool fadeOn = fk && (feb & fem);   // FadeAmount без bEnableFading может остаться от прошлого затемнения
                    int32_t hp = 0; const bool hk = pawn && eng.hpOffset() >= 0 && rf.ReadBytes(pawn + eng.hpOffset(), &hp, 4);
                    const bool dark = mevr::CineScreenDark(hp, hk, fa, fadeOn);
                    if (dark != mevr_game::g_screenDark.load()) MevrGameLog("[screendark] %s: Health=%d (прочитано %d) FadeAmount=%.2f (bEnableFading %d, прочитано %d) катсцена=%d",
                        dark ? "ВХОД" : "ВЫХОД", (int)hp, (int)hk, (double)fa, (int)fadeOn, (int)fk, (int)mevr_game::g_cineNow.load());
                    mevr_game::g_screenDark.store(dark); mevr_game::g_screenDarkMs.store(GetTickCount64());
                }
                const uint64_t sig = uint64_t(cn + 1) | uint64_t(ig) << 2 | uint64_t(vtPawn) << 10 | uint64_t(phys) << 11 | uint64_t(move) << 19 | uint64_t(cok && dist > 300.f) << 27 | uint64_t(freeLook) << 28;
                const DWORD nc = GetTickCount();
                {
                    mevr::CineSample cs; cs.ignoreMove = ig; cs.phys = phys; cs.viewTargetKnown = vt != 0; cs.viewTargetPawn = vtPawn; cs.freeLookState = freeLook;
                    { const DWORD nwc = GetTickCount(); cs.ownMove = dp_.on || (fistBlockT_ && nwc < fistBlockT_);   // HMD 26.11: свой удар в прыжке/подкате и разоружение блокируют ввод, но это не катсцена
                      int32_t hpc = 1; if (pawn && eng.hpOffset() >= 0 && eng.refl().ReadBytes(pawn + eng.hpOffset(), &hpc, 4)) cs.dead = hpc <= 0; }   // смерть: чёрный экран, рамку не показываем
                    const float rx = mevr_game::g_renderCamX.load() - loc[0], ry = mevr_game::g_renderCamY.load() - loc[1], rz = mevr_game::g_renderCamZ.load() - loc[2];
                    const bool allowed=!menuMap;
                    cs.renderDistUu = std::sqrt(rx * rx + ry * ry + rz * rz); if (!allowed) { cs.ignoreMove = 0; cs.viewTargetKnown = false; cs.renderDistUu = -1.f; cdet.reset(); }
                    // Достоверная активная сцена сумки известна до задержки мягкого детектора.
                    // Только конкретный ключ и прежние защиты: остальные сцены и лифт не меняем.
                    mevr_game::CineSceneLookup::Match scene;
                    if (allowed && ropeburn)
                        scene = mevr_game::CineSceneLookup::Find(cineRules, "Subway_Roof_Spt.InterpData");
                    else if (allowed && (cdet.active() || act || !previousCineKey.empty()))
                        scene = cineLookup.Playing(eng, cineRules);
                    cs.knownBagScene = scene.key == "edge_pt2_spt.interpdata_8";
                    cdet.update(cs, (float)dt);
                    // 29.11 (HMD 19:15, босс): родное выхватывание оружия (MovementState игрока 18 = MOVE_Snatch) идёт ~2.8 с и не должно отменяться; на это время — комфортный вид, как в катсцене.
                    bool snatchNow = false; { static const int oMsS = [&] { const uint32_t tc = rf.FindClass("TdPawn"); return tc ? rf.PropOffset(tc, "MovementState") : -1; }(); unsigned char msS = 0;
                        if (allowed && pawn && oMsS >= 0 && rf.ReadBytes(pawn + oMsS, &msS, 1) && msS == 18) { snatchNow = true; snatchUntilT_ = GetTickCount() + 400; } else if (snatchUntilT_ && GetTickCount() < snatchUntilT_) snatchNow = allowed; }
                    const bool a = (cdet.active() && allowed) || snatchNow;
                    mevr_game::g_cineSceneMode = snatchNow ? mevr::CineComfort : scene.mode;
                    if (scene.key != previousCineKey) {
                        if (!scene.key.empty()) MevrGameLog("[cine-route] scene=%s mode=%d", scene.key.c_str(), int(scene.mode));
                        previousCineKey = scene.key;
                    }
                    if (a != mevr_game::g_cineNow.load()) {
                        if (!a && !menuMap) {   // 30.11 (HMD, финал scraper_heli_spt): игра держит курс контроллера ≈ −90° всю сцену, наш курс 0 — после выхода «выкручивало на 90° вправо»; доворот Ropeburn теперь на выходе из ЛЮБОЙ катсцены. 29.11 (HMD 17:51): в Ropeburn игра крутит контроллер по ходу сцены (-94 -> -113 -> +70), а наш курс взгляда остаётся прежним — на выходе из просмотра игрока «ставило вот так». Доворачиваем взгляд туда, куда смотрит камера игры.
                            static const int oPCr = rf.PropOffset(rf.FindClass("PlayerController"), "PlayerCamera"), oCCr = rf.PropOffset(rf.FindClass("Camera"), "CameraCache");
                            int32_t cr[3] = {}; uint32_t pcam = 0; const uint32_t ctlr = eng.ctrl(); bool okc = false; float yawRad = 0.f;
                            if (ctlr && oPCr >= 0 && oCCr >= 0 && rf.U32(ctlr + oPCr, &pcam) && pcam && rf.ReadBytes(pcam + oCCr + 16, cr, 12)) { yawRad = (float)((int16_t)(cr[1] & 0xFFFF)) * 6.2831853f / 65536.f; okc = true; }
                            else { int32_t rr[3] = {}; if (eng.ReadControllerRot(rr)) { yawRad = (float)((int16_t)(rr[1] & 0xFFFF)) * 6.2831853f / 65536.f; okc = true; } }
                            if (okc) { mevr_game::g_recenterYaw.store(-yawRad); mevr_game::g_recenterSeq.fetch_add(1); recLastT_ = GetTickCount(); recSkipUntil_ = recLastT_ + 500;
                                MevrGameLog("[recenter] выход из катсцены (ropeburn=%d): взгляд доворачивается на курс камеры игры %.1f град", int(ropeburn), yawRad * 57.2958); }
                        }
                        mevr_game::g_cineNow.store(a);
                        MevrGameLog("[cineanchor] %s: ignoreMove=%u phys=%u viewTarget=%s расст.рендера=%.0f uu",
                            a ? "ВХОД" : "ВЫХОД", (unsigned)ig, (unsigned)phys, vtn.c_str(), (double)cs.renderDistUu);
                        static const bool keyProbe = [] { const char* e = std::getenv("MEVR_CINEKEY"); return e && e[0] == '1'; }();
                        static unsigned keyEntries = 0;
                        if (a && keyProbe && vt && keyEntries < 24) {
                            std::string outers;
                            uint32_t outer = rf.Outer(vt);
                            for (int i = 0; i < 12 && outer; ++i, outer = rf.Outer(outer)) {
                                const std::string name = rf.ObjName(outer);
                                if (name.empty()) break;
                                if (!outers.empty()) outers += '/';
                                outers += name;
                            }
                            MevrGameLog("[cinekey] вход #%u class=%s name='%s' map='%s' outers='%s' addr=%08X",
                                ++keyEntries, vtn.c_str(), rf.ObjName(vt).c_str(), eng.MapRoot(vt).c_str(), outers.c_str(), vt);
                        }
                    }
                }
                if (on && nLog < 800 && ((sig != pSig && nc - tcp > 100) || (act && nc - tcp > 500))) { tcp = nc; pSig = sig; ++nLog;
                    int32_t health = -1;
                    if (eng.hpOffset() >= 0) rf.ReadBytes(pawn + eng.hpOffset(), &health, sizeof health);
                    MevrGameLog("[cineprobe] cine=%d ignoreMove=%u phys=%u move=%u viewTarget=%s%s cam=(%.0f,%.0f,%.0f) pawn=(%.0f,%.0f,%.0f) расст=%.0f uu driving=%d v=(%.0f,%.0f,%.0f) hp=%d", cn, (unsigned)ig, (unsigned)phys, (unsigned)move, vtn.c_str(), vtPawn ? "(pawn)" : "", cok ? cl[0] : 0.f, cok ? cl[1] : 0.f, cok ? cl[2] : 0.f, loc[0], loc[1], loc[2], (double)dist, driving_ ? 1 : 0, vel[0], vel[1], vel[2], health); } }
        }
        { static DWORD tfc = 0; static bool gpOff = false, gpFlick = false; const DWORD nw = GetTickCount();   // тест: gpoff.on — признак геймплея всегда 0; gpflick.on — 0 по 0.8 с каждые 3 с
          if (nw - tfc > 100) { tfc = nw; gpOff = FileExists(L"\\MeVR\\gpoff.on"); gpFlick = FileExists(L"\\MeVR\\gpflick.on"); }
          if (gpOff || ropeburnNow_ || (gpFlick && (nw / 1000) % 3 == 0 && (nw % 1000) < 800)) m.gameplay = false; }
        if (driving_ && move != lastMove_) MevrGameLog("[puppet] ход ME %u -> %u (phys=%u) pos=(%.0f,%.0f,%.0f) v=(%.0f,%.0f,%.0f)", (unsigned)lastMove_, (unsigned)move, (unsigned)phys, loc[0], loc[1], loc[2], vel[0], vel[1], vel[2]);
        if (driving_ && move != lastMove_) for (int i = 0; i < 10; ++i) { const Rg& e = ring_[(ringN_ + i) % 10]; MevrGameLog("[ring] loc=(%.0f,%.0f,%.1f) vel=(%.0f,%.0f,%.0f) tgt=(%.0f,%.0f,%.1f) hh=%.0f земля=%d режим=%d", e.l[0], e.l[1], e.l[2], e.v[0], e.v[1], e.v[2], e.t[0], e.t[1], e.t[2], e.hh, e.g, e.m); }
        if (driving_ && move != lastMove_) { float efh = 0; if (eng.efhOffset() >= 0) eng.ReadFloatAt(pawn + eng.efhOffset(), &efh); int32_t hp = 0; float ldt = 0; if (eng.hpOffset() >= 0) eng.refl().ReadBytes(pawn + eng.hpOffset(), &hp, 4); if (eng.ldtOffset() >= 0) eng.ReadFloatAt(pawn + eng.ldtOffset(), &ldt); MevrGameLog("[puppet] EnterFallingHeight@%d = %.1f (loc.z=%.1f) Health=%d LastDamageTaken=%.1f", eng.efhOffset(), efh, loc[2], hp, ldt); }
        if (pawn != lastPawn_) lastHp_ = 0; // История Health принадлежит принятому pawn.
        { int32_t hp = 0; if (driving_ && eng.hpOffset() >= 0 && eng.refl().ReadBytes(pawn + eng.hpOffset(), &hp, 4)) { if (lastHp_ && hp < lastHp_ && !dmgHoldUntil_) {
              const float strength = std::min(1.f, 0.4f + (lastHp_ - hp) / 40.f);
              mevr_game::HapticOut::Fire(3, strength, 260.f);
              mevr_game::DamageFlash::Trigger(strength);
          }
          if (lastHp_ && hp != lastHp_ && !dmgHoldUntil_) MevrGameLog("[puppet] Health %d -> %d (move=%u phys=%u loc.z=%.1f vel.z=%.0f)", lastHp_, hp, (unsigned)move, (unsigned)phys, loc[2], vel[2]); lastHp_ = hp; } }
        lastMove_ = move;
        if (nativeMove || ropeburnNow_) {
            // 29.11 (лог 19:53): в Ropeburn puppet вёл pawn ещё 1.5 с (phys=4), а Release писал Walking(1) вместо None(0) — игра держала pawn на месте, сцена драки шла отдельно от игрока. Теперь отдаём сразу и возвращаем phys=0, как у игры на входе в состояние.
            if (driving_) {
                Release(eng, pawn, phys, loc, nativeMove ? (move == 93 ? "MOVE_Cutscene" : "MOVE_Interact") : "Ropeburn", true);
                if (!nativeMove) { eng.WritePhysics(pawn, 0); const float z[3] = {0, 0, 0}; eng.WriteVelocity(pawn, z); }
            }
            stableSince_ = badSince_ = 0;
            haveJump_ = haveSafe_ = false;
            return;
        }
        { static const bool noDrive = [] { const char* e = std::getenv("MEVR_NODRIVE"); return e && e[0] == '1'; }(); if (noDrive) { DevNoDrive(eng, pawn); return; } }   // контроль: тело ведёт сама ME, остаются только пробы и команды прогона
        const bool stumble = move == 35 || move == 55;   // Stumble/StumbleHard: удар/урон, ME играет анимацию на pawn — тело и камеру не отдаём
        const bool moveOk = move == 1 || move == 2 || move == 11 || move == 15 || move == 20 || (driving_ && (phys == 4 || stumble));
        if (!driving_) { static DWORD tg = 0; const DWORD n = GetTickCount(); if (n - tg > 2000) { tg = n; MevrGameLog("[puppet] ждём: ввод=%d геймплей=%d move=%u phys=%u возраст=%llu мс", (int)have, (int)m.gameplay, (unsigned)move, (unsigned)phys, (unsigned long long)(GetTickCount64() - m.stamp_ms)); } }
        if (!have || !m.gameplay || !moveOk) {   // гистерезис: признак геймплея (камерная эвристика) мигает при прыжке/подкате — тело не отдаём
            const ULONGLONG nowMs = GetTickCount64(); if (!badSince_) badSince_ = nowMs;
            const bool soft = driving_ && have && moveOk;   // мигнул только признак геймплея, ход и ввод в порядке — продолжаем вести до 1.5 с
            if (driving_ && nowMs - badSince_ < (soft ? (stumble ? 7000u : 1500u) : 200u)) { if (!soft) {CancelArmPose(); const float z[3] = {0, 0, 0}; eng.WriteVelocity(pawn, z); return; } }
            else { char why[96]; snprintf(why, sizeof why, "ввод/геймплей: ввод=%d геймплей=%d move=%u phys=%u", (int)have, (int)m.gameplay, (unsigned)move, (unsigned)phys); Release(eng, pawn, phys, loc, why); return; }
        }
        else badSince_ = 0;
        if (driving_ && pawn != lastPawn_ && lastPawn_) {CancelArmPose(); slideFxOn_ = false; driving_ = false; ready_ = false; haveSafe_ = false; MevrGameLog("[puppet] pawn сменился (%08x -> %08x) — управление отдано, переинициализация, ждём устойчивую ходьбу", lastPawn_, pawn); }
        {   // смена уровня с тем же адресом pawn: ME перенесла pawn за один тик на десятки метров (в логе 02.11: меню (-77,-467,94) -> старт главы (19309,-3009,8520)), а мы продолжили вести старое тело
            // и «опору» меню: тело падало до страховки, которая возвращала на старое место. Скачок больше 15 м за тик нельзя объяснить ходом — переинициализация как при смене pawn.
            const double jump = havePrevLoc_ ? std::sqrt((double)(loc[0] - prevLoc_[0]) * (loc[0] - prevLoc_[0]) + (double)(loc[1] - prevLoc_[1]) * (loc[1] - prevLoc_[1]) + (double)(loc[2] - prevLoc_[2]) * (loc[2] - prevLoc_[2])) : 0.0;
            if (driving_ && jump > 1500.0) { CancelArmPose(); slideFxOn_ = false; driving_ = false; ready_ = false; haveSafe_ = false; everGrounded_ = false; core_->Reset(); headWall_.Reset(); appliedHeadOff_ = {}; haveHeadW_ = false; haveTgt_ = false; haveGroundZ_ = false; stableSince_ = 0; MevrGameLog("[puppet] pawn переброшен на %.0f м за тик (смена уровня?) — управление отдано, опора сброшена", jump / 100.0);
                if (bargeSession_.Observe(pawn, true)) ResetDoorForNewLevel("телепорт pawn"); }
            prevLoc_[0] = loc[0]; prevLoc_[1] = loc[1]; prevLoc_[2] = loc[2]; havePrevLoc_ = true; }
        if (!driving_) {   // берём тело только когда ME сама стабильно стоит/идёт по полу ≥1 с: не в катсцене, не при подгрузке, не в воздухе
            const ULONGLONG nowMs = GetTickCount64(); const bool nat = phys == 1 && move == 1;
            if (!nat) stableSince_ = 0; else if (pawn != stablePawn_ || !stableSince_) stableSince_ = nowMs;
            stablePawn_ = pawn;
            if (!nat || !stableSince_ || nowMs - stableSince_ < (menuMap ? 500u : 1000u)) return;
        }
        if (pawn != lastPawn_) { haveSafe_ = false; core_->Reset(); headWall_.Reset(); appliedHeadOff_ = {}; haveHeadW_ = false; haveStuckRef_ = false; stuckTicks_ = 0; dmgHold_ = 0; dmgHoldUntil_ = 0; lastPawn_ = pawn; curHH_ = kHalfH; curR_ = 30.0;   // новый уровень/pawn — заново
            if (bargeSession_.Observe(pawn, false)) ResetDoorForNewLevel("смена pawn"); }
        mevr::DriveObs obs;
        obs.valid = true; obs.x = loc[1] / 100.0; obs.z = -loc[0] / 100.0; obs.feet = (loc[2] - curHH_) / 100.0;
        obs.vx = vel[1] / 100.0; obs.vy = vel[2] / 100.0; obs.vz = -vel[0] / 100.0;
        { float cy = 0; if (eng.ReadControllerYawDeg(&cy)) { const double r = cy * 3.14159265358979 / 180.0; obs.headingValid = true; obs.hx = std::sin(r); obs.hz = -std::cos(r); } }
        { static DWORD tsc = 0; const DWORD nw = GetTickCount(); if (nw - tsc > 500 && FileFlag(L"\\MeVR\\scan.on")) { tsc = nw; LedgeScan(obs); } }
        { static DWORD tob = 0; const DWORD nw = GetTickCount(); if (nw - tob > 300 && tutCls_ && FileFlag(L"\\MeVR\\tut.obj")) { tob = nw; OpenNativeMenu(eng, false); } }
        { static DWORD tmm = 0; const DWORD nw = GetTickCount(); if (nw - tmm > 300 && FileFlag(L"\\MeVR\\mainmenu.req")) { tmm = nw; OpenMainMenu(eng); } }
        { static DWORD ttt = 0; static bool used = false; const DWORD nw = GetTickCount();
          if (nw - ttt > 300 && FileFlag(L"\\MeVR\\tutorialtravel.req")) {
              ttt = nw;
              if (mevr::ConsumeTutorialTravelRequest(true, used) == mevr::TutorialTravelRequest::Attempt) OpenTutorialMap(eng);
          } }
        { static const bool devOn = [] { const char* e = std::getenv("MEVR_DEVCMD"); return e && e[0] == '1'; }(); static DWORD tdc = 0; const DWORD nw = GetTickCount();
          if (devOn && nw - tdc > 300) { tdc = nw; DevCommandPoll(eng); } }
        {   // L1 07.12: пресет Graphics Quality в Video Settings ставит ShadowFilterQualityBias=0 -> руки плоско-чёрные и свет «ломается» у стен
            // (Edge_p после трубы; sim A/B: 0 -> чёрные 2/2, 1 -> норм 2/2, SCALE SET 1 вживую -> норм; artifacts/night-20261207/light-*).
            // Держим не ниже MEVR_SHADOWFILTER_MIN (по умолчанию 1, 0 = выкл.) после смены карты и после закрытия меню.
            static const int sfMin = [] { const char* e = std::getenv("MEVR_SHADOWFILTER_MIN"); return e && e[0] >= '0' && e[0] <= '9' ? e[0] - '0' : 1; }();
            static uint64_t sfEpoch = ~0ull; static bool sfMenu = false; static DWORD sfDue = 0; const DWORD nw = GetTickCount();
            const uint64_t ep = g_cineEpoch.load(); const bool menu = (g_gameCtl.load() & (1u << 13)) != 0;
            if (sfMin > 0) {
                if (ep != sfEpoch || (sfMenu && !menu)) { sfEpoch = ep; sfDue = nw + 1000; if (!sfDue) sfDue = 1; }
                if (sfDue && !menu && (int)(nw - sfDue) >= 0) { sfDue = 0; char c[64]; sprintf_s(c, "scale set ShadowFilterQualityBias %d", sfMin); RunConsole(eng, c, "shadowfilter"); }
            }
            sfMenu = menu; }
        { static DWORD ttd = 0; const DWORD nw = GetTickCount(); if (nw - ttd > 1500 && FileFlag(L"\\MeVR\\tut.on")) { ttd = nw; TutDump(eng); } }   // read-only разведка критериев туториала: лог [tut]
        { static DWORD tsk = 0; const DWORD nw = GetTickCount(); if (nw - tsk > 1500 && FileFlag(L"\\MeVR\\skel.on")) { tsk = nw; SkelScan(eng, pawn); } }   // read-only разведка скелета рук (ИК): лог [skel]
        { static DWORD tvs = 0; const DWORD nw = GetTickCount(); if (nw - tvs > 500 && FileFlag(L"\\MeVR\\vols.on")) { tvs = nw; VolumeScan(eng); } }
        { static DWORD ttp = 0; const DWORD nw = GetTickCount();   // отладка: tp.txt "x y z" (uu) — перенос pawn (лестницы, тросы, качели)
          if (nw - ttp > 300) { ttp = nw; wchar_t pth[MAX_PATH]; if (GetEnvironmentVariableW(L"LOCALAPPDATA", pth, MAX_PATH)) { wcscat_s(pth, L"\\MeVR\\tp.txt");
              FILE* f = _wfopen(pth, L"r"); if (f) { float t[3]; const int k = fscanf(f, "%f %f %f", &t[0], &t[1], &t[2]); fclose(f); DeleteFileW(pth);
                  if (k == 3) { eng.mem().Write(pawn + eng.locOffset(), t, 12); const float z0[3] = {0, 0, 0}; eng.WriteVelocity(pawn, z0); MevrGameLog("[puppet] tp.txt: pawn перенесён в (%.0f,%.0f,%.0f)", t[0], t[1], t[2]); return; } } } } }
        const bool gripRaw[2] = {m.in.grip[0] != 0, m.in.grip[1] != 0};   // сырой грип хоста до оружейных фильтров — фронт для свидетеля хвата троса
        mevr::DriveIn in = m.in; in.dt = dt; in.timeScale = SlowMoTick(eng, pawn);
        {
            const int hm = WeaponProbe::sHeldMask.load();
            for (int h = 0; h < 2; ++h) if (hm & (1 << h)) in.grip[h] = false;
            const int support = 1 - mevr::WeaponLeadHand(hm);
            if (hm && !core_->trv().holding(support) && mevr_game::WeaponShape::SupportWeight() > 0.001f) in.grip[support] = false;
        }
        { const int pn = WeaponProbe::sPickNear.load(); const bool rideHold = core_->gripRideHold(); for (int h = 0; h < 2; ++h) if ((pn & (1 << h)) && !core_->trv().holding(h) && !rideHold) in.grip[h] = false; }   // уже висящую на опоре руку не срываем: и лазание (trv().holding), и нашу езду на тросе/перекладине (gripRideHold) — иначе пикап у кисти посреди трассы снимал грип и трос сбрасывал едущего без отпускания грипа (25.11); рука у оружия на полу — грип подбирает его, а не цепляется за уступ   // оружие в руке — хватов за поверхности нет (грип держит оружие)
        if (driving_ && !menuMap) ValveTick(eng, pawn, loc, in);   // до шага Traversal: держащая колесо рука снимает свой грип
        in.jump = m.jump_seq != lastJump_ && haveJump_; lastJump_ = m.jump_seq; haveJump_ = true;
        if (menuMap) in.jump = false;
        if (!driving_) { core_->Reset(); headWall_.Reset(); appliedHeadOff_ = {}; haveHeadW_ = false; haveTgt_ = false; haveGroundZ_ = false; }
        const LARGE_INTEGER a = q; (void)a;
        SoftDipTick(eng, pawn, dt);   // проседание вида за клипом посадки на мягкий мат (core_->viewDip)
        DirectButtonPending(eng); if (driving_) RideTick(eng, pawn); PSeg("до-step");
        if (driving_ && !menuMap && coreActivePrev_) GlassTorsoPreStep(eng, pawn, obs, dt);   // T-16F6A5F3: первый контакт торса с зарегистрированным стеклом — ДО единственного шага ядра
        const bool wasSlopeSliding = core_->trv().slopeSlidingNow();
        const double runPreScale = runWitnessOn ? core_->trv().speedScale() : 0.0;
        const bool runPreOwns = runWitnessOn && core_->trv().ownsVelocity();
        const bool runPreWall = runWitnessOn && core_->trv().groundBlocked();
        const mevr::DriveOut o = core_->step(in, obs);
        if (runWitnessSample) {
            const auto& tr = core_->trv(); const auto cd = tr.crouchDiag(); const auto& lo = core_->loco;
            int32_t hp = 0; const bool hpOk = eng.hpOffset() >= 0 && eng.refl().ReadBytes(pawn + eng.hpOffset(), &hp, sizeof hp);
            const double wallAge = tr.sinceGroundBlock();
            MevrGameLog("[run-witness-post] ms=%llu tick=%llu views_frame=%llu effective=(%.3f,%.3f) run=%.3f crouch=%d head=%.3f active=%d grounded=%d mode=%d climb=%d held=%d sticky=%d free=%d hh=%.3f r=%.3f preScale=%.3f preOwns=%d preWall=%d postScale=%.3f target=%.3f runs=%.3f actual_pre_pos=(%.3f,%.3f,%.3f) actual_pre_vel=(%.3f,%.3f,%.3f) loco=(%.3f,%.3f) core_out=(%.3f,%.3f,%.3f) postWall=%d wallAge=%.3f wallNormal=(%.1f,%.1f) postOwns=%d hp=%d hpOk=%d",
                (unsigned long long)runWitnessMs, (unsigned long long)ticks, (unsigned long long)runWitnessFrame, (double)in.stickL[0], (double)in.stickL[1], (double)in.runIntensity, (int)in.crouchBtn, in.head.p.y + in.yShift, (int)o.active, (int)o.grounded, (int)tr.mode(), (int)tr.body.climbing, (int)cd.held, (int)cd.sticky, cd.freeExit, tr.body.hh, tr.body.r, runPreScale, (int)runPreOwns, (int)runPreWall, tr.speedScale(), (double)lo.targetS, (double)lo.runS, obs.x, obs.feet, obs.z, obs.vx, obs.vy, obs.vz, (double)lo.vx, (double)lo.vz, o.vel.x, o.vel.y, o.vel.z, (int)tr.groundBlocked(), wallAge >= 0 && wallAge < 9999 ? wallAge : -1.0, tr.groundBlockNx(), tr.groundBlockNz(), (int)tr.ownsVelocity(), (int)hp, (int)hpOk);
        }
        if (o.runGuardFired || o.runGuardGaveUp) { const auto& g = o.runGuardDiag;   // 01.12 страж бега: что мешало набрать скорость (docs/specs/ME_RUN_GUARD_2026_12_01.md)
            MevrGameLog("[run-guard] %s | застой %.2f с, цель %.1f м/с, скорость %.2f (мин %.2f макс %.2f) | присед=%d место встать=%d голова %.2f м%s | тиков %d: Traversal срезал %d, срез между тиками %d, локомоции «не на земле» %d, landKeep %d, сжат %d",
                o.runGuardFired ? u8"помогаю: добор скорости по курсу" : u8"сдался через 2 с: скорость не растёт (вероятно, незамеченная преграда), пауза 2 с",
                g.stallSec, o.rgTarget, o.rgSpeed, g.minSpeed, g.maxSpeed, (int)o.rgTucked, (int)o.rgRoom, o.rgEye, o.runGuardRelease ? u8", присед отпущен" : "",
                g.ticks, g.trvCut, g.outsideCut, g.locoAir, g.landKeep, g.tucked); }
        if (o.rgQuiet) { const int w = o.rgQuietWhy; std::string r;   // 02.12: долгий медленный бег с махом, а страж не помог — какое условие его остановило
            static const struct { int bit; const char* name; } kW[] = {{1, u8"не свободный режим"}, {2, u8"лазание"}, {4, u8"подкат"}, {8, u8"Traversal ведёт скорость"}, {16, u8"трос/перекладина/балка"}, {32, u8"landKeep"}, {64, u8"замедление времени"},
                {128, u8"низкая цель"}, {256, u8"разворот"}, {512, u8"стена впереди"}, {1024, u8"намеренный присед"}, {2048, u8"скорость выше порога"}, {4096, u8"идёт разгон"}, {8192, u8"пауза после отказа"}};
            for (const auto& k : kW) if (w & k.bit) { if (!r.empty()) r += ", "; r += k.name; }
            if (r.empty()) r = u8"стик/мах/земля мигали";
            MevrGameLog("[run-guard] молчу: %s | медленно %.1f с, скорость %.2f, цель без множителя %.1f м/с (множитель %.2f), мах %.2f | присед=%d голова %.2f м",
                r.c_str(), o.rgQuietSec, o.rgQuietSpeed, o.rgQuietTarget, o.rgScale, o.rgRunS, (int)o.rgTucked, o.rgEye); }
        if (o.crouchWatchdog) MevrGameLog("[stuck-crouch] страж: сжат на земле при голове %.2f м (>1.45) — присед отпущен принудительно | held=%d sticky=%d кнопка=%d prof=%d freeStep=%d tutEMC=%d", (double)o.wdEye, (int)o.wdHeld, (int)o.wdSticky, (int)o.wdBtn, o.wdProf, o.wdFreeExit, tutActive_);
        coreActivePrev_ = o.active;   // для гейта pre-step стекла: как в посеве, торс-контакт только при активном ядре
        if (o.active) MoverCarryTick(eng, pawn, o);   // движущаяся опора под ногами везёт игрока (до расчёта цели tl)
        if (o.active) {   // 29.11 (поезда, лог 494–514 с: сдвиг 73–79 uu/тик у порога 0.75 м -> сброс ядра каждый тик, затем отрыв и падение): ядро едет с опорой, при прыжке с неё сохраняет скорость опоры (TdMove_Jump.uc:64-66)
            const bool carried = (moverCarry_[0] != 0.0 || moverCarry_[1] != 0.0 || moverCarry_[2] != 0.0) && !rideBase_;
            const DWORD nwc = GetTickCount();
            if (carried) {
                core_->carryFrame(moverCarry_[1] / 100.0, moverCarry_[2] / 100.0, -moverCarry_[0] / 100.0);
                const double dtc = moverCarryT_ ? std::max(0.004, std::min(0.1, (nwc - moverCarryT_) / 1000.0)) : 0.014;
                moverVel_[0] = moverCarry_[1] / 100.0 / dtc; moverVel_[1] = moverCarry_[2] / 100.0 / dtc; moverVel_[2] = -moverCarry_[0] / 100.0 / dtc; moverVelT_ = nwc;
                moverAirT_ = 0; moverVelDone_ = false;
            } else if (moverVelT_ && !o.grounded && nwc - moverVelT_ < 600 && !moverVelDone_) {
                // 29.11 (лог 21:09: grounded мигает каждый тик на поезде -> «отрыв» добавлял 40 м/с десятки раз, игрока швыряло): скорость опоры один раз и только после ≥120 мс непрерывного полёта
                if (!moverAirT_) moverAirT_ = nwc;
                else if (nwc - moverAirT_ >= 120) {
                    auto& lc = core_->loco; lc.vx += (float)moverVel_[0]; lc.vz += (float)moverVel_[2]; moverVelDone_ = true;
                    MevrGameLog("[mover] отрыв от опоры: добавлена скорость опоры (%.1f, %.1f) м/с", moverVel_[0], moverVel_[2]);
                }
            } else if (o.grounded) moverAirT_ = 0;
            moverCarryT_ = carried ? nwc : 0;
        }
        if (!wasSlopeSliding && core_->trv().slopeSlidingNow()) {
            MevrGameLog("[slope-slide] вход: нормаль.y=%.2f pos=(%.0f,%.0f,%.0f) v=%.2f",
                core_->trv().slideDbgNy, loc[0], loc[1], loc[2], std::hypot(o.vel.x, o.vel.z));
            {   // что об этом месте думает сама игра: флаг bUncontrolledSlide (ставится нативно по физ. материалу пола с bEnableUncontrolledSlide) и нормаль скольжения
                auto& rf = eng.refl(); const uint32_t tp = rf.FindClass("TdPawn"); uint32_t a = 0, m = 0; uint8_t bv = 0; float un[3] = {}; const int uo = tp ? rf.PropOffset(tp, "UncontrolledSlideNormal") : -1;
                const bool have = tp && rf.BoolLoc(pawn, tp, "bUncontrolledSlide", &a, &m) && a && eng.mem().Read(a, &bv, 1);
                if (uo >= 0) rf.ReadBytes(pawn + uo, un, 12);
                MevrGameLog("[slope-native] игра: bUncontrolledSlide=%s нормаль скольжения=(%.2f,%.2f,%.2f)", have ? ((bv & m) ? "1" : "0") : "не прочитано", un[0], un[1], un[2]); }
        }
        { static const bool enabled=GetEnvironmentVariableW(L"MEVR_AUTOPLAY_ROUTE_OBS",nullptr,0)>0; static mevr::AutoplayRouteBlock* block=nullptr; static uint64_t seq=0;
          if(enabled){if(!block){HANDLE h=CreateFileMappingA(INVALID_HANDLE_VALUE,nullptr,PAGE_READWRITE,0,(DWORD)sizeof(mevr::AutoplayRouteBlock),mevr::kAutoplayRouteMapping);if(h){const bool created=GetLastError()!=ERROR_ALREADY_EXISTS;block=(mevr::AutoplayRouteBlock*)MapViewOfFile(h,FILE_MAP_ALL_ACCESS,0,0,sizeof(mevr::AutoplayRouteBlock));if(block&&created)mevr::Init(block);}}if(block){mevr::AutoplayRouteObservation ro;ro.obs_seq=++seq;ro.game_tick=uint64_t(uint32_t(ticks));ro.pawn=pawn;ro.x=float(obs.x);ro.feet=float(obs.feet);ro.z=float(obs.z);ro.vx=float(obs.vx);ro.vy=float(obs.vy);ro.vz=float(obs.vz);ro.centerZ=loc[2]*.01f;ro.halfH=curHH_*.01f;ro.headingX=float(obs.hx);ro.headingZ=float(obs.hz);ro.headingValid=obs.headingValid?1:0;ro.phys=phys;ro.move=move;ro.valid=1;ro.gameplay=(!menuMap&&o.active)?1:0;ro.puppet=o.active?1:0;ro.reserved[0]=uint8_t(2u|unsigned(o.grounded));mevr::Write(block,ro,GetTickCount64());}}
        }
        // Bounded read-only witness: фактический pawn до step отдельно от цели ядра.
        { static const bool probe=GetEnvironmentVariableW(L"MEVR_AUTOPLAY_OBS",nullptr,0)>0;
          static uint64_t begin=0,last=0;static uint32_t seq=0,lastObsPawn=0;const uint64_t now=GetTickCount64();
          if(probe && !menuMap && o.active) {
              if(!begin)begin=now;
              if(now-begin<=600000 && (now-last>=50 || in.jump || m.jump_seq!=seq || pawn!=lastObsPawn)){last=now;seq=m.jump_seq;lastObsPawn=pawn;
                  MevrGameLog("[autoplay-obs] ms=%llu tick=%ld pawn=%08x actual=(%.4f,%.4f,%.4f) vel=(%.4f,%.4f,%.4f) phys=%u move=%u coreGround=%d jump=%d seq=%u targetY=%.4f centerZuu=%.4f halfHuu=%.4f",
                      (unsigned long long)now,ticks,pawn,obs.x,obs.feet,obs.z,obs.vx,obs.vy,obs.vz,
                      unsigned(phys),unsigned(move),int(o.grounded),int(in.jump),m.jump_seq,o.feet.y,double(loc[2]),double(curHH_));
              }
          }
        }
        PSeg("core-step");
        if (core_->zipRejHand >= 0 && core_->zipRejDist < 5.0) { static DWORD tz = 0; static int nzl = 0; const DWORD nz = GetTickCount(); if (nz - tz > (core_->zipRejDist < 3.0 ? 60u : 400u) && nzl < 400) { tz = nz; ++nzl;   // 13.11: рука с грипом рядом с тросом, но на трос не села — причина
            MevrGameLog("[zip-отказ] рука=%d до троса %.2f м (граница %.2f) рука над центром тела %.2f м (нужно >0.3) вдоль троса %.1f из %.1f м лицом·ход=%.2f причина=%d (1 далеко,2 рука низко,3 посадочная зона,4 лицом против хода,0 условия выполнены, сел бы)",
                core_->zipRejHand, core_->zipRejDist, core_->zipParams.grab, core_->zipRejHandDy, core_->zipRejZs, core_->zipLines.empty() ? 0.0 : core_->zipLines[0].length(), core_->zipRejDot, core_->zipRejWhy); } }
        {   // Свидетель события хвата (T-ABA0C438/T-ED8D7B94, 25.11, только чтение, <=24 строк за сессию): на фронте сырого грипа различает
            // (а) трос не зарегистрирован / (б) трос далеко/рука низко (числа ядра zipRej*) / (в) жест не дошёл до выбора.
            // Зонд только по явному MEVR_ZIPGRAB_TRACE=1 и только Tutorial_p/Stormdrain_p — пробы не тратятся вне жалобы.
            static const bool zipTraceOn = [] { const char* e = std::getenv("MEVR_ZIPGRAB_TRACE"); return e && e[0] == '1'; }();
            static int nWit = 0; static bool prevGrip[2] = {false, false};
            if (zipTraceOn && nWit < 24 && ((gripRaw[0] && !prevGrip[0]) || (gripRaw[1] && !prevGrip[1]))) {
                const std::string witMap = eng.MapRoot(pawn);
                for (int h = 0; mevr::ZipGrabTraceMap(witMap) && h < 2 && nWit < 24; ++h) {
                    if (!(gripRaw[h] && !prevGrip[h])) continue;
                    mevr::ZipGrabWitness w; w.hand = h; w.mapName = witMap.c_str();
                    w.handOk = in.handOk[h]; w.gripRaw = true; w.gripCore = in.grip[h];
                    w.zipEntered = o.zipEntered; w.ridingZip = o.zipActive; w.otherHold = o.swingActive || o.balActive; w.zipOff = core_->zipOff;
                    w.rejHand = core_->zipRejHand; w.rejWhy = core_->zipRejWhy; w.rejDist = core_->zipRejDist; w.rejZs = core_->zipRejZs; w.rejDy = core_->zipRejHandDy;
                    w.list = &core_->zipLines; w.grab = core_->zipParams.grab;
                    w.Run(); MevrGameLog("%s", w.detail.c_str()); ++nWit; } }
            prevGrip[0] = gripRaw[0]; prevGrip[1] = gripRaw[1]; }
        {   // Проба [speed-drop] (только чтение, 12.11): пик горизонтальной скорости за 0.4 с и падение >40% — с режимом Traversal, землёй, стиком и памятью бега. Нужна, чтобы по логу видеть, КАКОЙ механизм съел скорость (подкат, лестница, стена), а не гадать по [armlag].
            static double pk = 0, pkT = 0, lastLog = -9, tAcc = 0; tAcc += dt; const double sp = std::hypot(o.vel.x, o.vel.z);
            if (sp >= pk || tAcc - pkT > 0.4) { pk = sp; pkT = tAcc; }
            if (pk >= 4.5 && sp <= 0.6 * pk && tAcc - lastLog > 1.0) { lastLog = tAcc; const auto& lo = core_->loco;
                MevrGameLog("[speed-drop] %.1f -> %.1f м/с за %.2f с | режим=%d земля=%d climbing=%d slide=%d | стик=%.2f runS=%.2f mem=%.1f memT=%.2f boost=%d | поза: tucked=%d",
                    pk, sp, tAcc - pkT, (int)core_->trv().mode(), (int)o.grounded, (int)core_->trv().body.climbing, (int)core_->trv().slidingNow(), std::hypot((double)in.stickL[0], (double)in.stickL[1]), (double)lo.runS, (double)lo.mem, (double)lo.memT, (int)lo.boosting, (int)core_->trv().body.tucked);
                MevrGameLog("[speed-drop-witness] stick=(%.3f,%.3f) actual_pre=(%.3f,%.3f) core_post=(%.3f,%.3f) wall=%d wallAge=%.3f wallNormal=(%.1f,%.1f) owns=%d",
                    (double)in.stickL[0], (double)in.stickL[1], obs.vx, obs.vz, o.vel.x, o.vel.z, (int)core_->trv().groundBlocked(), core_->trv().sinceGroundBlock(), core_->trv().groundBlockNx(), core_->trv().groundBlockNz(), (int)core_->trv().ownsVelocity());
                if (runWitnessOn && !runWitnessLimited) MevrGameLog("[run-witness-drop] ms=%llu tick=%llu views_frame=%llu read_ok=%d have=%d peak=%.3f speed=%.3f elapsed=%.3f effective=(%.3f,%.3f) run=%.3f crouch=%d preScale=%.3f preOwns=%d preWall=%d actual_pre=(%.3f,%.3f) loco=(%.3f,%.3f) core_out=(%.3f,%.3f) postWall=%d postOwns=%d hh=%.3f r=%.3f",
                    (unsigned long long)runWitnessMs, (unsigned long long)ticks, (unsigned long long)runWitnessFrame, (int)runMailReadOk, (int)have, pk, sp, tAcc - pkT, (double)in.stickL[0], (double)in.stickL[1], (double)in.runIntensity, (int)in.crouchBtn, runPreScale, (int)runPreOwns, (int)runPreWall, obs.vx, obs.vz, (double)lo.vx, (double)lo.vz, o.vel.x, o.vel.z, (int)core_->trv().groundBlocked(), (int)core_->trv().ownsVelocity(), core_->trv().body.hh, core_->trv().body.r);
                pk = sp; pkT = tAcc; } }
        {   // Проба [run-stall] (30.11, только чтение): стик отклонён >0.6, на земле, скорость <0.8 м/с дольше 0.7 с — «не могу бегать». Пишет состояние ядра, чтобы по логу отделить упор/щель/присед/подкат/блок loco.
            static double stT = 0, lastSt = -9, tAccS = 0; tAccS += dt; const double smag = std::hypot((double)in.stickL[0], (double)in.stickL[1]), spS = std::hypot(o.vel.x, o.vel.z);
            if (o.active && o.grounded && smag > 0.6 && spS < 0.8 && !core_->trv().body.climbing) stT += dt; else stT = 0;
            if (stT > 0.7 && tAccS - lastSt > 2.0) { lastSt = tAccS; const auto& lo = core_->loco; const auto& bd = core_->trv().body;
                MevrGameLog("[run-stall] стик=%.2f v=%.2f %.1f с | режим=%d slide=%d tucked=%d hh=%.2f r=%.2f | runS=%.2f mem=%.1f memT=%.2f boost=%d | клин=%d челнок=%d",
                    smag, spS, stT, (int)core_->trv().mode(), (int)core_->trv().slidingNow(), (int)bd.tucked, (double)bd.hh, (double)bd.r, (double)lo.runS, (double)lo.mem, (double)lo.memT, (int)lo.boosting, (int)core_->trv().wedgeRelief, core_->trv().shuttleBlocks()); } }
        {   // Проба [челнок] (T-4EF43132, 19.11): чередующиеся упоры в противоположные стены — «пинг-понг» из фидбека 16.11; каждое событие в лог.
            static int lastShuttle = 0; const int sh = core_->trv().shuttleBlocks();
            if (sh > lastShuttle) MevrGameLog("[челнок] упор в противоположную стену вскоре после предыдущей (№%d) | v=%.1f земля=%d режим=%d", sh, (double)std::hypot(o.vel.x, o.vel.z), (int)o.grounded, (int)core_->trv().mode());
            lastShuttle = sh; }
        tutorialTrace_.Vr(o.active,core_->trv().slidingNow(),core_->trv().body.tucked,o.grounded,uint64_t(ticks));
        if (o.swingReleased) swFlyT_ = 3.0; else if (o.grounded || tutActive_ != 35) swFlyT_ = 0; else swFlyT_ = std::max(0.0, swFlyT_ - dt);   // полёт после перекладины: CP135/138 (MOVE_None) надо коснуться в воздухе под подменой, иначе MOVE_Walking их сбрасывает
        tutorialTouch_.Vr(o.active,core_->trv().slidingNow(),o.grounded,core_->trv().body.climbing||core_->trv().body.tucked,(core_->trv().mode()==trav::Traversal::Mode::WallRun||(tutActive_==8&&!o.grounded&&std::hypot(core_->trv().body.vx,core_->trv().body.vz)>=4.0)),o.swingActive||o.swingNear||swFlyT_>0,(core_->trv().body.climbing&&(tutActive_==12||tutActive_==15||tutActive_==35))||(core_->trv().body.tucked&&!o.grounded&&tutActive_==37),o.zipActive,o.grounded&&tutActive_==34,!o.grounded&&tutActive_==23);
        BalanceDrive(eng, pawn, o, m.in); PSeg("Balance");
        SwingDrive(eng, pawn, o); PSeg("Swing");
        ZipDrive(eng, pawn, o); PSeg("Zip"); ZipProbe(in, o);
        LedgeDrive(eng, pawn); PSeg("Ledge");
        WireDrive(eng, pawn, o); PSeg("Wire");
        tutorialTrace_.Drive(); PSeg("trace-Drive");
        if (!o.active) { IkRelease(eng, pawn, "ядро неактивно"); return; }
        float tl[3] = {(float)(-o.feet.z * 100.0), (float)(o.feet.x * 100.0), (float)(o.cy * 100.0)};   // центр цилиндра = центр капсулы
        if (moverCarry_[0] != 0.0 || moverCarry_[1] != 0.0 || moverCarry_[2] != 0.0) { tl[0] += (float)moverCarry_[0]; tl[1] += (float)moverCarry_[1]; tl[2] += (float)moverCarry_[2]; }   // едет опора под ногами
        {   // Отодвигание головы от стены (22.11, Burst): сфера головы по трассам ME, смещение копится и уходит в цель pawn (без телепорта).
            const DWORD nhp = GetTickCount(); if (nhp - headFileT_ > 100) { headFileT_ = nhp; headFileOff_ = FileExists(L"\\MeVR\\headpush.off"); }
            const auto& lp = core_->loco.p;
            const double ch = std::cos(o.yaw), sh = std::sin(o.yaw);
            const trav::V3 rigHead{o.rigOrigin.x + in.head.p.x * ch - in.head.p.z * sh, o.rigOrigin.y + in.head.p.y, o.rigOrigin.z + in.head.p.x * sh + in.head.p.z * ch};
            const trav::V3 rawHead{rigHead.x - appliedHeadOff_.x, rigHead.y - appliedHeadOff_.y, rigHead.z - appliedHeadOff_.z};   // голова без уже применённой добавки
            mevr::HeadWallIn hi; hi.prevHead = headW_; hi.head = rawHead; hi.havePrev = haveHeadW_; hi.dt = dt;
            hi.r = lp.headPushR; hi.returnSpeed = lp.headReturn; hi.leanDepth = lp.headLeanDepth; hi.grounded = o.grounded;
            hi.enable = lp.headPush > 0.5f && !headFileOff_;   // файл-выключатель действует сразу
            hi.ownsVelocity = core_->trv().body.climbing || o.zipActive || o.swingActive || o.balActive;   // у стены висим — норма
            const mevr::HeadWallOut ho = headWall_.Step(hi, &tr_);
            headW_ = rawHead; haveHeadW_ = true;
            const trav::V3 dOff{ho.off.x - appliedHeadOff_.x, ho.off.y - appliedHeadOff_.y, ho.off.z - appliedHeadOff_.z};
            tl[0] += (float)(-dOff.z * 100.0); tl[1] += (float)(dOff.x * 100.0); tl[2] += (float)(dOff.y * 100.0);   // мир→UE: x=-z, y=x
            appliedHeadOff_ = ho.off;
            { static DWORD thp = 0; const DWORD nowp = GetTickCount();
              if ((ho.hit || ho.leanAllowed || std::hypot(ho.off.x, ho.off.z) > 0.005) && nowp - thp > 500) { thp = nowp;
                  MevrGameLog("[headpush] глубина=%.2f м нормаль=(%.2f,%.2f,%.2f) смещение=(%.2f,%.2f,%.2f) м наклон=%d owns=%d вкл=%d", ho.depth, ho.n.x, ho.n.y, ho.n.z, ho.off.x, ho.off.y, ho.off.z, (int)ho.leanAllowed, (int)hi.ownsVelocity, (int)hi.enable); } }
            {   // границы застреваний: тело стоит при ненулевом стике — ТОЛЬКО лог, движение не правим до репро
              const bool stickOn = std::hypot((double)in.stickL[0], (double)in.stickL[1]) > 0.5;
              const double mx = obs.x - stuckX_, mz = obs.z - stuckZ_;
              if (!haveStuckRef_ || std::sqrt(mx * mx + mz * mz) > 0.03) { stuckX_ = (float)obs.x; stuckZ_ = (float)obs.z; haveStuckRef_ = true; stuckTicks_ = 0; }
              else if (stickOn && driving_) { if (++stuckTicks_ == 72) { const DWORD nows = GetTickCount(); if (nows - stuckLogT_ > 2000) { stuckLogT_ = nows;
                  MevrGameLog("[headpush] тело не двигается %.1f с при стике=%.2f: pawn=(%.0f,%.0f,%.0f) режим=%d стик уже жмут — ждём репро", stuckTicks_ / 72.0, std::hypot((double)in.stickL[0], (double)in.stickL[1]), loc[0], loc[1], loc[2], (int)core_->trv().mode()); } } }
              else stuckTicks_ = 0;
            }
        }
        UpdateBodyScale(in); meshHang_ = o.zipActive || o.swingActive; zipNow_ = o.zipActive; ApplyMeshBack(eng, pawn, true);   // трос/перекладина: капсула сжата у рук, ноги НЕ пристёгиваем к её низу (иначе меш на ~50 uu выше и ноги в камере)
        for (int k = 0; k < 3; ++k) { sTlPrev_[k] = sTl_[k]; sTl_[k] = tl[k]; }   // цель центра pawn этого и прошлого тика — для замера отставания LocalToWorld меша
        {   // проба вентиляции (только чтение): капсула сжата на земле — сколько места над ней, встал бы полный рост, где глаз относительно ног и что даёт стик
            static DWORD tvt = 0; const DWORD nvt = GetTickCount();
            const bool ventStuckLike = std::hypot((double)in.stickL[0], (double)in.stickL[1]) > 0.5 && std::hypot(o.vel.x, o.vel.z) < 0.3;   // стик жмут, а тело стоит — пишем чаще (разбор «застрял в вентиляции»)
            if (o.grounded && nvt - tvt > (ventStuckLike ? 100u : 500u)) { const auto vi = core_->trv().ventInfo(); if (vi.compressed || vi.gapUp < 0.45) { tvt = nvt;
                MevrGameLog("[vent] hh=%.0f см места над капсулой=%.2f м стоя помещается=%d | глаз над ногами=%.0f см | стик=%.2f скорость=%.1f м/с режим=%d | r=%.2f зазор по осям x-/x+/z-/z+: %.2f/%.2f/%.2f/%.2f м", vi.hh * 100.0, vi.gapUp, (int)vi.standFits, (o.rigOrigin.y + in.head.p.y) * 100.0 - ((double)tl[2] - curHH_), std::hypot((double)in.stickL[0], (double)in.stickL[1]), std::hypot(o.vel.x, o.vel.z), (int)core_->trv().mode(), vi.r, vi.gx0, vi.gx1, vi.gz0, vi.gz1); } }
        }
        {   // 29.11 автовыход из зажима: после клаймба капсула оказывается вплотную к геометрии (зазор над головой и со всех 4 сторон 0, стик жмут, скорость 0).
            // Запоминаем последнее надёжное место (стоял в полный рост на земле); при зажиме >1 с возвращаем туда.
            static double sx = 0, sy = 0, sz = 0; static bool haveSafe = false; static DWORD tSafe = 0, tChk = 0, tCool = 0; static int nEmb = 0;
            const DWORD nw2 = GetTickCount(); auto& tb = core_->trv().body; const double spd = std::hypot(o.vel.x, o.vel.z);
            if (o.grounded && tb.hh >= core_->trv().params().standHH - 1e-6 && !tb.climbing && !o.zipActive && !o.swingActive && nw2 - tSafe > 300) { tSafe = nw2; sx = o.feet.x; sy = o.feet.y; sz = o.feet.z; haveSafe = true; }
            const bool stickPush = std::hypot((double)in.stickL[0], (double)in.stickL[1]) > 0.5;
            if (driving_ && stickPush && spd < 0.3 && nw2 - tChk > 100 && nw2 > tCool) { tChk = nw2; const auto vi = core_->trv().ventInfo();
                const bool emb = vi.gapUp < 0.03 && vi.gx0 < 0.03 && vi.gx1 < 0.03 && vi.gz0 < 0.03 && vi.gz1 < 0.03 && !vi.standFits;
                nEmb = emb ? nEmb + 1 : 0;
                if (nEmb >= 10) { nEmb = 0;
                    if (haveSafe && std::hypot(sx - o.feet.x, sz - o.feet.z) + std::fabs(sy - o.feet.y) > 0.3) { core_->relocate(sx, sy, sz); tCool = nw2 + 3000;
                        MevrGameLog("[unstick] зажат в геометрии >1 с (зазоры вверх/по осям 0, hh=%.0f см): возвращён на последнее надёжное место (%.2f,%.2f,%.2f) из (%.2f,%.2f,%.2f)", vi.hh * 100.0, sx, sy, sz, o.feet.x, o.feet.y, o.feet.z); }
                    else { tCool = nw2 + 3000; MevrGameLog("[unstick] зажат в геометрии, надёжного места нет (hh=%.0f см) — ничего не делаю", vi.hh * 100.0); } } }
            else if (!stickPush || spd >= 0.3) nEmb = 0;
        }
        {   // [ventray] (только чтение, MEVR_VENTRAY=1): стоим на земле, стик жмут, скорость ~0 - вертикальные лучи 3x3 вверх/вниз от капсулы, "внутри ли геометрии", разница ядро/движок; не более 150 строк
            static const bool vr = std::getenv("MEVR_VENTRAY") != nullptr; static DWORD tvr = 0; static int nvr = 0; const DWORD nvr2 = GetTickCount();
            const bool stuck = std::hypot((double)in.stickL[0], (double)in.stickL[1]) > 0.5 && std::hypot(o.vel.x, o.vel.z) < 0.3;
            if (vr && nvr < 150 && o.grounded && stuck && nvr2 - tvr > 500) { tvr = nvr2; ++nvr; const auto rr = core_->trv().ventRays(); const auto& bd = core_->trv().body;
                MevrGameLog("[ventray] ядро x=%.3f c=%.3f z=%.3f hh=%.2f r=%.2f | внутри=%d стоя(R)=%d | pawn движка=(%.0f,%.0f,%.0f) цель ядра=(%.0f,%.0f,%.0f) расхождение=%.1f см", bd.x, bd.c, bd.z, bd.hh, bd.r, (int)rr.inside, (int)rr.fitsStandR, loc[0], loc[1], loc[2], tl[0], tl[1], tl[2], std::sqrt((loc[0] - tl[0]) * (loc[0] - tl[0]) + (loc[1] - tl[1]) * (loc[1] - tl[1]) + (loc[2] - tl[2]) * (loc[2] - tl[2])));
                MevrGameLog("[ventray] шаг=%.2f м; вверх (x-: z-,z0,z+ | x0 | x+): %.2f %.2f %.2f | %.2f %.2f %.2f | %.2f %.2f %.2f; вниз: %.2f %.2f %.2f | %.2f %.2f %.2f | %.2f %.2f %.2f", rr.d, rr.up[0], rr.up[1], rr.up[2], rr.up[3], rr.up[4], rr.up[5], rr.up[6], rr.up[7], rr.up[8], rr.dn[0], rr.dn[1], rr.dn[2], rr.dn[3], rr.dn[4], rr.dn[5], rr.dn[6], rr.dn[7], rr.dn[8]); } }
        {   // проба [bal-entry] (только чтение): рядом с балкой, но вне её зоны входа — какое из условий Inside не выполнено (жалоба: запрыгнуть сбоку почти невозможно)
            static DWORD tbe = 0; const DWORD nbe = GetTickCount(); const auto& rl = core_->rail;
            if (rl.set && nbe - tbe > 400) { auto& bd = core_->trv().body; const double feet = bd.c - bd.hh, al = rl.Along(bd.x, bd.z), lt = rl.Lat(bd.x, bd.z), dy = feet - rl.topY;
                if (std::fabs(lt) < 2.5 && al > rl.s0 - 1.5 && al < rl.s1 + 1.5 && std::fabs(dy) < 1.8 && !rl.Inside(bd.x, bd.z, feet)) { tbe = nbe;
                    MevrGameLog("[bal-entry] вне зоны балки: вдоль=%.2f (зона %.2f..%.2f) бок=%.2f (макс %.2f) ноги-верх=%.2f (допуск %.2f) земля=%d vy=%.1f капсула hh=%.2f r=%.2f", al, rl.s0, rl.s1, lt, rl.latMax, dy, rl.yTol, (int)o.grounded, bd.vy, bd.hh, bd.r); } } }
        {   // замер (только чтение): живые числа движения ME — гравитация, прыжок, скорость, разгон; раз на пешку
            static uint32_t lastMp = 0;
            if (pawn != lastMp) { lastMp = pawn; auto& rf3 = eng.refl(); const uint32_t pc = rf3.ClassOf(pawn);
                auto rdF = [&](uint32_t obj, const char* prop, double* out) { const int off = obj ? rf3.PropOffset(rf3.ClassOf(obj), prop) : -1; float v = 0; if (off < 0 || !eng.mem().Read(obj + off, &v, 4)) return false; *out = v; return true; };
                double gz = 0, jz = 0, gs = 0, ar = 0, ac = 0, ms = 0, wg = 0; uint32_t pv = 0, wi = 0;
                const int opv = pc ? rf3.PropOffset(pc, "PhysicsVolume") : -1; if (opv >= 0) rf3.U32(pawn + opv, &pv);
                const int owi = pc ? rf3.PropOffset(pc, "WorldInfo") : -1; if (owi >= 0) rf3.U32(pawn + owi, &wi);
                const bool a = rdF(pv, "GravityZ", &gz), b = rdF(pawn, "JumpZ", &jz), c = rdF(pawn, "GroundSpeed", &gs), d = rdF(pawn, "AccelRate", &ar), e = rdF(pawn, "AirControl", &ac), f = rdF(pawn, "MaxStepHeight", &ms), g = rdF(wi, "WorldGravityZ", &wg);
                MevrGameLog("[meparams] volume.GravityZ=%.1f(%d) WorldGravityZ=%.1f(%d) JumpZ=%.1f(%d) GroundSpeed=%.1f(%d) AccelRate=%.1f(%d) AirControl=%.3f(%d) MaxStepHeight=%.1f(%d) | высота прыжка JumpZ^2/2g=%.0f uu", gz, (int)a, wg, (int)g, jz, (int)b, gs, (int)c, ar, (int)d, ac, (int)e, ms, (int)f, (gz != 0 ? jz * jz / (2.0 * std::fabs(gz)) : (wg != 0 ? jz * jz / (2.0 * std::fabs(wg)) : 0.0))); } }
        {   // замер (только чтение): где тело относительно головы при сжатии цилиндра (хват/подкат/присед) — «улёт тела вверх»
            static DWORD tbf = 0; const DWORD nbf = GetTickCount();
            if ((curHH_ < 60.0 || o.grounded) && nbf - tbf > (curHH_ < 60.0 ? 400 : 1000) && oMesh_ >= 0 && sOffL2W_ >= 0) { tbf = nbf; uint32_t mesh = 0; float mt[16] = {}; auto& rf2 = eng.refl();
                if (rf2.U32(pawn + oMesh_, &mesh) && mesh && rf2.ReadBytes(mesh + sOffL2W_, mt, 64)) {
                    const double headZ = (o.rigOrigin.y + in.head.p.y) * 100.0;   // глаз в мире UE, см
                    MevrGameLog("[bodyfly] hh=%.0f режим=%d земля=%d | глаз.z=%.0f центр pawn.z=%.0f низ капсулы=%.0f меш.T.z=%.0f (меш-низ=%.0f) глаз-низ=%.0f | масштаб=%.2f", curHH_, (int)core_->trv().mode(), (int)o.grounded, headZ, (double)tl[2], (double)tl[2] - curHH_, (double)mt[14], (double)mt[14] - ((double)tl[2] - curHH_), headZ - ((double)tl[2] - curHH_), bodyScale_);
                    if (sOffSB_ >= 0) { uint32_t dat = 0, num = 0; rf2.U32(mesh + sOffSB_, &dat); rf2.U32(mesh + sOffSB_ + 4, &num);   // самая низкая кость в мире относительно низа капсулы (пол): ноги в полу => отрицательно
                        if (dat && num > 0 && num <= 256) { std::vector<float> sb(num * 16); if (rf2.ReadBytes(dat, sb.data(), num * 64)) { double mn = 1e9; uint32_t mi = 0; double z0 = 0;
                            for (uint32_t b = 0; b < num; ++b) { const float* f = &sb[b * 16]; const double wz = f[12] * mt[2] + f[13] * mt[6] + f[14] * mt[10] + mt[14]; if (b == 0) z0 = wz; if (wz < mn) { mn = wz; mi = b; } }
                            MevrGameLog("[feet] самая низкая кость #%u из %u: %.1f uu от низа капсулы (корень #0: %.1f) | режим=%d земля=%d hh=%.0f", mi, num, mn - ((double)tl[2] - curHH_), z0 - ((double)tl[2] - curHH_), (int)core_->trv().mode(), (int)o.grounded, curHH_); } } } } }
        }
        // Жест «часы» убран (случайно открывал задачи миссии): экран задач — кнопкой в меню паузы (tut.obj)
        PSeg("mesh-замеры");
        PoseHookTick(eng, pawn); PSeg("PoseHook");
        HandIk(eng,pawn); PSeg("HandIk");
        ApplyCylinder(eng, pawn, o.r * 100.0, o.hh * 100.0); PSeg("Cylinder");   // Location после смены размера выставит перенос на цель ниже
        // Рывок цели, не объяснимый скоростью тела (выход из стены при вставании, смена профиля, быстрое падение выше потолка скорости Flying), —
        // не гоним pawn скоростью в геометрию (ME отвечает Stumble): переносим на цель и дальше ведём скоростью Traversal.
        // Ступенька (Traversal поднял капсулу за один шаг): диагональная скорость цепляет кромку цилиндром ME, поэтому сперва поднимаем pawn вертикально на высоту
        // ступеньки (поверх кромки места достаточно: капсулу на цели проверил Traversal), а дальше горизонталь идёт скоростью.
        { const double dzu = (tl[2] - loc[2]) - o.vel.y * 100.0 * dt;
          if (o.grounded && dzu > 1.5 && dzu <= 60.0) {
              const float nl[3] = {loc[0], loc[1], loc[2] + (float)dzu};
              eng.mem().Write(pawn + eng.locOffset(), nl, 12); loc[2] = nl[2]; ++stepUps_;
              static DWORD tsu = 0; if (GetTickCount() - tsu > 500) { tsu = GetTickCount(); MevrGameLog("[puppet] ступенька: pawn поднят на %.1f uu (всего %ld)", dzu, stepUps_); } } }
        { const double ex = -o.vel.z * 100.0 * dt, ey = o.vel.x * 100.0 * dt, ez = o.vel.y * 100.0 * dt;
          const double dx = (tl[0] - loc[0]) - ex, dy = (tl[1] - loc[1]) - ey, dz = (tl[2] - loc[2]) - ez;
          if (std::sqrt(dx * dx + dy * dy + dz * dz) > 10.0) {
              const float nl[3] = {tl[0] - (float)ex, tl[1] - (float)ey, tl[2] - (float)ez};
              eng.mem().Write(pawn + eng.locOffset(), nl, 12); loc[0] = nl[0]; loc[1] = nl[1]; loc[2] = nl[2]; ++snaps; static DWORD tsn = 0; if (GetTickCount() - tsn > 250) { tsn = GetTickCount(); MevrGameLog("[puppet] перенос pawn на цель: рывок %.0f uu (режим=%d)", std::sqrt(dx * dx + dy * dy + dz * dz), (int)core_->trv().mode()); } } }
        const float v[3] = {(float)((tl[0] - loc[0]) / dt), (float)((tl[1] - loc[1]) / dt), (float)((tl[2] - loc[2]) / dt)};
        if (!driving_) { eng.WritePhysics(pawn, 4); driving_ = true; takeT_ = GetTickCount(); recTake_ = true; recWinT_ = takeT_; haveWroteYaw_ = false; takeWalk_ = (phys == 1); everGrounded_ = false; { int32_t hp = 0; if (eng.hpOffset() >= 0) eng.refl().ReadBytes(pawn + eng.hpOffset(), &hp, 4); MevrGameLog("[puppet] управление взято: pos=(%.0f,%.0f,%.0f) Health=%d", loc[0], loc[1], loc[2], hp); }
            if (SpawnYawTraceEnabled()) {
                SpawnYawTrace(eng, pawn, "takeover");
                CtrlEdgeTrace("takeover", m.gameplay, phys, move, nativeMove);
            }
        }
        else if (phys != 4) eng.WritePhysics(pawn, 4);   // игра вернула физику — отбираем
        { const double jump3 = std::sqrt(double(tl[0] - loc[0]) * (tl[0] - loc[0]) + double(tl[1] - loc[1]) * (tl[1] - loc[1]) + double(tl[2] - loc[2]) * (tl[2] - loc[2]));
          if (jump3 > 15.0) MevrGameLog("[puppet] скачок цели %.0f uu за тик (dt=%.3f): режим=%d dz=%.0f земля=%d", jump3, dt, (int)core_->trv().mode(), tl[2] - loc[2], (int)o.grounded); }
        ring_[ringN_++ % 10] = {{loc[0], loc[1], loc[2]}, {vel[0], vel[1], vel[2]}, {tl[0], tl[1], tl[2]}, (float)curHH_, (int)o.grounded, (int)core_->trv().mode()};
        PSeg("до-WriteVel"); const bool runWriteOk = eng.WriteVelocity(pawn, v); PSeg("WriteVel");
        if (runWitnessSample) MevrGameLog("[run-witness-write] ms=%llu tick=%llu views_frame=%llu requested_ue=(%.2f,%.2f,%.2f) target_ue=(%.2f,%.2f,%.2f) ok=%d",
            (unsigned long long)runWitnessMs, (unsigned long long)ticks, (unsigned long long)runWitnessFrame, (double)v[0], (double)v[1], (double)v[2], (double)tl[0], (double)tl[1], (double)tl[2], (int)runWriteOk);
        {   // страховка от падения в пустоту (нет геометрии под ногами): глубже 45 м ниже последней опоры — возвращаем на неё
            auto& bd = core_->trv().body; const double feet = bd.c - bd.hh;
            if (o.grounded) everGrounded_ = true;
            else if (!everGrounded_ && !haveSafe_ && GetTickCount() - takeT_ > (takeWalk_ ? 250u : 1500u)) { const float rl[3] = {loc[0], loc[1], loc[2]}; uint8_t rp = 4; Release(eng, pawn, rp, rl, "под ногами нет опоры сразу после взятия — отдаём игре"); stableSince_ = 0; return; }
            if (o.grounded) killTried_ = false;
            if (o.grounded && !bd.climbing) { safeX_ = bd.x; safeY_ = feet; safeZ_ = bd.z; haveSafe_ = true; }
            else if (haveSafe_ && feet < safeY_ - 45.0) {
                mevr::VoidFallIn vi; vi.belowSafeM = safeY_ - feet; vi.fallHeightUu = haveGroundZ_ ? fallFromZ_ - tl[2] : 0.0; vi.zipFall = zipFall_; vi.killReady = fallDmg_ && haveGroundZ_;
                vi.killTried = killTried_; vi.killWaitExpired = killTried_ && GetTickCount() - killT_ > 6000;
                switch (mevr::DecideVoidFall(vi)) {
                case mevr::VoidFallAction::Kill: {   // смертельная высота (>= 10 м): штатная смерть ME, а не телепорт — она сама затемняет экран и возвращает на чекпоинт
                    killTried_ = true; killT_ = GetTickCount();
                    eng.WriteEnterFallingHeight(pawn, fallFromZ_); CallLanded(eng, pawn);
                    int32_t hp = 0; if (eng.hpOffset() >= 0) eng.refl().ReadBytes(pawn + eng.hpOffset(), &hp, 4);
                    MevrGameLog("[checkpoint] падение %.0f uu без опоры — запрошена штатная смерть (Landed), Health=%d; телепорт на опору отменён", vi.fallHeightUu, hp);
                    break; }
                case mevr::VoidFallAction::Teleport:
                    core_->trv().teleport(safeX_, safeY_ + 0.1, safeZ_); haveGroundZ_ = false; killTried_ = false; MevrGameLog("[puppet] провал в пустоту (%.0f м ниже опоры) — возврат на последнюю опору (%.1f,%.1f,%.1f)", safeY_ - feet, safeX_, safeY_, safeZ_); HapticOut::Fire(3, 0.6f, 120.f); break;
                default: break; }
            }
        }
        if (o.grounded || core_->trv().body.climbing) { fallFromZ_ = haveGroundZ_ ? groundZ_ : tl[2]; eng.WriteEnterFallingHeight(pawn, tl[2]); groundZ_ = tl[2]; haveGroundZ_ = true; }
        if (o.zipActive || o.zipReleased) zipFall_ = true;   // нативный TdMove_ZipLine.StopMove ставит EnterFallingHeight=80: после троса урона от падения нет (срыв посреди троса тоже)
        // высота начала падения = последняя опора (хват за уступ тоже опора: падение обнуляется); урон от посадки считает сама ME
        if (!menuMap) menuYawSet_ = false;
        else if (!menuYawSet_) { menuYaw_ = (float)std::atan2(o.fwdX, -o.fwdZ); menuYawSet_ = true; }   // главное меню: курс игры выставляется один раз (поворот к плашке), дальше за головой не ходит
        {   // 08.12 (пользователь: «при появлении в меню сбрасывать моё положение, чтобы я смотрел в правильную сторону»): через 1.5 с после входа
            // на карту меню — тот же рецентр, что после катсцены: хост берёт текущий курс головы за «вперёд», курс — камеры матине (CameraCache).
            const uint64_t nm = GetTickCount64();
            if (!menuMap) { menuEnterMs_ = 0; menuRecDone_ = false; }
            else if (!menuEnterMs_) menuEnterMs_ = nm;
            else if (!menuRecDone_ && nm - menuEnterMs_ >= 1500) {
                menuRecDone_ = true; auto& rf = eng.refl();
                static const int oPCm = rf.PropOffset(rf.FindClass("PlayerController"), "PlayerCamera"), oCCm = rf.PropOffset(rf.FindClass("Camera"), "CameraCache");
                int32_t cr[3] = {}; uint32_t pcam = 0; const uint32_t ctlr = eng.ctrl();
                if (ctlr && oPCm >= 0 && oCCm >= 0 && rf.U32(ctlr + oPCm, &pcam) && pcam && rf.ReadBytes(pcam + oCCm + 16, cr, 12)) {
                    const float yawRad = (float)((int16_t)(cr[1] & 0xFFFF)) * 6.2831853f / 65536.f;
                    mevr_game::g_recenterYaw.store(-yawRad); mevr_game::g_recenterSeq.fetch_add(1);
                    MevrGameLog("[recenter] вход в главное меню: взгляд на курс камеры меню %.1f град", yawRad * 57.2958);
                } else MevrGameLog("[recenter] вход в главное меню: камера не прочитана, рецентр пропущен");
            }
        }
        {   // 28.11 (видео 16:56): игра сама повернула контроллер (окно захвата катсцены -94 -> 30 град, возрождение, «запустить главу») — читаем курс ДО своей записи и просим хост довернуть взгляд игрока
            int32_t crr[3] = {};
            if (!menuMap && eng.ReadControllerRot(crr)) {
                const float curRad = (float)((int16_t)(crr[1] & 0xFFFF)) * 6.2831853f / 65536.f; const DWORD nwr = GetTickCount();
                const bool jumped = haveWroteYaw_ && std::fabs(std::remainder(curRad - lastWroteYaw_, 6.2831853f)) > 0.35f;
                if (recTake_ || (jumped && (nwr - recWinT_ < 1500) && nwr - recLastT_ > 1500)) {
                    recTake_ = false; recLastT_ = nwr; lastWroteYaw_ = curRad; haveWroteYaw_ = true; mevr_game::g_recenterYaw.store(-curRad); mevr_game::g_recenterSeq.fetch_add(1); recSkipUntil_ = nwr + 500;
                    MevrGameLog("[recenter] игра повернула контроллер: %.1f град (наш прошлый курс %.1f град, скачок=%d) -> хосту доворот взгляда, запись курса пропущена 0.5 с", curRad * 57.2958, haveWroteYaw_ ? lastWroteYaw_ * 57.2958 : 0.0, int(jumped));
                }
            }
        }
        if (menuMap || GetTickCount() >= recSkipUntil_) { const float wy = menuMap ? menuYaw_ : (float)std::atan2(o.fwdX, -o.fwdZ); eng.WriteControllerYaw(wy); lastWroteYaw_ = wy; haveWroteYaw_ = true; }
        { const mevr::Vec3 hf = mevr::Rotate(in.head.q, mevr::Vec3{0, 0, -1});   // взгляд головы (STAGE, y вверх): наклон для отсечения объектов
          const float pd = std::asin(std::fmax(-1.f, std::fmin(1.f, hf.y))) * 57.2957795f;
          eng.SetControllerPitchDeg(menuMap ? 0.f : pd);
          static DWORD tpc = 0; if (pd < -35.f && GetTickCount() - tpc > 1000) { tpc = GetTickCount(); MevrGameLog("[puppet] взгляд вниз: тангаж=%.0f° голова.y=%.2f м pawn=(%.0f,%.0f,%.0f) земля=%d (для разбора куллинга объектов внизу)", pd, (double)in.head.p.y, loc[0], loc[1], loc[2], (int)o.grounded);
            int32_t cr[3] = {}; if (eng.ReadControllerRot(cr)) { const double pr = (int16_t)(cr[0] & 0xFFFF) * 360.0 / 65536.0; MevrGameLog("[cullpitch] записали %.1f°, в контроллере сейчас %.1f° (расхождение %.1f°) | слайд по склону=%d режим=%d", (double)pd, pr, pr - (double)pd, (int)core_->trv().slopeSlidingNow(), (int)core_->trv().mode()); } } }
        ++driven; seenDrive_ = true; lastGrounded_ = o.grounded;
        sFpMode_ = int(core_->trv().mode()); sFpGround_ = o.grounded ? 1 : 0; sFpSpeed_ = float(std::hypot(o.vel.x, o.vel.z));
        {   // [clock]: реальные часы раз в 5 с — чтобы привязывать лог к видео (имя файла видео = время старта записи)
            static DWORD tclk = 0; const DWORD nc = GetTickCount();
            if (nc - tclk > 5000) { tclk = nc; SYSTEMTIME st; GetLocalTime(&st); MevrGameLog("[clock] %04d-%02d-%02d %02d:%02d:%02d.%03d", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond, st.wMilliseconds); } }
        PSeg("страховка-контроллер");
        {   // проба [animstate] (только чтение): какие состояния анимации пишет/держит сам pawn под нашим управлением; лог при смене или раз в 3 с
            auto& rf = eng.refl(); static int oMv = -2, oAn, oWk; static uint8_t pMv = 255, pAn = 255, pWk = 255; static DWORD tA = 0;
            if (oMv == -2) { const uint32_t tp = rf.FindClass("TdPawn"); oMv = tp ? rf.PropOffset(tp, "MovementState") : -1; oAn = tp ? rf.PropOffset(tp, "AnimationMovementState") : -1; oWk = tp ? rf.PropOffset(tp, "CurrentWalkingState") : -1;
                MevrGameLog("[animstate] смещения: MovementState@%d AnimationMovementState@%d CurrentWalkingState@%d", oMv, oAn, oWk); }
            uint8_t mv = 255, an = 255, wk = 255; if (oMv >= 0) rf.ReadBytes(pawn + oMv, &mv, 1); if (oAn >= 0) rf.ReadBytes(pawn + oAn, &an, 1); if (oWk >= 0) rf.ReadBytes(pawn + oWk, &wk, 1);
            static int pCine = -2; int cine = -1;   // C4: родной признак катсцены PlayerController.bCinematicMode (1/0, -1 нет данных) - для сверки с признаком по FOV; в логе только дописывается
            { const int oCt = rf.PropOffset(rf.FindClass("Pawn"), "Controller"); uint32_t ct = 0; uint32_t ca = 0, cm = 0, cb = 0; if (oCt >= 0 && rf.U32(pawn + oCt, &ct) && ct && rf.BoolLoc(ct, rf.ClassOf(ct), "bCinematicMode", &ca, &cm) && ca && eng.mem().Read(ca, &cb, 1)) cine = (cb & cm) ? 1 : 0; }
            if ((mv != pMv || an != pAn || wk != pWk || cine != pCine || GetTickCount() - tA > 3000) && GetTickCount() - tA > 150) { tA = GetTickCount(); pMv = mv; pAn = an; pWk = wk; pCine = cine;
                MevrGameLog("[animstate] MovementState=%u AnimationMovementState=%u WalkingState=%u | наш режим=%d grounded=%d v=%.1f cine=%d", mv, an, wk, int(core_->trv().mode()), o.grounded ? 1 : 0, std::hypot(o.vel.x, o.vel.z), cine); } }
        if (fnStep_) { // скорость по фактическому смещению ног (учитывает и шаги по комнате, которые Traversal-скорость не содержит), сглаженная ~0.15 с
          const double mv = stepHave_ ? std::hypot(o.feet.x - stepPx_, o.feet.z - stepPz_) / std::max(dt, 1e-4) : 0.0; stepPx_ = o.feet.x; stepPz_ = o.feet.z; stepHave_ = true;
          stepSp_ += (std::min(mv, 12.0) - stepSp_) * std::min(1.0, dt / 0.15);
          const int ft = steps_.stepFoot(o.grounded && core_->trv().mode() != trav::Traversal::Mode::Slide, std::max(stepSp_, std::hypot(o.vel.x, o.vel.z)), dt); if (ft) CallStep(eng, pawn, ft); }
        { const double ex = std::hypot(obs.x - o.feet.x, obs.z - o.feet.z); (void)ex;
          static DWORD tf = 0; const double dy = std::fabs(obs.feet - tgtY_);
          if (haveTgt_ && dy > 0.05 && GetTickCount() - tf > 300) { tf = GetTickCount(); MevrGameLog("[puppet] отставание по Y %.1f см: цель vy=%.1f факт vy=%.1f м/с (запрошено %.0f uu/с)", dy * 100.0, prevVy_, obs.vy, (double)v[2]); }
          tgtY_ = o.feet.y; prevVy_ = o.vel.y; haveTgt_ = true; }
        { const double sp = std::hypot(o.vel.x, o.vel.z); const double sm = std::hypot((double)in.stickL[0], (double)in.stickL[1]);
          if (sm > 0.5 && sp < 0.3 && o.grounded) { if (!stuckT_) stuckT_ = GetTickCount64(); else if (!stuckLogged_ && GetTickCount64() - stuckT_ > 400) { stuckLogged_ = true; MevrGameLog("[puppet] упёрлись: feet=(%.2f,%.2f,%.2f) УЕ=(%.0f,%.0f,%.0f)", o.feet.x, o.feet.y, o.feet.z, loc[0], loc[1], loc[2]); } }
          else { stuckT_ = 0; stuckLogged_ = false; } }
        {   // Зонд [lateral] (T-1290A8D5, только чтение, MEVR_LATERAL_TRACE=1, ≤60 строк за сессию, раз в 0.5 с на беге):
            // пропорция осей стика, скорости поворота курса головы и боковой/продольной компонент скорости в базисе курса.
            // «ядро» — расчёт DriveOut этого тика; «игра прошл.тик» — obs.vx/vz (что игра реально сделала с телом).
            static const bool latOn = [] { const char* v = std::getenv("MEVR_LATERAL_TRACE"); return v && v[0] == '1'; }();
            static int latLines = 0;
            static double pFx = 0, pFz = 0; static bool pHave = false; static DWORD lt = 0;
            if (latOn && latLines < 60) {
                const double fx = o.fwdX, fz = o.fwdZ;
                const double gameFwd = obs.vx * fx + obs.vz * fz, gameSide = obs.vx * -fz + obs.vz * fx;
                if (pHave && gameFwd > 2.0 && GetTickCount() - lt > 500) {   // нулевой/малый fwd не считаем и слот не расходуем
                    lt = GetTickCount(); ++latLines;
                    const double crs = pFx * fz - pFz * fx, dot = std::clamp(pFx * fx + pFz * fz, -1.0, 1.0);
                    const double deg = std::atan2(crs, dot) * 57.2958 / std::max(dt, 1e-4);
                    MevrGameLog("[lateral] стик=(%+.3f,%.3f) мах=%.2f курс=%+.1f°/с | ядро: вперёд=%.2f бок=%+.3f | игра прошл.тик: вперёд=%.2f бок=%+.3f (земля=%d)",
                        in.stickL[0], in.stickL[1], in.runIntensity, deg,
                        o.vel.x * fx + o.vel.z * fz, o.vel.x * -fz + o.vel.z * fx, gameFwd, gameSide, (int)o.grounded); }
                pFx = fx; pFz = fz; pHave = true; }
        }
        { const trav::Events& ev = core_->events;
          {   // тело ME: пишем AnimationMovementState из режима Traversal, чтобы родное дерево анимаций играло прыжок/полёт/подкат/воллран/хват (проба: кандидат A спеки). Выкл: файл \MeVR\animstate.off
            auto& rf = eng.refl(); static int oAn = -2; static uint8_t last = 255, lastRead = 255; static DWORD tJump = 0, tKick = 0, tRoll = 0, tOff = 0; static bool off = false;
            if (oAn == -2) { const uint32_t tp = rf.FindClass("TdPawn"); oAn = tp ? rf.PropOffset(tp, "AnimationMovementState") : -1; }
            const DWORD nowA = GetTickCount(); if (nowA - tOff > 500) { tOff = nowA; off = FileExists(L"\\MeVR\\animstate.off"); }
            if (ev.jumped) tJump = nowA; if (ev.wallKicked) tKick = nowA; if (ev.rolled) tRoll = nowA;
            const auto& tb = core_->trv().body; const auto md = core_->trv().mode(); using M = trav::Traversal::Mode;
            uint8_t want = 0;   // 0 — без принуждения: дерево берёт MovementState (ходьба/бег)
            static DWORD tHa = 0; static bool haOff = false; if (nowA - tHa > 500) { tHa = nowA; haOff = FileExists(L"\\MeVR\\handanim.off"); }
            bool& onPipe = onPipe_; onPipe = false; if (tb.climbing && !haOff) for (const auto& bx : bars_) if (tb.x >= bx.min.x - 0.7 && tb.x <= bx.max.x + 0.7 && tb.z >= bx.min.z - 0.7 && tb.z <= bx.max.z + 0.7 && tb.c >= bx.min.y && tb.c <= bx.max.y + 1.0) { onPipe = true; break; }
            if (o.zipActive && !haOff) want = 28;                       // MOVE_ZipLine: родное дерево играет висение на тросе (кисти/тело)
            else if (tb.climbing) want = 21;                            // MOVE_Climb на любом хвате (труба, лестница, уступ): поза лазания вместо Grabbing с разведёнными ногами (пользователь 25.10)
            else if (md == M::WallRun) want = core_->trv().wallRunWallRight() ? 4 : 5;   // MOVE_WallRunningRight (4) / Left (5) по TdMove_WallRun: MovementState 4 — стена справа
            else if (md == M::Slide) want = 0;                           // подкат и перекат играются клипами слота 2 (PlayClip), не состоянием дерева
            else if (nowA - tRoll < 700) want = 0;
            else if (!tb.grounded) want = (nowA - tKick < 700) ? 23 : bodyAnim_.coiling() ? 61 : (nowA - tJump < 450) ? 11 : 2;   // WallKick / Coil (поджатие ног) / Jump / Falling   // WallKick / Jump / Falling
            else if (tb.tucked) want = 15;                               // MOVE_Crouch
            animState_ = (oAn >= 0 && !off) ? want : 0;
            if (oAn >= 0 && !off) { if (want != last) { rf.ReadBytes(pawn + oAn, &lastRead, 1); eng.mem().Write(pawn + oAn, &want, 1);
                    MevrGameLog("[animstate] пишем AnimationMovementState %u -> %u (режим=%d земля=%d)", (unsigned)last, (unsigned)want, int(md), tb.grounded ? 1 : 0); last = want; }
                else if (want) eng.mem().Write(pawn + oAn, &want, 1); }   // игра может сбросить поле — держим
            else if (off && last != 0 && last != 255 && oAn >= 0) { const uint8_t z = 0; eng.mem().Write(pawn + oAn, &z, 1); last = 0; } }
          {   // вибрация контроллеров (хост применяет через OpenXR; сила и вкл/выкл — в меню хоста)
            using mevr_game::HapticOut;
            if (ev.landed) HapticOut::Fire(3, (float)std::clamp(ev.landSpeed / 8.0, 0.35, 1.0), 80.f + (float)std::clamp(ev.landSpeed * 14.0, 0.0, 180.0));
            if (ev.jumped) HapticOut::Fire(3, 0.22f, 45.f);
            for (int hh = 0; hh < 2; ++hh) if (ev.grabbed[hh]) HapticOut::Fire(1u << hh, 1.0f, 140.f);
            if (ev.rolled) HapticOut::Fire(3, 0.7f, 160.f);
            if (ev.slideBegan) { HapticOut::Fire(3, 0.35f, 120.f); SlideFx(eng, pawn, true); }
            PSeg("до-FallFx"); FallFxTick(eng, pawn, o, dt); PSeg("FallFx");
            BodyAnimTick(eng, pawn, o, ev, dt); PSeg("BodyAnim");
            LegLevelTick(eng, pawn, o, (o.rigOrigin.y + in.head.p.y + mevr::HeadCenterDy(in.head.q)) * 100.0, (double)tl[2], dt);   // уровень таза относительно головы в воздухе = как стоя на земле (автоподстройка, без ручных смещений)   // анимации тела: прыжок/полёт/посадка/воллран/трос/вис/балка/волт/удары/кувырок (core/body_anim.hpp)
            {   // F2 «ноги в камере» (спека ME_LEGS_IN_CAMERA_2026_11_21): глаз в мире UE и низ капсулы — для клэмпа ног в OnPose
                mevr::RigPose rp; rp.ox = o.rigOrigin.x; rp.oy = o.rigOrigin.y; rp.oz = o.rigOrigin.z; rp.yaw = o.yaw; rp.pitch = core_->trv().rollSpinPitch(); rp.valid = true;
                mevr::EyeFrame ef;
                if (mevr::EyeFrameFromRig(rp, in.head, &ef)) { sLegEyeX_ = ef.pos.x; sLegEyeY_ = ef.pos.y; sLegEyeZ_ = ef.pos.z; sLegFwdX_ = ef.fwd.x; sLegFwdZ_ = ef.fwd.y; sLegEyeOk_ = true; sLegEyeStamp_ = GetTickCount64(); }
                sLegFloorZ_ = o.grounded ? (float)((double)tl[2] - curHH_) : std::numeric_limits<float>::quiet_NaN();   // 22.11 вечер: на земле пол = низ капсулы; В ВОЗДУХЕ пола нет (вис: дно капсулы у головы — старый «пол» задирал таз обратно к глазам и отменял клэмп)
                sLegAir_ = !o.grounded;   // 22.11: плоскость «глаза − keepBelow» активна только в воздухе
                if (sLegAir_) sLegAirStamp_ = GetTickCount64();   // окно 0.35 с после посадки — кадры выхода на уступ тоже под клэмпом/висе
                if (ev.rolled) { sLegRollT_ = GetTickCount64(); const auto& rpl = core_->trv().params(); sLegRollDur_ = std::max(rpl.rollMinTime, rpl.rollSpin ? rpl.rollSpinTime : 0.0); }   // 07.12: клэмп ног молчит в кувырке
                if (ev.landed && !legPrevClimb_) sLegLandT_ = GetTickCount64();   // и 0,35 с после посадки с падения (выход с хвата — нет: там окно вис→уступ)
                legPrevClimb_ = core_->trv().body.climbing;
            }
            PSeg("LegLevel"); if (ev.slideEnded || (slideFxOn_ && !core_->trv().slidingNow())) SlideFx(eng, pawn, false);
            if (ev.wallJumped || ev.wallKicked || ev.hangJumped) HapticOut::Fire(3, 0.5f, 90.f);
            if (ev.wallRunBegan) HapticOut::Fire(3, 0.3f, 100.f);
            { static DWORD tc = 0; const DWORD nw = GetTickCount();   // продолжительные режимы: слабая дрожь раз в 140 мс (подкат, воллран, бег)
              const auto mode = core_->trv().mode();
              if (nw - tc > 140) { const float a = mode == trav::Traversal::Mode::Slide ? 0.22f : mode == trav::Traversal::Mode::WallRun ? 0.16f : 0.f;   // на беге вибрации нет (по просьбе)
                  if (a > 0.f) { tc = nw; HapticOut::Fire(3, a, 70.f); } } }
          }
          double kd1 = -1, kd2 = -1, ki = 0, kf = 0; core_->trv().wallKickDbg(&kd1, &kd2, &ki, &kf);
          if (ev.jumped && core_->trv().springNear()) { double se1, se2; core_->trv().springEdges(&se1, &se2); MevrGameLog("[puppet] почти спрингборд: первый уступ найден, условий нет; профиль высот по курсу: %s края=%.1f/%.1f v=%.1f", core_->trv().springProf(), se1, se2, std::hypot(o.vel.x, o.vel.z)); }
          if (ev.bounced) MevrGameLog("[puppet] событие: отпрыг от опоры vy=%.1f v=%.1f", core_->trv().body.vy, std::hypot(o.vel.x, o.vel.z));
          else if (in.jump && !ev.jumped && !core_->trv().body.grounded) { double sg, age, se1, se2; bool used; core_->trv().bounceDbg(&sg, &age, &used); core_->trv().springEdges(&se1, &se2); MevrGameLog("[puppet] прыжок в воздухе без отпрыга: от земли %.2f с, опора под ногами была %.2f с назад (окно %.2f), использован=%d; профиль высот по курсу (-1.6..3.2 м, 0.2 м/символ, 0.1 м): %s края=%.1f/%.1f", sg, age, 0.3, (int)used, core_->trv().springProf(), se1, se2); }
          if (ev.jumped && !ev.wallKicked) MevrGameLog("[puppet] событие: прыжок v=%.1f (отпрыг вверх отказ=%d стена пояс=%.2f верх=%.2f м; на стену=%.1f м/с cos=%.2f)", std::hypot(o.vel.x, o.vel.z), core_->trv().wallKickWhy(), kd1, kd2, ki, kf);
          else if (ev.jumped) MevrGameLog("[puppet] событие: прыжок v=%.1f", std::hypot(o.vel.x, o.vel.z));
          if (ev.wallRunBegan) MevrGameLog("[puppet] событие: воллран начат v=%.1f", std::hypot(o.vel.x, o.vel.z));
          if (ev.wallJumped) {   // T-73AF0F58: замер вектора прыжка с воллрана относительно курса (до = ход вдоль стены, после = вектор отрыва)
              const double phx = obs.vx, phz = obs.vz, phl = std::hypot(phx, phz);
              const double qx = o.vel.x, qz = o.vel.z, ql = std::hypot(qx, qz);
              const double dot = phl > .2 && ql > .2 ? (phx * qx + phz * qz) / (phl * ql) : 2.0;
              MevrGameLog("[walljump] до=(%.2f,%.2f) после=(%.2f,%.2f,%.2f) |v|=%.2f угол=%.0f° при=(%.1f,%.1f,%.1f)",
                          phx, phz, qx, o.vel.y, qz, ql, dot >= -1.0 && dot <= 1.0 ? std::acos(dot) * 57.2958 : -1.0,
                          obs.x, obs.feet, obs.z);
          }
          { static DWORD tsl = 0; const DWORD nw = GetTickCount();   // T-7E9644C6: замер скорости на склоне — нормаль опоры под ногами + текущая скорость (сравнение склон/ровно по накопленным строкам)
            if (nw - tsl > 500 && o.grounded && std::hypot(obs.vx, obs.vz) > 2.0 && world_) {
                trav::V3 wp{}, wn{}; const bool hit = world_->rayFirst({obs.x, obs.feet + 0.2, obs.z}, {obs.x, obs.feet - 1.0, obs.z}, wp, wn);
                if (hit && wn.y < 0.995) { tsl = nw;
                    char nat[96] = "нативный флаг не прочитан";   // 28.11: что игра думает о поверхности (bUncontrolledSlide/нормаль) — сравнение с допуском материала
                    { auto& rf = eng.refl(); const uint32_t tp = rf.FindClass("TdPawn"); uint32_t fa = 0, fm = 0; uint8_t fv = 0; float un[3] = {}; const int uo = tp ? rf.PropOffset(tp, "UncontrolledSlideNormal") : -1;
                      if (tp && rf.BoolLoc(pawn, tp, "bUncontrolledSlide", &fa, &fm) && fa && eng.mem().Read(fa, &fv, 1)) { if (uo >= 0) rf.ReadBytes(pawn + uo, un, 12); std::snprintf(nat, sizeof(nat), "игра: bUncontrolledSlide=%d нормаль=(%.2f,%.2f,%.2f)", (fv & fm) ? 1 : 0, un[0], un[1], un[2]); } }
                    MevrGameLog("[slope] ny=%.3f наклон=%.0f° v=(%.2f,%.2f) |v|=%.2f при=(%.1f,%.1f,%.1f) | %s", wn.y, std::acos(std::min(1.0, std::max(-1.0, wn.y))) * 57.2958, obs.vx, obs.vz, std::hypot(obs.vx, obs.vz), obs.x, obs.feet, obs.z, nat); } } }
          if (ev.wallRunEnded) MevrGameLog("[puppet] событие: воллран кончен причина=%d (1 препятствие по ходу,2 пол/потолок,3 взгляд,4 макс.время,5 потеря стены,6 потеря намерения,7 прыжок,8 прервано) v=%.1f этап=%d move=%d обходов=%d", core_->trv().wallRunEndWhy(), std::hypot(o.vel.x, o.vel.z), (int)tutActive_, (int)core_->trv().mode(), core_->trv().wallRunBypassCount());
          { static DWORD twr = 0; const int rw = core_->trv().wallRunWhy(); if (rw > 1 && !o.grounded && GetTickCount() - twr > 400) { twr = GetTickCount(); MevrGameLog("[puppet] воллран не вошёл: причина=%d (2 намерение,3 та же стена,4/5 скорость/угол вдоль,6 взгляд,7 высота,8 стена низкая,9 стена не сплошная,11 свежий упор в стену) v=%.1f", rw, std::hypot(o.vel.x, o.vel.z)); } }
          if (ev.landed) MevrGameLog("[puppet] событие: посадка vy=%.1f высота падения=%.2f м (порог кувырка %.2f)", ev.landSpeed, core_->trv().lastFallHeight(), core_->trv().params().rollMinFall);
          {   // [vent] низкая капсула после посадки (T-92B1766B): на событии посадки — одна строка, если причина НЕ «встаём сами»; затем одна строка, если через 0.6 с всё ещё сжаты. ventInfo (sweep/fits/люфт) считаем только в момент строки, не каждый тик.
              auto logVent = [&](const trav::Traversal::VentInfo& vi, double lowT) {
                  const int lc = trav::Traversal::ventLowCause(vi, o.grounded, lowT);
                  MevrGameLog("[vent] посадка сжатой: причина=%s сжат=%.1f с hh=%.0f см над=%.2f м crouch=%d grounded тело/сервис=%d/%d | стоя sweep=%d fits=%d play=%d stuckLow=%.1f с | r=%.2f зазор x=%.2f/%.2f z=%.2f/%.2f | jumped=%d prof=%d режим=%d vy=%.1f", trav::Traversal::ventLowCauseName(lc), lowT, vi.hh * 100.0, vi.gapUp, (int)vi.crouchHeld, (int)vi.grounded, (int)o.grounded, (int)vi.standRoomSweep, (int)vi.standFits, (int)vi.standPlayOk, vi.stuckLowT, vi.r, vi.gx0, vi.gx1, vi.gz0, vi.gz1, (int)vi.jumped, vi.prof, (int)core_->trv().mode(), o.vel.y);
              };
              if (ev.landed) {
                  const bool lowNow = core_->trv().body.hh < core_->trv().params().standHH;
                  ventLowT_ = lowNow ? 0.0 : -1.0; ventLowFired_ = false;
                  if (lowNow) { const auto vi = core_->trv().ventInfo(); if (trav::Traversal::ventLowCause(vi, o.grounded, 0.0) != trav::Traversal::VentLowOk) logVent(vi, 0.0); }   // сразу различаем crouch/ceiling/tight/grounded; «встаём сами» не шумим — поймает фаза 0.6 с, если затянется
              } else if (ventLowT_ >= 0.0) {
                  if (core_->trv().body.hh >= core_->trv().params().standHH - 1e-6 || !core_->trv().body.grounded) ventLowT_ = -1.0;   // встал или оторвался — ждём следующей посадки
                  else { ventLowT_ += dt; if (!ventLowFired_ && ventLowT_ > 0.6) { ventLowFired_ = true; logVent(core_->trv().ventInfo(), ventLowT_); } }
              }
              {   // 26.11 [stuck-tuck]: сжаты на земле без приседа — раз в 1 с ветка выхода freeStep и затворы вставания (лог 354-369 с: hh=35, fits=1 play=1, stuckLow=0)
                  static DWORD tst = 0; const auto& tb = core_->trv().body;
                  if (tb.grounded && tb.hh < core_->trv().params().standHH - 1e-6 && !core_->trv().crouchHeld() && GetTickCount() - tst > 1000) { tst = GetTickCount(); const auto vi = core_->trv().ventInfo();
                      MevrGameLog("[stuck-tuck] prof=%d режим=%d climbing=%d выход freeStep=%s hh=%.0f r=%.2f над=%.2f room=%d fits=%d play=%d stuckLow=%.2f сжат без приседа=%.2f с стражем встали=%d jumped=%d сервис земля=%d",
                                  vi.prof, vi.mode, (int)vi.climbing, trav::Traversal::freeExitName(vi.freeExit), vi.hh * 100.0, vi.r, vi.gapUp, (int)vi.standRoomSweep, (int)vi.standFits, (int)vi.standPlayOk, vi.stuckLowT, vi.tuckGroundT, vi.guardFixes, (int)vi.jumped, (int)o.grounded); } }
          }
          if (ev.landed && tutActive_ == 37) coilRetouchT_ = GetTickCount() + 150;   // этап 37: после Coil-зачёта завершение ждёт повторного касания объёма при Walking; ждём, пока нативный ход вернётся 61 -> 1
          if (coilRetouchT_ && GetTickCount() >= coilRetouchT_) { coilRetouchT_ = 0; uint32_t vol = 0;
              if (tutActive_ == 37 && o.grounded && tutorialTouch_.TakeCoilVolume(6000, vol)) { const bool ok = CallNamed(eng, vol, "Touch", {{"Other", (uint64_t)pawn, 4}}); MevrGameLog("[tutorial-touch] повторное касание объёма %08X после посадки (этап 37, Coil): вызов=%d", vol, (int)ok); } }
          if (ev.released) MevrGameLog("[puppet] событие: хват отпущен (сигнал grip L=%d R=%d, посадка=%d)", (int)in.grip[0], (int)in.grip[1], (int)o.grounded);
          if (ev.tuckEnded && !ev.released) MevrGameLog("[puppet] событие: встал (climbing=%d grip L=%d R=%d земля=%d vy=%.1f)", (int)core_->trv().body.climbing, (int)in.grip[0], (int)in.grip[1], (int)o.grounded, o.vel.y);
          if (ev.rolled) MevrGameLog("[puppet] событие: кувырок после падения %.1f м", core_->trv().lastFallHeight());
          {   // звуки кувырка по таймлайну анимации ME fallinglandroll (1.267 с), сжатому под нашу длительность
              const auto& rp = core_->trv().params();
              if (ev.rolled) rollSnd_.Start(std::clamp(std::max(rp.rollMinTime, rp.rollSpin ? rp.rollSpinTime : 0.0) / 1.267, 0.3, 1.0));
              int rb[8]; const int rn = rollSnd_.Step(dt, rb, 8);
              if (fnStep_) for (int ri = 0; ri < rn; ++ri) CallStep(eng, pawn, rb[ri]);
          }
          if (tutCls_) {   // обучение: что сделал бы родной ход (EMovement) / событие кнопочного теста
              PSeg("события-лог"); TutActiveUpdate(eng); PSeg("TutActiveUpdate");
              if ((tutActive_ == 23) != rollLow_) {   // EMC_RollLanding: лог 13:5x — прыжок с ~1 м падения, присед при посадке => не кувырок, а MOVE_Crouch (в ResetCriteria CP32) => сброс; в туториале порог ниже
                  auto rp2 = core_->trv().params(); rollLow_ = (tutActive_ == 23);
                  if (rollLow_) { rollBase_ = rp2.rollMinFall; rp2.rollMinFall = std::min(rp2.rollMinFall, 0.8); } else rp2.rollMinFall = rollBase_;
                  core_->trv().setParams(rp2); MevrGameLog("[tutorial] порог кувырка %.2f м (%s)", rp2.rollMinFall, rollLow_ ? "этап RollLanding" : "обычный");
              }
              auto& tutorialRf = eng.refl(); uint32_t tutorialListener = 0;
              const bool haveTutorialListener = tutOff_ >= 0 && tutorialRf.IsA(tutorialRf.ClassOf(pawn), tutCls_)
                  && tutorialRf.U32(pawn + tutOff_, &tutorialListener) && tutorialListener != 0;
              mevr::TutorialMapInput ti; ti.events = ev;
              ti.generation = (uint64_t(pawn) << 32) | tutorialListener;
              ti.enabled = haveTutorialListener; ti.grounded = o.grounded;
              ti.sliding = core_->trv().slidingNow(); ti.wallRight = core_->trv().wallRunWallRight();
              ti.slideRepTrack = tutActive_ == 2 || tutActive_ == 7 || tutActive_ == 37 || tutActive_ == 19;   // SlideOne/SlideTwo/CoilJump/SoftLanding
              ti.crouchRepTrack = tutActive_ == 36 || tutActive_ == 2 || tutActive_ == 7 || tutActive_ == 25;   // ButtonTest/SlideOne/SlideTwo: CP принимает MOVE_Crouch, пока пешка в объёме
              ti.walkTrack = tutActive_ == 36 || tutActive_ == 19 || tutActive_ == 25;
              ti.tuckedGround = core_->trv().body.tucked && core_->trv().body.grounded;
              const mevr::TutorialNotices tn = tutMap_.Step(ti, dt);
              {   // EMC_Swing: труба CP89 завершается через OnPlayerSetMove(MOVE_Climb) при перекрытии объёма, а Touch приходит раньше хвата (лог 13:5x: касание 90* за 16 мс до хвата) — шлём сами, пока висим на трубе
                  if (haveTutorialListener && tutActive_ == 35 && core_->trv().body.climbing && !o.grounded) {
                      climbNotifyT_ -= dt;
                      if (climbNotifyT_ <= 0) { climbNotifyT_ = 0.4; if (climbMv_ == -2) { climbMv_ = EnumValue(eng, "EMovement", "MOVE_Climb"); MevrGameLog("[tutorial-pipe] MOVE_Climb=%d", climbMv_); }
                          if (climbMv_ > 0) { MevrGameLog("[tutorial-pipe] висим на трубе в EMC_Swing: шлю OnPlayerSetMove(MOVE_Climb)"); const auto ft = tutorialTouch_.BeginForcedTouch(90); TutNotify(eng, pawn, climbMv_, 0); tutorialTouch_.EndForcedTouch(ft); } }
                  } else climbNotifyT_ = 0;
              }
              for (size_t k = 0; k < tn.count; ++k) TutNotify(eng, pawn, tn.values[k].move, tn.values[k].event);
              {   // EMC_SpeedVault (4): CP27 ждёт ETE_SpeedVault, нативного волта у нас нет — засчитываем прыжок с разбега + хват/касание CP38
                  mevr::SpeedVaultIn sv; sv.dt = dt; sv.stage = haveTutorialListener && tutActive_ == 4; sv.jumped = ev.jumped;
                  sv.jumpSpeed = std::hypot(o.vel.x, o.vel.z); sv.grabbed = ev.grabbed[0] || ev.grabbed[1];
                  sv.cp38Touch = tutorialTouch_.ConsumeCp38Touch(300); sv.airborne = !o.grounded; sv.tucked = core_->trv().body.tucked;
                  if (speedVault_.Step(sv)) {
                      if (svMove_ == -2) { svMove_ = EnumValue(eng, "EMovement", "MOVE_SpeedVaulting"); svEvt_ = EnumValue(eng, "ETutorialEvents", "ETE_SpeedVault");
                          MevrGameLog("[tutorial-speedvault] MOVE_SpeedVaulting=%d ETE_SpeedVault=%d", svMove_, svEvt_); }
                      MevrGameLog("[tutorial-speedvault] зачёт: v=%.1f хват=%d", sv.jumpSpeed, int(sv.grabbed));
                      if (svEvt_ > 0) TutNotify(eng, pawn, svMove_ > 0 ? svMove_ : 0, svEvt_);
                  }
              }
          }
          { float wh[2][3]; bool wok[2]; for (int h = 0; h < 2; ++h) { wok[h] = core_->handWorldOk[h]; wh[h][0] = float(-core_->handWorld[h].z * 100.0); wh[h][1] = float(core_->handWorld[h].x * 100.0); wh[h][2] = float(core_->handWorld[h].y * 100.0); } const bool wtr[2] = {in.trigger[0], in.trigger[1]}; const float wta[2] = {mevr::arm::gMeTriggerAnalog[0], mevr::arm::gMeTriggerAnalog[1]}; const float wgr[2] = {mevr::arm::gMeGripAnalog[0], mevr::arm::gMeGripAnalog[1]}; const unsigned busy = core_->gripRideHold() ? 3u :
              (static_cast<unsigned>(core_->trv().holding(0)) | (static_cast<unsigned>(core_->trv().holding(1)) << 1));
            const int pickStance = core_->trv().slidingNow() ? 2 : (core_->trv().body.grounded && core_->trv().body.tucked ? 1 : 0);   // 0 стоя, 1 присед, 2 подкат: в низкой стойке зона подбора оружия с пола шире (weapon_probe.hpp)
            weaponProbe_.Tick(eng, pawn, wh, wok, wtr, wta, wgr, dt, busy, pickStance); visKeep_.Tick(eng, pawn); visKeep_.FovLockTick(eng, 140.f); BodyModeTick(eng, pawn); }   // Занятая лазанием или тросом кисть не берёт оружие.
          PSeg("после-Fist"); DisarmTick(eng, pawn, o, in, dt); PSeg("Disarm");   // обезоруживание: хват у вооружённого врага + рывок к себе (ME_FIST_COMBAT, F6)
          PSeg("до-Fist"); FistTick(eng, pawn, o, dt, ev.jumped); PSeg("Fist");   // бой кулаками (ME_FIST_COMBAT): удар кистью/пинок по TdBotPawn -> TakeDamage с родным DamageType
          BargeTick(eng, pawn, o, obs, dt); PSeg("Barge");   // удар/толчок рукой по двери — на любой карте (раньше стоял внутри if (tutCls_) и работал только в туториале)
          if (ev.jumped) PlayCue(eng, pawn, 20, "прыжок");
          if (ev.grabbed[0] || ev.grabbed[1]) PlayCue(eng, pawn, 23, "хват");
          const bool slopeLanding = ev.landed && core_->trv().slopeSlidingNow();
          if (ev.landed && !slopeLanding && ev.landSpeed > 4.0 && haveGroundZ_ && fallFromZ_ - tl[2] <= hardLanding_) PlayCue(eng, pawn, 17, "посадка");
          if (dmgHoldUntil_ && eng.hpOffset() >= 0) {   // родная регенерация стартует сразу (мы пишем Health мимо TakeDamage): держим сниженное здоровье на время RegenerateDelay
              if ((int)(dmgHoldUntil_ - GetTickCount()) <= 0) dmgHoldUntil_ = 0;
              else { int32_t hp = 0; eng.refl().ReadBytes(pawn + eng.hpOffset(), &hp, 4); if (hp > dmgHold_ && hp <= 100) eng.WriteHealth(pawn, dmgHold_); }
          }
          if (slopeLanding) MevrGameLog("[slope-slide] посадка в слайд без урона: удар %.1f м/с, скорость %.1f м/с", ev.landSpeed, std::hypot(o.vel.x, o.vel.z));
          else if (ev.landed && zipFall_) MevrGameLog("[puppet] посадка после зиплайна: урон от падения не применяется (как нативный EnterFallingHeight=80), высота %.0f uu", fallFromZ_ - tl[2]);
          else if (ev.landed && haveGroundZ_) { const double fh = fallFromZ_ - tl[2]; const double smf = core_->trv().params().softLandMaxFall * 100.0;   // м -> uu; выше — смертельное падение (ME), присед не спасает
          const bool softSurface = fh > hardLanding_ && SoftSurfaceUnderfoot(eng, pawn);   // мат: нативный IsLandingOnSoftObject по физ. материалу под ногами
          const auto& rpl = core_->trv().params(); const bool crouchSoft = mevr::CrouchSoftLanding(core_->trv().softLanding(), core_->trv().lastFallHeight(), rpl.rollMinFall, rpl.rollMaxFall);   // HMD 26.11: присед выше rollMaxFall — ни кувырка, ни урона; теперь гасит только там, где кувырок возможен
          if (!softSurface && fh > hardLanding_ && core_->trv().softLanding() && !crouchSoft) MevrGameLog("[puppet] падение %.0f uu (ядро %.2f м > rollMaxFall %.2f): присед без кувырка — урон не гасим", fh, core_->trv().lastFallHeight(), rpl.rollMaxFall);
          if (softSurface) MevrGameLog("[puppet] падение %.0f uu: мягкая поверхность (мат) — урон погашен", fh);
          else if (mevr::FallDamageCancelled(fh, hardLanding_, crouchSoft, smf, false)) MevrGameLog("[puppet] падение %.0f uu: присед/подкат на посадке — урон погашен", fh);
          else if (fh > hardLanding_ && fh < 1000.f && eng.hpOffset() >= 0 && fallDmg_) {   // fallDmg_ (MEVR_NOFALLDMG) гасит и прямую запись Health   // не смертельное падение: урон пишем в Health сами — штатный Landed запускает ходы Landing/Stumble, они отнимают тело и крутят его
            int32_t hp = 0; eng.refl().ReadBytes(pawn + eng.hpOffset(), &hp, 4); const int32_t nh = hp - (int32_t)hardDmg_;
            if (nh > 0 && eng.WriteHealth(pawn, nh)) {
                PlayCue(eng, pawn, 18, "боль от падения");
                mevr_game::HapticOut::Fire(3, 1.0f, 320.f);
                if (dmgNative_) NativeHit(eng, (int)hardDmg_);
                mevr_game::DamageFlash::Trigger(1.0f);
                dmgHold_ = nh;
                dmgHoldUntil_ = GetTickCount() + (DWORD)(core_->trv().params().fallDmgRegenDelay * 1000.0);
                auto& body = core_->trv().body;
                const double speed = std::hypot(body.vx, body.vz);
                const double scale = mevr::HardLandingSpeedScale(speed);
                body.vx *= scale;
                body.vz *= scale;
                MevrGameLog("[puppet] падение %.0f uu: урон %.0f напрямую (Health %d -> %d), скорость %.2f -> %.2f м/с", fh, hardDmg_, hp, nh, speed, speed * scale);
            }
            else { eng.WriteEnterFallingHeight(pawn, fallFromZ_); CallLanded(eng, pawn); eng.WriteEnterFallingHeight(pawn, tl[2]); } }
          else if (fh > hardLanding_) { MevrGameLog("[puppet] падение %.0f uu (> %.0f): вызываю Landed -> урон", fh, hardLanding_); eng.WriteEnterFallingHeight(pawn, fallFromZ_); CallLanded(eng, pawn); eng.WriteEnterFallingHeight(pawn, tl[2]); } }
          if (ev.landed) zipFall_ = false;
          if (ev.grabbed[0] || ev.grabbed[1]) { const auto& tg = core_->trv(); const auto ga = tg.anchorOf(ev.grabbed[0] ? 0 : 1); MevrGameLog("[puppet] событие: хват рука=%d%d магнит=%d%d тип=%d/%d (1 плоскость 2 кромка 3 стержень 4 труба) якорь=(%.2f,%.2f,%.2f)", (int)ev.grabbed[0], (int)ev.grabbed[1], (int)ev.gripMagnet[0], (int)ev.gripMagnet[1], tg.holding(0) ? int(tg.gripKindOf(0)) : 0, tg.holding(1) ? int(tg.gripKindOf(1)) : 0, ga.x, ga.y, ga.z); }   // магнит — хват взят по gripMagnetR (07.12)
          if (ev.dashed) MevrGameLog("[puppet] событие: дэш");
          if (ev.slideBegan) MevrGameLog("[puppet] событие: подкат");
          if (ev.glideBegan) { const double* gd = core_->glideDiag(); MevrGameLog("[puppet] событие: глайд включён %s v=%.1f vy=%.1f бег=%.2f руки: между=%.2f ниже головы L=%.2f R=%.2f наклон=%.2f", core_->trv().glideViaTrigger() ? "триггерами" : "позой рук", std::hypot(core_->trv().body.vx, core_->trv().body.vz), core_->trv().body.vy, stepSp_, gd[0], gd[1], gd[2], gd[3]); }
          if (ev.crouchBegan) MevrGameLog("[puppet] событие: присед на земле (hh %.2f, вход приседа=%d)", core_->trv().body.hh, (int)core_->trv().crouchHeld());
          for (int gh = 0; gh < 2; ++gh) if (ev.gripMissed[gh]) { const auto& tv = core_->trv(); const auto n = tv.gripMissNormal(gh), pt = tv.gripMissPoint(gh), hw = tv.gripMissHand(gh); MevrGameLog("[gripmiss] рука=%d причина=%d (1 нет попадания,2 noClimb,3 стена без площадки,4 стена круче 60°,5 кромка занята,6 площадка занята,7 иное) нормаль=(%.2f,%.2f,%.2f) угол от горизонтали=%.0f° точка=(%.2f,%.2f,%.2f) кисть=(%.2f,%.2f,%.2f) режим=%d", gh, tv.gripMissWhy(gh), n.x, n.y, n.z, std::acos(std::clamp(n.y, -1.0, 1.0)) * 57.29578, pt.x, pt.y, pt.z, hw.x, hw.y, hw.z, (int)tv.mode()); }
          if (ev.wallKicked) { double kd1 = -1, kd2 = -1, ki = 0, kf = 0; core_->trv().wallKickDbg(&kd1, &kd2, &ki, &kf);
            MevrGameLog("[puppet] событие: воллклаймб vy=%.1f верх стены %.2f м над ногами; стена пояс/верхний щуп=%.2f/%.2f м; на стену=%.1f м/с взгляд=%.2f ровная=%d", core_->trv().body.vy, core_->trv().wallKickTop(), kd1, kd2, ki, kf, (int)core_->trv().kickFlat()); }
          if (ev.hookCaptured) MevrGameLog("[puppet] событие: хук захвачен"); if (ev.hookEnded) MevrGameLog("[puppet] событие: хук окончен");
          if (ev.slideEnded) { const auto& tv = core_->trv(); MevrGameLog("[puppet] событие: подкат окончен, причина=%d нормаль.y=%.2f мин.y=%.2f краёв=%d полёт=%.2f с длит=%.2f с", tv.slideEndWhy, tv.slideDbgNy, tv.slideDbgMinNy, tv.slideDbgEdges, tv.slideDbgAirT, tv.slideDbgLen); } }
        mevr::RigMail r; r.active = true; r.stamp_ms = GetTickCount64();
        r.rig.valid = true; r.rig.ox = o.rigOrigin.x; r.rig.oy = o.rigOrigin.y; r.rig.oz = o.rigOrigin.z; r.rig.yaw = o.yaw; r.rig.pitch = core_->trv().rollSpinPitch();
        rollPitch_ = r.rig.pitch;
        { static bool axSet = false; static double axx = 0, axz = 0;   // ось кувырка фиксируем на старте оборота: курс при взгляде вниз плывёт
          if (r.rig.pitch > 0) { if (!axSet) { const auto ax = mevr::RollAxis(r.rig, in.head); axx = ax.x; axz = ax.z; axSet = true; } r.rig.axisFixed = true; r.rig.axx = axx; r.rig.axz = axz; rollAxX_ = axx; rollAxZ_ = axz; } else axSet = false; }
        r.pawn=pawn;r.arm_epoch=sPoseLease_.epoch();r.tick=(uint64_t)ticks;r.source_frame=m.source_frame;
        {   // скорость для сдвига рига к моменту показа; на хвате/тросе/перекладине риг ведёт не скорость тела — не экстраполируем
            LARGE_INTEGER qn, qf; QueryPerformanceCounter(&qn); QueryPerformanceFrequency(&qf);
            r.qpc_us = uint64_t(double(qn.QuadPart) * 1e6 / double(qf.QuadPart));
            const bool still = o.swingActive || o.zipActive || o.balActive || core_->trv().body.climbing;
            r.vx = still ? 0.f : float(o.vel.x); r.vz = still ? 0.f : float(o.vel.z);
        }
        PSeg("до-rigMail"); rigMail.Write(r);
        HandButtonTick(eng, pawn, loc, !menuMap && m.gameplay && move == 1 && o.grounded &&
                       core_->trv().mode() == trav::Traversal::Mode::Free && !g_nativeModal.load() && !g_cineNow.load());
        if (driven % 144 == 1) MevrGameLog("[puppet] feet=(%.2f,%.2f,%.2f) v=%.1f земля=%d | слежение макс=%.1f см сбросов=%ld подтяжек=%ld | трасс=%llu | жест run=%.2f курс=(%.2f,%.2f) rig.yaw=%.2f | под управлением=%.0f%% (%ld из %ld тиков)", o.feet.x, o.feet.y, o.feet.z,
                                          std::hypot(o.vel.x, o.vel.z), (int)o.grounded, core_->maxFollowErr * 100.0, core_->resets, snaps, tr_.calls, (double)in.runIntensity, o.fwdX, o.fwdZ, o.yaw, sinceFirst_ ? 100.0 * driven / sinceFirst_ : 100.0, driven, sinceFirst_);
        if (driven % 144 == 1) core_->maxFollowErr = 0;
    }
private:
    static constexpr double kHalfH = 90.0;     // половина высоты цилиндра pawn, uu
    float menuYaw_ = 0; bool menuYawSet_ = false; uint64_t menuEnterMs_ = 0; bool menuRecDone_ = false;   // 08.12 рецентр взгляда при входе в главное меню
    float prevLoc_[3] = {}; bool havePrevLoc_ = false;
    bool ready_ = false, driving_ = false, haveJump_ = false, coreActivePrev_ = false; uint8_t lastMove_ = 0; int32_t lastHp_ = 0; struct Rg { float l[3], v[3], t[3], hh; int g, m; } ring_[10]; unsigned ringN_ = 0;
    double curHH_ = kHalfH, curR_ = 30.0; int cylFights_ = 0;
    static constexpr float kMeshLiftUU = 10.f;
    static constexpr float kSlideLiftUU = 10.f, kSlideFwdUU = 6.f; float slideBlend_ = 0.f;   // подкат: доп. подъём меша и вынос вперёд, uu
    float dzSmooth_ = 0.f; DWORD dzT_ = 0; bool dzT0_ = false, hangBody_ = true, meshHang_ = false;   // сглаженная компенсация высоты меша; hangBody_ — ключ меню hangBody
    // Разведка EMC_Barge (9), только чтение. Один раз: акторы в радиусе 15 м от центра объёма 28 (там откатывало): объёмы/триггеры/скелетные/Td* подробно,
    // StaticMeshActor — по имени меша (Door/Barge/Bash помечаются), плюс объекты с включённым bInteractable.
    int doorReconN_ = 0; DWORD doorReconT_ = 0;
    void DoorRecon(EngineLink& eng, uint32_t pawn) {
        const DWORD nw = GetTickCount(); if (doorReconN_ >= 1 || nw - doorReconT_ < 1500) return; doorReconT_ = nw; ++doorReconN_;
        auto& rf = eng.refl(); float pl[3] = {}; if (!eng.mem().Read(pawn + eng.locOffset(), pl, 12)) return;
        const float C[3] = {-1296.f, -6176.f, 4352.f};
        MevrGameLog("[door-recon] v3 пешка (%.0f,%.0f,%.0f), центр объёма 28 (%.0f,%.0f,%.0f)", pl[0], pl[1], pl[2], C[0], C[1], C[2]);
        const char* fns[] = {"TakeDamage", "Bump", "Touch", "Open", "Barge", "Interact", "OnBarge", "BargedInto", "Used", "Trigger", "TriggerEvent", "UnTouch", "Destroyed", "OnTutorialEvent"};
        auto skip = [](const std::string& c) { for (const char* p : {"PointLight", "SpotLight", "DirectionalLight", "Emitter", "AmbientSound", "DecalActor", "DecalComponent", "AudioComponent", "SkyLight", "HeightFog", "LensFlare", "PathNode", "TdTutorialCheckpoint", "TdCheckpointVolume", "PrefabInstance"}) if (c.find(p) != std::string::npos) return true; return false; };
        auto has = [](const std::string& s) { return s.find("Door") != std::string::npos || s.find("Barge") != std::string::npos || s.find("Bash") != std::string::npos; };
        std::map<std::string, int> hist; int shown = 0, meshes = 0; std::unordered_map<uint32_t, int> locOff;
        for (uint32_t i = 0; i < rf.NumObjects(); ++i) {
            const uint32_t o = rf.Obj(i); if (!o) continue; const uint32_t cls = rf.ClassOf(o); if (!cls) continue;
            auto it = locOff.find(cls); if (it == locOff.end()) it = locOff.emplace(cls, rf.PropOffset(cls, "Location")).first; if (it->second < 0) continue;
            const std::string on = rf.ObjName(o); if (on.rfind("Default__", 0) == 0) continue;
            float p[3] = {}; if (!eng.mem().Read(o + it->second, p, 12)) continue;
            const float dx = p[0] - C[0], dy = p[1] - C[1], dz = p[2] - C[2], dNear = std::sqrt(dx * dx + dy * dy + dz * dz);
            const std::string cn = rf.ObjName(cls);
            uint32_t ia = 0, im = 0; uint8_t bv = 0; const bool bi = rf.BoolLoc(o, cls, "bInteractable", &ia, &im); if (bi && ia) eng.mem().Read(ia, &bv, 1);
            const bool inter = bi && (bv & im);
            const float ex = p[0] - pl[0], ey = p[1] - pl[1], ez = p[2] - pl[2];
            const bool wide = (cn == "BlockingVolume" || cn == "Trigger" || cn.find("Door") != std::string::npos) && ex * ex + ey * ey + ez * ez < 6000.f * 6000.f;   // блокеры и триггеры в 60 м от пешки
            if (dNear > 3000.f && !wide) continue;
            std::string mesh;
            if (cn == "StaticMeshActor") {   // имя меша: StaticMeshComponent -> StaticMesh
                const int co = rf.PropOffset(cls, "StaticMeshComponent"); uint32_t comp = 0, m = 0;
                if (co >= 0 && rf.U32(o + co, &comp) && comp) { const int mo = rf.PropOffset(rf.ClassOf(comp), "StaticMesh"); if (mo >= 0 && rf.U32(comp + mo, &m) && m) mesh = rf.ObjName(m); } }
            if (dNear <= 3000.f) ++hist[cn];
            const bool door = has(on) || has(cn) || has(mesh);
            if (door) ++meshes;
            if (((dNear <= 3000.f && !skip(cn) && (cn != "StaticMeshActor" || door)) || inter || wide) && shown < 100) {
                ++shown; std::string have; for (const char* f : fns) if (rf.FindFunction(cls, f)) { have += f; have += ' '; }
                MevrGameLog("[door-recon]   %s [%s] меш=%s (%.0f,%.0f,%.0f) от_объёма28=%.0f bInteractable=%d%s функции: %s", on.c_str(), cn.c_str(), mesh.c_str(), p[0], p[1], p[2], dNear, inter ? 1 : 0, door ? " ДВЕРЬ?" : "", have.c_str());
            }
        }
        std::string h; for (auto& kv : hist) h += kv.first + "x" + std::to_string(kv.second) + " ";
        MevrGameLog("[door-recon] классы в радиусе 30 м от объёма 28: %s", h.c_str());
        MevrGameLog("[door-recon] подробных строк %d, с Door/Barge/Bash в имени/классе/меше: %d", shown, meshes);
    }
    // ---- EMC_Barge (9): дверь открывается ударом/толчком рукой (в воздухе тоже). Цель — InterpActor с bInteractable=1 (нативный Barge бьёт её уроном 100,
    // Kismet SeqEvent_TakeDamage проигрывает открытие). Разведка 23.10: дверь x≈-4178, InterpActor(-4178,-6308,4464) bInteractable=1.
    mevr::BargeStrike barge_; mevr::BargeSession bargeSession_; uint32_t doorActor_ = 0, dmgTypeCls_ = 0, glassDt_ = 0, glassChainDone_ = 0; bool dmgTypeTried_ = false, doorIsGlass_ = false, glassDtTried_ = false; int doorFindN_ = 0, bargeHits_ = 0; DWORD doorFindT_ = 0, bargeLogT_ = 0, glassSelT_ = 0; float doorFindPos_[2] = {1e9f, 1e9f}, fistFindPos_[2] = {1e9f, 1e9f}; std::string doorMesh_; unsigned char dmgBuf_[256] = {};   // где был последний полный перебор объектов: повтор не раньше сдвига игрока (перебор ~7–14 мс, 12.11)
    // Стеклянные панели стены в радиусе удара (скан FindDoorActor): цель для стекла выбирается по точке
    // перед лицом на высоте кистей, а не по 3D-близости пешки (лог 23:48: урон летел в нижний битый остаток,
    // пока игрок бил целую панель перед лицом; оба битых остатка «сломались сами» от наших попаданий).
    struct GlassPane { uint32_t a; float p[3]; std::string mesh; mevr::GlassSurface surface; };
    std::vector<GlassPane> glassList_;
    DWORD glassScanT_ = 0; float glassScanPos_[3] = {1e9f, 1e9f, 1e9f};   // независимый скан стекла (26.11)
    // Контактное разбитие стекла (21.11): события punch/ram от чистого ядра glass_break.hpp;
    // пороги живые — %LOCALAPPDATA%\MeVR\glass.ini, режим дверей «только руками» — doorkick.off.
    mevr::GlassBreak glass_; mevr::GlassBreakParams glassPar_; bool doorPunchOnly_ = false, glassIniTried_ = false;
    struct PendingGlassBreak { uint32_t actor; DWORD started, lastProbe; mevr::GlassSurfaceHit contact; bool sourceProven; int probeMiss = 0; bool lateHideProven = false; };
    std::vector<PendingGlassBreak> pendingGlassBreaks_;
    struct GlassHandMotion { double prev[3] = {}, quiet = 0; bool tracked = false, spent = false; };
    GlassHandMotion glassHands_[2];
    std::vector<mevr::GlassSurface> liveGlassSurfaces_;
    std::vector<std::string> glassProvenMeshes_;
    // Строго связанные осколки с ОДНИМ принятым штатным уроном в тик освобождения: отметка
    // живёт 900 мс (окно pending-страховки — дальше его цепь скрыла осколок), вечный список
    // raw actor ID запрещён: ID может переиспользоваться.
    struct GlassFinishedFragment { uint32_t actor; DWORD at; };
    std::vector<GlassFinishedFragment> glassFinishedFragments_;
    uint32_t glassTargetDumped_ = 0;
    // Незарегистрированные стеклопанели, у которых цепочку уже дампили (25.11): разовый
    // дамп на актёра; список ограничен и сбрасывается на смену уровня.
    std::vector<uint32_t> glassUntrackedDumped_;
    double handRamPrev_[2][3] = {}; bool handRamHave_[2] = {false, false}; DWORD doorRamCd_ = 0, modeFileT_ = 0;
    // Скрытая (разбитая) панель: дальнейшие удары по ней ничего не дают, цель надо переводить на соседей.
    bool PaneHidden(EngineLink& eng, uint32_t o) {
        auto& rf = eng.refl(); uint32_t a = 0, m = 0; uint8_t v = 0;
        return rf.BoolLoc(o, rf.ClassOf(o), "bHidden", &a, &m) && a && eng.mem().Read(a, &v, 1) && (v & m);
    }
    bool ObjAlive(EngineLink& eng, uint32_t p) { auto& rf = eng.refl(); uint32_t i = 0; return p >= 0x10000 && rf.U32(p + 4, &i) && i < rf.NumObjects() && rf.Obj(i) == p; }
    bool ReadLoc(EngineLink& eng, uint32_t o, float* p) { auto& rf = eng.refl(); const int lo = rf.PropOffset(rf.ClassOf(o), "Location"); return lo >= 0 && eng.mem().Read(o + lo, p, 12); }
    mevr::HandButtonPress handButtons_[2];
    std::vector<uint32_t> buttonActors_;
    // Разведка вентилей (T-B5868DA9, только чтение, MEVR_BUTTON_PROBE): параметры TdTrigger типа 1, меш колеса, цепочка Kismet за выходами,
    // и смена CurrentRev/MovementState — чтобы видеть штатное кручение (MOVE_Interact=39) по кнопке пада.
    std::vector<uint32_t> valveActors_, valveEvents_, valveDumped_; std::vector<int> valveLastRev_; uint8_t valveLastMove_ = 0xff; int valveLastEn_ = -1;
    void ValveProbe(EngineLink& eng, uint32_t pawn, const float* loc, uint8_t move) {
        if (valveActors_.empty()) { if (move != valveLastMove_) valveLastMove_ = move; return; }
        auto& rf = eng.refl();
        static const uint32_t trigCls = rf.FindClass("TdTrigger"), evCls = rf.FindClass("SeqEvent_TdUsed"), actCls = rf.FindClass("Actor"),
                              smaCls = rf.FindClass("SkeletalMeshActor"), primCls = rf.FindClass("PrimitiveComponent");
        static const int oRevs = rf.PropOffset(trigCls, "NumberOfRevs"), oCur = rf.PropOffset(trigCls, "CurrentRev"), oAng = rf.PropOffset(trigCls, "AngleLimit"),
                         oRot = rf.PropOffset(actCls, "Rotation"), oMeshRef = rf.PropOffset(evCls, "InteractSkelMeshRef"), oCount = rf.PropOffset(evCls, "TriggerCount"),
                         oSkc = smaCls ? rf.PropOffset(smaCls, "SkeletalMeshComponent") : -1, oBounds = primCls ? rf.PropOffset(primCls, "Bounds") : -1,
                         oCRot = primCls ? rf.PropOffset(primCls, "Rotation") : -1;
        static uint32_t openOff = 0, openMask = 0, enOff = 0, enMask = 0, intOff = 0, intMask = 0;
        if (!openMask) rf.BoolLoc(0, trigCls, "bValveStartOpen", &openOff, &openMask);
        if (!enMask) rf.BoolLoc(0, trigCls, "Enabled", &enOff, &enMask);
        if (!intMask) rf.BoolLoc(0, evCls, "bInteract", &intOff, &intMask);
        static uint32_t evEnOff = 0, evEnMask = 0;
        if (!evEnMask) rf.BoolLoc(0, evCls, "bEnabled", &evEnOff, &evEnMask);
        valveLastRev_.resize(valveActors_.size(), -999);
        for (size_t i = 0; i < valveActors_.size(); ++i) {
            const uint32_t a = valveActors_[i], ev = valveEvents_[i];
            float p[3];
            if (!ObjAlive(eng, a) || !ReadLoc(eng, a, p)) continue;
            const double d = std::hypot(p[0] - loc[0], p[1] - loc[1], p[2] - loc[2]);
            int revs = -1, cur = -1; float ang = 0; uint32_t bits = 0, ebits = 0, ibits = 0, count = 0;
            if (oRevs >= 0) rf.ReadBytes(a + oRevs, &revs, 4);
            if (oCur >= 0) rf.ReadBytes(a + oCur, &cur, 4);
            if (oAng >= 0) rf.ReadBytes(a + oAng, &ang, 4);
            if (openMask) rf.U32(a + openOff, &bits);
            if (enMask) rf.U32(a + enOff, &ebits);
            const bool evOk = ObjAlive(eng, ev);
            if (evOk && intMask) rf.U32(ev + intOff, &ibits);
            if (evOk && oCount >= 0) rf.U32(ev + oCount, &count);
            uint32_t evEnBits = 0; if (evOk && evEnMask) rf.U32(ev + evEnOff, &evEnBits);
            if (d < 1500 && std::find(valveDumped_.begin(), valveDumped_.end(), a) == valveDumped_.end()) {
                valveDumped_.push_back(a);
                int32_t r[3] = {}; if (oRot >= 0) rf.ReadBytes(a + oRot, r, 12);
                MevrGameLog("[valve] %s loc=(%.0f,%.0f,%.0f) rot=(%d,%d,%d) revs=%d cur=%d startOpen=%d enabled=%d angle=%.0f event=%s trig=%u inter=%d | пешка (%.0f,%.0f,%.0f) d=%.0f",
                            rf.ObjName(a).c_str(), p[0], p[1], p[2], r[0], r[1], r[2], revs, cur, int(bool(bits & openMask)), int(bool(ebits & enMask)), ang,
                            evOk ? rf.ObjName(ev).c_str() : "-", count, int(bool(ibits & intMask)), loc[0], loc[1], loc[2], d);
                uint32_t mesh = 0;
                if (evOk && oMeshRef >= 0 && rf.U32(ev + oMeshRef, &mesh) && ObjAlive(eng, mesh)) {
                    float mp[3] = {}; int32_t mr[3] = {}; ReadLoc(eng, mesh, mp); if (oRot >= 0) rf.ReadBytes(mesh + oRot, mr, 12);
                    uint32_t comp = 0; float b[7] = {}; int32_t cr[3] = {};
                    const bool compOk = oSkc >= 0 && rf.U32(mesh + oSkc, &comp) && ObjAlive(eng, comp);
                    if (compOk && oBounds >= 0) rf.ReadBytes(comp + oBounds, b, sizeof b);
                    if (compOk && oCRot >= 0) rf.ReadBytes(comp + oCRot, cr, 12);
                    MevrGameLog("[valve]   меш %s [%s] loc=(%.0f,%.0f,%.0f) rot=(%d,%d,%d) comp=%s rot=(%d,%d,%d) bounds o=(%.0f,%.0f,%.0f) ext=(%.0f,%.0f,%.0f) r=%.0f",
                                rf.ObjName(mesh).c_str(), rf.ClassName(rf.ClassOf(mesh)).c_str(), mp[0], mp[1], mp[2], mr[0], mr[1], mr[2],
                                compOk ? rf.ObjName(comp).c_str() : "-", cr[0], cr[1], cr[2], b[0], b[1], b[2], b[3], b[4], b[5], b[6]);
                } else MevrGameLog("[valve]   меш не привязан (InteractSkelMeshRef@%d)", oMeshRef);
                if (evOk) KismetChainProbe(eng, ev);
            }
            const int enNow = int(bool(ebits & enMask)) | (int(bool(evEnBits & evEnMask)) << 1);   // бит0 триггер Enabled, бит1 событие bEnabled
            if (d < 600 && (cur != valveLastRev_[i] || move != valveLastMove_ || enNow != valveLastEn_))
                MevrGameLog("[valve] %s cur=%d/%d trig=%u inter=%d enabled(trig|ev<<1)=%d move=%u d=%.0f", rf.ObjName(a).c_str(), cur, revs, count, int(bool(ibits & intMask)), enNow, unsigned(move), d);
            valveLastRev_[i] = cur; valveLastEn_ = enNow;
        }
        valveLastMove_ = move;
    }
    // Кручение вентиля рукой (T-B5868DA9, docs/specs/ME_VALVE_TURN.md): ядро core/valve_turn.hpp; колесо крутится штатным AddValveRoll,
    // по окончании — DirectUse (событие Kismet, выход 3 через 0,85 с), как у кнопки. Держащая колесо рука не уходит в хват Traversal.
    double valveAutoC_[3] = {}, valveAutoR_ = 0, valveAutoYaw_ = 0;
    mevr::ValveTurn valve_; uint32_t valveCur_ = 0, valveMesh_ = 0; int valveRolled_ = 0, valveTurns_ = 0; bool valveSent_ = false, valveHeldPrev_[2] = {};
    void ValveTick(EngineLink& eng, uint32_t pawn, const float* loc, mevr::DriveIn& in) {
        if (valveActors_.empty()) return;
        auto& rf = eng.refl();
        static const uint32_t trigCls = rf.FindClass("TdTrigger"), evCls = rf.FindClass("SeqEvent_TdUsed"), actCls = rf.FindClass("Actor"),
                              smaCls = rf.FindClass("SkeletalMeshActor"), primCls = rf.FindClass("PrimitiveComponent");
        static const int oRevs = rf.PropOffset(trigCls, "NumberOfRevs"), oCur = rf.PropOffset(trigCls, "CurrentRev"), oRot = rf.PropOffset(actCls, "Rotation"),
                         oMeshRef = rf.PropOffset(evCls, "InteractSkelMeshRef"), oSkc = smaCls ? rf.PropOffset(smaCls, "SkeletalMeshComponent") : -1,
                         oBounds = primCls ? rf.PropOffset(primCls, "Bounds") : -1;
        static uint32_t enOff = 0, enMask = 0;
        if (!enMask) rf.BoolLoc(0, trigCls, "Enabled", &enOff, &enMask);
        if (oRevs < 0 || oCur < 0 || oRot < 0 || oMeshRef < 0 || oSkc < 0 || oBounds < 0 || !enMask) return;
        uint32_t best = 0, bestMesh = 0; double bestD = 150; float bestB[7] = {}; int bestRevs = 0, bestCur = 0, bestDir = 1, bestTurns = 1; int32_t bestYaw = 0;
        for (size_t i = 0; i < valveActors_.size(); ++i) {
            const uint32_t a = valveActors_[i], ev = valveEvents_[i];
            uint32_t en = 0, mesh = 0, comp = 0; int revs = 0, cur = 0; float b[7] = {}; int32_t r[3] = {};
            if (!ObjAlive(eng, a) || !ObjAlive(eng, ev) || !rf.U32(a + enOff, &en) || !(en & enMask)) continue;
            if (!rf.ReadBytes(a + oRevs, &revs, 4) || !rf.ReadBytes(a + oCur, &cur, 4) || revs <= 0 || revs > 20) continue;
            if (cur < 0 || cur > revs) continue;   // открытый (CurrentRev == NumberOfRevs) — цель закрытия, см. PlanValveTurn
            if (!rf.U32(ev + oMeshRef, &mesh) || !ObjAlive(eng, mesh) || !rf.U32(mesh + oSkc, &comp) || !ObjAlive(eng, comp) ||
                !rf.ReadBytes(comp + oBounds, b, sizeof b) || !rf.ReadBytes(mesh + oRot, r, 12)) continue;
            const double d = std::hypot(b[0] - loc[0], b[1] - loc[1]);
            if (d < bestD && std::fabs(b[2] - loc[2]) < 160) {
                const auto plan = mevr::PlanValveTurn(cur, revs);
                bestD = d; best = a; bestMesh = mesh; std::memcpy(bestB, b, sizeof b); bestRevs = revs; bestCur = cur;
                bestDir = plan.dir; bestTurns = plan.revs; bestYaw = r[1];
            }
        }
        if (best != valveCur_) {
            valveCur_ = best; valveMesh_ = bestMesh; valveRolled_ = 0; valveSent_ = false; valveHeldPrev_[0] = valveHeldPrev_[1] = false;
            if (!best) return;
            const double yaw = bestYaw * 2 * 3.14159265358979323846 / 65536.0, s = std::sin(yaw), c = std::cos(yaw);
            const double hperp = std::fabs(bestB[3] * s) + std::fabs(bestB[4] * c), radius = 0.5 * (hperp + bestB[5]);
            mevr::ValveTurnParams p; p.revs = bestTurns; p.forcedDir = bestDir; valveTurns_ = bestTurns;
            valve_.Reset({{bestB[0], bestB[1], bestB[2]}, {c, s, 0}, radius}, p);
            valveAutoC_[0] = bestB[0]; valveAutoC_[1] = bestB[1]; valveAutoC_[2] = bestB[2]; valveAutoR_ = radius; valveAutoYaw_ = yaw;
            MevrGameLog("[valve-turn] цель %s центр=(%.0f,%.0f,%.0f) ось=(%.2f,%.2f) радиус=%.0f оборотов=%d (из %d) режим=%s cur=%d",
                        rf.ObjName(best).c_str(), bestB[0], bestB[1], bestB[2], c, s, radius, p.revs, bestRevs,
                        bestDir < 0 ? "закрытие" : "открытие", bestCur);
        }
        if (!best) return;
        // 29.11: зона вентиля — хват двери/окружения (клаймб) отключён для кистей рядом с колесом; сам хват колеса берёт сырой in.grip (hi ниже), маска ставится после.
        auto zoneMask = [&]() {
            const double zc[3] = {valveAutoC_[0], valveAutoC_[1], valveAutoC_[2]};
            for (int h = 0; h < 2; ++h) {
                if (!core_->handWorldOk[h] || !in.grip[h]) continue;
                const auto& w = core_->handWorldRaw[h]; const double hp[3] = {-w.z * 100, w.x * 100, w.y * 100};
                if (mevr::InValveZone(hp, zc, valveAutoR_)) { in.grip[h] = false; static int n = 0; if (n++ < 12) MevrGameLog("[valve-zone] рука=%d в зоне вентиля: хват двери/клаймб отключён", h); }
            }
        };
        if (valveSent_) { zoneMask(); return; }
        mevr::ValveHandIn hi[2];
        for (int h = 0; h < 2; ++h) {
            const auto& w = core_->handWorldRaw[h];
            hi[h].tracked = core_->handWorldOk[h]; hi[h].grip = in.grip[h]; hi[h].pos = {-w.z * 100, w.x * 100, w.y * 100};
        }
        {   // отладка без игрока: файл valve.auto — правая «рука» идёт по ободу (0,05 рад/тик), проверка моста, не жеста
            static int autoT = 0;
            if (FileExists(L"\\MeVR\\valve.auto")) {
                const double sgn = valve_.dir() ? valve_.dir() : 1, a = autoT < 5 ? 0.0 : (autoT - 5) * 0.05 * sgn, r = valveAutoR_;
                const double ux = -std::sin(valveAutoYaw_), uy = std::cos(valveAutoYaw_);   // горизонталь в плоскости колеса
                hi[1].tracked = true; hi[1].grip = autoT >= 3;
                hi[1].pos = {valveAutoC_[0] + r * std::cos(a) * ux, valveAutoC_[1] + r * std::cos(a) * uy, valveAutoC_[2] + r * std::sin(a)};
                if (autoT == 0) MevrGameLog("[valve-turn] valve.auto: синтетический круг правой руки");
                ++autoT;
            } else autoT = 0;
        }
        const auto o = valve_.Update(hi);
        for (int h = 0; h < 2; ++h) {
            if (o.held[h]) in.grip[h] = false;   // эта рука держит колесо — Traversal её хват не видит
            if (o.held[h] != valveHeldPrev_[h]) {
                valveHeldPrev_[h] = o.held[h];
                MevrGameLog("[valve-turn] рука=%d %s угол=%.0f°", h, o.held[h] ? "взяла обод" : "отпустила", o.angle * 180 / 3.14159265358979323846);
                if (o.held[h]) mevr_game::HapticOut::Fire(1 << h, 0.3f, 40.f);
            }
        }
        zoneMask();
        static const double rollSign = [this] { std::string v; return ReadIniLine("valveRollSign", v) && atof(v.c_str()) < 0 ? -1.0 : 1.0; }();
        const int want = int(std::lround(o.angle * 65536.0 / (2 * 3.14159265358979323846) * rollSign)), step = want - valveRolled_;
        if (step && ObjAlive(eng, valveMesh_) && CallNamed(eng, valveMesh_, "AddValveRoll", {{"RollValue", (uint64_t)(uint32_t)step, 4}})) valveRolled_ = want;
        if (o.revEdge) {
            MevrGameLog("[valve-turn] оборот %d/%d", o.rev, valveTurns_);
            mevr_game::HapticOut::Fire((o.held[0] ? 1 : 0) | (o.held[1] ? 2 : 0) | (o.done ? 3 : 0), o.done ? 0.6f : 0.35f, o.done ? 120.f : 50.f);
        }
        if (o.doneEdge) {
            valveSent_ = true;
            const int wrote = valve_.dir() < 0 ? 0 : bestRevs;   // закрытие стартово-открытого: как bReverseRev в TdMove_Interact, CurrentRev до 0
            const bool revOk = eng.mem().Write(best + oCur, &wrote, 4);
            const bool used = DirectUse(eng, pawn, best, o.held[1] ? 1 : 0, 0);
            MevrGameLog("[valve-turn] докручен: CurrentRev=%d (запись=%d), UsedBy=%d", wrote, int(revOk), int(used));
        }
    }
    uint32_t buttonPawn_ = 0, buttonCursor_ = 0;
    DWORD nextButtonScan_ = 0;
    void HandButtonTick(EngineLink& eng, uint32_t pawn, const float* loc, bool canPress) {
        if (!canPress || pawn != buttonPawn_) {
            for (auto& button : handButtons_) button.Update(0, 0);
            if (pawn != buttonPawn_) {
                buttonPawn_ = pawn;
                buttonCursor_ = 0;
                nextButtonScan_ = 0;
                buttonActors_.clear();
            }
            if (!canPress) return;
        }
        auto& rf = eng.refl();
        static const bool probe = std::getenv("MEVR_BUTTON_PROBE") != nullptr;
        const uint32_t ctrl = eng.ctrl();
        if (!ctrl) return;
        static const uint32_t eventClass = rf.FindClass("SeqEvent_TdUsed"), triggerClass = rf.FindClass("TdTrigger");
        static const int originOff = rf.PropOffset(eventClass, "Originator"), typeOff = rf.PropOffset(triggerClass, "TriggerType");
        static const int worldOff = rf.PropOffset(rf.FindClass("Actor"), "WorldInfo"), locOff = eng.locOffset();
        static const int inputOff = rf.PropOffset(rf.ClassOf(ctrl), "bIgnoreButtonInput");
        static const uint32_t usedFn = rf.FindFunction(triggerClass, "UsedBy");
        static uint32_t enabledOff = 0, enabledMask = 0;
        if (!enabledMask) rf.BoolLoc(0, triggerClass, "Enabled", &enabledOff, &enabledMask);
        uint32_t world = 0;
        uint8_t inputLocked = 0;
        static uint32_t lastProbedPawn = 0;
        if (probe && lastProbedPawn != pawn) {
            lastProbedPawn = pawn;
            MevrGameLog("[hand-button] scan objects=%u event=%08x trigger=%08x origin@%d type@%d world@%d loc@%d input@%d enabledMask=%x UsedBy=%08x",
                        rf.NumObjects(), eventClass, triggerClass, originOff, typeOff, worldOff, locOff, inputOff, enabledMask, usedFn);
        }
        if (originOff < 0 || typeOff < 0 || worldOff < 0 || locOff < 0 || !enabledMask || !usedFn ||
            !rf.U32(pawn + worldOff, &world) || !world || inputOff < 0 || !rf.ReadBytes(ctrl + inputOff, &inputLocked, 1) || inputLocked) {
            for (auto& button : handButtons_) button.Update(0, 0);
            return;
        }
        const DWORD now = GetTickCount();
        const bool scan = !nextButtonScan_ || int(now - nextButtonScan_) >= 0;
        const uint32_t end = scan ? std::min(buttonCursor_ + 256, rf.NumObjects()) : buttonCursor_;
        for (; buttonCursor_ < end; ++buttonCursor_) {
            const uint32_t ev = rf.Obj(buttonCursor_);
            uint32_t actor = 0, actorWorld = 0;
            if (!ev || rf.ClassOf(ev) != eventClass || !rf.U32(ev + originOff, &actor) ||
                !ObjAlive(eng, actor) || !rf.IsA(rf.ClassOf(actor), triggerClass) ||
                !rf.U32(actor + worldOff, &actorWorld) || actorWorld != world) continue;
            if (std::find(buttonActors_.begin(), buttonActors_.end(), actor) != buttonActors_.end()) continue;
            uint8_t type = 0;
            if (rf.ReadBytes(actor + typeOff, &type, 1) && type == 1 &&
                std::find(valveActors_.begin(), valveActors_.end(), actor) == valveActors_.end()) { valveActors_.push_back(actor); valveEvents_.push_back(ev); }
            if (!rf.ReadBytes(actor + typeOff, &type, 1) || (type != 0 && type != 2)) continue;
            buttonActors_.push_back(actor);
            float pos[3];
            if (probe && rf.ReadBytes(actor + locOff, pos, sizeof(pos)))
                MevrGameLog("[hand-button] %s type=%u loc=(%.0f,%.0f,%.0f)", rf.ObjName(actor).c_str(), unsigned(type), pos[0], pos[1], pos[2]);
        }
        if (scan && buttonCursor_ >= rf.NumObjects()) {
            buttonCursor_ = 0;
            nextButtonScan_ = now + 3000;
        }        uint32_t nearest[2] = {};
        double distance[2] = {60, 60};
        for (auto it = buttonActors_.begin(); it != buttonActors_.end();) {
            const uint32_t actor = *it;
            uint32_t actorWorld = 0, enabled = 0;
            if (!ObjAlive(eng, actor) || !rf.U32(actor + worldOff, &actorWorld) || actorWorld != world) {
                it = buttonActors_.erase(it);
                continue;
            }
            ++it;
            float p[3];
            if (!rf.U32(actor + enabledOff, &enabled) || !rf.ReadBytes(actor + locOff, p, sizeof(p)) ||
                std::hypot(p[0] - loc[0], p[1] - loc[1], p[2] - loc[2]) > 130) continue;
            if (probe && ticks % 36 == 0) {
                const auto& w = core_->handWorld[1];
                MevrGameLog("[hand-button] near %s enabled=%d loc=(%.0f,%.0f,%.0f) right=%d (%.0f,%.0f,%.0f)",
                            rf.ObjName(actor).c_str(), int(bool(enabled & enabledMask)), p[0], p[1], p[2],
                            int(core_->handWorldOk[1]), -w.z * 100, w.x * 100, w.y * 100);
            }
            if (!(enabled & enabledMask)) continue;
            for (int h = 0; h < 2; ++h) {
                if (!core_->handWorldOk[h] || core_->trv().holding(h)) continue;
                const auto& w = core_->handWorld[h];
                const double d = std::hypot(-w.z * 100 - p[0], w.x * 100 - p[1], w.y * 100 - p[2]);
                if (d < distance[h]) { nearest[h] = actor; distance[h] = d; }
            }
        }
        for (int h = 0; h < 2; ++h) {
            if (!handButtons_[h].Update(nearest[h], distance[h])) continue;
            DirectUse(eng, pawn, nearest[h], h, distance[h]);
            return;
        }
    }
    // Прямое «использование» триггера рукой: UsedBy у цели, без анимации подхода (кнопки; вентиль по окончании кручения).
    // Возвращает, вызван ли UsedBy. Тело вынесено без изменений из HandButtonTick.
    bool DirectUse(EngineLink& eng, uint32_t pawn, uint32_t target, int h, double dist) {
        auto& rf = eng.refl();
        static const bool probe = std::getenv("MEVR_BUTTON_PROBE") != nullptr;
        static const uint32_t eventClass = rf.FindClass("SeqEvent_TdUsed"), triggerClass = rf.FindClass("TdTrigger");
        static const int originOff = rf.PropOffset(eventClass, "Originator");
        static const uint32_t usedFn = rf.FindFunction(triggerClass, "UsedBy");
        (void)probe;
        // Вызвать UsedBy именно у задетой кнопки. Штатный Use сортирует соседние триггеры по направлению взгляда.
        int arg = -1, ret = -1;
        const int size = FnParamsOrdered(eng, usedFn, &arg, 1, &ret);
        uint32_t vt = 0, pe = 0;
        rf.U32(target, &vt);
        if (vt) rf.U32(vt + 61 * 4, &pe);
        unsigned char params[64] = {};
        if (size > sizeof(params) || arg < 0 || arg + 4 > size || ret < 0 || ret >= size || !EngineLink::IsExecutable(pe)) {
            if (probe) MevrGameLog("[hand-button] UsedBy недоступен: args=%d pawn@%d result@%d", size, arg, ret);
            return false;
        }
        std::memcpy(params + arg, &pawn, sizeof(pawn));
        // Касание без MOVE_Interact: Kismet получает импульс выхода 0 напрямую; только для единственного связанного события, иначе штатный путь.
        const bool directRequested = std::getenv("MEVR_BUTTON_ANIM") == nullptr && sButtonDirect.load();   // 13.11: касание сразу засчитывается без анимации подхода; выход 0 сразу, выход 3 («взаимодействие закончено», он едет лифтом) через 0.85 с как в штатном MOVE_Interact. MEVR_BUTTON_ANIM=1 — штатный путь
        uint32_t evDirect = 0, eventMatches = 0, iOff = 0, iMask = 0;
        uint32_t outData = 0, outNum = 0, outOff = 0, outMask = 0, countOff = 0;
        mevr::DirectButtonEvent saved{};
        bool direct = false;
        if (directRequested) {
            const int oo = rf.PropOffset(eventClass, "OutputLinks"), co = rf.PropOffset(eventClass, "TriggerCount");
            for (uint32_t i = 0; i < rf.NumObjects(); ++i) {
                const uint32_t ev = rf.Obj(i); uint32_t origin = 0;
                if (ev && rf.ClassOf(ev) == eventClass && rf.U32(ev + originOff, &origin) && origin == target) { evDirect = ev; ++eventMatches; }
                if (ev && rf.ObjName(ev) == "SeqOpOutputLink" && rf.ClassName(ev) == "ScriptStruct") {
                    for (const auto& field : rf.Members(ev)) if (field.name == "bHasImpulse" && field.cls == "BoolProperty") { outOff = field.off; outMask = field.mask; }
                }
            }
            if (eventMatches == 1 && oo >= 0 && co >= 0 && outMask && rf.BoolLoc(0, eventClass, "bInteract", &iOff, &iMask) &&
                rf.U32(evDirect + oo, &outData) && rf.U32(evDirect + oo + 4, &outNum) && outData && outNum > 0 && outNum < 64 &&
                rf.U32(evDirect + iOff, &saved.interactBits) && rf.U32(evDirect + co, &saved.triggerCount) &&
                rf.U32(outData + outOff, &saved.outputBits) && mevr::CanBeginDirectButton(saved, iMask)) {
                countOff = (uint32_t)co;
                direct = true;   // bInteract заранее НЕ ставим: игра тогда считает кнопку занятой и UsedBy возвращает false (лог 12.11: accepted=0, лифт не ехал)
            }
            if (!direct) MevrGameLog("[hand-button-direct] prerequisites missing; штатный путь, matches=%u", eventMatches);
        }
        { static uint32_t chainDone = 0; if (evDirect == 0) { for (uint32_t i = 0; i < rf.NumObjects(); ++i) { const uint32_t ev = rf.Obj(i); uint32_t origin = 0; if (ev && rf.ClassOf(ev) == eventClass && rf.U32(ev + originOff, &origin) && origin == target) { evDirect = ev; break; } } }
          if (evDirect && chainDone != evDirect) { chainDone = evDirect; KismetChainProbe(eng, evDirect); } }
        const bool called = RawCall(pe, target, usedFn, params);
        if (direct) {
            const bool accepted = called && params[ret] != 0;
            if (accepted) {   // штатный UsedBy успел запустить MOVE_Interact (подход+анимация): отменяем в том же тике, до первого движения, и сами даём импульс выхода 0
                uint8_t mv = 0, ph = 0; float pl[3], vl[3];
                if (eng.ReadPawnBasic(pawn, pl, vl, &ph, &mv) && mv == 39) {
                    const uint32_t fnSet = rf.FindFunction(rf.ClassOf(pawn), "SetMove"); int po[4] = {-1, -1, -1, -1}, pr = -1;
                    const int psz = fnSet ? FnParamsOrdered(eng, fnSet, po, 4, &pr) : 0; uint32_t pvt = 0, ppe = 0; rf.U32(pawn, &pvt); if (pvt) rf.U32(pvt + 61 * 4, &ppe);
                    unsigned char sb[64] = {};
                    bool cancelled = false;
                    if (fnSet && psz > 0 && psz <= (int)sizeof sb && po[0] >= 0 && EngineLink::IsExecutable(ppe)) { sb[po[0]] = 1; cancelled = RawCall(ppe, pawn, fnSet, sb); }
                    uint8_t mv2 = 0; eng.ReadPawnBasic(pawn, pl, vl, &ph, &mv2);
                    MevrGameLog("[hand-button-direct] MOVE_Interact отменён: вызов=%d move %u -> %u", int(cancelled), unsigned(mv), unsigned(mv2));
                }
            }
            const auto after = mevr::FinishDirectButton(saved, accepted, iMask, outMask);
            const bool hold3 = accepted && outNum > 3;   // событие latent: пока bInteract=1, Kismet его обрабатывает; сбросим после импульса выхода 3
            const uint32_t ibits = hold3 ? (after.interactBits | iMask) : after.interactBits;
            const bool restored = eng.mem().Write(evDirect + iOff, &ibits, 4);
            if (hold3) { dbIAddr_ = evDirect + iOff; dbIClr_ = after.interactBits & ~iMask; dbIMask_ = iMask; }
            const bool countOk = eng.mem().Write(evDirect + countOff, &after.triggerCount, 4);
            const bool outputOk = eng.mem().Write(outData + outOff, &after.outputBits, 4);
            if (accepted && outNum > 3) {   // штатный MOVE_Interact через 0.85 с даёт ActivateOutputLink(3): по нему в Kismet стартует лифт/матинэ; без него двери закрывались, а кабина стояла (лог 12.11)
                const uint32_t stride = OutputLinkStride(eng), a3 = outData + 3 * stride + outOff; uint32_t b3 = 0;
                if (stride && rf.U32(a3, &b3)) { dbEv_ = evDirect; dbAddr_ = a3; dbBits_ = b3 | outMask; dbImpMask_ = outMask; dbT_ = GetTickCount() + 850; if (!dbT_) dbT_ = 1; MevrGameLog("[hand-button-direct] выход 3 запланирован через 0.85 с (шаг записи %u)", stride); }
            }
            MevrGameLog("[hand-button-direct] event=%08x accepted=%d restore=%d count=%d output=%d", evDirect, int(accepted), int(restored), int(countOk), int(outputOk));
        }
        uint8_t move = 0, phys = 0;
        float after[3], vel[3];
        if (called) eng.ReadPawnBasic(pawn, after, vel, &phys, &move);
        MevrGameLog("[hand-button] %s рука=%d dist=%.1f вызов=%d move=%u", rf.ObjName(target).c_str(), h, dist, int(called), unsigned(move));
        if (move == 39) mevr_game::HapticOut::Fire(1 << h, 0.35f, 45.f);
        return called;
    }
    // Имя меша статик-компонента актёра (пустое — не прочиталось): InterpActor наследует StaticMeshComponent -> StaticMesh.
    std::string ReadMeshName(EngineLink& eng, uint32_t o) {
        auto& rf = eng.refl(); const int co = rf.PropOffset(rf.ClassOf(o), "StaticMeshComponent"); uint32_t comp = 0, m = 0;
        if (co < 0 || !rf.U32(o + co, &comp) || !comp) return {};
        const int mo = rf.PropOffset(rf.ClassOf(comp), "StaticMesh");
        return (mo >= 0 && rf.U32(comp + mo, &m) && m) ? rf.ObjName(m) : std::string();
    }
    // 07.12 лаги: поиск двери делал 2 полных прохода по GObjects, скан стекла — третий (вместе ~28 мс раз в 1–2 с на бегу).
    // Теперь один проход собирает все InterpActor, список живёт 1 с; потребители проверяют живость и класс сами.
    std::vector<uint32_t> interpList_; DWORD interpListT_ = 0; uint32_t interpListCls_ = 0;
    const std::vector<uint32_t>& InterpActors(EngineLink& eng, uint32_t cls) {
        const DWORD nw = GetTickCount();
        if (cls != interpListCls_ || interpList_.empty() || nw - interpListT_ > 1000) {
            auto& rf = eng.refl(); interpList_.clear(); interpListCls_ = cls; interpListT_ = nw;
            for (uint32_t i = 0; i < rf.NumObjects(); ++i) { const uint32_t o = rf.Obj(i); if (o && rf.ClassOf(o) == cls) interpList_.push_back(o); }
        }
        return interpList_;
    }
    uint32_t FindDoorActor(EngineLink& eng, const float* pl) {
        auto& rf = eng.refl(); const uint32_t cls = rf.FindClass("InterpActor"); if (!cls) return 0;
        uint32_t best = 0, bestNg = 0; float bd = 1e30f, bdNg = 1e30f; std::string bestMesh, bestNgMesh;
        const std::vector<uint32_t> interp = InterpActors(eng, cls);
        for (const uint32_t o : interp) {
            if (!ObjAlive(eng, o) || rf.ClassOf(o) != cls) continue;
            uint32_t ia = 0, im = 0; if (!rf.BoolLoc(o, cls, "bInteractable", &ia, &im) || !ia) continue; uint8_t bv = 0; if (!eng.mem().Read(ia, &bv, 1) || !(bv & im)) continue;
            float p[3]; if (!ReadLoc(eng, o, p)) continue; const float dx = p[0] - pl[0], dy = p[1] - pl[1], dz = p[2] - pl[2], d = dx * dx + dy * dy + dz * dz;
            if (d < 6000.f * 6000.f && (d < bd || d < bdNg)) {
                const std::string m = ReadMeshName(eng, o);
                if (d < bd) { bd = d; best = o; bestMesh = m; }
                if (d < bdNg && !mevr::IsGlassMeshName(m.c_str())) { bdNg = d; bestNg = o; bestNgMesh = m; }   // 28.11: настоящая дверь важнее ближайшего окна
            }
        }
        if (bestNg && bdNg < 1500.f * 1500.f) { best = bestNg; bestMesh = bestNgMesh; }   // лог 16:56 Flight: окна вдоль коридора держали «ближайшую дверь», обычная находилась лишь у самой створки (поиск раз в 2 с) — «открывается через раз"; стекло ведает отдельный список панелей
        {   // 28.11 (видео 17:42: дверь «открывается где-то справа, не вся»): ближайший интерактивный актёр — S_DoorClosingMech (доводчик у петли), а не полотно. Ищем рядом (<4 м) не-доводчик и не стекло; все кандидаты <8 м пишем в лог.
            auto& rf2 = eng.refl(); const uint32_t cls2 = rf2.FindClass("InterpActor"); uint32_t alt = 0; float ad = 1e30f; std::string altMesh; int shown = 0;
            for (const uint32_t o : interp) {
                if (!cls2 || !ObjAlive(eng, o) || rf2.ClassOf(o) != cls2) continue;
                uint32_t ia = 0, im = 0; uint8_t bv = 0; if (!rf2.BoolLoc(o, cls2, "bInteractable", &ia, &im) || !ia || !eng.mem().Read(ia, &bv, 1) || !(bv & im)) continue;
                float p[3]; if (!ReadLoc(eng, o, p)) continue; const float dx = p[0] - pl[0], dy = p[1] - pl[1], dz = p[2] - pl[2], d = dx * dx + dy * dy + dz * dz; if (d > 800.f * 800.f) continue;
                const std::string m = ReadMeshName(eng, o);
                if (shown++ < 8) MevrGameLog("[door-cand] %08X %s на %.0f uu (%.0f,%.0f,%.0f)", o, m.c_str(), std::sqrt(d), p[0], p[1], p[2]);
                if (m.find("ClosingMech") == std::string::npos && !mevr::IsGlassMeshName(m.c_str()) && d < ad) { ad = d; alt = o; altMesh = m; }
            }
            if (alt && bestMesh.find("ClosingMech") != std::string::npos && ad < 400.f * 400.f) { MevrGameLog("[door-cand] вместо доводчика выбрано полотно %08X %s (%.0f uu)", alt, altMesh.c_str(), std::sqrt(ad)); best = alt; bestMesh = altMesh; }
        }
        // Стекло (SPT_SLCWindowGlas…, S_OfficeGlassWallPlane…): бьётся только руками, автопинок ногой не запускается (19.11).
        doorMesh_ = bestMesh; doorIsGlass_ = mevr::IsGlassMeshName(doorMesh_.c_str());
        ScanGlassPanes(eng, pl);
        return best;
    }
    // Список стеклянных панелей (26.11, T-16F6A5F3): отдельный скан, не привязанный к двери и
    // к bInteractable. Раньше список собирался только внутри FindDoorActor (интерактивные
    // InterpActor в 3D-радиусе 900), а тот повторялся лишь при двери дальше 9 м: у стекла
    // список устаревал, панели на другой высоте/дальше не попадали — «не ломается», стоп
    // торса, воллклаймб по стеклу. Радиус по горизонтали 900, по высоте ±700.
    void ScanGlassPanes(EngineLink& eng, const float* pl) {
        glassScanT_ = GetTickCount();
        for (int k = 0; k < 3; ++k) glassScanPos_[k] = pl[k];
        auto& rf = eng.refl(); const uint32_t cls = rf.FindClass("InterpActor");
        glassList_.clear();
        if (!cls) return;
        const std::vector<uint32_t> interp = InterpActors(eng, cls);
        for (const uint32_t o : interp) {
            if (!ObjAlive(eng, o) || rf.ClassOf(o) != cls) continue;
            float p[3]; if (!ReadLoc(eng, o, p)) continue;
            if (std::hypot(p[0] - pl[0], p[1] - pl[1]) > 900.f || std::fabs(p[2] - pl[2]) > 700.f) continue;
            const std::string m = ReadMeshName(eng, o);
            if (!mevr::IsGlassMeshName(m.c_str())) continue;
            // Неинтерактивная панель — только с живой цепочкой SeqEvent_TakeDamage на самой
            // панели (как незарегистрированные 491D2D00/491D1900 в логе 26.11): глухое
            // декоративное стекло без штатного разрушения в список не берём.
            uint32_t ia = 0, im = 0; uint8_t bv = 0;
            const bool interactable = rf.BoolLoc(o, cls, "bInteractable", &ia, &im) && ia && eng.mem().Read(ia, &bv, 1) && (bv & im);
            if (!interactable && !GlassDamageChainWired(eng, o)) continue;
            if (glassList_.size() >= 64) break;
            GlassPane pane{o, {p[0], p[1], p[2]}, m, {}};
            const int co = rf.PropOffset(rf.ClassOf(o), "StaticMeshComponent");
            uint32_t comp = 0;
            if (co >= 0 && rf.U32(o + co, &comp) && comp) {
                const int bo = rf.PropOffset(rf.ClassOf(comp), "Bounds");
                float bounds[6] = {};
                if (bo >= 0 && rf.ReadBytes(comp + bo, bounds, sizeof bounds)) {
                    pane.surface.id = o;
                    for (int k = 0; k < 3; ++k) {
                        pane.surface.center[k] = bounds[k];
                        pane.surface.half[k] = bounds[3+k];
                    }
                }
            }
            glassList_.push_back(pane);
        }
    }
    // DamageType для удара: класс с «Barge» в имени, наследник DamageType (если нет — 0)
    uint32_t FindBargeDamageType(EngineLink& eng) {
        auto& rf = eng.refl(); const uint32_t dt = rf.FindClass("DamageType"); if (!dt) return 0;
        for (uint32_t i = 0; i < rf.NumObjects(); ++i) { const uint32_t o = rf.Obj(i); if (!o || rf.ClassName(o) != "Class") continue;
            const std::string n = rf.ObjName(o); if (n.find("Barge") == std::string::npos || n.rfind("Default__", 0) == 0) continue; if (rf.IsA(o, dt)) return o; }
        return 0;
    }
    // 29.11 (разбор TdMove_Barge.uc + лог 20:04: дверь «через раз», «не вся», «в другую сторону»): родной удар шлёт TakeDamage(100, ctl, HitLocation, -HitNormal (единичный, Z=0), DamageType)
    // и ещё всем «дополнительным целям» (FindAdditionalTargets: створки двустворчатых дверей). Мы слали вектор к центру двери длиной 600 — боковой толчок, и только одной створке.
    // Теперь: импульс = нормаль створки (тонкая горизонтальная ось Bounds), знак — от руки/ноги внутрь двери; урон получают и интерактивные не-стеклянные InterpActor в 2.5 м от цели.
    bool DoorDamage(EngineLink& eng, uint32_t pawn, uint32_t door, const float* hit, const float* dirOld) {
        auto& rf = eng.refl(); float dir[3] = {dirOld[0], dirOld[1], dirOld[2]}; bool fixedDir = false;
        float dc[3] = {}; float bounds[6] = {};
        const int co = rf.PropOffset(rf.ClassOf(door), "StaticMeshComponent"); uint32_t comp = 0;
        if (co >= 0 && rf.U32(door + co, &comp) && comp) { const int bo = rf.PropOffset(rf.ClassOf(comp), "Bounds");
            if (bo >= 0 && rf.ReadBytes(comp + bo, bounds, sizeof bounds)) {
                for (int k = 0; k < 3; ++k) dc[k] = bounds[k];
                const float hx = bounds[3], hy = bounds[4];
                if (std::isfinite(hx) && std::isfinite(hy) && hx > 0.f && hy > 0.f) {
                    const bool nx = hx < hy; const float toward = nx ? (dc[0] - hit[0]) : (dc[1] - hit[1]);
                    dir[0] = nx ? (toward >= 0.f ? 1.f : -1.f) : 0.f; dir[1] = nx ? 0.f : (toward >= 0.f ? 1.f : -1.f); dir[2] = 0.f; fixedDir = true; } } }
        // как родной barge: актёр, в которого реально попадает Pawn.Trace от руки к двери; если он bInteractable и не тот — удар получает и он (лог 20:43: у двери с доводчиком были только S_DoorClosingMech и стекло)
        uint32_t traced = 0; float tl[3] = {}, tn[3] = {};
        { float dcc[3] = {dc[0], dc[1], dc[2]}; float dl = std::sqrt((dcc[0]-hit[0])*(dcc[0]-hit[0]) + (dcc[1]-hit[1])*(dcc[1]-hit[1]) + (dcc[2]-hit[2])*(dcc[2]-hit[2]));
          if (fixedDir && dl > 1.f) { const float k = (dl + 60.f) / dl; const float en[3] = {hit[0] + (dcc[0]-hit[0]) * k, hit[1] + (dcc[1]-hit[1]) * k, hit[2] + (dcc[2]-hit[2]) * k};
            traced = tr_.TraceActorUe(hit, en, tl, tn); } }
        const bool ok = CallTakeDamage(eng, pawn, door, hit, dir);
        if (traced && traced != door) {
            uint32_t ia = 0, im = 0; uint8_t bv = 0; const uint32_t tc = rf.ClassOf(traced);
            const bool inter = rf.BoolLoc(traced, tc, "bInteractable", &ia, &im) && ia && eng.mem().Read(ia, &bv, 1) && (bv & im);
            MevrGameLog("[door-trace] Actor.Trace от руки к двери попал в %08X класс=%s меш=%s bInteractable=%d точка=(%.0f,%.0f,%.0f) нормаль=(%.2f,%.2f,%.2f)", traced, rf.ClassName(traced).c_str(), ReadMeshName(eng, traced).c_str(), int(inter), tl[0], tl[1], tl[2], tn[0], tn[1], tn[2]);
            if (inter) { float d2[3] = {-tn[0], -tn[1], 0.f}; const float L = std::sqrt(d2[0]*d2[0] + d2[1]*d2[1]); if (L > 1e-3f) { d2[0] /= L; d2[1] /= L; } else { d2[0] = dir[0]; d2[1] = dir[1]; }
                const bool ok3 = CallTakeDamage(eng, pawn, traced, tl, d2); MevrGameLog("[door-trace] TakeDamage на попавшего актёра: %s", ok3 ? "ок" : "ОШИБКА"); }
        } else MevrGameLog("[door-trace] Actor.Trace от руки к двери: %s", traced ? "тот же актёр" : "промах");
        int extra = 0; float p0[3] = {};
        if (ReadLoc(eng, door, p0)) {
            const uint32_t cls = rf.FindClass("InterpActor");
            for (uint32_t i = 0; i < rf.NumObjects() && cls && extra < 4; ++i) {
                const uint32_t o = rf.Obj(i); if (!o || o == door || rf.ClassOf(o) != cls) continue;
                uint32_t ia = 0, im = 0; uint8_t bv = 0; if (!rf.BoolLoc(o, cls, "bInteractable", &ia, &im) || !ia || !eng.mem().Read(ia, &bv, 1) || !(bv & im)) continue;
                float q[3]; if (!ReadLoc(eng, o, q)) continue; if (std::sqrt((q[0]-p0[0])*(q[0]-p0[0]) + (q[1]-p0[1])*(q[1]-p0[1]) + (q[2]-p0[2])*(q[2]-p0[2])) > 250.f) continue;
                const std::string m = ReadMeshName(eng, o); if (mevr::IsGlassMeshName(m.c_str())) continue;
                const bool ok2 = CallTakeDamage(eng, pawn, o, hit, dir); ++extra;
                MevrGameLog("[door-extra] доп. цель %08X %s -> TakeDamage: %s", o, m.c_str(), ok2 ? "ок" : "ОШИБКА");
            }
        }
        MevrGameLog("[door-dmg] цель %08X импульс=(%.0f,%.0f) %s, доп. целей %d", door, dir[0], dir[1], fixedDir ? "нормаль по Bounds" : "прежний вектор (Bounds не прочитать)", extra);
        return ok;
    }
    bool CallTakeDamage(EngineLink& eng, uint32_t pawn, uint32_t target, const float* hit, const float* dir, int amount = 100, uint32_t dmgType = 0) {
        auto& rf = eng.refl(); const uint32_t cls = rf.ClassOf(target), fn = rf.FindFunction(cls, "TakeDamage"); if (!fn) return false;
        uint32_t vt = 0, pe = 0; rf.U32(target, &vt); rf.U32(vt + 61 * 4, &pe); if (!pe) return false;
        std::memset(dmgBuf_, 0, sizeof dmgBuf_); uint32_t head = 0; rf.U32(fn + 0x4C, &head); int found = 0;
        const int oCtl = rf.PropOffset(rf.FindClass("Pawn"), "Controller"); uint32_t ctl = 0; if (oCtl >= 0) rf.U32(pawn + oCtl, &ctl);
        for (uint32_t c = head, n = 0; c && n < 24; ++n) {
            if (rf.ClassName(c).find("Property") == std::string::npos) break;
            const std::string nm = rf.ObjName(c); uint32_t off = 0, es = 0; rf.U32(c + 0x64, &off); rf.U32(c + 0x48, &es);
            if (off + 12 <= sizeof dmgBuf_ && off + es <= sizeof dmgBuf_) {
                if (nm == "DamageAmount" || nm == "Damage") { std::memcpy(dmgBuf_ + off, &amount, 4); ++found; }
                else if (nm == "EventInstigator" || nm == "InstigatedBy") { std::memcpy(dmgBuf_ + off, &ctl, 4); ++found; }
                else if (nm == "HitLocation") { std::memcpy(dmgBuf_ + off, hit, 12); ++found; }
                else if (nm == "Momentum" || nm == "damageMomentum") { std::memcpy(dmgBuf_ + off, dir, 12); ++found; }
                else if (nm == "DamageType") { const uint32_t dt = dmgType ? dmgType : dmgTypeCls_; std::memcpy(dmgBuf_ + off, &dt, 4); ++found; }
                else if (nm == "DamageCauser") { std::memcpy(dmgBuf_ + off, &pawn, 4); ++found; } }
            uint32_t nx = 0; if (!rf.U32(c + 0x40, &nx)) break; c = nx; }
        if (found < 4) { MevrGameLog("[barge] TakeDamage: нашёл только %d параметров", found); return false; }
        return RawCall(pe, target, fn, dmgBuf_);
    }
    // ---- Бой кулаками (ME_FIST_COMBAT_2026_10_25). Событие этапа тутора рождается на цели: TdAI_Tutorial.NotifyDamage -> OnAttackEvent(DamageType) -> ETE_*.
    // Поэтому доставка = TakeDamage(50) на ближайший TdBotPawn с родным DamageType: кулак -> MeleeLeft/Right, присед -> MeleeCrouch, прыжок -> MeleeAir, подкат -> MeleeSlide.
    // Тип обязан совпасть с этапом (чужой тип сбрасывает этап), его выбирает FistStrike по состоянию игрока. Выключатель: файл MeVR\fist.off.
    mevr::FistOut fistPendR_; DWORD fistPendT_ = 0;
    mevr::FistStrike fist_; std::unordered_map<uint32_t, bool> botClsMemo_; uint32_t fistTarget_ = 0, botCls_ = 0, fistDt_[6] = {}; mevr::VaultKick vaultKick_; bool fistSlideBrake_ = false; DWORD fistBlockT_ = 0, fistTailT_ = 0, fistChkT_ = 0, fistWalkT_ = 0; int fistChkStage_ = 0, fistChkEvt_ = 0; uint32_t fistTailMask_ = 0; float fistTailAmp_ = 0.f; double fistDiagV_[2] = {0, 0}, fistDiagGap_[2] = {1e9, 1e9}, fistDiagPrev_[2][3] = {}; bool fistDiagHave_[2] = {false, false}; int fistDtTries_ = 0; DWORD fistDtT_ = 0; bool fistOff_ = false; DWORD fistFindT_ = 0, fistFileT_ = 0, fistLogT_ = 0; float fistR_ = 34.f, fistHH_ = 90.f;
    uint32_t FindFistTarget(EngineLink& eng, uint32_t pawn, const float* pl, const double* fwd) {
        auto& rf = eng.refl(); if (!botCls_) botCls_ = rf.FindClass("TdBotPawn"); if (!botCls_) return 0;
        std::vector<uint32_t> cand; std::vector<std::array<double, 3>> cp;   // кандидаты, затем выбор с учётом направления взгляда (core/target_pick.hpp)
        for (uint32_t i = 0; i < rf.NumObjects(); ++i) {
            const uint32_t o = rf.Obj(i); if (!o || o == pawn) continue; const uint32_t c = rf.ClassOf(o); if (!c) continue;
            auto it = botClsMemo_.find(c); if (it == botClsMemo_.end()) it = botClsMemo_.emplace(c, rf.IsA(c, botCls_)).first; if (!it->second) continue;   // IsA по цепочке — один раз на класс
            if (rf.ObjName(o).find("Default__") == 0) continue;
            int32_t hp = 1; if (eng.hpOffset() >= 0 && rf.ReadBytes(o + eng.hpOffset(), &hp, 4) && hp <= 0) continue;   // мёртвых не бьём
            float p[3]; if (!ReadLoc(eng, o, p)) continue; cand.push_back(o); cp.push_back({p[0], p[1], p[2]}); }
        if (cand.empty()) return 0;
        const double pw[3] = {pl[0], pl[1], pl[2]}; std::vector<double> flat; flat.reserve(cp.size() * 3); for (auto& a : cp) for (double v : a) flat.push_back(v);
        const int k = mevr::PickTarget(reinterpret_cast<const double(*)[3]>(flat.data()), (int)cand.size(), pw, fwd);
        return k >= 0 ? cand[k] : 0;
    }
    // Размеры капсулы цели: Actor.CollisionComponent -> CylinderComponent.CollisionRadius/CollisionHeight (полувысота); не прочиталось — 34/90
    void ReadFistCylinder(EngineLink& eng, uint32_t bot) {
        auto& rf = eng.refl(); fistR_ = 34.f; fistHH_ = 90.f; const int oColl = rf.PropOffset(rf.FindClass("Actor"), "CollisionComponent"); uint32_t comp = 0;
        if (oColl < 0 || !rf.U32(bot + oColl, &comp) || !comp) return; const uint32_t cc = rf.ClassOf(comp);
        const int oR = rf.PropOffset(cc, "CollisionRadius"), oH = rf.PropOffset(cc, "CollisionHeight"); float r = 0, h = 0;
        if (oR >= 0 && oH >= 0 && rf.ReadBytes(comp + oR, &r, 4) && rf.ReadBytes(comp + oH, &h, 4) && r > 5.f && r < 200.f && h > 20.f && h < 300.f) { fistR_ = r; fistHH_ = h; } }
    uint32_t FindDmgTypeByName(EngineLink& eng, const char* want) {
        auto& rf = eng.refl();
        for (uint32_t i = 0; i < rf.NumObjects(); ++i) { const uint32_t o = rf.Obj(i); if (!o || rf.ClassName(o) != "Class") continue; if (rf.ObjName(o) == want) return o; }
        return 0;
    }
    // Проба (жалоба 25.10: Целеста на зиплайне/воллране «сбрасывается» посреди показа): раз в 0.4 с лог положения/физики/состояния каждого TdBotPawn на этапах 8 (воллран) и 18 (зиплайн)
    DWORD celProbeT_ = 0; std::unordered_map<uint32_t, std::array<float, 3>> celLast_, celBone_; std::unordered_map<uint32_t, bool> celHid_;
    // Диагностика сброса Целесты на зиплайне (этапы 17–19; сброс на старт при неподвижном игроке, 25.10): позиция каждого Matinee (SeqAct_Interp.Position) — рестарт виден как падение позиции — и вход/выход пешки в радиус 500 uu от любых Volume/Trigger/чекпоинтов.
    std::unordered_map<uint32_t, float> zipPos_; std::unordered_map<uint32_t, bool> zipNear_; DWORD zipT_ = 0;
    std::vector<std::pair<uint32_t, int>> zipList_; DWORD zipListT_ = 0;
    void ZipProbe(EngineLink& eng, uint32_t pawn, DWORD nw) {
        if (nw - zipT_ < 100) return; zipT_ = nw; auto& rf = eng.refl();
        const uint32_t ci = rf.FindClass("SeqAct_Interp"), cv = rf.FindClass("Volume"), ct = rf.FindClass("Trigger"), cp = rf.FindClass("TdTutorialCheckpoint"); float pl[3] = {}; if (!eng.mem().Read(pawn + eng.locOffset(), pl, 12)) return;
        if (nw - zipListT_ > 2500) {   // полный обход объектов — раз в 2.5 с (раз в 100 мс давал лаги, 25.10); между ними опрашиваем только список кандидатов
            zipListT_ = nw; zipList_.clear();
            for (uint32_t i = 0; i < rf.NumObjects() && zipList_.size() < 160; ++i) {
                const uint32_t ob = rf.Obj(i); if (!ob || ob == pawn) continue; const uint32_t c = rf.ClassOf(ob); if (!c) continue;
                if (ci && rf.IsA(c, ci)) { if (rf.ObjName(ob).find("Default__") != 0) zipList_.push_back({ob, 0}); continue; }
                if (!((cv && rf.IsA(c, cv)) || (ct && rf.IsA(c, ct)) || (cp && rf.IsA(c, cp)))) continue;
                float p[3] = {}; if (!ReadLoc(eng, ob, p)) continue; const double dd = std::hypot(std::hypot((double)p[0] - pl[0], (double)p[1] - pl[1]), (double)p[2] - pl[2]); if (dd < 1200.0 && rf.ObjName(ob).find("Default__") != 0) zipList_.push_back({ob, 1}); }
        }
        int lines = 0;
        for (const auto& e : zipList_) { if (lines >= 14) break; const uint32_t ob = e.first; const uint32_t c = rf.ClassOf(ob); if (!c) continue;
            if (e.second == 0) { const int oP = rf.PropOffset(c, "Position"); float pos = 0; if (oP < 0 || !rf.ReadBytes(ob + oP, &pos, 4)) continue;
                auto it = zipPos_.find(ob); if (it == zipPos_.end()) { zipPos_[ob] = pos; continue; }
                if (pos < it->second - 0.3f) { MevrGameLog("[zip] этап=%d Matinee %s %08X Position %.2f -> %.2f <<< ОТКАТ/РЕСТАРТ | игрок (%.0f,%.0f,%.0f)", tutActive_, rf.ObjName(ob).c_str(), ob, it->second, pos, pl[0], pl[1], pl[2]); ++lines; }
                it->second = pos; continue; }
            float p[3] = {}; if (!ReadLoc(eng, ob, p)) continue; const double d = std::sqrt((double)(p[0] - pl[0]) * (p[0] - pl[0]) + (double)(p[1] - pl[1]) * (p[1] - pl[1]) + (double)(p[2] - pl[2]) * (p[2] - pl[2]));
            const bool inR = d < 300.0; auto it = zipNear_.find(ob); const bool was = it != zipNear_.end() && it->second; zipNear_[ob] = inR;
            if (inR != was) { MevrGameLog("[zip] этап=%d игрок %s в 300 uu от %s %s %08X (%.0f,%.0f,%.0f) расстояние=%.0f | игрок (%.0f,%.0f,%.0f)", tutActive_, inR ? "ВОШЁЛ" : "вышел", rf.ClassName(c).c_str(), rf.ObjName(ob).c_str(), ob, p[0], p[1], p[2], d, pl[0], pl[1], pl[2]); ++lines; } }
    }
    // Быстрая проба зиплайна (этапы 17–19): раз в ~100 мс кость Hips и возраст рендера каждой SkeletalMeshActor из списка, найденного полным обходом; пишем рывок Hips >60 uu и смену «не рендерится»
    // Гипотеза пользователя 31.10 (по логу celeste-fast: Целеста не рендерится 0.3–1.6 с, а её Hips-корень Matinee продолжает двигать): без bUpdateSkelWhenNotRendered скелет вне кадра не обновляется,
    // и анимация после возвращения в кадр стартует заново. На этапах 17–19 включаем обновление скелета вне кадра у SkeletalMeshActor (выкл. файлом \MeVR\celeste_keep.off).
    DWORD celKeepT_ = 0; std::vector<uint32_t> celKeepList_; std::unordered_map<uint32_t, bool> celKeepDone_; DWORD celKeepScanT_ = 0;
    void KeepCelesteAnim(EngineLink& eng, DWORD nw) {
        if (nw - celKeepT_ < 1000) return; celKeepT_ = nw; auto& rf = eng.refl(); const uint32_t sk = rf.FindClass("SkeletalMeshActor"); if (!sk) return;
        static DWORD offT = 0; static bool off = false; if (nw - offT > 3000) { offT = nw; off = FileExists(L"\\MeVR\\celeste_keep.off"); } if (off) return;
        if (celKeepList_.empty() || nw - celKeepScanT_ > 8000) { celKeepScanT_ = nw; celKeepList_.clear();
            for (uint32_t i = 0; i < rf.NumObjects() && celKeepList_.size() < 48; ++i) { const uint32_t ob = rf.Obj(i); if (!ob) continue; const uint32_t c = rf.ClassOf(ob); if (!c || !rf.IsA(c, sk)) continue; if (rf.ObjName(ob).find("Default__") == 0) continue; celKeepList_.push_back(ob); } }
        for (const uint32_t ob : celKeepList_) { const uint32_t c = rf.ClassOf(ob); if (!c) continue; const int oC = rf.PropOffset(c, "SkeletalMeshComponent"); uint32_t comp = 0; if (oC < 0 || !rf.U32(ob + oC, &comp) || !comp) continue;
            int k = 0; for (const char* nm : {"bUpdateSkelWhenNotRendered", "bTickAnimNodesWhenNotRendered"}) { const uint32_t key = ob + (uint32_t)k++; const bool first = !celKeepDone_[key]; celKeepDone_[key] = true; uint32_t a = 0, m = 0;
                if (!rf.BoolLoc(comp, rf.ClassOf(comp), nm, &a, &m)) { if (first) MevrGameLog("[celeste] %s %08X: свойство %s не найдено", rf.ObjName(ob).c_str(), ob, nm); continue; }
                uint32_t v = 0; if (!eng.mem().Read(a, &v, 4)) continue; if (v & m) { if (first) MevrGameLog("[celeste] %s %08X: %s уже включён", rf.ObjName(ob).c_str(), ob, nm); continue; }
                v |= m; eng.mem().Write(a, &v, 4); MevrGameLog("[celeste] %s %08X: %s включён (обновление скелета вне кадра)", rf.ObjName(ob).c_str(), ob, nm); } } }
    // Гипотеза по логам 31.10 (3 из 3 сбросов Целесты в начало идут после «не рендерится» >0.5 с; такие же паузы <0.5 с без сброса): уровень/скрипт телепортирует её, если её давно не рисовали.
    // VR-камера по-другому отсекает объекты, поэтому для скрипта она «невидима», хотя игрок смотрит. Пока стоит этап 17–19, подмешиваем LastRenderTime = TimeSeconds у SkeletalMeshActor и его компонента.
    // Слоумо ME = Game.SetGameSpeed -> WorldInfo.TimeDilation (TdPlayerController.UpdateReactionTime, туториал TdSPTutorialGame). Наше тело идёт по Traversal в реальном времени,
    // поэтому масштаб уходит в ядро (физика тела — во внутриигровом времени). Тело (клипы) замедляем слабее: CustomTimeDilation пешки возвращает долю реального времени.
    float lastWroteYaw_ = 0.f; bool haveWroteYaw_ = false, recTake_ = false; DWORD recWinT_ = 0, recSkipUntil_ = 0;   // рецентр взгляда (см. [recenter])
    DWORD snatchUntilT_ = 0, snatchBlockT_ = 0;
    bool cineSlowOn_ = false; bool ropeburnNow_ = false; DWORD recLastT_ = 0;
    double slowTs_ = 1.0; bool slowCtdOn_ = false; float slowCtdOld_ = 1.f; uint32_t slowCtdPawn_ = 0; DWORD slowLogT_ = 0, slowOffT_ = 0; bool slowOff_ = false;
    static constexpr double kSlowBodyBack = 0.35;   // 0 — тело замедлено как мир, 1 — тело идёт в реальном времени
    double SlowMoTick(EngineLink& eng, uint32_t pawn) {
        auto& rf = eng.refl(); static int oW = -2, oT = -2, oC = -2; if (oW == -2) { oW = rf.PropOffset(rf.ClassOf(pawn), "WorldInfo"); oC = rf.PropOffset(rf.FindClass("Actor"), "CustomTimeDilation"); }
        double ts = 1.0; uint32_t wi = 0;
        if (oW >= 0 && rf.U32(pawn + oW, &wi) && wi) { if (oT == -2) oT = rf.PropOffset(rf.ClassOf(wi), "TimeDilation"); float td = 1.f; if (oT >= 0 && rf.ReadBytes(wi + oT, &td, 4) && td > 0.04f && td < 1.5f) ts = std::min(1.0, (double)td); }
        const DWORD nw = GetTickCount(); if (nw - slowOffT_ > 3000) { slowOffT_ = nw; slowOff_ = FileExists(L"\\MeVR\\slowmo_body.off"); }
        if (slowCtdOn_ && slowCtdPawn_ != pawn) slowCtdOn_ = false;   // пешку пересоздали (загрузка уровня): старое значение не восстанавливаем
        const bool want = ts < 0.97 && !slowOff_ && oC >= 0;
        if (want) { const double back = ts + (1.0 - ts) * kSlowBodyBack; const float ctd = (float)std::clamp(back / ts, 1.0, 3.0);
            if (!slowCtdOn_) { slowCtdOn_ = true; slowCtdPawn_ = pawn; rf.ReadBytes(pawn + oC, &slowCtdOld_, 4); if (!(slowCtdOld_ > 0.01f)) slowCtdOld_ = 1.f; }
            eng.mem().Write(pawn + oC, &ctd, 4); }
        else if (slowCtdOn_) { slowCtdOn_ = false; eng.mem().Write(pawn + oC, &slowCtdOld_, 4); MevrGameLog("[slowmo] конец: CustomTimeDilation пешки возвращён (%.2f)", slowCtdOld_); }
        if (std::fabs(ts - slowTs_) > 0.04 && nw - slowLogT_ > 400) { slowLogT_ = nw; MevrGameLog("[slowmo] TimeDilation=%.2f -> физика тела x%.2f, тело (клипы) x%.2f", ts, ts, ts + (1.0 - ts) * kSlowBodyBack); slowTs_ = ts; }
        else if (ts >= 0.97) slowTs_ = ts;
        return ts;
    }
    DWORD celRenderT_ = 0; std::unordered_map<uint32_t, bool> celRenderLog_;
    void KeepCelesteRender(EngineLink& eng, uint32_t pawn, DWORD nw) {
        if (nw - celRenderT_ < 50 || celKeepList_.empty()) return; celRenderT_ = nw; static DWORD offT = 0; static bool off = false; if (nw - offT > 3000) { offT = nw; off = FileExists(L"\\MeVR\\celeste_keep.off"); } if (off) return;
        auto& rf = eng.refl(); uint32_t wi = 0; const int oW = rf.PropOffset(rf.ClassOf(pawn), "WorldInfo"); float ts = 0; if (oW < 0 || !rf.U32(pawn + oW, &wi) || !wi) return; const int oT = rf.PropOffset(rf.ClassOf(wi), "TimeSeconds"); if (oT < 0 || !rf.ReadBytes(wi + oT, &ts, 4)) return;
        for (const uint32_t ob : celKeepList_) { const uint32_t c = rf.ClassOf(ob); if (!c) continue; const int oA = rf.PropOffset(c, "LastRenderTime"); if (oA >= 0) eng.mem().Write(ob + oA, &ts, 4);
            const int oC = rf.PropOffset(c, "SkeletalMeshComponent"); uint32_t comp = 0; if (oC >= 0 && rf.U32(ob + oC, &comp) && comp) { const int oL = rf.PropOffset(rf.ClassOf(comp), "LastRenderTime"); if (oL >= 0) eng.mem().Write(comp + oL, &ts, 4);
                if (!celRenderLog_[ob]) { celRenderLog_[ob] = true; MevrGameLog("[celeste] %s %08X: LastRenderTime подмешивается (актёр %s, компонент %s)", rf.ObjName(ob).c_str(), ob, oA >= 0 ? "да" : "нет свойства", oL >= 0 ? "да" : "нет свойства"); } } } }
    DWORD botRenderT_ = 0; uint32_t botKeep_ = 0;
    // Бой с Целестой (TdBotPawn): та же подмена «давно не рисовали» для самого бота и его меша + обновление скелета вне кадра (31.10: Целеста снова пропадает).
    void KeepBotRender(EngineLink& eng, uint32_t pawn, DWORD nw) {
        if (!fistTarget_ || nw - botRenderT_ < 50) return; botRenderT_ = nw; static DWORD offT = 0; static bool off = false; if (nw - offT > 3000) { offT = nw; off = FileExists(L"\MeVR\celeste_keep.off"); } if (off) return;
        auto& rf = eng.refl(); uint32_t wi = 0; const int oW = rf.PropOffset(rf.ClassOf(pawn), "WorldInfo"); float ts = 0; if (oW < 0 || !rf.U32(pawn + oW, &wi) || !wi) return; const int oT = rf.PropOffset(rf.ClassOf(wi), "TimeSeconds"); if (oT < 0 || !rf.ReadBytes(wi + oT, &ts, 4)) return;
        const uint32_t ob = fistTarget_, c = rf.ClassOf(ob); if (!c) return; const int oA = rf.PropOffset(c, "LastRenderTime"); if (oA >= 0) eng.mem().Write(ob + oA, &ts, 4);
        const int oM = rf.PropOffset(rf.FindClass("TdPawn"), "Mesh3p"); uint32_t comp = 0; if (oM < 0 || !rf.U32(ob + oM, &comp) || !comp) return;
        const int oL = rf.PropOffset(rf.ClassOf(comp), "LastRenderTime"); if (oL >= 0) eng.mem().Write(comp + oL, &ts, 4);
        if (botKeep_ != ob) { botKeep_ = ob; for (const char* nm : {"bUpdateSkelWhenNotRendered", "bTickAnimNodesWhenNotRendered"}) { uint32_t a = 0, m = 0, v = 0; if (rf.BoolLoc(comp, rf.ClassOf(comp), nm, &a, &m) && eng.mem().Read(a, &v, 4) && !(v & m)) { v |= m; eng.mem().Write(a, &v, 4); } }
            MevrGameLog("[celeste] бот %08X: LastRenderTime подмешивается (актёр %s, Mesh3p %s), обновление скелета вне кадра включено", ob, oA >= 0 ? "да" : "нет", oL >= 0 ? "да" : "нет"); }
    }
    DWORD coilRetouchT_ = 0; std::vector<uint32_t> celActors_; DWORD celFastT_ = 0; std::unordered_map<uint32_t, std::array<float, 3>> celFastPos_; std::unordered_map<uint32_t, bool> celFastHid_;
    void CelesteFast(EngineLink& eng, uint32_t pawn, DWORD nw) {
        if (nw - celFastT_ < 100) return; celFastT_ = nw; auto& rf = eng.refl();
        static const char* bn[1] = {"Hips"}; static uint32_t bi[1] = {}; static bool bt = false; if (!bt) { bt = true; rf.FindNameIndices(bn, bi, 1); } if (!bi[0]) return;
        uint32_t wi = 0; const int oW = rf.PropOffset(rf.ClassOf(pawn), "WorldInfo"); float ts = 0; if (oW < 0 || !rf.U32(pawn + oW, &wi) || !wi) return; const int oT = rf.PropOffset(rf.ClassOf(wi), "TimeSeconds"); if (oT < 0 || !rf.ReadBytes(wi + oT, &ts, 4)) return;
        for (const uint32_t ob : celActors_) { const uint32_t c = rf.ClassOf(ob); if (!c) continue; uint32_t comp = 0; const int oC = rf.PropOffset(c, "SkeletalMeshComponent"); if (oC < 0 || !rf.U32(ob + oC, &comp) || !comp) continue;
            unsigned char vb[16] = {}; uint64_t rr = 0; if (!CallNamed(eng, comp, "GetBoneLocation", {{"BoneName", (uint64_t)bi[0], 8}}, &rr, vb)) continue; float bv[3] = {}; std::memcpy(bv, vb, 12); if (bv[0] == 0.f && bv[1] == 0.f && bv[2] == 0.f) continue;
            float lr = 0; const int oL = rf.PropOffset(rf.ClassOf(comp), "LastRenderTime"); const float age = (oL >= 0 && rf.ReadBytes(comp + oL, &lr, 4)) ? ts - lr : -1.f; const bool hid = age > 0.25f;
            auto ip = celFastPos_.find(ob); auto ih = celFastHid_.find(ob);
            const float dd = ip == celFastPos_.end() ? 0.f : std::sqrt((bv[0] - ip->second[0]) * (bv[0] - ip->second[0]) + (bv[1] - ip->second[1]) * (bv[1] - ip->second[1]) + (bv[2] - ip->second[2]) * (bv[2] - ip->second[2]));
            const bool flip = ih != celFastHid_.end() && ih->second != hid;
            if (dd > 60.f || flip) MevrGameLog("[celeste-fast] этап=%d %08X Hips=(%.0f,%.0f,%.0f) рывок=%.0f рендер=%s (возраст %.2f с)", tutActive_, ob, bv[0], bv[1], bv[2], dd, hid ? "НЕТ" : "да", age);
            celFastPos_[ob] = {bv[0], bv[1], bv[2]}; celFastHid_[ob] = hid; } }
    // [menubtn] (MEVR_MENUPROBE=1, по умолчанию выкл.; только чтение): кнопки родных меню при смене экрана. Снимает риск спеки N-MENU-3: есть ли GamepadSettingsButton и в какой сцене. Обход GObjects только на смене экрана, ≤200 строк.
    void MenuButtonsProbe(EngineLink& eng) {
        static const bool on = [] { const char* e = std::getenv("MEVR_MENUPROBE"); return e && e[0] == '1'; }(); static int nLog = 0; if (!on || nLog >= 200) return;
        auto& rf = eng.refl(); const uint32_t btn = rf.FindClass("UILabelButton"); if (!btn) { MevrGameLog("[menubtn] класс UILabelButton не найден"); return; }
        for (uint32_t i = 0; i < rf.NumObjects() && nLog < 200; ++i) {
            const uint32_t ob = rf.Obj(i); if (!ob) continue; const uint32_t c = rf.ClassOf(ob); if (!c || !rf.IsA(c, btn)) continue;
            const std::string nm = rf.ObjName(ob); if (nm.find("Default__") == 0) continue;
            const uint32_t o1 = rf.Outer(ob), o2 = o1 ? rf.Outer(o1) : 0;
            MevrGameLog("[menubtn] %s %08X внутри %s / %s", nm.c_str(), ob, o1 ? rf.ObjName(o1).c_str() : "-", o2 ? rf.ObjName(o2).c_str() : "-"); ++nLog; }
    }
    // [cineactors] (MEVR_CINEACTORS=1, по умолчанию выкл.; только чтение): жалоба 04.11 «сумка в катсцене крутится». Лог не называет актёра сумки и её крепление. В катсцене раз в 0.5 с: подвижные актёры у камеры рендера, Base/кость и смена поворота. Обход GObjects дорогой, поэтому только под флагом; ≤600 строк.
    void CineActorsProbe(EngineLink& eng, uint32_t pawn) {
        static const int mode = [] { const char* e = std::getenv("MEVR_CINEACTORS"); return e ? atoi(e) : 0; }(); if (mode <= 0 || !pawn || !mevr_game::g_cineNow.load()) return;   // 1: все классы раз в 0.5 с; 2: только SkeletalMeshActor раз в 0.1 с
        static DWORD tp = 0; static int nLog = 0; const DWORD nw = GetTickCount(); if (nw - tp < (mode == 2 ? 100u : 500u) || nLog >= (mode == 2 ? 1500 : 600)) return; tp = nw;
        struct Seen { float p[3]; int r[3]; }; static std::map<uint32_t, Seen> seen;
        auto& rf = eng.refl(); const uint32_t cls[4] = {rf.FindClass("SkeletalMeshActor"), rf.FindClass("KActor"), rf.FindClass("InterpActor"), rf.FindClass("DynamicSMActor")};
        const float cx = mevr_game::g_renderCamX.load(), cy = mevr_game::g_renderCamY.load(), cz = mevr_game::g_renderCamZ.load(); int lines = 0;
        for (uint32_t i = 0; i < rf.NumObjects() && lines < 20; ++i) {
            const uint32_t ob = rf.Obj(i); if (!ob || ob == pawn) continue; const uint32_t c = rf.ClassOf(ob); if (!c) continue;
            bool want = false; for (uint32_t k : cls) if (k && rf.IsA(c, k) && (mode != 2 || k == cls[0])) want = true; if (!want) continue;
            const std::string nm = rf.ObjName(ob); if (nm.find("Default__") == 0) continue;
            float p[3] = {}; if (!ReadLoc(eng, ob, p)) continue; const float dx = p[0] - cx, dy = p[1] - cy, dz = p[2] - cz; if (dx * dx + dy * dy + dz * dz > 2000.f * 2000.f) continue;
            int r[3] = {}; const int oR = rf.PropOffset(c, "Rotation"); if (oR >= 0) rf.ReadBytes(ob + oR, r, 12);
            auto it = seen.find(ob); const bool isNew = it == seen.end(); float dRot = 0.f, dPos = 0.f;
            if (!isNew) { for (int k = 0; k < 3; ++k) dRot = std::max(dRot, std::fabs((float)(int16_t)(uint16_t)(r[k] - it->second.r[k])) * 360.f / 65536.f); for (int k = 0; k < 3; ++k) dPos = std::max(dPos, std::fabs(p[k] - it->second.p[k])); if (dRot < 5.f && dPos < 5.f) continue; }
            uint32_t base = 0, bone = 0; unsigned char ph = 0; const int oB = rf.PropOffset(c, "Base"), oN = rf.PropOffset(c, "BaseBoneName"), oP = rf.PropOffset(c, "Physics"); if (oB >= 0) rf.U32(ob + oB, &base); if (oN >= 0) rf.U32(ob + oN, &bone); if (oP >= 0) rf.ReadBytes(ob + oP, &ph, 1);
            float age = -1.f; { uint32_t comp = 0, wi = 0; float ts = 0, lr = 0; const int oC = rf.PropOffset(c, "SkeletalMeshComponent"), oW = rf.PropOffset(rf.ClassOf(pawn), "WorldInfo"); if (oC >= 0 && oW >= 0 && rf.U32(ob + oC, &comp) && comp && rf.U32(pawn + oW, &wi) && wi) { const int oT = rf.PropOffset(rf.ClassOf(wi), "TimeSeconds"), oL = rf.PropOffset(rf.ClassOf(comp), "LastRenderTime"); if (oT >= 0 && oL >= 0 && rf.ReadBytes(wi + oT, &ts, 4) && rf.ReadBytes(comp + oL, &lr, 4)) age = ts - lr; } }

            std::string meshName = "-"; { uint32_t comp = 0, sm = 0; const int oC = rf.PropOffset(c, "SkeletalMeshComponent"); if (oC >= 0 && rf.U32(ob + oC, &comp) && comp) { const int oM = rf.PropOffset(rf.ClassOf(comp), "SkeletalMesh"); if (oM >= 0 && rf.U32(comp + oM, &sm) && sm) meshName = rf.ObjName(sm); } }

            float bl[3] = {}, pl[3] = {}; if (base) ReadLoc(eng, base, bl); ReadLoc(eng, pawn, pl);
            MevrGameLog("[cineactors] %s %s %08X loc=(%.0f,%.0f,%.0f) rot=(%d,%d,%d) dRot=%.0f dPos=%.0f phys=%d base=%s %08X своя=%d baseLoc=(%.0f,%.0f,%.0f) pawnLoc=(%.0f,%.0f,%.0f) меш=%s кость=%s рендер=%.2f с", rf.ClassName(ob).c_str(), nm.c_str(), ob, p[0], p[1], p[2], r[0], r[1], r[2], dRot, dPos, (int)ph, base ? rf.ObjName(base).c_str() : "-", base, base == pawn ? 1 : 0, bl[0], bl[1], bl[2], pl[0], pl[1], pl[2], meshName.c_str(), bone ? rf.Name(bone).c_str() : "-", age);
            Seen s; std::memcpy(s.p, p, sizeof p); std::memcpy(s.r, r, sizeof r); seen[ob] = s; ++lines; ++nLog; }
        static DWORD tpw = 0; if (mode == 2 && nw - tpw >= 500) { tpw = nw; const uint32_t pc = rf.FindClass("Pawn"); int np = 0;   // кто ещё в сцене: кому могла достаться сумка
            for (uint32_t i = 0; pc && i < rf.NumObjects() && np < 6; ++i) { const uint32_t ob = rf.Obj(i); if (!ob || ob == pawn) continue; const uint32_t c = rf.ClassOf(ob); if (!c || !rf.IsA(c, pc)) continue; const std::string nm = rf.ObjName(ob); if (nm.find("Default__") == 0) continue; float q[3] = {}; if (!ReadLoc(eng, ob, q)) continue; MevrGameLog("[cinepawn] %s %s %08X loc=(%.0f,%.0f,%.0f)", rf.ClassName(ob).c_str(), nm.c_str(), ob, q[0], q[1], q[2]); ++np; ++nLog; } }
    }
    void CelesteProbe(EngineLink& eng, uint32_t pawn, DWORD nw) {
        if (nw - celProbeT_ < 1500) return; celProbeT_ = nw; celActors_.clear(); static int dumpStage = -99; const bool dump = dumpStage != tutActive_; dumpStage = tutActive_; int dumped = 0;
        auto& rf = eng.refl(); const uint32_t pc = rf.FindClass("Pawn"), sk = rf.FindClass("SkeletalMeshActor"); if (!pc) return;   // Целеста в показе — матинэ/скрипт, не только TdBotPawn
        int lines = 0;
        for (uint32_t i = 0; i < rf.NumObjects() && lines < 12; ++i) {
            const uint32_t ob = rf.Obj(i); if (!ob || ob == pawn) continue; const uint32_t c = rf.ClassOf(ob); if (!c || !(rf.IsA(c, pc) || (sk && rf.IsA(c, sk)))) continue;
            if (rf.ObjName(ob).find("Default__") == 0) continue;
            float p[3] = {}; if (!ReadLoc(eng, ob, p)) continue;
            if (dump && dumped < 14 && (rf.ObjName(ob).find("eleste") != std::string::npos || rf.IsA(c, pc))) { ++dumped; MevrGameLog("[celeste] этап=%d список: %s %08X (%.0f,%.0f,%.0f)", tutActive_, rf.ObjName(ob).c_str(), ob, p[0], p[1], p[2]); }
            if (sk && rf.IsA(c, sk)) { if (celActors_.size() < 12) celActors_.push_back(ob);   // Matinee/клип двигает кости, а не Location: следим за костью корня (прогон 25.10: Целеста на зиплайне не меняла Location)
                static const char* bn[3] = {"Hips", "Root", "Pelvis"}; static uint32_t bi[3] = {}; static bool bt = false; if (!bt) { bt = true; rf.FindNameIndices(bn, bi, 3); }
                const int oC = rf.PropOffset(c, "SkeletalMeshComponent"); uint32_t comp = 0;
                if (oC >= 0 && rf.U32(ob + oC, &comp) && comp) for (int k = 0; k < 3; ++k) { if (!bi[k]) continue; unsigned char vb[16] = {}; uint64_t rr = 0; float bv[3] = {};
                    if (!CallNamed(eng, comp, "GetBoneLocation", {{"BoneName", (uint64_t)bi[k], 8}}, &rr, vb)) continue; std::memcpy(bv, vb, 12); if (bv[0] == 0.f && bv[1] == 0.f && bv[2] == 0.f) continue;
                    auto bt2 = celBone_.find(ob); if (bt2 == celBone_.end()) { celBone_[ob] = {bv[0], bv[1], bv[2]}; break; }
                    const float dd = std::sqrt((bv[0] - bt2->second[0]) * (bv[0] - bt2->second[0]) + (bv[1] - bt2->second[1]) * (bv[1] - bt2->second[1]) + (bv[2] - bt2->second[2]) * (bv[2] - bt2->second[2]));
                    if (dd > 5.f && lines < 12) { MevrGameLog("[celeste] этап=%d КОСТЬ %s %s %08X (%.0f,%.0f,%.0f) сдвиг=%.0f%s", tutActive_, bn[k], rf.ObjName(ob).c_str(), ob, bv[0], bv[1], bv[2], dd, dd > 150.f ? " <<< СКАЧОК" : ""); ++lines; bt2->second = {bv[0], bv[1], bv[2]}; }
                    break; }
                {   // гипотеза пользователя 31.10: Целеста на время не рендерится (куллинг) и анимация обнуляется, звук идёт. Пишем смену «не рендерится >0.25 с» по LastRenderTime компонента
                    uint32_t comp2 = 0, wi = 0; float ts = 0, lr = 0; const int oC2 = rf.PropOffset(c, "SkeletalMeshComponent"), oW = rf.PropOffset(rf.ClassOf(pawn), "WorldInfo");
                    if (oC2 >= 0 && oW >= 0 && rf.U32(ob + oC2, &comp2) && comp2 && rf.U32(pawn + oW, &wi) && wi) {
                        const int oT = rf.PropOffset(rf.ClassOf(wi), "TimeSeconds"), oL = rf.PropOffset(rf.ClassOf(comp2), "LastRenderTime");
                        if (oT >= 0 && oL >= 0 && rf.ReadBytes(wi + oT, &ts, 4) && rf.ReadBytes(comp2 + oL, &lr, 4)) {
                            const bool hid = ts - lr > 0.25f; auto ih = celHid_.find(ob);
                            if (ih == celHid_.end()) celHid_[ob] = hid;
                            else if (ih->second != hid) { ih->second = hid; MevrGameLog("[celeste] этап=%d %s %08X %s (возраст рендера %.2f с)", tutActive_, rf.ObjName(ob).c_str(), ob, hid ? "ПЕРЕСТАЛА рендериться" : "снова рендерится", ts - lr); }
                        } } } }
            auto it = celLast_.find(ob); if (it == celLast_.end()) { celLast_[ob] = {p[0], p[1], p[2]}; continue; }   // первое появление не пишем: ищем только движущиеся
            const float d = std::sqrt((p[0] - it->second[0]) * (p[0] - it->second[0]) + (p[1] - it->second[1]) * (p[1] - it->second[1]) + (p[2] - it->second[2]) * (p[2] - it->second[2])); if (d < 1.f) continue;
            const int offPhys = rf.PropOffset(rf.ClassOf(ob), "Physics"); unsigned char ph = 0; if (offPhys >= 0) rf.ReadBytes(ob + offPhys, &ph, 1);
            MevrGameLog("[celeste] этап=%d %s %08X loc=(%.0f,%.0f,%.0f) сдвиг=%.0f phys=%d state=%s", tutActive_, rf.ObjName(ob).c_str(), ob, p[0], p[1], p[2], d, (int)ph, rf.ObjName(StateOf(eng, ob)).c_str());
            it->second = {p[0], p[1], p[2]}; ++lines;
        }
    }
    void FistTick(EngineLink& eng, uint32_t pawn, const mevr::DriveOut& o, double dt, bool jumped) {
        const DWORD nw = GetTickCount();
        {   // родное выхватывание нельзя отменять ударом: пока игрок в MOVE_Snatch (18) и 0.5 с после — удары мода и новые приёмы молчат
            auto& rfS = eng.refl(); static const int oMsF = [&] { const uint32_t tc = rfS.FindClass("TdPawn"); return tc ? rfS.PropOffset(tc, "MovementState") : -1; }(); unsigned char msF = 0;
            if (pawn && oMsF >= 0 && rfS.ReadBytes(pawn + oMsF, &msF, 1) && msF == 18) snatchBlockT_ = nw + 500;
            if (snatchBlockT_ && nw < snatchBlockT_) return; }
        if (nw - fistFileT_ > 500) { fistFileT_ = nw; fistOff_ = FileExists(L"\\MeVR\\fist.off"); }
        if (fistChkT_ && nw >= fistChkT_) {   // пинок в прыжке/подкате: прямой TakeDamage не засчитал этап (лог 25.10: 5 ударов MeleeAir без смены EMC) -> шлём ETE_JumpKick/SlideKick напрямую
            fistChkT_ = 0;
            if (tutActive_ == fistChkStage_) { TutNotify(eng, pawn, 0, fistChkEvt_); fistWalkT_ = nw + 6000; MevrGameLog("[fist] EMC этапа %d не сдвинулся за 0.5 с -> TutNotify(ETE %d) напрямую; ждём посадку и шлём MOVE_Walking (CP24 ждёт Walking/Crouch после пинка)", fistChkStage_, fistChkEvt_); }
            else MevrGameLog("[fist] этап %d засчитан штатно (EMC теперь %d)", fistChkStage_, tutActive_);
        }
        if (fistWalkT_) {   // после пинка в прыжке/подкате следующий CP закрывается ходом Walking/Crouch; наш SetMove при посадке шлёт только Jump(11), Walking не шлётся
            if (nw >= fistWalkT_ || (tutActive_ != 26 && tutActive_ != 27)) fistWalkT_ = 0;
            else if (o.grounded) { fistWalkT_ = 0; TutNotify(eng, pawn, 1, 0); MevrGameLog("[fist] посадка после пинка: SetMove(Walking) отправлен (этап %d)", tutActive_); }
        }
        if (fistTailT_ && nw >= fistTailT_) { fistTailT_ = 0; HapticOut::Fire(fistTailMask_, fistTailAmp_, 90.f); }
        { static DWORD pT = 0; static bool pOn = false; if (nw - pT > 2000) { pT = nw; pOn = FileExists(L"\\MeVR\\celeste_probe.on"); }   // записи Целесты/зиплайна выключены (пользователь 25.10), включаются файлом
          if (pOn && tutActive_ >= 0) CelesteProbe(eng, pawn, nw);
          if (pOn && tutActive_ >= 17 && tutActive_ <= 19) CelesteFast(eng, pawn, nw);
          if (tutActive_ >= 17 && tutActive_ <= 37) { KeepCelesteAnim(eng, nw); KeepCelesteRender(eng, pawn, nw); KeepBotRender(eng, pawn, nw); }
          if (pOn && ((tutActive_ >= 17 && tutActive_ <= 19) || tutActive_ == 37)) ZipProbe(eng, pawn, nw); }
        PSeg("Fist-пробы-Celeste");
        if (fistOff_ || !o.active) { fist_.Reset(); return; }
        float pl[3] = {}; if (!eng.mem().Read(pawn + eng.locOffset(), pl, 12)) return;
        if (fistTarget_ && !ObjAlive(eng, fistTarget_)) fistTarget_ = 0;
        PSeg("Fist-ObjAlive");
        if (nw - fistFindT_ > (fistTarget_ ? 3000u : 1500u) && (fistTarget_ || nw - fistFindT_ > 8000u || (pl[0] - fistFindPos_[0]) * (pl[0] - fistFindPos_[0]) + (pl[1] - fistFindPos_[1]) * (pl[1] - fistFindPos_[1]) > 300.0f * 300.0f)) { fistFindT_ = nw; fistFindPos_[0] = pl[0]; fistFindPos_[1] = pl[1]; const uint32_t prev = fistTarget_; const double fw[2] = {-o.fwdZ, o.fwdX}; fistTarget_ = FindFistTarget(eng, pawn, pl, fw);
            if (fistTarget_ != prev) { if (fistTarget_) ReadFistCylinder(eng, fistTarget_); float tp[3] = {}; if (fistTarget_) ReadLoc(eng, fistTarget_, tp);
                MevrGameLog("[fist] цель: %s %08X (%.0f,%.0f,%.0f) капсула r=%.0f полувысота=%.0f", fistTarget_ ? "найдена" : "нет", fistTarget_, tp[0], tp[1], tp[2], fistR_, fistHH_); } }
        if (fistDtTries_ < 6 && nw - fistDtT_ > 3000 && !(fistDt_[0] && fistDt_[1] && fistDt_[2] && fistDt_[3] && fistDt_[4] && fistDt_[5])) { fistDtT_ = nw; ++fistDtTries_; static const char* nm[6] = {"TdDmgType_MeleeLeft", "TdDmgType_MeleeRight", "TdDmgType_MeleeCrouch", "TdDmgType_MeleeAir", "TdDmgType_MeleeSlide", "TdDmgType_MeleeVaultKick"};
            for (int k = 0; k < 6; ++k) { if (!fistDt_[k]) fistDt_[k] = FindDmgTypeByName(eng, nm[k]); MevrGameLog("[fist] DamageType %s: %08X", nm[k], fistDt_[k]); } }
        PSeg("Fist-поиск-цели");
        mevr::FistIn fi; fi.dt = dt; fi.enabled = true; float tp[3] = {}; fi.targetKnown = fistTarget_ && ReadLoc(eng, fistTarget_, tp);
        fi.airborne = !o.grounded; fi.sliding = core_->trv().slidingNow(); fi.crouching = o.grounded && core_->trv().body.tucked && !fi.sliding;
        fi.targetR = fistR_; fi.targetHalfH = fistHH_;
        for (int k = 0; k < 3; ++k) { fi.target[k] = tp[k]; fi.pawn[k] = pl[k]; }
        if (fi.targetKnown && std::fabs(tp[2] - pl[2]) < fistHH_ + 90.0 && !dp_.on) {   // коллизия с ботом (25.10: «нет коллизий с Целестой»): Traversal трассирует только мир, боты не блокируют -> выталкиваем тело из суммы радиусов.
            // На этапах отнимания (30/31/33) радиус тела меньше (подойти ближе) и выталкивание плавное (<=1 м/с); пока идёт клип — не трогаем (31.10: «грубо отталкивает»).
            const bool disSt = tutActive_ == 30 || tutActive_ == 31 || tutActive_ == 33;
            auto& bb = core_->trv().body; const double dx = pl[0] - tp[0], dy = pl[1] - tp[1], L2 = std::hypot(dx, dy), Rs = (double)fistR_ + bb.r * 100.0 * (disSt ? 0.6 : 1.0);
            if (L2 < Rs && L2 > 1e-3) { double push = (Rs - L2) / 100.0; if (disSt) push = std::min(push, 1.0 * dt); bb.x += dy / L2 * push; bb.z += -dx / L2 * push;
                static int cl = 0, cd = 0; if (disSt ? cd++ < 6 : cl++ < 3) MevrGameLog("[collision] тело вытолкнуто из капсулы цели на %.1f см (расстояние %.0f < %.0f)%s", push * 100.0, L2, Rs, disSt ? " [отнимание: плавно]" : ""); } }
        if (fistBlockT_ && fi.targetKnown) {   // после пинка/подката 2 с не пускаем внутрь капсулы цели (лог 25.10: стик/физический шаг проносили игрока сквозь Целесту): гасим скорость к цели
            if (nw >= fistBlockT_) { fistBlockT_ = 0; fistSlideBrake_ = false; }
            else { const double dx = pl[0] - tp[0], dy = pl[1] - tp[1], L2 = std::sqrt(dx * dx + dy * dy);
                if (L2 > 1e-3 && L2 < 110.0) { const double ux = dy / L2, uz = -dx / L2; auto& b = core_->trv().body; const double toward = -(b.vx * ux + b.vz * uz);   // скорость к цели в раскладке Traversal
                    if (toward > 0) { b.vx += toward * ux; b.vz += toward * uz; } }
                if (fistSlideBrake_) { const double f = std::exp(-4.0 * dt); auto& bb = core_->trv().body; bb.vx *= f; bb.vz *= f; } } }   // подкат в цель: торможение нарастает за остаток окна
        fi.headFwd[0] = -o.fwdZ; fi.headFwd[1] = o.fwdX;   // курс головы в раскладке UE (-z, x), как у Barge
        fi.bodyVel[0] = -o.vel.z * 100.0; fi.bodyVel[1] = o.vel.x * 100.0; fi.bodyVel[2] = o.vel.y * 100.0;
        for (int h = 0; h < 2; ++h) { fi.handOk[h] = core_->handWorldOk[h];
            fi.hand[h][0] = -core_->handWorld[h].z * 100.0; fi.hand[h][1] = core_->handWorld[h].x * 100.0; fi.hand[h][2] = core_->handWorld[h].y * 100.0; }
        if (fi.targetKnown) {   // диагностика раз в секунду, пока враг ближе 6 м: почему удар не засчитался (скорость/зазор/вынос кисти, взгляд, состояния)
            const double tdx = fi.target[0] - fi.pawn[0], tdy = fi.target[1] - fi.pawn[1], td = std::sqrt(tdx * tdx + tdy * tdy);
            for (int h = 0; h < 2; ++h) { if (fistDiagHave_[h] && dt > 0) { double d2 = 0; for (int k = 0; k < 3; ++k) { const double v = (fi.hand[h][k] - fistDiagPrev_[h][k]) / dt - fi.bodyVel[k]; d2 += v * v; } fistDiagV_[h] = std::max(fistDiagV_[h], std::sqrt(d2)); }
                const double gx = fi.hand[h][0] - fi.target[0], gy = fi.hand[h][1] - fi.target[1]; fistDiagGap_[h] = std::min(fistDiagGap_[h], std::sqrt(gx * gx + gy * gy) - (fi.targetR + 20.0));
                for (int k = 0; k < 3; ++k) fistDiagPrev_[h][k] = fi.hand[h][k]; fistDiagHave_[h] = fi.handOk[h]; }
            if (td < 600.0 && nw - fistLogT_ >= 1000) { fistLogT_ = nw; const double cs = td > 1e-6 ? (fi.headFwd[0] * tdx + fi.headFwd[1] * tdy) / td : 0;
                MevrGameLog("[fist-diag] цель %.0f см, взгляд cos=%.2f | левая vmax=%.0f зазор=%.0f | правая vmax=%.0f зазор=%.0f | воздух=%d подкат=%d присед=%d этап=%d (удар: v>=250, зазор<=0, cos>=0.35)",
                    td, cs, fistDiagV_[0], fistDiagGap_[0], fistDiagV_[1], fistDiagGap_[1], int(fi.airborne), int(fi.sliding), int(fi.crouching), tutActive_);
                for (int h = 0; h < 2; ++h) { fistDiagV_[h] = 0; fistDiagGap_[h] = 1e9; } } }
        if (tutActive_ == 28 && fi.targetKnown) {   // этап 28 SpeedVaultAttack: пинок через перемахивание (core/vault_kick.hpp), DamageType MeleeVaultKick -> ETE_SpeedVaultAttack
            mevr::VaultKickIn vi; vi.dt = dt; vi.stage = true; vi.targetKnown = true; vi.jumped = jumped; vi.airborne = fi.airborne; vi.jumpSpeed = std::hypot(o.vel.x, o.vel.z); vi.targetR = fistR_;
            for (int k = 0; k < 3; ++k) { vi.target[k] = tp[k]; vi.pawn[k] = pl[k]; } vi.headFwd[0] = fi.headFwd[0]; vi.headFwd[1] = fi.headFwd[1];
            if (vaultKick_.Step(vi).fire) {
                float dir[3] = {tp[0] - pl[0], tp[1] - pl[1], 0.f}; const float L = std::sqrt(dir[0] * dir[0] + dir[1] * dir[1]); if (L > 1e-3f) { dir[0] *= 200.f / L; dir[1] *= 200.f / L; }
                const float hit[3] = {tp[0], tp[1], tp[2]}; const bool ok = fistDt_[5] && CallTakeDamage(eng, pawn, fistTarget_, hit, dir, 50, fistDt_[5]);
                MevrGameLog("[fist] пинок через перемахивание -> TakeDamage(50, %08X) на %08X: %s", fistDt_[5], fistTarget_, ok ? "вызов без исключения" : "ОШИБКА/нет DamageType"); HapticOut::Fire(3u, 1.0f, 160.f); }
        } else vaultKick_.Reset();
        fist_.autoLead = 0.75;   // прыжок/подкат: удар стартует заранее (клип MeleeInAir 0.57 с / MeleeSlide 0.67 с), урон — ближе к концу клипа
        if (fistPendT_ && !fi.targetKnown) fistPendT_ = 0;
        mevr::FistOut r = fist_.Step(fi);
        bool slideContact = false;   // подкат в цель: бьём в момент касания капсулы, не дожидаясь таймера клипа (выкл: файл MeVR/slidecontact.off)
        if (fistPendT_ && fistPendR_.kind == mevr::FistKind::Slide && fi.targetKnown && !FileExists(L"\\MeVR\\slidecontact.off")) {
            const double dx = pl[0] - tp[0], dy = pl[1] - tp[1], L2 = std::sqrt(dx * dx + dy * dy), Rs = (double)fistR_ + core_->trv().body.r * 100.0;
            const double el = 0.68 - (double)((int)(fistPendT_ - nw)) * 0.001;
            slideContact = mevr::SlideContactDue(L2, Rs, el);
            if (slideContact) MevrGameLog("[fist] подкат: контакт с капсулой (расстояние %.0f <= %.0f), удар сразу, прошло %.2f с", L2, Rs + 12.0, el); }
        const bool pendDue = fistPendT_ && (nw >= fistPendT_ || slideContact);
        if (fistPendT_ && !pendDue) return;
        if (pendDue) { r = fistPendR_; fistPendT_ = 0; for (int k = 0; k < 3; ++k) r.hit[k] = tp[k]; }
        else if (!r.fire) return;
        mevr::FistKind kind = r.kind;
        if (tutActive_ > 0) {   // в туториале тип удара обязан совпасть с этапом (иначе ResetCriteria сбросит этап): 24 кулак, 25 низкий, 26 прыжок, 27 подкат; остальные этапы — не бьём
            const mevr::FistKind want = tutActive_ == 24 ? mevr::FistKind::Punch : tutActive_ == 25 ? mevr::FistKind::Low : tutActive_ == 26 ? mevr::FistKind::Air : tutActive_ == 27 ? mevr::FistKind::Slide : mevr::FistKind::None;
            if (want == mevr::FistKind::None) return;
            if (kind != want) { if (want == mevr::FistKind::Punch && kind == mevr::FistKind::Low) kind = want; else return; }
        }
        if (!pendDue && (kind == mevr::FistKind::Air || kind == mevr::FistKind::Slide)) {
            const double lead = kind == mevr::FistKind::Air ? 0.60 : 0.68;
            fistPendR_ = r; fistPendT_ = nw + (DWORD)(lead * 1000.0); fistBlockT_ = nw + 2500;   // не пускаем в капсулу цели, пока идёт замах
            if (kind == mevr::FistKind::Air) strikeAirF_ = true; else strikeSlideF_ = true;
            MevrGameLog("[fist] %s: клип запущен, удар через %.2f с (сближение %.0f см/с)", kind == mevr::FistKind::Air ? "прыжок" : "подкат", lead, r.speed); return; }
        const int slot = kind == mevr::FistKind::Punch ? (r.hand == 0 ? 0 : 1) : kind == mevr::FistKind::Low ? 2 : kind == mevr::FistKind::Air ? 3 : 4;
        const float hit[3] = {(float)r.hit[0], (float)r.hit[1], (float)r.hit[2]};
        float dir[3] = {tp[0] - pl[0], tp[1] - pl[1], 0.f}; const float L = std::sqrt(dir[0] * dir[0] + dir[1] * dir[1]); if (L > 1e-3f) { dir[0] *= 150.f / L; dir[1] *= 150.f / L; }   // импульс forward*150, как в TestHit
        if (TrySnatchInWindow(eng, pawn, kind == mevr::FistKind::Punch || kind == mevr::FistKind::Low)) { HapticOut::Fire(1u << r.hand, 1.0f, 90.f); return; }   // 29.11 (решение пользователя, вариант C): удар в окно выхватывания = нажатие «выхватить»
        const bool ok = fistDt_[slot] && CallTakeDamage(eng, pawn, fistTarget_, hit, dir, 50, fistDt_[slot]);
        float enemyDot = -9.f; { auto& rf = eng.refl(); uint32_t ctl = 0; const uint32_t pc = rf.FindClass("Pawn"), cc = rf.FindClass("TdAIController"); const int oc = pc ? rf.PropOffset(pc, "Controller") : -1, od = cc ? rf.PropOffset(cc, "EnemyDot") : -1;
            if (oc >= 0 && od >= 0 && rf.U32(fistTarget_ + oc, &ctl) && ctl) rf.ReadBytes(ctl + od, &enemyDot, 4); }
        MevrGameLog("[fist] удар вид=%d рука=%d авто=%d v=%.0f см/с -> TakeDamage(50, %08X) на %08X: %s | EnemyDot цели=%.2f (нужно >0.70, иначе ETE_MeleeFromBehind) этап=%d", int(kind), r.hand, int(r.autoMode), r.speed, fistDt_[slot], fistTarget_, ok ? "вызов без исключения" : "ОШИБКА/нет DamageType", enemyDot, tutActive_);
        // «вес» удара: резкий импульс и затухающий хвост (хвост — в начале FistTick через fistTailT_)
        if (r.autoMode) { HapticOut::Fire(3u, 1.0f, 70.f); fistTailMask_ = 3u; fistTailAmp_ = 0.45f; }
        else { HapticOut::Fire(1u << r.hand, 1.0f, 55.f); fistTailMask_ = 1u << r.hand; fistTailAmp_ = 0.35f; }
        fistTailT_ = nw + 70;
        if (kind == mevr::FistKind::Low) strikeLowF_ = true;   // Air/Slide: клип запущен при планировании удара   // клипы удара в воздухе/подкате/присед (BodyAnimTick)
        if (ok && (kind == mevr::FistKind::Air || kind == mevr::FistKind::Slide)) {   // как в ME (TdMove_MeleeAir: Velocity = от цели*500 uu/с, Z=50; подкат упирается в капсулу бота): без этого игрок пролетает сквозь цель
            double dx = pl[0] - tp[0], dy = pl[1] - tp[1]; const double L2 = std::sqrt(dx * dx + dy * dy);
            if (L2 > 1e-3) { dx /= L2; dy /= L2; auto& b = core_->trv().body;   // UE (x,y) -> Traversal: x=y/100, z=-x/100
                if (kind == mevr::FistKind::Air) { b.vx = dy * 2.5; b.vz = -dx * 2.5; b.vy = 0.4; }
                else { const double sp = std::hypot(b.vx, b.vz); if (sp > 0.8) { b.vx *= 0.8 / sp; b.vz *= 0.8 / sp; } fistSlideBrake_ = true; }
                MevrGameLog("[fist] %s: скорость игрока сброшена (было %.1f м/с)", kind == mevr::FistKind::Air ? "отскок от цели 2.5 м/с" : "подкат притормаживает до 0.8 м/с и дальше затухает", r.speed / 100.0); } }
        if (ok && (kind == mevr::FistKind::Air || kind == mevr::FistKind::Slide)) fistBlockT_ = nw + 2000;
        if (tutActive_ == 26 || tutActive_ == 27) { fistChkT_ = nw + 500; fistChkStage_ = tutActive_; fistChkEvt_ = tutActive_ == 26 ? 5 : 6; }
    }
    // ---- Обезоруживание (F6). Нативный TdMOVE_Disarm — анимированный ход с выравниванием пешки, нашу пешку ведёт Traversal, поэтому ход не запускаем:
    // зачёт идёт через контроллер цели TdAI_Tutorial.OnDisarmed() (шлёт нужный ETE_FrontDisarm/RearDisarm по DisarmEventIdentifier и возвращает ИИ в Idle),
    // запасной путь — событие этапа напрямую (TutNotify 9/8), затем ETE_WeaponDropped(19) через ~0.8 с. Выключатель: тот же fist.off.
    WeaponProbe weaponProbe_; VisKeep visKeep_;
    // 07.12 body.mode (core/body_mode.hpp): 1 — только руки с IK, нижняя часть тела (Mesh1pLowerBody) не рисуется владельцу.
    // Штатный SetOwnerNoSee (PrimitiveComponent); игра сама переключает его в SetFirstPerson — поэтому проверка раз в 0.5 с.
    int bodyMode_ = 0; bool bodyLowerHidByUs_ = false; DWORD bodyModeT_ = 0; uint32_t bodyLowerMesh_ = 0;
    void BodyModeTick(EngineLink& eng, uint32_t pawn) {
        const DWORD nw = GetTickCount(); if (!pawn || nw - bodyModeT_ < 500u) return; bodyModeT_ = nw;
        auto& rf = eng.refl(); const uint32_t tp = rf.FindClass("TdPawn"), pc = rf.FindClass("Pawn"); if (!tp || !pc) return;
        const int oLow = rf.PropOffset(tp, "Mesh1pLowerBody"), o1p = rf.PropOffset(tp, "Mesh1p"), oMesh = rf.PropOffset(pc, "Mesh");
        uint32_t low = 0, m1p = 0, cur = 0;
        if (oLow < 0 || o1p < 0 || oMesh < 0 || !rf.U32(pawn + oLow, &low) || !low || !rf.U32(pawn + o1p, &m1p) || !rf.U32(pawn + oMesh, &cur)) return;
        if (low != bodyLowerMesh_) { bodyLowerMesh_ = low; bodyLowerHidByUs_ = false; }   // новый pawn (респавн/загрузка): старая правка не наша
        uint32_t a = 0, mk = 0, bits = 0; bool noSee = false;
        if (rf.BoolLoc(low, rf.ClassOf(low), "bOwnerNoSee", &a, &mk) && rf.U32(a, &bits)) noSee = (bits & mk) != 0; else return;
        const int act = mevr::BodyModeLowerAction(bodyMode_, cur == m1p, noSee, bodyLowerHidByUs_);
        if (act < 0) return;
        const bool called = CallNamed(eng, low, "SetOwnerNoSee", {{"bNewOwnerNoSee", (uint64_t)act, 4}});
        if (!called && rf.U32(a, &bits)) { bits = act ? (bits | mk) : (bits & ~mk); eng.mem().Write(a, &bits, 4); }   // запасной путь: бит напрямую (прокси рендера может обновиться только при переподключении компонента)
        bool after = noSee; if (rf.U32(a, &bits)) after = (bits & mk) != 0;
        bodyLowerHidByUs_ = act == 1 && after;
        MevrGameLog("[body-mode] режим %d: нижняя часть тела %s, SetOwnerNoSee вызов=%d, bOwnerNoSee %d->%d", bodyMode_, act ? "скрыта" : "возвращена", (int)called, (int)noSee, (int)after);
    }
    mevr::DisarmDetect disarm_; DWORD disarmDropT_ = 0; int disarmDropEvt_ = 0;
    // ---- Проба разоружения (docs/specs/ME_DISARM_VR_2026_10_25.md, этап 0). Включается файлом %LOCALAPPDATA%\MeVR\disarm_probe.ini (строки key=value: anim, pauseAt=0.6,1.2 (сек клипа), holdSec=3, maxSec=14).
    // По срабатыванию обычного детектора (этапы 30/31/33) вместо ETE запускает клип на враге (StartCannedMove(36) + TriggerCannedAnim), пишет `[disarm-probe]` раз в 0.1 с (время/длина/Rate клипа, позиции), замораживает клип (Rate=0) на заданных секундах и продолжает.
    struct FnArg { const char* name; uint64_t v; int sz; };
    bool CallNamed(EngineLink& eng, uint32_t obj, const char* fname, std::initializer_list<FnArg> args, uint64_t* ret = nullptr, unsigned char* retBytes = nullptr) {
        auto& rf = eng.refl(); const uint32_t fn = obj ? rf.FindFunction(rf.ClassOf(obj), fname) : 0; if (!fn) return false;
        uint32_t vt = 0, pe = 0; rf.U32(obj, &vt); rf.U32(vt + 61 * 4, &pe); if (!pe) return false;
        unsigned char buf[160] = {}; uint32_t head = 0; rf.U32(fn + 0x4C, &head); int retOff = -1, retSz = 0, bound = 0; std::string seen;
        for (uint32_t c = head, n = 0; c && n < 16; ++n) {
            if (rf.ClassName(c).find("Property") == std::string::npos) break;
            const std::string nm = rf.ObjName(c); uint32_t off = 0, es = 0; rf.U32(c + 0x64, &off); rf.U32(c + 0x48, &es);
            if (off + es > sizeof buf) return false;
            for (const FnArg& a : args) if (nm == a.name) { std::memcpy(buf + off, &a.v, a.sz < 8 ? a.sz : 8); ++bound; }
            seen += nm; seen += ' ';
            if (nm == "ReturnValue") { retOff = (int)off; retSz = (int)es; }
            uint32_t nx = 0; if (!rf.U32(c + 0x40, &nx)) break; c = nx; }
        if (bound < (int)args.size()) { MevrGameLog("[disarm-probe] %s: нашёл %d из %d параметров (есть: %s)", fname, bound, (int)args.size(), seen.c_str()); return false; }
        const bool called = RawCall(pe, obj, fn, buf);
        rf.Refresh();   // 08.12: вызов игры мог загрузить сцену и перевыделить GObjects — дальше в этом же тике читаем по новому адресу
        if (!called) return false;
        if (ret) { *ret = 0; if (retOff >= 0) std::memcpy(ret, buf + retOff, retSz < 8 ? retSz : 8); }
        if (retBytes && retOff >= 0) std::memcpy(retBytes, buf + retOff, retSz < 16 ? retSz : 16);
        return true;
    }
    struct DProbe { bool on = false; DWORD t0 = 0, logT = 0, endT = 0; uint32_t victim = 0, node = 0, animIdx = 0; std::string anim; std::vector<float> pauses; size_t pi = 0; float holdSec = 3.f, maxSec = 14.f; DWORD holdUntil = 0; bool frozen = false, sawNode = false, holdEnd = false, endHeld = false; float holdT = 0, pin[2] = {}, pinT[2] = {}, pinCur[2] = {}; bool pinOk = false; int pinLogs = 0; int ph = 0, firstHand = 0; bool failed = false; DWORD phDeadline = 0, hpT = 0; float holdAt = 0, hp[2][3] = {}, handNow[2][3] = {}; bool gripNow[2] = {false, false}; int mech = 0, dilOff = -1; float dilOld = 1.f; struct Sv { uint32_t node; int off; float rate; }; std::vector<Sv> saved; } dp_;
    static bool ReadIniLine(const char* key, std::string& out) {
        wchar_t p[MAX_PATH]; if (!GetEnvironmentVariableW(L"LOCALAPPDATA", p, MAX_PATH)) return false; wcscat_s(p, L"\\MeVR\\disarm_probe.ini");
        FILE* f = nullptr; if (_wfopen_s(&f, p, L"r") != 0 || !f) return false; char ln[256]; bool ok = false; const size_t kl = strlen(key);
        while (fgets(ln, sizeof ln, f)) { if (strncmp(ln, key, kl) == 0 && ln[kl] == '=') { out = ln + kl + 1; while (!out.empty() && (out.back() == '\n' || out.back() == '\r' || out.back() == ' ')) out.pop_back(); ok = true; break; } }
        fclose(f); return ok;
    }
    // Удар кулаком по вооружённому врагу в его окне выхватывания (замах MovementState 17 или стаггер босса 35) вместо урона шлёт игре родное «выхватить» (PressedSwitchWeapon -> SnatchAttempt -> TdMOVE_Disarm).
    // Окно решает сама игра: TdAIController.QueryDisarmState(игрок) == DS_Stage1 (2). Игрок с оружием в руке не выхватывает (родное PressedSwitchWeapon сперва бросит оружие) — тогда обычный удар.
    bool TrySnatchInWindow(EngineLink& eng, uint32_t pawn, bool allowed) {
        if (!allowed || tutActive_ >= 0 || ropeburnNow_ || !fistTarget_) return false;
        auto& rf = eng.refl(); const uint32_t pc = rf.FindClass("Pawn"), tc = rf.FindClass("TdPawn"), ac = rf.FindClass("TdAIController");
        const int oW = pc ? rf.PropOffset(pc, "Weapon") : -1, oC = pc ? rf.PropOffset(pc, "Controller") : -1, oMs = tc ? rf.PropOffset(tc, "MovementState") : -1;
        if (oW < 0 || oC < 0 || oMs < 0 || !ac) return false;
        uint32_t myW = 0, enW = 0, eCtl = 0; unsigned char ms = 0;
        if (!rf.U32(pawn + oW, &myW) || myW) return false;                       // у игрока оружие в руке
        if (!rf.U32(fistTarget_ + oW, &enW) || !enW) return false;               // у врага нет оружия
        if (!rf.U32(fistTarget_ + oC, &eCtl) || !eCtl || !rf.IsA(rf.ClassOf(eCtl), ac)) return false;
        rf.ReadBytes(fistTarget_ + oMs, &ms, 1); if (ms != 17 && ms != 35) return false;   // только замах или стаггер
        uint64_t qr = 0; if (!CallNamed(eng, eCtl, "QueryDisarmState", {{"Disarmer", (uint64_t)pawn, 4}}, &qr) || (qr & 0xFF) != 2) return false;
        const uint32_t ctl = eng.ctrl(); uint64_t rr = 0; if (!ctl || !CallNamed(eng, ctl, "PressedSwitchWeapon", {}, &rr)) return false;
        unsigned char myMs = 0; rf.ReadBytes(pawn + oMs, &myMs, 1);
        MevrGameLog("[disarm] удар в окно выхватывания: враг MovementState=%d, QueryDisarmState=2 -> PressedSwitchWeapon; MovementState игрока=%d (18=выхват)", (int)ms, (int)myMs);
        return myMs == 18;   // не вошли в выхват — обычный удар, ход не теряем
    }
    void StartDisarmProbe(EngineLink& eng, uint32_t pawn, uint32_t victim) {
        auto& rf = eng.refl(); dp_ = DProbe(); dp_.victim = victim; dp_.t0 = GetTickCount();
        std::string v; dp_.anim = tutActive_ == 30 ? "SnatchBack" : "SnatchFwd"; if (ReadIniLine("anim", v) && !v.empty()) dp_.anim = v;
        if (ReadIniLine("holdEnd", v)) dp_.holdEnd = atoi(v.c_str()) != 0; if (ReadIniLine("holdSec", v)) dp_.holdSec = (float)atof(v.c_str()); if (ReadIniLine("maxSec", v)) dp_.maxSec = (float)atof(v.c_str());
        if (ReadIniLine("pauseAt", v)) { size_t i = 0; while (i < v.size()) { size_t j = v.find(',', i); if (j == std::string::npos) j = v.size(); const float t = (float)atof(v.substr(i, j - i).c_str()); if (t > 0) dp_.pauses.push_back(t); i = j + 1; } }
        const char* nm[1] = {dp_.anim.c_str()}; uint32_t idx[1] = {}; rf.FindNameIndices(nm, idx, 1); dp_.animIdx = idx[0];
        const int oCtl = rf.PropOffset(rf.FindClass("Pawn"), "Controller"); uint32_t ctl = 0; if (oCtl >= 0) rf.U32(victim + oCtl, &ctl);
        uint64_t r1 = 0, r2 = 0; const bool c1 = ctl && CallNamed(eng, ctl, "StartCannedMove", {{"Move", 36, 4}}, &r1);
        const uint64_t nameArg = (uint64_t)dp_.animIdx;   // FName: Index (низ) + Number=0 (верх)
        bool c2 = false; if (ctl && dp_.animIdx) c2 = CallNamed(eng, ctl, "TriggerCannedAnim", {{"Move", 36, 4}, {"CannedAnimationName", nameArg, 8}}, &r2) || CallNamed(eng, ctl, "TriggerCannedAnim", {{"Move", 36, 4}, {"AnimationName", nameArg, 8}}, &r2);
        MevrGameLog("[disarm-probe] старт: этап=%d клип=%s (имя %u) контроллер=%08X StartCannedMove: вызов=%d результат=%d | TriggerCannedAnim: вызов=%d | паузы=%d hold=%.1f", tutActive_, dp_.anim.c_str(), dp_.animIdx, ctl, (int)c1, (int)(r1 & 0xFF), (int)c2, (int)dp_.pauses.size(), dp_.holdSec);
        { float v0[3] = {}, p0[3] = {}; if (ReadLoc(eng, victim, v0)) { dp_.pin[0] = dp_.pinCur[0] = dp_.pinT[0] = v0[0]; dp_.pin[1] = dp_.pinCur[1] = dp_.pinT[1] = v0[1]; dp_.pinOk = true;
            if (tutActive_ != 30 && eng.mem().Read(pawn + eng.locOffset(), p0, 12)) { double ax = v0[0] - p0[0], ay = v0[1] - p0[1]; const double al = std::hypot(ax, ay); if (al > 1e-3) { std::string bv; double back = 0.0; if (ReadIniLine("backoff", bv)) back = atof(bv.c_str()); dp_.pinT[0] = v0[0] + ax / al * back; dp_.pinT[1] = v0[1] + ay / al * back; } } } }   // Целеста в замахе тянется головой к лицу игрока (лог: Head в 7 uu от игрока) -> отводим её на 80 uu назад
        dp_.holdAt = tutActive_ == 30 ? 1.8f : 2.0f; if (ReadIniLine("holdAt", v)) dp_.holdAt = (float)atof(v.c_str()); dp_.on = true; (void)pawn;
    }
    bool EnemyBone(EngineLink& eng, uint32_t victim, const char* nm, float* out) {   // мировая позиция кости Mesh3p врага (uu)
        auto& rf = eng.refl(); static std::unordered_map<std::string, uint32_t> cache; uint32_t idx = 0; auto it = cache.find(nm);
        if (it == cache.end()) { const char* a[1] = {nm}; uint32_t b[1] = {}; rf.FindNameIndices(a, b, 1); cache[nm] = idx = b[0]; } else idx = it->second;
        const int oM = rf.PropOffset(rf.FindClass("TdPawn"), "Mesh3p"); uint32_t mesh = 0; if (!idx || oM < 0 || !rf.U32(victim + oM, &mesh) || !mesh) return false;
        unsigned char vb[16] = {}; uint64_t rr = 0; if (!CallNamed(eng, mesh, "GetBoneLocation", {{"BoneName", (uint64_t)idx, 8}}, &rr, vb)) return false; std::memcpy(out, vb, 12); return true;
    }
    void DisarmProbeTick(EngineLink& eng, uint32_t pawn) {
        if (!dp_.on) return; const DWORD nw = GetTickCount(); auto& rf = eng.refl();
        if (nw - dp_.t0 > (DWORD)(dp_.maxSec * 1000) || !ObjAlive(eng, dp_.victim)) { EndDisarmProbe(eng, "время вышло/цель пропала"); return; }
        if (nw - dp_.logT < 100u) return; dp_.logT = nw;
        uint32_t node = 0;
        for (int type = 0; type < 2 && !node; ++type) {   // слот клипа: PlayMoveAnim(0, …) — ищем узел с нашим именем
            uint64_t r = 0; if (!CallNamed(eng, dp_.victim, "GetCustomAnimation", {{"Type", (uint64_t)type, 1}}, &r) || !r) continue;
            const uint32_t cand = (uint32_t)r; const int oN = rf.PropOffset(rf.ClassOf(cand), "AnimSeqName"); uint32_t ni = 0;
            if (oN >= 0 && rf.U32(cand + oN, &ni) && ni == dp_.animIdx) node = cand; }
        float tm = -1, rate = -1, len = -1; uint32_t seq = 0;
        if (node) { dp_.sawNode = true; const uint32_t nc = rf.ClassOf(node); const int oT = rf.PropOffset(nc, "CurrentTime"), oR = rf.PropOffset(nc, "Rate"), oS = rf.PropOffset(nc, "AnimSeq");
            if (oT >= 0) rf.ReadBytes(node + oT, &tm, 4); if (oR >= 0) rf.ReadBytes(node + oR, &rate, 4);
            if (oS >= 0 && rf.U32(node + oS, &seq) && seq) { const int oL = rf.PropOffset(rf.ClassOf(seq), "SequenceLength"); if (oL >= 0) rf.ReadBytes(seq + oL, &len, 4); }
            dp_.node = node;
            if (dp_.pauses.empty() && !FileExists(L"\\MeVR\\disarm_hold.off") && len > 0) {   // игровой автомат (решение пользователя 25.10)
                // этап 30 (сзади): одно движение — хват+рывок запускают клип, в точке holdAt клип перематывается в конец (удар пропущен), этап засчитывается;
                // бой (31/33): после ловли враг замедлен (Rate 0.1) до 2 с — надо потянуть кисть на себя (>=150 см/с от врага), иначе провал (ETE_Failed)
                float vpe[3] = {}, ppl[3] = {}; ReadLoc(eng, dp_.victim, vpe); eng.mem().Read(pawn + eng.locOffset(), ppl, 12);
                const double dtp = dp_.hpT ? (nw - dp_.hpT) / 1000.0 : 0; double pullSp = 0;
                if (dtp > 0.02) { double ex = ppl[0] - vpe[0], ey = ppl[1] - vpe[1]; const double el = std::hypot(ex, ey); if (el > 1e-3) { ex /= el; ey /= el;
                        pullSp = ((dp_.handNow[dp_.firstHand][0] - dp_.hp[dp_.firstHand][0]) * ex + (dp_.handNow[dp_.firstHand][1] - dp_.hp[dp_.firstHand][1]) * ey) / dtp; } }
                for (int h = 0; h < 2; ++h) for (int k = 0; k < 3; ++k) dp_.hp[h][k] = dp_.handNow[h][k]; dp_.hpT = nw;
                if (tutActive_ == 30) {
                    if (dp_.ph == 0 && tm >= dp_.holdAt) { const int oTf = rf.PropOffset(rf.ClassOf(node), "CurrentTime"); const float endT = len - 0.06f; if (oTf >= 0) eng.mem().Write(node + oTf, &endT, 4);
                        dp_.ph = 2; HapticOut::Fire(3u, 1.0f, 150.f); MevrGameLog("[disarm-hold] этап 30: поза на t=%.2f -> перемотка клипа в конец (удар пропущен)", tm); }
                } else {
                    if (dp_.ph == 0) { dp_.ph = 1; dp_.phDeadline = nw + 2000; dp_.saved.clear();
                        for (int type = 0; type < 9; ++type) { uint64_t r = 0; if (!CallNamed(eng, dp_.victim, "GetCustomAnimation", {{"Type", (uint64_t)type, 1}}, &r) || !r) continue;
                            const uint32_t nd = (uint32_t)r; const int oR2 = rf.PropOffset(rf.ClassOf(nd), "Rate"); float rt = 0; if (oR2 < 0 || !rf.ReadBytes(nd + oR2, &rt, 4)) continue; dp_.saved.push_back({nd, oR2, rt}); const float z = 0.1f; eng.mem().Write(nd + oR2, &z, 4); }
                        HapticOut::Fire(1u << dp_.firstHand, 0.7f, 120.f); MevrGameLog("[disarm-hold] ловля удалась: враг замедлен (Rate 0.1), тяни кисть на себя >=150 см/с до 2 с"); }
                    else if (dp_.ph == 1) {
                        if (!dp_.gripNow[dp_.firstHand]) { dp_.failed = true; dp_.ph = 3; MevrGameLog("[disarm-hold] грип отпущен -> провал"); }
                        else if (pullSp >= 150.0) { dp_.ph = 2; HapticOut::Fire(3u, 1.0f, 150.f); MevrGameLog("[disarm-hold] рывок на себя %.0f см/с -> выхватывание", pullSp); }
                        else if (nw >= dp_.phDeadline) { dp_.failed = true; dp_.ph = 3; MevrGameLog("[disarm-hold] время вышло (последний рывок %.0f см/с) -> провал", pullSp); }
                        else if (nw % 500 < 100) MevrGameLog("[disarm-hold] тяга %.0f см/с", pullSp); } }
                if (dp_.ph == 3) giveGunAt_ = 0;   // провал: пистолет не выдаём
                if ((dp_.ph == 2 || dp_.ph == 3) && !dp_.saved.empty()) {   // отпускаем клип
                    for (auto& sv : dp_.saved) eng.mem().Write(sv.node + sv.off, &sv.rate, 4); dp_.saved.clear(); if (dp_.ph == 3) HapticOut::Fire(3u, 0.4f, 200.f); }
                // Целеста не должна подтягиваться к игроку нативным ходом: возвращаем в точку ловли
                if (dp_.pinOk && dp_.ph < 2) { const double stp = 400.0 * (dtp > 0.02 ? dtp : 0.1); for (int k = 0; k < 2; ++k) { const double d = dp_.pinT[k] - dp_.pinCur[k]; dp_.pinCur[k] += std::fabs(d) <= stp ? d : (d > 0 ? stp : -stp); }
                    const double ddx = vpe[0] - dp_.pinCur[0], ddy = vpe[1] - dp_.pinCur[1]; if (std::hypot(ddx, ddy) > 3.0) { const int oL = rf.PropOffset(rf.FindClass("Actor"), "Location"); if (oL >= 0) { float back[3] = {(float)dp_.pinCur[0], (float)dp_.pinCur[1], vpe[2]}; eng.mem().Write(dp_.victim + oL, back, 12);
                            if (dp_.pinLogs++ < 4) MevrGameLog("[disarm-hold] Целеста возвращена/отведена на %.0f uu (цель отвода %.0f,%.0f)", std::hypot(ddx, ddy), dp_.pinT[0], dp_.pinT[1]); } } }
            }
            // Три способа заморозки (прогон 25.10: по логу узел замирал, а в шлеме пользователь видел, что клип идёт): паузы по очереди #1 Rate=0 у ВСЕХ узлов кастом-анимации, #2 Actor.CustomTimeDilation=0, #3 оба сразу; пауза на последнем кадре (holdEnd) — как #3.
            const bool wantEnd = !dp_.frozen && dp_.holdEnd && !dp_.endHeld && dp_.pi >= dp_.pauses.size() && len > 0 && tm >= len - 0.12f;
            if (!dp_.frozen && ((dp_.pi < dp_.pauses.size() && tm >= dp_.pauses[dp_.pi]) || wantEnd)) {
                const int mech = wantEnd ? 2 : (int)(dp_.pi % 4); dp_.mech = mech; dp_.holdT = tm; dp_.frozen = true; dp_.endHeld = dp_.endHeld || wantEnd; dp_.holdUntil = nw + (DWORD)(dp_.holdSec * 1000); dp_.saved.clear();
                if (mech != 2) for (int type = 0; type < 9; ++type) { uint64_t r = 0; if (!CallNamed(eng, dp_.victim, "GetCustomAnimation", {{"Type", (uint64_t)type, 1}}, &r) || !r) continue;
                    const uint32_t nd = (uint32_t)r, nc2 = rf.ClassOf(nd); const int oR2 = rf.PropOffset(nc2, "Rate"), oT2 = rf.PropOffset(nc2, "CurrentTime"), oN2 = rf.PropOffset(nc2, "AnimSeqName"); float rt = 0, ct = 0; uint32_t ni = 0;
                    if (oR2 < 0 || !rf.ReadBytes(nd + oR2, &rt, 4)) continue; if (oT2 >= 0) rf.ReadBytes(nd + oT2, &ct, 4); if (oN2 >= 0) rf.U32(nd + oN2, &ni);
                    dp_.saved.push_back({nd, oR2, rt}); const float z = mech == 0 ? 0.005f : 0.f; eng.mem().Write(nd + oR2, &z, 4);
                    MevrGameLog("[disarm-probe]   узел тип=%d %08X имя=%u t=%.2f rate=%.2f -> 0", type, nd, ni, ct, rt); }
                if (mech >= 2) { const int oD = rf.PropOffset(rf.FindClass("Actor"), "CustomTimeDilation"); dp_.dilOff = oD; if (oD >= 0) { rf.ReadBytes(dp_.victim + oD, &dp_.dilOld, 4); const float z = mech == 2 ? 0.02f : 0.f; eng.mem().Write(dp_.victim + oD, &z, 4); } }
                MevrGameLog("[disarm-probe] ЗАМОРОЗКА #%d способ=%s на t=%.2f (длина %.2f) на %.1f с%s", (int)dp_.pi + 1, mech == 0 ? "Rate=0.02 у всех узлов" : mech == 1 ? "Rate=0 + CurrentTime принудительно" : mech == 2 ? "CustomTimeDilation=0.02" : "Rate=0 + время + Dilation=0", tm, len, dp_.holdSec, wantEnd ? " [последний кадр]" : "");
            } else if (dp_.frozen && nw < dp_.holdUntil && (dp_.mech == 1 || dp_.mech == 3)) {   // принудительно держим время клипа: Rate=0 игра могла перезаписывать
                const int oTf = rf.PropOffset(rf.ClassOf(node), "CurrentTime"); if (oTf >= 0) eng.mem().Write(node + oTf, &dp_.holdT, 4);
            } else if (dp_.frozen && nw >= dp_.holdUntil) {
                for (auto& sv : dp_.saved) eng.mem().Write(sv.node + sv.off, &sv.rate, 4);
                if (dp_.mech >= 2 && dp_.dilOff >= 0) eng.mem().Write(dp_.victim + dp_.dilOff, &dp_.dilOld, 4);
                dp_.frozen = false; ++dp_.pi; MevrGameLog("[disarm-probe] ПРОДОЛЖЕНИЕ после паузы #%d", (int)dp_.pi); }
        } else if (dp_.sawNode && !dp_.endT) { if (dp_.ph == 2 && !dp_.failed) { const int evt2 = tutActive_ == 30 ? 8 : 9; ArmDisarmFallback(nw, evt2); MevrGameLog("[disarm-probe] клип оборван игрой после удачного рывка: ждём родной зачёт, запасной ETE %d через 1.5 с", evt2); } dp_.endT = nw + 1500; MevrGameLog("[disarm-probe] узел клипа исчез (клип закончился или сброшен) t=%u мс", (unsigned)(nw - dp_.t0)); }
        if (node && len > 0 && tm >= len - 0.05f && !dp_.endT) {   // прогон 25.10: клип доиграл и замер на последнем кадре, игра этап не засчитала (EMC остался 30) -> событие этапа шлём сами, как в прямом пути
            const int evt = tutActive_ == 30 ? 8 : 9; dp_.endT = nw + 300;   // 31.10: ETE_Failed(10) вместе с родным зачётом клипа давал «фейл и засчитали» — при провале сами ничего не шлём
            if (!dp_.failed) ArmDisarmFallback(nw, evt);   // 31.10: свой ETE шёл раньше/вместе с родным зачётом -> дубль сбрасывал подсказку («фейл + зачёт»)
            MevrGameLog("[disarm-probe] клип доигран (t=%.2f/%.2f): %s этапу %d", tm, len, dp_.failed ? "провал рывка, события не шлём" : "ждём родной зачёт (запасной ETE через 1.5 с)", tutActive_); }
        if (dp_.endT && nw >= dp_.endT) { EndDisarmProbe(eng, "клип закончился"); return; }
        float vp[3] = {}, pl[3] = {}; ReadLoc(eng, dp_.victim, vp); eng.mem().Read(pawn + eng.locOffset(), pl, 12);
        const int oMs = rf.PropOffset(rf.FindClass("TdPawn"), "MovementState"); unsigned char ms = 0; if (oMs >= 0) rf.ReadBytes(dp_.victim + oMs, &ms, 1);
        {   // кости врага для якоря руки игрока: Mesh3p.GetBoneLocation(имя) (мировые uu) и кисти игрока (uu) — чтобы выбрать кость хвата и проверить сдвиг по времени клипа
            static const char* bn[4] = {"RightHand", "LeftHand", "Head", "RightForeArm"}; static uint32_t bi[4] = {}; static bool bt = false; if (!bt) { bt = true; rf.FindNameIndices(bn, bi, 4); }
            const int oM = rf.PropOffset(rf.FindClass("TdPawn"), "Mesh3p"); uint32_t mesh = 0; char bs[240] = ""; int w = 0;
            if (oM >= 0 && rf.U32(dp_.victim + oM, &mesh) && mesh) for (int k = 0; k < 4; ++k) { unsigned char vb[16] = {}; uint64_t rr = 0;
                if (bi[k] && CallNamed(eng, mesh, "GetBoneLocation", {{"BoneName", (uint64_t)bi[k], 8}}, &rr, vb)) { float bv[3]; std::memcpy(bv, vb, 12); w += _snprintf_s(bs + w, sizeof bs - w, _TRUNCATE, "%s=(%.0f,%.0f,%.0f) ", bn[k], bv[0], bv[1], bv[2]); } }
            MevrGameLog("[disarm-probe]   кости врага: %s| кисти игрока L=(%.0f,%.0f,%.0f) R=(%.0f,%.0f,%.0f)", bs, -core_->handWorld[0].z * 100.0, core_->handWorld[0].x * 100.0, core_->handWorld[0].y * 100.0, -core_->handWorld[1].z * 100.0, core_->handWorld[1].x * 100.0, core_->handWorld[1].y * 100.0);
        }
        MevrGameLog("[disarm-probe] +%u мс клип t=%.2f/%.2f rate=%.2f узел=%08X | враг (%.0f,%.0f,%.0f) MovementState=%d | игрок (%.0f,%.0f,%.0f) расстояние=%.0f | EMC=%d", (unsigned)(nw - dp_.t0), tm, len, rate, node, vp[0], vp[1], vp[2], (int)ms, pl[0], pl[1], pl[2], std::sqrt((vp[0] - pl[0]) * (vp[0] - pl[0]) + (vp[1] - pl[1]) * (vp[1] - pl[1])), tutActive_);
    }
    void EndDisarmProbe(EngineLink& eng, const char* why) {
        // нативный TriggerCannedAnim в туториале выключает кнопки игрока (IgnoreButtonInput(true)); возвращаем их
        const uint32_t ctrl = eng.ctrl(); if (ctrl) CallNamed(eng, ctrl, "IgnoreButtonInput", {{"bNewButtonInput", 0, 4}});
        MevrGameLog("[disarm-probe] конец: %s; кнопки игрока возвращены; EMC=%d", why, tutActive_); dp_.on = false;
    }
    // Отнятое оружие: запрос выдачи пистолета в руку (файл weapon.give читает WeaponProbe), если в руке пусто
    DWORD disFbT_ = 0; int disFbStage_ = 0, disFbEvt_ = 0;
    void ArmDisarmFallback(DWORD nw, int evt) { if (!disFbT_) { disFbT_ = nw + 1500; disFbStage_ = tutActive_; disFbEvt_ = evt; } }
    DWORD giveGunAt_ = 0, awaitDropT_ = 0; bool awaitDrop_ = false; unsigned dropSeqSeen_ = 0;
    // Бросок оружия игроком (отпускание грипа/меню) нативный ETE_WeaponDropped не шлёт: после отнимания на этапе 30 (чекпоинт #72, подсказка DiscardWeapon) шлём его сами.
    void DropNotifyTick(EngineLink& eng, uint32_t pawn, DWORD nw) {
        const unsigned ds = WeaponProbe::sDropSeq.load();
        if (!awaitDrop_) { dropSeqSeen_ = ds; return; }
        if (nw >= awaitDropT_ || tutActive_ != 30) { if (nw >= awaitDropT_) awaitDrop_ = false; dropSeqSeen_ = ds; return; }
        if (ds != dropSeqSeen_) { dropSeqSeen_ = ds; awaitDrop_ = false; TutNotify(eng, pawn, 0, 19); MevrGameLog("[disarm] оружие брошено игроком -> ETE_WeaponDropped(19) этапу 30"); }
    }
    // Рука, схватившая оружие Целесты, держится за её кисть, пока идёт клип и грип зажат (иначе рука остаётся там, где контроллер: 31.10 «не снапится»).
    void DisarmPinTick(EngineLink& eng, uint32_t pawn, const mevr::DriveIn& in) {
        bool on[2] = {false, false};
        if (dp_.on && !dp_.failed && dp_.ph < 3 && dp_.victim && (tutActive_ == 30 || tutActive_ == 31 || tutActive_ == 33)) {
            const int h = dp_.firstHand; float b[3] = {};
            if (h >= 0 && h < 2 && in.grip[h] && !(WeaponProbe::sHeldMask.load() & (1 << h)) && EnemyBone(eng, dp_.victim, "RightHand", b)) {
                core_->handPin[h] = {b[1] / 100.0, b[2] / 100.0, -b[0] / 100.0}; on[h] = true; sPin_[h][0] = b[0]; sPin_[h][1] = b[1]; sPin_[h][2] = b[2];
                float pl3[3] = {}, vp3[3] = {}; if (dp_.pinOk && dp_.ph < 2 && eng.mem().Read(pawn + eng.locOffset(), pl3, 12) && ReadLoc(eng, dp_.victim, vp3)) {   // рука игрока достаёт ~45 см от плеча: если кисть Целесты дальше — подтягиваем её к игроку (<=100 uu)
                    const double hd = std::hypot(b[0] - pl3[0], b[1] - pl3[1]), ex = hd - 42.0, tx = pl3[0] - vp3[0], ty = pl3[1] - vp3[1], tl = std::hypot(tx, ty);
                    if (ex > 3.0 && tl > 1e-3) { const double m = std::min(ex, 100.0); dp_.pinT[0] = vp3[0] + tx / tl * m; dp_.pinT[1] = vp3[1] + ty / tl * m; static int al = 0; if (al++ < 4) MevrGameLog("[disarm] кисть Целесты дальше досягаемости на %.0f uu -> Целеста подтягивается к игроку", ex); }
                    else { dp_.pinT[0] = dp_.pinCur[0] = vp3[0]; dp_.pinT[1] = dp_.pinCur[1] = vp3[1]; } }
                static int pl = 0; if (!core_->handPinOn[h] && pl++ < 6) MevrGameLog("[disarm] рука %d снапится к кисти Целесты (%.0f,%.0f,%.0f)", h, b[0], b[1], b[2]); } }
        for (int h = 0; h < 2; ++h) { core_->handPinOn[h] = on[h]; sPinOn_[h] = on[h]; }
    }
    static void RequestGiveGun() {
        if (WeaponProbe::sHeldMask.load()) return; wchar_t gp[MAX_PATH]; if (!GetEnvironmentVariableW(L"LOCALAPPDATA", gp, MAX_PATH)) return; wcscat_s(gp, L"\\MeVR\\weapon.give"); FILE* gf = nullptr;
        if (_wfopen_s(&gf, gp, L"wb") == 0 && gf) { fputs("TdWeapon_Pistol_Colt1911", gf); fclose(gf); MevrGameLog("[disarm] оружие отнято: выдаю пистолет игроку в руку (запрос weapon.give)"); }
    }
    void DisarmTick(EngineLink& eng, uint32_t pawn, const mevr::DriveOut& o, const mevr::DriveIn& in, double dt) {
        const DWORD nw = GetTickCount();
        if (giveGunAt_ && nw >= giveGunAt_) { giveGunAt_ = 0; RequestGiveGun(); }
        if (disFbT_ && nw >= disFbT_) { disFbT_ = 0; if (tutActive_ == disFbStage_) { TutNotify(eng, pawn, 0, disFbEvt_); MevrGameLog("[disarm] игра сама не засчитала этап %d -> запасной ETE %d", tutActive_, disFbEvt_); } else MevrGameLog("[disarm] этап засчитан игрой сам (EMC %d -> %d), запасной ETE не нужен", disFbStage_, tutActive_); }
        DisarmProbeTick(eng, pawn);
        DisarmPinTick(eng, pawn, in); DropNotifyTick(eng, pawn, nw);
        if (disarmDropEvt_ && nw >= disarmDropT_) { TutNotify(eng, pawn, 0, disarmDropEvt_); MevrGameLog("[disarm] ETE_WeaponDropped(%d) послан", disarmDropEvt_); disarmDropEvt_ = 0;
            RequestGiveGun(); }
        if (fistOff_ || !o.active || !fistTarget_ || !ObjAlive(eng, fistTarget_) || (tutActive_ >= 0 && tutActive_ != 30 && tutActive_ != 31 && tutActive_ != 33)) { disarm_.Reset(); return; }   // 0 = «между этапами»: пробу/приём там нельзя (25.10 проба запустила SnatchFwd на Целесте на EMC=0 и сломала бой)
        auto& rf = eng.refl(); float tp[3] = {}; if (!ReadLoc(eng, fistTarget_, tp)) return; float pl[3] = {}; if (!eng.mem().Read(pawn + eng.locOffset(), pl, 12)) return;
        const int oWeap = rf.PropOffset(rf.FindClass("Pawn"), "Weapon"), oCtl = rf.PropOffset(rf.FindClass("Pawn"), "Controller"), oRot = rf.PropOffset(rf.FindClass("Actor"), "Rotation");
        uint32_t weap = 0, ctl = 0; int32_t rot[3] = {};
        if (oWeap >= 0) rf.U32(fistTarget_ + oWeap, &weap); if (oCtl >= 0) rf.U32(fistTarget_ + oCtl, &ctl); if (oRot >= 0) rf.ReadBytes(fistTarget_ + oRot, rot, 12);
        { static bool once = false; if (!once && (oWeap < 0 || oRot < 0)) { once = true; MevrGameLog("[disarm] не найдены свойства: Weapon=%d Rotation=%d — приём не сработает", oWeap, oRot); } }
        const double yaw = rot[1] * (6.283185307179586 / 65536.0);
        mevr::DisarmIn di; di.dt = dt; di.enabled = true; di.targetKnown = true; di.targetArmed = weap != 0; di.targetR = fistR_; di.targetHalfH = fistHH_;
        di.targetFwd[0] = std::cos(yaw); di.targetFwd[1] = std::sin(yaw);
        for (int k = 0; k < 3; ++k) { di.target[k] = tp[k]; di.pawn[k] = pl[k]; }
        di.headFwd[0] = -o.fwdZ; di.headFwd[1] = o.fwdX;
        di.bodyVel[0] = -o.vel.z * 100.0; di.bodyVel[1] = o.vel.x * 100.0; di.bodyVel[2] = o.vel.y * 100.0;
        for (int h = 0; h < 2; ++h) { di.handOk[h] = core_->handWorldOk[h]; di.grip[h] = in.grip[h];
            di.hand[h][0] = -core_->handWorldRaw[h].z * 100.0; di.hand[h][1] = core_->handWorldRaw[h].x * 100.0; di.hand[h][2] = core_->handWorldRaw[h].y * 100.0; }   // handWorldRaw: до привязки к кисти Целесты (иначе рывок «не виден»)
        if (tutActive_ == 31 || tutActive_ == 33) {   // диагностика боевого хвата (25.10: пользователь ни разу не поймал ствол). Нативно TdMOVE_Disarm.CanDoMove требует QueryDisarmState: враг в MovementState 17 (замах) и лицом к игроку (RotationDot<-0.8) в окне MoveActiveTime; наш детектор этого не проверял.
            static bool gp[2] = {false, false}; static DWORD dT = 0; auto& rf = eng.refl(); const int oMs = rf.PropOffset(rf.FindClass("TdPawn"), "MovementState"); unsigned char ms = 0; if (oMs >= 0) rf.ReadBytes(fistTarget_ + oMs, &ms, 1);
            float rh[3] = {}, lh[3] = {}; { const int oM = rf.PropOffset(rf.FindClass("TdPawn"), "Mesh3p"); uint32_t mesh = 0; static const char* bn[2] = {"RightHand", "LeftHand"}; static uint32_t bi[2] = {}; static bool bt = false; if (!bt) { bt = true; rf.FindNameIndices(bn, bi, 2); }
                if (oM >= 0 && rf.U32(fistTarget_ + oM, &mesh) && mesh) { unsigned char vb[16] = {}; uint64_t rr = 0; if (bi[0] && CallNamed(eng, mesh, "GetBoneLocation", {{"BoneName", (uint64_t)bi[0], 8}}, &rr, vb)) std::memcpy(rh, vb, 12); if (bi[1] && CallNamed(eng, mesh, "GetBoneLocation", {{"BoneName", (uint64_t)bi[1], 8}}, &rr, vb)) std::memcpy(lh, vb, 12); } }
            auto d3 = [&](int h, const float* b) { const double dx = di.hand[h][0] - b[0], dy = di.hand[h][1] - b[1], dz = di.hand[h][2] - b[2]; return std::sqrt(dx * dx + dy * dy + dz * dz); };
            const double cx = di.hand[0][0] - tp[0], cy = di.hand[0][1] - tp[1], c1x = di.hand[1][0] - tp[0], c1y = di.hand[1][1] - tp[1];
            bool edge = false; for (int h = 0; h < 2; ++h) { if (di.grip[h] && !gp[h]) edge = true; gp[h] = di.grip[h]; }
            if (edge || nw - dT >= 500) { dT = nw; MevrGameLog("[disarm-diag] этап=%d%s враг MovementState=%d (17=замах) оружие=%08X | грип L=%d R=%d | кисть L: до центра %.0f см, до RightHand врага %.0f, до LeftHand %.0f | кисть R: до центра %.0f, до RightHand %.0f, до LeftHand %.0f | зона хвата: центр<=%.0f см, расстояние до врага %.0f", tutActive_, edge ? " [НАЖАТ ГРИП]" : "", (int)ms, weap, (int)di.grip[0], (int)di.grip[1], std::hypot(cx, cy), d3(0, rh), d3(0, lh), std::hypot(c1x, c1y), d3(1, rh), d3(1, lh), di.targetR + 20.0, std::hypot(tp[0] - pl[0], tp[1] - pl[1])); } }
        for (int h = 0; h < 2; ++h) { dp_.gripNow[h] = di.grip[h]; for (int k = 0; k < 3; ++k) dp_.handNow[h][k] = (float)di.hand[h][k]; }
        mevr::DisarmOut r = disarm_.Step(di);
        if ((tutActive_ == 31 || tutActive_ == 33) && !dp_.on) {   // боевой хват (запрос пользователя 25.10): рука у кисти врага с оружием, пока враг в замахе (MovementState 17), и нажат грип — в любой момент замаха
            r = mevr::DisarmOut(); unsigned char ms2 = 0; { const int oMs2 = rf.PropOffset(rf.FindClass("TdPawn"), "MovementState"); if (oMs2 >= 0) rf.ReadBytes(fistTarget_ + oMs2, &ms2, 1); }
            float wh[3] = {}; if (ms2 == 17 && EnemyBone(eng, fistTarget_, "RightHand", wh)) { double best = 1e9;
                for (int h = 0; h < 2; ++h) if (di.grip[h]) { const double dx = di.hand[h][0] - wh[0], dy = di.hand[h][1] - wh[1], dz = di.hand[h][2] - wh[2], d = std::sqrt(dx * dx + dy * dy + dz * dz); if (d <= 45.0 && d < best) { best = d; r.fire = true; r.hand = h; r.front = true; r.speed = 0; } } }
        }
        if (!r.fire) return;
        if (dp_.on) return;
        if (!FileExists(L"\\MeVR\\disarm_direct.on")) { giveGunAt_ = tutActive_ >= 0 ? nw + 2500 : 0;   /* HMD 26.11 (лог2 227.4–229.9 с): вне учебки родной SnatchFwd сам роняет настоящее оружие врага пикапом (MP5K), выдача Colt1911 сверху давала «пистолет из ниоткуда» */ awaitDrop_ = tutActive_ == 30; awaitDropT_ = nw + 120000; StartDisarmProbe(eng, pawn, fistTarget_); if (tutActive_ == 33) { TutNotify(eng, pawn, 0, 23); MevrGameLog("[disarm] этап 33: ETE_DisarmInitiated(23) послан (чекпоинт #107)"); } dp_.firstHand = r.hand; for (int h2 = 0; h2 < 2; ++h2) { dp_.gripNow[h2] = di.grip[h2]; for (int k2 = 0; k2 < 3; ++k2) { dp_.handNow[h2][k2] = (float)di.hand[h2][k2]; dp_.hp[h2][k2] = (float)di.hand[h2][k2]; } } dp_.hpT = nw; HapticOut::Fire(1u << r.hand, 1.0f, 140.f); MevrGameLog("[disarm] приём рука=%d %s v=%.0f см/с -> родной клип Целесты (этап %d)", r.hand, r.front ? "спереди" : "сзади", r.speed, tutActive_); return; }   // родной клип: StartCannedMove+TriggerCannedAnim, этап засчитает сама игра по концу клипа; прямое событие — флаг disarm_direct.on
        // OnDisarmed() у TdAI_Tutorial шлёт успех только при DisarmEventIdentifier 8/9 (его ставит нативный TriggerCannedAnim, мы ход не запускаем), иначе ETE_Failed -> событие этапа шлём сами
        int evt = r.front ? 9 : 8; if (tutActive_ == 30) evt = 8; else if (tutActive_ == 31 || tutActive_ == 33) evt = 9;
        TutNotify(eng, pawn, 0, evt); disarmDropEvt_ = 19; disarmDropT_ = nw + 800;
        MevrGameLog("[disarm] приём рука=%d %s v=%.0f см/с оружие=%08X -> ETE %d (этап %d)", r.hand, r.front ? "спереди" : "сзади", r.speed, weap, evt, tutActive_);
        HapticOut::Fire(1u << r.hand, 1.0f, 140.f);
    }
    // Балка (D58): свой Traversal по рельсе (core/balance_rail.hpp), нативный ход 29 не пускаем (CanDoMove ложь: LastStopMoveTime огромный при RedoMoveTime>=0).
    // Рельса пока задана для балки туториала (объём TdBalanceWalkVolume в (−5732,−6385)); на других балках нативный ход остаётся. Выключатель: файл balance.off в MeVR (LOCALAPPDATA).
    struct BalVol { uint32_t obj; mevr::BalanceRail rail; };
    std::vector<BalVol> balVols_; uint32_t balPawn_ = 0; DWORD balScanT_ = 0, balBlockT_ = 0; bool balAny_ = false;
    // Рельса из объёма: Start/End (или SplineLocations) в мире UE → Traversal (x=y/100, z=-x/100); верх балки = низ объёма + 9 см (туториал: 4264+9=4273 стоп, логи 23.10).
    // Для балки туториала запасная ось из лога 23.10. Если оси нет — рельсы нет, нативный ход остаётся только если объёмов с осью нет вовсе.
    bool BuildRail(EngineLink& eng, uint32_t vol, mevr::BalanceRail& out) {
        auto& rf = eng.refl(); const uint32_t vc = rf.ClassOf(vol); const int oLoc = rf.PropOffset(rf.FindClass("Actor"), "Location");
        float l[3] = {}; if (oLoc >= 0) rf.ReadBytes(vol + oLoc, l, 12);
        float bo[6] = {}; { const int oColl = rf.PropOffset(rf.FindClass("Actor"), "CollisionComponent"); uint32_t comp = 0;
            if (oColl >= 0 && rf.U32(vol + oColl, &comp) && comp) { const int ob = rf.PropOffset(rf.ClassOf(comp), "Bounds"); if (ob >= 0) rf.ReadBytes(comp + ob, bo, 24); } }
        float S[3] = {}, E[3] = {}; bool have = false; const int oS = rf.PropOffset(vc, "Start"), oE = rf.PropOffset(vc, "End");
        if (oS >= 0 && oE >= 0) { rf.ReadBytes(vol + oS, S, 12); rf.ReadBytes(vol + oE, E, 12); }
        auto inBox = [&](const float* p) { return std::fabs(p[0] - bo[0]) <= bo[3] + 150.f && std::fabs(p[1] - bo[1]) <= bo[4] + 150.f && std::fabs(p[2] - bo[2]) <= bo[5] + 150.f; };
        const double len = std::hypot((double)E[0] - S[0], (double)E[1] - S[1]);
        have = bo[3] > 0.f && std::isfinite(len) && len >= 300.0 && inBox(S) && inBox(E);
        MevrGameLog("[balance] объём %s loc=(%.0f,%.0f,%.0f) бокс центр=(%.0f,%.0f,%.0f) полуразмеры=(%.0f,%.0f,%.0f) Start=(%.0f,%.0f,%.0f) End=(%.0f,%.0f,%.0f) -> %s", rf.ObjName(vol).c_str(), l[0], l[1], l[2], bo[0], bo[1], bo[2], bo[3], bo[4], bo[5], S[0], S[1], S[2], E[0], E[1], E[2], have ? "ось из Start/End" : "Start/End негодны");
        const double top = (bo[2] - bo[5]) / 100.0 + 0.09;
        if (have) { out.Set(S[1] / 100.0, -S[0] / 100.0, (E[1] - S[1]) / 100.0, -(E[0] - S[0]) / 100.0, -0.4, len / 100.0 + 0.4, top); out.yTol = 0.35; return true; }
        if (std::fabs(l[0] + 5732.f) < 60.f && std::fabs(l[1] + 6385.f) < 60.f) {   // балка туториала: ось по логу 23.10 y = -0.2937·x - 8039.9, верх 4365
            const double ux = -5728.0, uy = -0.29369 * ux - 8039.88; out.Set(uy / 100.0, -ux / 100.0, 0.2818, 0.9595, -0.4, 11.8, 42.73); return true; }
        return false;
    }
    void BalanceSetup(EngineLink& eng, uint32_t pawn, const mevr::DriveOut& o) {
        const DWORD nw = GetTickCount();
        if (pawn != balPawn_) { balPawn_ = pawn; balVols_.clear(); balAny_ = false; balScanT_ = 0; core_->rail = mevr::BalanceRail{}; }
        if (nw - balScanT_ > (balVols_.empty() ? 7000u : 20000u)) {   // подгрузка подуровней: пересканируем, добавляя новые объёмы (13.11: раз в 20–32 с с разными периодами, чтобы сканеры не совпадали — пять полных переборов за один кадр давали зависание ~40 мс каждые 5 с)
            balScanT_ = nw; auto& rf = eng.refl(); const uint32_t base = rf.FindClass("TdBalanceWalkVolume");
            if (base) for (uint32_t i = 0; i < rf.NumObjects(); ++i) {
                const uint32_t ob = rf.Obj(i); if (!ob) continue; const uint32_t c = rf.ClassOf(ob); if (!c || !rf.IsA(c, base)) continue; if (rf.ObjName(ob).find("Default__") == 0) continue;
                bool known = false; for (const auto& v : balVols_) if (v.obj == ob) { known = true; break; } if (known) continue;
                BalVol v{ob, {}}; BuildRail(eng, ob, v.rail); balVols_.push_back(v); balAny_ = true; }
        }
        // активная рельса — ближайшая к телу (в Traversal-координатах); остальные игроку не мешают
        double bd = 1e30; const mevr::BalanceRail* best = nullptr;
        for (const auto& v : balVols_) if (v.rail.set) { const double dx = o.feet.x - v.rail.px, dz = o.feet.z - v.rail.pz, d = dx * dx + dz * dz; if (d < bd) { bd = d; best = &v.rail; } }
        if (best && best->px != core_->rail.px) { const double lm = core_->rail.latMax; core_->rail = *best; core_->rail.latMax = lm; }
        if (!best) core_->rail = mevr::BalanceRail{};
    }
    void BlockNativeMove(EngineLink& eng, uint32_t pawn, int idx, DWORD& lastT, const char* tag) {   // раз в 0.5 с: Moves[idx].LastStopMoveTime = 1e9 (объект хода может смениться при загрузке)
        const DWORD nw = GetTickCount(); if (nw - lastT < 500) return; lastT = nw;
        auto& rf = eng.refl(); static int oMoves = -2, oLast = -1;
        if (oMoves == -2) { oMoves = rf.PropOffset(rf.ClassOf(pawn), "Moves"); const uint32_t mc = rf.FindClass("TdMove"); if (mc) oLast = rf.PropOffset(mc, "LastStopMoveTime"); MevrGameLog("[balance] офсеты Moves=%d LastStopMoveTime=%d", oMoves, oLast); }
        if (oMoves < 0 || oLast < 0) return;
        uint32_t data = 0, mv = 0; if (!rf.U32(pawn + oMoves, &data) || !data || !rf.U32(data + idx * 4, &mv) || !mv) return;
        float cur = 0; rf.ReadBytes(mv + oLast, &cur, 4); if (cur < 1e8f) { const float big = 1e9f; eng.mem().Write(mv + oLast, &big, 4); MevrGameLog("[%s] нативный ход %d заблокирован (LastStopMoveTime %.1f -> 1e9)", tag, idx, cur); }
    }
    void BalanceBlockNative(EngineLink& eng, uint32_t pawn) { BlockNativeMove(eng, pawn, 29, balBlockT_, "balance"); }
    // --- Перекладина (D58): объёмы TdSwingVolume -> core_->swingBars; нативный ход 60 заблокирован, пока есть наши перекладины. Флаги меню (вкладка «Механики»): swing.off, swing.throw
    std::vector<uint32_t> swVols_; uint32_t swPawn_ = 0; DWORD swScanT_ = 0, swBlockT_ = 0, swFileT_ = 0, swLogT_ = 0;
    void SwingScan(EngineLink& eng) {
        auto& rf = eng.refl(); const uint32_t base = rf.FindClass("TdSwingVolume"); if (!base) return;
        const uint32_t ac = rf.FindClass("Actor"); const int oLoc = rf.PropOffset(ac, "Location"), oRot = rf.PropOffset(ac, "Rotation"), oColl = rf.PropOffset(ac, "CollisionComponent");
        for (uint32_t i = 0; i < rf.NumObjects(); ++i) {
            const uint32_t ob = rf.Obj(i); if (!ob) continue; const uint32_t c = rf.ClassOf(ob); if (!c || !rf.IsA(c, base)) continue; if (rf.ObjName(ob).find("Default__") == 0) continue;
            bool known = false; for (uint32_t k : swVols_) if (k == ob) { known = true; break; } if (known) continue;
            float l[3] = {}; int32_t rot[3] = {}; float bo[6] = {};
            if (oLoc >= 0) rf.ReadBytes(ob + oLoc, l, 12); if (oRot >= 0) rf.ReadBytes(ob + oRot, rot, 12);
            { uint32_t comp = 0; if (oColl >= 0 && rf.U32(ob + oColl, &comp) && comp) { const int obn = rf.PropOffset(rf.ClassOf(comp), "Bounds"); if (obn >= 0) rf.ReadBytes(comp + obn, bo, 24); } }
            const double yaw = (double)rot[1] * 6.283185307179586 / 65536.0, ux = -std::sin(yaw), uy = std::cos(yaw);   // ось = Y объёма (GetAxes), UE-плоскость
            double half = (std::fabs(ux) * bo[3] + std::fabs(uy) * bo[4]) / 100.0; if (!(half > 0.4) || !std::isfinite(half)) half = 1.0;
            mevr::SwingBar sb; sb.Set(l[1] / 100.0, -l[0] / 100.0, uy, -ux, -half, half, l[2] / 100.0);   // UE (x,y,z) -> Traversal (y/100, z/100, -x/100)
            swVols_.push_back(ob); if (!sb.set) continue; core_->swingBars.push_back(sb);
            MevrGameLog("[swing] перекладина %s loc=(%.0f,%.0f,%.0f) yaw=%d° полудлина=%.2f м -> трав.(%.2f,%.2f) y=%.2f", rf.ObjName(ob).c_str(), l[0], l[1], l[2], (int)(yaw * 57.2958), half, sb.px, sb.pz, sb.y);
        }
    }
    void SwingDrive(EngineLink& eng, uint32_t pawn, const mevr::DriveOut& o) {
        const DWORD nw = GetTickCount();
        if (pawn != swPawn_) { swPawn_ = pawn; swVols_.clear(); core_->swingBars.clear(); swScanT_ = 0; }
        if (nw - swScanT_ > (swVols_.empty() ? 8000u : 23000u)) { swScanT_ = nw; SwingScan(eng); }
        if (nw - swFileT_ > 500) { swFileT_ = nw; core_->swingOff = FileExists(L"\\MeVR\\swing.off");
            mevr::SwingMode m = FileExists(L"\\MeVR\\swing.throw") ? mevr::SwingMode::Throw : mevr::SwingMode::Pendulum;   // меню: «Механики» -> бросок вместо маятника
            if (m != core_->swingMode) MevrGameLog("[swing] режим: %s", m == mevr::SwingMode::Throw ? "throw (бросок)" : "pendulum (маятник)");
            core_->swingMode = m; }
        if (!core_->swingBars.empty() && !core_->swingOff) BlockNativeMove(eng, pawn, 60, swBlockT_, "swing");
        if (o.swingEntered) HapticOut::Fire(3u, 1.0f, 140.f);   // хват перекладины: как хват уступа (ev.grabbed)
        if (o.swingReleased) HapticOut::Fire(3u, o.swingThrown ? 0.7f : 0.45f, o.swingThrown ? 120.f : 90.f);   // прыжок/отпускание с перекладины: как прыжок с уступа, бросок сильнее
        if (o.swingEntered) MevrGameLog("[swing] хват: режим=%s", core_->swingMode == mevr::SwingMode::Throw ? "бросок" : "маятник");
        if (o.swingReleased) MevrGameLog("[swing] отпуск: %s, скорость=(%.2f,%.2f,%.2f) м/с, взмах=%.2f м/с, буфер=%.2f с, напр.=%+.0f", o.swingThrown ? "бросок" : "хват снят", o.vel.x, o.vel.y, o.vel.z, o.swingArmV, o.swingArmAge, o.swingDir);
        if (o.swingActive && nw - swLogT_ >= 200) { swLogT_ = nw; MevrGameLog("[swing] θ=%.2f рад pos=(%.2f,%.2f,%.2f) v=(%.2f,%.2f,%.2f)", o.swingTheta, o.feet.x, o.feet.y, o.feet.z, o.vel.x, o.vel.y, o.vel.z); }
    }
    // --- Зиплайн (D58): TdZiplineVolume.SplineLocations -> core_->zipLines; нативные ходы 27/28 блокируются, пока есть наши тросы. Файл %LOCALAPPDATA%\\MeVR\\zip.off выключает.
    mevr::ZipScanRegistry zpVols_; uint32_t zpPawn_ = 0; DWORD zpScanT_ = 0, zpBlockT_ = 0, zpBlock2T_ = 0, zpFileT_ = 0, zpLogT_ = 0;
    std::map<std::string, double> zipVisUpLive_; double zipVisUpDef_ = std::numeric_limits<double>::quiet_NaN(); std::string zipVisUpMap_;   // visUp per-map из params_live (zip.visup.<карта> / zip.visup), NaN = записи нет
    std::string vrTurnBase_;   // последний применённый params_live.txt — база turn-override нативного VR-экрана; сам файл игра НЕ пишет (единственный владелец записи — хост)
    void ZipScan(EngineLink& eng) {
        auto& rf = eng.refl(); const uint32_t base = rf.FindClass("TdZiplineVolume"); if (!base) return;
        const int oSp = rf.PropOffset(rf.FindClass("TdMovementVolume"), "SplineLocations"); if (oSp < 0) { static bool once = false; if (!once) { once = true; MevrGameLog("[zip] SplineLocations не найден"); } return; }
        for (uint32_t i = 0; i < rf.NumObjects(); ++i) {
            const uint32_t ob = rf.Obj(i); if (!ob) continue; const uint32_t c = rf.ClassOf(ob); if (!c || !rf.IsA(c, base)) continue; if (rf.ObjName(ob).find("Default__") == 0) continue;
            if (zpVols_.Known(ob)) continue;
            uint32_t dat = 0, num = 0; rf.U32(ob + oSp, &dat); rf.U32(ob + oSp + 4, &num);
            if (!dat || num < 2 || num > 256) continue;   // не загружен/пуст — попробуем в следующий скан
            std::vector<mevr::ZipPoint> pts; for (uint32_t q = 0; q < num; ++q) { float v[3]; if (!rf.ReadBytes(dat + 12 * q, v, 12)) { pts.clear(); break; } pts.push_back({v[1] / 100.0, v[2] / 100.0, -v[0] / 100.0}); }
            { const std::string mr = zpPawn_ ? eng.MapRoot(zpPawn_) : std::string(); core_->zipParams.visUp = mevr::ZipVisUp(mr, zipVisUpLive_, zipVisUpDef_);   /* 17.11: смещение видимого троса над сплайном индивидуально per-level (Escape_p +0.35, Stormdrain 0); по умолчанию 0 = нативный сплайн */ if (mr != zipVisUpMap_) { zipVisUpMap_ = mr; MevrGameLog("[zip] visUp %.2f м для карты '%s' (видимый трос над сплайном; 0 = нативный сплайн)", core_->zipParams.visUp, mr.c_str()); } } for (auto& q : pts) q.y += core_->zipParams.visUp;   /* линия хвата = сплайн + смещение видимого меша; игра вешает центр капсулы на 0.90 м под нативным сплайном */ mevr::ZipLine zl; zl.Set(pts);
            if (!zpVols_.Register(ob, zl)) continue;   // 24.11 (T-ABA0C438): ID и линия добавляются ТОЛЬКО после валидной выборки; битая первая проба (стриминг) повторится в следующий скан, а не запомнит объём навсегда без линии
            core_->zipLines.push_back(zl);
            MevrGameLog("[zip] трос %s: %u точек, длина %.1f м, начало (%.2f,%.2f,%.2f) конец (%.2f,%.2f,%.2f)", rf.ObjName(ob).c_str(), num, zl.length(), zl.p.front().x, zl.p.front().y, zl.p.front().z, zl.p.back().x, zl.p.back().y, zl.p.back().z);
            {   // проба [zipspline] (только чтение, 14.11, раз на объём): наша ломаная по SplineLocations против нативной кривой GetLocationOnSpline(t) - едем ли мы по той же линии, что игра (жалоба: на Edge_p тело на 0.5-1 м ниже троса, в обучении нет)
                std::string sp; char bf[96]; for (const auto& q : zl.p) { std::snprintf(bf, sizeof bf, " (%.2f,%.2f,%.2f)", q.x, q.y, q.z); sp += bf; }
                MevrGameLog("[zipspline] %s %08X точки SplineLocations:%s", rf.ObjName(ob).c_str(), ob, sp.c_str());
                std::string sn; double worst = 0, worstDy = 0; int okN = 0;
                for (int k = 0; k <= 20; ++k) { const float t = k / 20.0f; uint32_t tb = 0; std::memcpy(&tb, &t, 4); unsigned char vb[16] = {}; uint64_t rr = 0;
                    if (!CallNamed(eng, ob, "GetLocationOnSpline", {{"ParamT", (uint64_t)tb, 4}}, &rr, vb)) { sn += " вызов не удался"; break; }
                    float v[3] = {}; std::memcpy(v, vb, 12); const double nx = v[1] / 100.0, ny = v[2] / 100.0, nz = -v[0] / 100.0; double dd = 0; const double ss = zl.Nearest(nx, ny, nz, &dd); const auto ap = zl.At(ss); ++okN;
                    if (dd > worst) { worst = dd; worstDy = ny - ap.y; } std::snprintf(bf, sizeof bf, " t=%.2f(%.2f,%.2f,%.2f)d=%.2f", t, nx, ny, nz, dd); sn += bf; if (k == 10) { MevrGameLog("[zipspline] %08X нативные точки (мир Traversal, d - до нашей ломаной, м):%s", ob, sn.c_str()); sn.clear(); } }
                MevrGameLog("[zipspline] %s %08X нативная кривая, точек %d, наибольшее расхождение с ломаной %.2f м (нативная выше ломаной на %.2f м):%s", rf.ObjName(ob).c_str(), ob, okN, worst, worstDy, sn.c_str()); }
            {   // проба [zipmesh] (25.11 всегда включена, раз на объём, 1 строка): ближайший к линии
                // «кабельный» объект (zip/cable/rope/wire в имени/классе) и его отстояние — сдвиг
                // ВИДИМОГО троса относительно линии хвата. Жалоба 21:49: из трёх зиплайнов корректен
                // один, «его нет нигде» — линия хвата может не совпадать с видимым мешем per-level
                // (Escape_p меш выше сплайна на 0.35 м). Данные для калибровки КАЖДОГО троса.
                static int nZm = 0;
                if (nZm < 64) {
                    const uint32_t ac = rf.FindClass("Actor"); const int oL = ac ? rf.PropOffset(ac, "Location") : -1;
                    auto low = [](std::string t) { for (auto& ch : t) ch = (char)std::tolower((unsigned char)ch); return t; };
                    double bestD = 1e9; uint32_t bestO = 0; std::string bestNm, bestCn;
                    for (uint32_t i = 0; i < rf.NumObjects(); ++i) { const uint32_t o2 = rf.Obj(i); if (!o2 || o2 == ob) continue; const uint32_t c2 = rf.ClassOf(o2); if (!c2) continue;
                        const std::string nm = rf.ObjName(o2), cn = rf.ClassName(o2); if (nm.find("Default__") == 0) continue; const std::string ln = low(nm + " " + cn);
                        if (ln.find("zip") == std::string::npos && ln.find("cable") == std::string::npos && ln.find("rope") == std::string::npos && ln.find("wire") == std::string::npos) continue;
                        if (!rf.IsA(c2, ac) || oL < 0) continue; float L[3]; if (!rf.ReadBytes(o2 + oL, L, 12)) continue; double dd = 0; zl.Nearest(L[1] / 100.0, L[2] / 100.0, -L[0] / 100.0, &dd);
                        if (dd < bestD) { bestD = dd; bestO = o2; bestNm = nm; bestCn = cn; } }
                    ++nZm;
                    if (bestO) MevrGameLog("[zipmesh] %s %08X: ближайший видимый «трос» %s (%s) на %.2f м от линии хвата (сплайн%svisUp=%.2f) — калибровочный сдвиг в логе", rf.ObjName(ob).c_str(), ob, bestNm.c_str(), bestCn.c_str(), bestD, core_->zipParams.visUp != 0.0 ? "+" : "", core_->zipParams.visUp);
                    else MevrGameLog("[zipmesh] %s %08X: кабельный объект не найден (видимый трос не по имени zip/cable/rope/wire)", rf.ObjName(ob).c_str(), ob);
                }
            }
            {   // проба [zipgeo] (MEVR_ZIPGEO=1, по умолчанию выкл., раз на объём): Location/Rotation/DrawScale3D объёма - SplineLocations нативно мировые (TdMove_IntoZipLine сравнивает их с PawnOwner.Location), здесь проверка, что объём не смещён/не масштабирован
                static const bool zg = [] { const char* e = std::getenv("MEVR_ZIPGEO"); return e && e[0] == '1'; }();
                if (zg) { const uint32_t ac = rf.FindClass("Actor"); const int oL = ac ? rf.PropOffset(ac, "Location") : -1, oR = ac ? rf.PropOffset(ac, "Rotation") : -1, oS = ac ? rf.PropOffset(ac, "DrawScale3D") : -1; float L[3] = {0, 0, 0}, Sc[3] = {0, 0, 0}; int R[3] = {0, 0, 0};
                    const bool okL = oL >= 0 && rf.ReadBytes(ob + oL, L, 12), okR = oR >= 0 && rf.ReadBytes(ob + oR, R, 12), okS = oS >= 0 && rf.ReadBytes(ob + oS, Sc, 12);
                    MevrGameLog("[zipgeo] %s %08X: Location(%s)=(%.0f,%.0f,%.0f) Rotation(%s)=(%d,%d,%d) DrawScale3D(%s)=(%.2f,%.2f,%.2f) uu; нативный HangOffset.Z=-90 uu (центр капсулы под тросом), наш ZipParams.hang=%.2f м", rf.ObjName(ob).c_str(), ob, okL ? "ok" : "нет", L[0], L[1], L[2], okR ? "ok" : "нет", R[0], R[1], R[2], okS ? "ok" : "нет", Sc[0], Sc[1], Sc[2], core_->zipParams.hang); } }
        }
    }
    // [zipprobe] (MEVR_ZIPGEO=1, только чтение, <=300 строк, раз в 0.2 с при хвате): где кисть относительно линии троса по формуле ядра и по формуле рендера (EyeFrameInGame). Различает: A - видимый трос не там, где сплайн; B - нарисованная рука не там, где рука ядра.
    void ZipProbe(const mevr::DriveIn& in, const mevr::DriveOut& o) {
        static const bool on = [] { const char* e = std::getenv("MEVR_ZIPGEO"); return e && e[0] == '1'; }(); static int nLog = 0; static DWORD t0 = 0;
        if (!on || nLog >= 300 || core_->zipLines.empty()) return; const DWORD nw = GetTickCount(); if (nw - t0 < 200) return;
        for (int h = 0; h < 2; ++h) { if (!in.handOk[h] || !in.grip[h]) continue;
            const double cx = core_->zipHandDbg[h][0], cy = core_->zipHandDbg[h][1], cz = core_->zipHandDbg[h][2];
            const float fx = mevr_game::g_camFwdX.load(), fy = mevr_game::g_camFwdY.load(), rx = mevr_game::g_camRightX.load(), ry = mevr_game::g_camRightY.load();
            const float fl = std::sqrt(fx * fx + fy * fy), rl = std::sqrt(rx * rx + ry * ry); if (fl < 0.2f || rl < 0.2f) continue;
            mevr::Vec3 d = in.hand[h].p - mevr::Vec3{mevr_game::g_vrRefX.load(), mevr_game::g_vrRefY.load(), mevr_game::g_vrRefZ.load()}; d = mevr::vrdetail::RotYaw(d, -mevr_game::g_vrRefYaw.load());
            const float wx = mevr_game::g_renderCamX.load() + ((rx / rl) * d.x + (fx / fl) * (-d.z)) * 100.f, wy = mevr_game::g_renderCamY.load() + ((ry / rl) * d.x + (fy / fl) * (-d.z)) * 100.f, wz = mevr_game::g_renderCamZ.load() + d.y * 100.f;
            const double qx = wy / 100.0, qy = wz / 100.0, qz = -wx / 100.0;   // game uu -> оси ядра
            double dc = 1e9, dr = 1e9; int ic = -1; for (size_t i = 0; i < core_->zipLines.size(); ++i) { double a = 0, c = 0; core_->zipLines[i].Nearest(cx, cy, cz, &a); core_->zipLines[i].Nearest(qx, qy, qz, &c); if (a < dc) { dc = a; ic = (int)i; } if (c < dr) dr = c; }
            if (dc > 6.0 && dr > 6.0) continue; t0 = nw; ++nLog; const auto& bd = core_->trv().body;
            MevrGameLog("[zipprobe] рука%d: ядро=(%.2f,%.2f,%.2f) до троса #%d %.2f м | рендер=(%.2f,%.2f,%.2f) до троса %.2f м | тело=(%.2f,%.2f) база.y=%.2f | камера=(%.2f,%.2f,%.2f) | стойка ref=(%.2f,%.2f,%.2f) yaw=%.2f hand=(%.2f,%.2f,%.2f) head=(%.2f,%.2f,%.2f) активен=%d", h, cx, cy, cz, ic, dc, qx, qy, qz, dr, bd.x, bd.z, core_->trv().baseY(), mevr_game::g_renderCamY.load() / 100.0, mevr_game::g_renderCamZ.load() / 100.0, -mevr_game::g_renderCamX.load() / 100.0,
                mevr_game::g_vrRefX.load(), mevr_game::g_vrRefY.load(), mevr_game::g_vrRefZ.load(), mevr_game::g_vrRefYaw.load(), in.hand[h].p.x, in.hand[h].p.y, in.hand[h].p.z, in.head.p.x, in.head.p.y, in.head.p.z, (int)o.zipActive); return; }
    }
    DWORD zpHapT_ = 0;
    void ZipDrive(EngineLink& eng, uint32_t pawn, const mevr::DriveOut& o) {
        const DWORD nw = GetTickCount();
        if (pawn != zpPawn_) { zpPawn_ = pawn; zpVols_.clear(); core_->zipLines.clear(); zpScanT_ = 0; }
        if (nw - zpScanT_ > (zpVols_.empty() ? 5000u : 26000u)) { zpScanT_ = nw; ZipScan(eng); }
        if (nw - ldSigT_ > 4000) { ldSigT_ = nw; const uint64_t sg = LadderSig(eng); if (sg != ldSig_ && !core_->trv().body.climbing) { MevrGameLog("[puppet] набор лестниц изменился (вход через меню, подгрузка части уровня) - пересканирую"); ScanLadders(eng); } }   // 15.11: скан был один раз при «ядро готово»; при «Продолжить» это происходит ещё в главном меню, и на уровне (Escape_p) не было ни одной лестницы
        if (nw - zpFileT_ > 500) { zpFileT_ = nw; core_->zipOff = FileExists(L"\\MeVR\\zip.off"); }
        if (!core_->zipLines.empty() && !core_->zipOff) { BlockNativeMove(eng, pawn, 27, zpBlockT_, "zip"); BlockNativeMove(eng, pawn, 28, zpBlock2T_, "zip"); }
        if (o.zipActive && nw - zpHapT_ >= 80) { zpHapT_ = nw; const float amp = 0.2f + 0.4f * (float)std::min(1.0, std::hypot(o.vel.x, o.vel.z) / 12.0); HapticOut::Fire(3u, amp, 110.f); }   // как ZiplineWaveform в ME: вибрация, пока едем
        if (o.zipEntered) HapticOut::Fire(3u, 1.0f, 140.f);   // хват троса
        if (o.zipReleased) HapticOut::Fire(3u, 0.5f, 90.f);   // отпускание троса
        if (o.zipEntered) {   // хват троса: высота подвеса на реальном тросе (родной HangOffset.Z=-90 uu = 0.90 м центр капсулы под тросом; наш ZipParams.hang=1.25 м), ближайшая точка троса по горизонтали
            double best = 1e18, ry = 0; int bi = -1; for (size_t zi = 0; zi < core_->zipLines.size(); ++zi) for (const auto& pt : core_->zipLines[zi].p) { const double hd = std::hypot(pt.x - o.feet.x, pt.z - o.feet.z); if (hd < best) { best = hd; ry = pt.y; bi = (int)zi; } }
            MevrGameLog("[zip] хват троса: feet=(%.2f,%.2f,%.2f) центр капсулы y=%.2f | ближайший трос #%d горизонт.=%.2f м, трос y=%.2f: трос-центр=%.2f м, трос-ноги=%.2f м (родной подвес 0.90 м; наш hang=%.2f)", o.feet.x, o.feet.y, o.feet.z, o.cy, bi, best, ry, ry - o.cy, ry - o.feet.y, core_->zipParams.hang); }
        if (o.zipEntered) MevrGameLog("[zip] хват троса");
        if (o.zipReleased) MevrGameLog("[zip] отпуск: причина=%s скорость=(%.2f,%.2f,%.2f) м/с", o.zipWhy == 2 ? "конец троса" : o.zipWhy == 1 ? "грип потерян" : "иная (сброс/выкл)", o.vel.x, o.vel.y, o.vel.z);
        if (o.zipDip > 0) MevrGameLog("[zip] провал грипа %.2f с пережит (допуск %.2f с)", o.zipDip, core_->zipParams.gripGrace);
        if (o.zipActive && nw - zpLogT_ >= 200) { zpLogT_ = nw; MevrGameLog("[zip] pos=(%.2f,%.2f,%.2f) v=(%.2f,%.2f,%.2f)", o.feet.x, o.feet.y, o.feet.z, o.vel.x, o.vel.y, o.vel.z); }
    }
    // --- Хождение по уступу (LedgeWalk, ход 30): нативный ход при входе в TdLedgeWalkVolume разворачивает пешку лицом к стене и обнуляет скорость — как балка/перекладина конфликтует с нашим телом. Блокируем; файл %LOCALAPPDATA%\\MeVR\\ledge.native возвращает нативный.
    DWORD ldBlockT_ = 0, ldFileT_ = 0; bool ldNative_ = false;
    struct LedgeVol { float c[3], e[3]; int type; };
    std::vector<LedgeVol> ldVols_; DWORD ldScanT_ = 0; bool ldInside_ = false;
    void LedgeScan(EngineLink& eng) {
        ldVols_.clear(); auto& rf = eng.refl(); const uint32_t base = rf.FindClass("TdLedgeWalkVolume"); if (!base) return;
        const int oT = rf.PropOffset(base, "LedgeWalkType"), oColl = rf.PropOffset(rf.FindClass("Actor"), "CollisionComponent");
        for (uint32_t i = 0; i < rf.NumObjects(); ++i) {
            const uint32_t ob = rf.Obj(i); if (!ob) continue; const uint32_t c = rf.ClassOf(ob); if (!c || !rf.IsA(c, base) || rf.ObjName(ob).find("Default__") == 0) continue;
            LedgeVol v{}; uint8_t t = 0; if (oT >= 0) rf.ReadBytes(ob + oT, &t, 1); v.type = t;
            float bo[6] = {}; uint32_t comp = 0; if (oColl >= 0 && rf.U32(ob + oColl, &comp) && comp) { const int obn = rf.PropOffset(rf.ClassOf(comp), "Bounds"); if (obn >= 0) rf.ReadBytes(comp + obn, bo, 24); }
            if (!(bo[3] > 0.f)) continue; for (int k = 0; k < 3; ++k) { v.c[k] = bo[k]; v.e[k] = bo[3 + k]; }
            ldVols_.push_back(v); MevrGameLog("[ledge] объём %s тип=%d центр=(%.0f,%.0f,%.0f) полуразмеры=(%.0f,%.0f,%.0f)", rf.ObjName(ob).c_str(), v.type, v.c[0], v.c[1], v.c[2], v.e[0], v.e[1], v.e[2]);
        }
    }
    // --- Колючая проволока (TdBarbedWireVolume): над ней ноги должны быть поджаты. Авто (по умолчанию): поджимаем сами и скрываем плашку CoilJump;
    // tuck.manual: поджатие — присед в воздухе игрока, только в зоне проволоки. В зоне с поджатыми ногами пишем MOVE_Coil, чтобы нативный Touch проволоки не бросал в стамбл.
    std::vector<LedgeVol> wrVols_; DWORD wrScanT_ = 0, wrFileT_ = 0; DWORD wrGrace_ = 0; bool wrManual_ = false, wrIn_ = false, wrWrote_ = false; int oMvW_ = -2;
    void WireScan(EngineLink& eng) {
        wrVols_.clear(); auto& rf = eng.refl(); const uint32_t base = rf.FindClass("TdBarbedWireVolume"); if (!base) return;
        const int oColl = rf.PropOffset(rf.FindClass("Actor"), "CollisionComponent");
        for (uint32_t i = 0; i < rf.NumObjects(); ++i) {
            const uint32_t ob = rf.Obj(i); if (!ob) continue; const uint32_t c = rf.ClassOf(ob); if (!c || !rf.IsA(c, base) || rf.ObjName(ob).find("Default__") == 0) continue;
            LedgeVol v{}; float bo[6] = {}; uint32_t comp = 0; if (oColl >= 0 && rf.U32(ob + oColl, &comp) && comp) { const int obn = rf.PropOffset(rf.ClassOf(comp), "Bounds"); if (obn >= 0) rf.ReadBytes(comp + obn, bo, 24); }
            if (!(bo[3] > 0.f)) continue; for (int k = 0; k < 3; ++k) { v.c[k] = bo[k]; v.e[k] = bo[3 + k]; }
            wrVols_.push_back(v); MevrGameLog("[wire] колючка %s центр=(%.0f,%.0f,%.0f) полуразмеры=(%.0f,%.0f,%.0f)", rf.ObjName(ob).c_str(), v.c[0], v.c[1], v.c[2], v.e[0], v.e[1], v.e[2]);
        }
    }
    void WireDrive(EngineLink& eng, uint32_t pawn, const mevr::DriveOut& o) {
        const DWORD nw = GetTickCount(); if (nw - wrFileT_ > 500) { wrFileT_ = nw; wrManual_ = FileExists(L"\\MeVR\\tuck.manual"); }
        mevr::CoilAutoHide().store(!wrManual_);
        if (nw - wrScanT_ > (wrVols_.empty() ? 9000u : 29000u)) { wrScanT_ = nw; WireScan(eng); }
        const auto& b = core_->trv().body; const double ux = -b.z * 100.0, uy = b.x * 100.0, uz = b.c * 100.0; bool in = false;
        if (!o.grounded) for (const auto& v : wrVols_) if (std::fabs(ux - v.c[0]) <= v.e[0] + 150 && std::fabs(uy - v.c[1]) <= v.e[1] + 150 && uz >= v.c[2] - v.e[2] - 40 && uz <= v.c[2] + v.e[2] + 250) { in = true; break; }
        core_->trv().setBounceBlock(in || (wrGrace_ && nw < wrGrace_));   // над колючкой нет двойного прыжка от самой проволоки
        if (in != wrIn_) { wrIn_ = in; MevrGameLog("[wire] зона колючки: %s (режим %s)", in ? "вошли" : "вышли", wrManual_ ? "вручную" : "авто"); }
        if (in && !wrManual_ && !b.tucked) core_->trv().enterTuck();
        if (in && b.tucked) wrGrace_ = nw + 1200;
        bool foot = false; if (!in && wrGrace_ && nw < wrGrace_) for (const auto& v : wrVols_) if (std::fabs(ux - v.c[0]) <= v.e[0] + 35 && std::fabs(uy - v.c[1]) <= v.e[1] + 35 && uz >= v.c[2] - v.e[2] - 60 && uz <= v.c[2] + v.e[2] + 120) { foot = true; break; }
        if (foot && !wrWrote_) MevrGameLog("[wire] посадка в проволоке после поджатия: защита (MOVE_Coil) держится ещё до 1.2 с — урон от касания гасится");
        if ((in && b.tucked) || foot) {   // защита держится и после посадки в проволоку: раньше она снималась ровно в кадр приземления, когда нативный Touch и бил (лог 25.10: Health 100->65, ход 61->35)
            if (oMvW_ == -2) { const uint32_t tp = eng.refl().FindClass("TdPawn"); oMvW_ = tp ? eng.refl().PropOffset(tp, "MovementState") : -1; }
            if (oMvW_ >= 0) { const uint8_t coil = 61; eng.mem().Write(pawn + oMvW_, &coil, 1); wrWrote_ = true; }
        } else if (wrWrote_ && oMvW_ >= 0) { const uint8_t walk = 1; eng.mem().Write(pawn + oMvW_, &walk, 1); wrWrote_ = false; }   // вышли из зоны/распрямились — возвращаем состояние, как у марионетки (1)
    }
    void LedgeDrive(EngineLink& eng, uint32_t pawn) {
        const DWORD nw = GetTickCount(); if (nw - ldFileT_ > 500) { ldFileT_ = nw; ldNative_ = FileExists(L"\\MeVR\\ledge.native"); }
        if (nw - ldScanT_ > (ldVols_.empty() ? 10000u : 32000u)) { ldScanT_ = nw; LedgeScan(eng); }
        { const auto& b = core_->trv().body; const double ux = -b.z * 100.0, uy = b.x * 100.0, uz = (b.c - b.hh) * 100.0 + 40.0; bool in = false;   // Traversal -> UE: x=-z, y=x, z=y (см)
          for (const auto& v : ldVols_) if (v.type == 1 && std::fabs(ux - v.c[0]) <= v.e[0] + 25 && std::fabs(uy - v.c[1]) <= v.e[1] + 25 && std::fabs(uz - v.c[2]) <= v.e[2] + 60) { in = true; break; }
          core_->ledgeNarrow = in && !ldNative_; if (in != ldInside_) { ldInside_ = in; MevrGameLog("[ledge] узкий уступ: %s", in ? "вошли (капсула r=10 см)" : "вышли"); } }
        if (!ldNative_) BlockNativeMove(eng, pawn, 30, ldBlockT_, "ledge");
    }
    void BalanceDrive(EngineLink& eng, uint32_t pawn, const mevr::DriveOut& o, const mevr::DriveIn& in) {
        static DWORD tOff = 0, tl = 0; static bool off = false; const DWORD nw = GetTickCount();
        if (nw - tOff > 500) { tOff = nw; off = FileExists(L"\\MeVR\\balance.off"); }
        core_->rail.latMax = off ? -1.0 : 0.9;   // balance.off: рельса не включается
        BalanceSetup(eng, pawn, o);
        if (balAny_ && !off) BalanceBlockNative(eng, pawn);
        mevr::ViewRollRad().store((float)o.viewRoll);
        mevr::WallClingFlag().store(core_->trv().kickClingLeft() > 0);
        if (o.balHapticNow) for (int h = 0; h < 2; ++h) if (o.balHaptic[h] > 0) HapticOut::Fire(1u << h, o.balHaptic[h], 110.f);
        if (o.balActive && nw - tl >= 100) { tl = nw;
            MevrGameLog("[balance] BF=%.3f опасно=%d упал=%d | жест=%.2f крен=%.1f° | pos=(%.2f,%.2f) v=(%.2f,%.2f) | стик=(%.2f,%.2f)", o.balBF, (int)o.balDanger, (int)o.balFell, o.balControl, o.balRoll * 57.2958,
                o.feet.x, o.feet.z, o.vel.x, o.vel.z, in.stickL[0], in.stickL[1]); }
    }
    DWORD doorKickT_ = 0, doorKickCd_ = 0;
    // Смена уровня/pawn (включая перезапуск через меню): старые позиции кистей, цель и
    // кулдаун не должны переходить в новый мир — иначе первый замах бьёт с нереальной скоростью.
    void ResetDoorForNewLevel(const char* why) {
        barge_.Reset(); bargeHits_ = 0; doorActor_ = 0; doorKickT_ = 0; doorIsGlass_ = false; doorMesh_.clear(); glassChainDone_ = 0; glassDt_ = 0; glassDtTried_ = false; glassList_.clear(); glassTargetDumped_ = 0; glassUntrackedDumped_.clear();
        glass_.ResetAll(); pendingGlassBreaks_.clear(); glassFinishedFragments_.clear(); for (auto& hand : glassHands_) hand = {}; handRamHave_[0] = handRamHave_[1] = false; doorRamCd_ = 0;
        doorFindT_ = 0; doorFindPos_[0] = doorFindPos_[1] = 1e9f;
        glassScanT_ = 0; glassScanPos_[0] = glassScanPos_[1] = glassScanPos_[2] = 1e9f; glassTouchOpened_.clear();
        SetKickNearDoor(false);
        MevrGameLog("[barge] сброс состояния двери: %s", why);
    }
    // Живые поверхности ЗАРЕГИСТРИРОВАННЫХ разбиваемых панелей: только они могут быть
    // первым нативным блокером объёма тела (T-16F6A5F3); прочие стены остаются нативными.
    void BuildLiveGlassSurfaces(EngineLink& eng) {
        liveGlassSurfaces_.clear();
        for (const auto& g : glassList_) {
            if (!ObjAlive(eng, g.a) || PaneHidden(eng, g.a)) continue;   // разбитые (скрытые) — не блокер
            if (g.surface.id) liveGlassSurfaces_.push_back(g.surface);
        }
    }
    static trav::V3 GlassTravPoint(const double* p) { return trav::V3{p[1] / 100, p[2] / 100, -p[0] / 100}; }
    // Штатная трасса к стене: контакт принимается только для зарегистрированной панели,
    // в которую направлено движение (спека 24.11 §36: AABB наклонённой панели может не
    // иметь узкой оси — тогда трасса с актёром и нормалью подтверждает контакт).
    mevr::GlassSurfaceHit GlassTraceWall(EngineLink& eng, const double* from, const double* to,
                                         const double* extent, const double* speed, double minToward) {
        const auto hit = tr_.Trace(GlassTravPoint(from), GlassTravPoint(to),
                                   {extent[1] / 100, extent[2] / 100, extent[0] / 100});
        if (!hit.hit) return mevr::GlassSurfaceHit{};
        const uint32_t actor = tr_.LastHitActor(eng);
        const auto pane = std::find_if(glassList_.begin(), glassList_.end(),
            [&](const GlassPane& registered) { return registered.a == actor; });
        if (pane == glassList_.end() || !ObjAlive(eng, actor) || PaneHidden(eng, actor))
            return mevr::GlassSurfaceHit{};
        const double outward[] = {-hit.n.z, hit.n.x, hit.n.y};
        const double support = std::abs(outward[0]) * extent[0] + std::abs(outward[1]) * extent[1] +
                               std::abs(outward[2]) * extent[2];
        const double point[] = {-hit.loc.z * 100 - support * outward[0],
                                 hit.loc.x * 100 - support * outward[1],
                                 hit.loc.y * 100 - support * outward[2]};
        return mevr::GlassWallTraceContact(actor, point, outward, speed, minToward);
    }
    bool GlassClearToSurface(EngineLink& eng, const double* from, const mevr::GlassSurfaceHit& contact) {
        if (!tr_.ready()) return false;
        const auto start = GlassTravPoint(from);
        const auto hit = tr_.Trace(start, GlassTravPoint(contact.point), {.01, .01, .01});
        if (!hit.hit) return true;
        const uint32_t blocker = tr_.LastHitActor(eng);
        if (blocker && blocker != contact.pane) return false;
        const auto point = GlassTravPoint(contact.point);
        return std::hypot(hit.loc.x-start.x, hit.loc.y-start.y, hit.loc.z-start.z) + 0.08 >=
               std::hypot(point.x-start.x, point.y-start.y, point.z-start.z);
    }
    // Трасса объёма тела (только чтение): факт перекрытия и блокирующий актёр — по позиции
    // и скорости тика, без записи в pawn. hitOut — данные последнего свипа (точка/нормаль)
    // для узкого fallback'а торса; читатель один, другой свип их затирает.
    uint32_t GlassBodyProbe(EngineLink& eng, const mevr::DriveObs& before, double dt, bool& blocked,
                            mevr::TraceHit* hitOut = nullptr) {
        blocked = false;
        if (!tr_.ready() || !(dt > 0 && dt < 0.1)) return 0;
        const trav::V3 start{before.x, before.feet + curHH_ / 100, before.z};
        const trav::V3 end{start.x + before.vx * dt, start.y + before.vy * dt, start.z + before.vz * dt};
        const auto hit = tr_.Trace(start, end, {curR_ / 100, curHH_ / 100, curR_ / 100});
        blocked = hit.hit;
        if (hitOut) *hitOut = hit;
        return blocked ? tr_.LastHitActor(eng) : 0u;
    }
    // Живое событие урона на САМОЙ панели (ревью 25.11): SeqEvent_TakeDamage в
    // Actor.GeneratedEvents — то же чтение, которым нативный прогон читал ДРУГОЙ актёр
    // (native-glass-02: дамп [glass-chain] был у 3BEAED80, меш S_OfficeGlassWallPlane_Broken_01;
    // цепочка тараненной 3BEA5A00 в логе не читалась). Это НЕОБХОДИМОЕ условие
    // освобождения, но НЕ доказательство разрушения: доказательство модели копится только
    // нативным фактом (glassProvenMeshes_ — скрытие нашим уроном до fallback-страховки).
    // Нет события — освобождения нет вовсе.
    bool GlassDamageChainWired(EngineLink& eng, uint32_t actor) {
        auto& rf = eng.refl();
        const uint32_t ac = rf.FindClass("Actor");
        const int eo = ac ? rf.PropOffset(ac, "GeneratedEvents") : -1;
        uint32_t data = 0, num = 0;
        if (eo < 0 || !rf.U32(actor + eo, &data) || !rf.U32(actor + eo + 4, &num) || !data || num > 32) return false;
        const uint32_t td = rf.FindClass("SeqEvent_TakeDamage");
        if (!td) return false;
        for (uint32_t i = 0; i < num; ++i) {
            uint32_t ev = 0;
            if (rf.U32(data + 4 * i, &ev) && ev && rf.IsA(rf.ClassOf(ev), td)) return true;
        }
        return false;
    }
    // Незарегистрированный блокер трассы объёма тела со стеклоподобным мешем (25.11,
    // hmd-201949 80.219: панель 455ADC00 жива, видима, стоит перед игроком, но glassList_
    // её не содержит — список это снимок радиуса 900 на момент пересканирования
    // FindDoorActor, панель может выпасть между пересканированиями; в 57.906 она была
    // целью из списка). Правило минимального фикса: разовый дамп цепочки; живая цепочка
    // SeqEvent_TakeDamage на самой панели -> регистрируем панель как цель (удар/таран как
    // у остальных, со следующего тика штатного пути торса/рук); цепочки нет -> явный
    // лог-факт «нативный факт: цепочки нет», видимость и коллизию не трогаем. Общего
    // принудительного скрытия не добавляем.
    void HandleUntrackedGlassBlocker(EngineLink& eng, uint32_t actor) {
        const std::string mesh = ReadMeshName(eng, actor);
        if (!mevr::IsGlassMeshName(mesh.c_str())) return;   // не стеклоподобный меш — обычная нативная стена
        if (std::find(glassUntrackedDumped_.begin(), glassUntrackedDumped_.end(), actor) == glassUntrackedDumped_.end()) {
            if (glassUntrackedDumped_.size() < 64) glassUntrackedDumped_.push_back(actor);
            DumpUntrackedGlassChain(eng, actor, mesh);   // разовый дамп цепочки панели
        }
        const bool alive = ObjAlive(eng, actor);
        const bool visible = alive && !PaneHidden(eng, actor);
        const mevr::GlassUntrackedPaneCheck state{true, alive && visible && GlassDamageChainWired(eng, actor), alive, visible, false};
        if (mevr::GlassUntrackedPaneRegister(state)) { RegisterUntrackedGlassPane(eng, actor, mesh); return; }
        static DWORD noChainLogT = 0;
        const DWORD nw = GetTickCount();
        if (nw - noChainLogT > 1000) { noChainLogT = nw;
            MevrGameLog("[glass-block] панель %08X меш=%s нативный факт: цепочки нет (живого SeqEvent_TakeDamage на самой панели нет) — панель не регистрируется, видимость не трогаем", actor, mesh.c_str()); }
    }
    // Разовый дамп цепочки SeqEvent_TakeDamage незарегистрированной панели: та же раскладка,
    // что [glass-target] (меш, события, ближайшие действия цепочки KismetChainProbe). Только
    // чтение, ничего не решает.
    void DumpUntrackedGlassChain(EngineLink& eng, uint32_t actor, const std::string& mesh) {
        auto& rf = eng.refl();
        MevrGameLog("[glass-block] дамп цепочки незарегистрированной панели %08X меш=%s", actor, mesh.c_str());
        const uint32_t ac = rf.FindClass("Actor");
        const int eo = ac ? rf.PropOffset(ac, "GeneratedEvents") : -1;
        uint32_t data = 0, num = 0;
        bool anyEvent = false;
        if (eo >= 0 && rf.U32(actor + eo, &data) && rf.U32(actor + eo + 4, &num) && num <= 32) {
            const uint32_t td = rf.FindClass("SeqEvent_TakeDamage");
            for (uint32_t i = 0; i < num && data; ++i) {
                uint32_t ev = 0;
                if (!rf.U32(data + 4 * i, &ev) || !ev || !td || !rf.IsA(rf.ClassOf(ev), td)) continue;
                anyEvent = true;
                MevrGameLog("[glass-block] событие %s %08X", rf.ObjName(ev).c_str(), ev);
                KismetChainProbe(eng, ev);
            }
        }
        if (!anyEvent) MevrGameLog("[glass-block] живого SeqEvent_TakeDamage на панели не найдено");
    }
    // Регистрация панели как цели: та же раскладка, что FindDoorActor (локация + Bounds
    // статик-компонента для sweep/trace рук); дубликат в списке не создаём. Только сам
    // список: видимость, коллизию и цепочку не трогаем — ими ведает штатный путь.
    void RegisterUntrackedGlassPane(EngineLink& eng, uint32_t actor, const std::string& mesh) {
        for (const auto& g : glassList_) if (g.a == actor) return;
        float p[3] = {}; if (!ReadLoc(eng, actor, p)) return;
        auto& rf = eng.refl();
        GlassPane pane{actor, {p[0], p[1], p[2]}, mesh, {}};
        const int co = rf.PropOffset(rf.ClassOf(actor), "StaticMeshComponent");
        uint32_t comp = 0;
        if (co >= 0 && rf.U32(actor + co, &comp) && comp) {
            const int bo = rf.PropOffset(rf.ClassOf(comp), "Bounds");
            float bounds[6] = {};
            if (bo >= 0 && rf.ReadBytes(comp + bo, bounds, sizeof bounds)) {
                pane.surface.id = actor;
                for (int k = 0; k < 3; ++k) {
                    pane.surface.center[k] = bounds[k];
                    pane.surface.half[k] = bounds[3 + k];
                }
            }
        }
        glassList_.push_back(pane);
        MevrGameLog("[glass-register] панель %08X (%.0f,%.0f,%.0f) меш=%s — незарегистрированный блокер с живой цепочкой SeqEvent_TakeDamage, зарегистрирована как цель (удар/таран как у остальных)",
            actor, p[0], p[1], p[2], mesh.c_str());
    }
    // Статически доказанные модели (этап 25.11): разбиваемость подтверждена нативным
    // прогоном native-learned-glass-01 (Cranes_p, обе реальные панели 4D8F5A00/4D8F3480
    // меша S_OfficeGlassWallPlane_01 разбились штатной цепочкой, осколки подтверждены).
    // НЕ whitelist по гаданию: каждая запись обязана опираться на нативный факт.
    // Привязка ЦЕЛЕЙ самих actions (VariableLinks «Targets») из [chain]-дампа не видна
    // и критерием не считается: статический путь требует живые ПРЯМЫЕ связи события
    // урона с ToggleHidden и ActorFactory у самого актёра (GlassDirectBreakChainLive).
    static constexpr const char* kStaticProvenGlassModels[] = {"S_OfficeGlassWallPlane_01"};
    bool StaticProvenModel(const std::string& mesh) const {
        for (const char* m : kStaticProvenGlassModels) if (mesh == m) return true;
        return false;
    }
    // Живые прямые связи у самого актёра (этап 25.11): у SeqEvent_TakeDamage панели среди
    // ПРЯМЫХ выходов есть SeqAct_ToggleHidden и SeqAct_ActorFactory — та же раскладка
    // KismetChainProbe (FindKismetLinkLayout), но без рекурсивного обхода и без дампа.
    bool GlassDirectBreakChainLive(EngineLink& eng, uint32_t actor) {
        auto& rf = eng.refl();
        const KismetLinkLayout lay = FindKismetLinkLayout(eng);
        if (!lay.ok()) return false;
        const uint32_t ac = rf.FindClass("Actor");
        const int eo = ac ? rf.PropOffset(ac, "GeneratedEvents") : -1;
        uint32_t data = 0, num = 0;
        if (eo < 0 || !rf.U32(actor + eo, &data) || !rf.U32(actor + eo + 4, &num) || !data || num > 32) return false;
        const uint32_t td = rf.FindClass("SeqEvent_TakeDamage");
        if (!td) return false;
        for (uint32_t i = 0; i < num && data; ++i) {
            uint32_t ev = 0;
            if (!rf.U32(data + 4 * i, &ev) || !ev || !rf.IsA(rf.ClassOf(ev), td)) continue;
            uint32_t ldata = 0, lnum = 0;
            if (!rf.U32(ev + lay.opOut, &ldata) || !rf.U32(ev + lay.opOut + 4, &lnum) || !ldata || lnum > 16) continue;
            bool hasHide = false, hasSpawn = false;
            for (uint32_t k = 0; k < lnum && !(hasHide && hasSpawn); ++k) {
                const uint32_t lo = ldata + k * lay.outStride;
                uint32_t ld = 0, ln = 0;
                rf.U32(lo + lay.linksOff, &ld); rf.U32(lo + lay.linksOff + 4, &ln);
                for (uint32_t j = 0; ld && j < ln && j < 8 && !(hasHide && hasSpawn); ++j) {
                    uint32_t op = 0;
                    if (!rf.U32(ld + j * lay.ioStride + lay.linkOpOff, &op) || !op) continue;
                    const std::string cls = rf.ClassName(op);
                    if (cls == "SeqAct_ToggleHidden") hasHide = true;
                    else if (cls == "SeqAct_ActorFactory") hasSpawn = true;
                }
            }
            if (hasHide && hasSpawn) return true;   // прямая связка «скрой и роди осколок» в одном событии
        }
        return false;
    }
    // Копилка доказанных моделей (ревью 25.11): меш попадает ТОЛЬКО по нативному факту —
    // наш урон -> панель скрыта штатной цепочкой ДО fallback-страховки (elapsed<900 в
    // pending-цикле). Угаданных записей нет; в новом сеансе копилка пуста => синхронное
    // освобождение выключено по умолчанию до нативного подтверждения модели.
    bool ProvenGlassModel(const std::string& mesh) const {
        return !mesh.empty() && std::find(glassProvenMeshes_.begin(), glassProvenMeshes_.end(), mesh) != glassProvenMeshes_.end();
    }
    // Завершённый связанный осколок (урон в тик освобождения принят ≤900 мс назад): из
    // целей руки исключается и повторно не повреждается. Просроченные отметки вытесняются.
    bool GlassFragmentFinished(uint32_t actor) {
        const DWORD now = GetTickCount();
        glassFinishedFragments_.erase(
            std::remove_if(glassFinishedFragments_.begin(), glassFinishedFragments_.end(),
                [&](const GlassFinishedFragment& f) { return now - f.at > 900; }),
            glassFinishedFragments_.end());
        for (const auto& f : glassFinishedFragments_) if (f.actor == actor) return true;
        return false;
    }
    void RememberProvenGlassModel(const std::string& mesh) {
        if (mesh.empty() || ProvenGlassModel(mesh)) return;
        glassProvenMeshes_.push_back(mesh);
        MevrGameLog("[glass-model] меш=%s доказан нативным разрушением — синхронное освобождение этой модели разрешено до конца сеанса", mesh.c_str());
    }
    // Штатное выключение коллизии панели (только столкновения, БЕЗ SetHidden): видимость
    // остаётся нативной цепочке (SeqAct_ToggleHidden в Kismet — предскрытие дралось бы с
    // toggle; осколок и звук родит та же цепочка). Тот же набор вызовов, что у openGlass
    // в pending-страховке: SetCollision(false) + SetActorCollision(false) на компоненте.
    bool OpenGlassCollision(EngineLink& eng, uint32_t piece) {
        auto& rf = eng.refl();
        const uint32_t cls = rf.ClassOf(piece);
        const uint32_t collision = rf.FindFunction(cls, "SetCollision");
        uint32_t vt = 0, pe = 0;
        if (rf.U32(piece, &vt) && vt) rf.U32(vt + 61 * 4, &pe);
        if (!collision || !EngineLink::IsExecutable(pe)) return false;
        uint32_t params[16] = {};
        if (!RawCall(pe, piece, collision, params)) return false;
        const int componentOffset = rf.PropOffset(cls, "StaticMeshComponent");
        uint32_t component = 0, componentVt = 0, componentPe = 0;
        if (componentOffset >= 0 && rf.U32(piece + componentOffset, &component) &&
            component && rf.U32(component, &componentVt) && componentVt &&
            rf.U32(componentVt + 61 * 4, &componentPe) && EngineLink::IsExecutable(componentPe)) {
            const uint32_t setActorCollision = rf.FindFunction(rf.ClassOf(component), "SetActorCollision");
            if (setActorCollision) {
                std::memset(params, 0, sizeof params);
                RawCall(componentPe, component, setActorCollision, params);
            }
        }
        return true;
    }
    // Подтверждение связанного живого осколка успешного удара (эпизод hmd-093306 71.609->
    // 71.625 (6.6->0) ->71.640, 74.640->74.656, 110.937): строгий меш семейства Broken_ +
    // наш свежий (<=500 мс) успешный удар в pending (модель панели доказана нативным
    // скрытием в этом сеансе) + осколок на месте удара: нормальный offset<8 дополняет
    // поточная трасса с footprint сквозь точку удара — вся стена одна плоскость, соседний
    // несвязанный осколок только по offset не отличить. Заполняет факты связи для
    // mevr::GlassLinkedFragmentReleaseConfirmed; вызывается ДО RegisterSurface/порога
    // нового тарана и на ударном тике после принятого урона, когда first сменился.
    bool LinkedFragmentConfirmed(EngineLink& eng, uint32_t fragment, const std::string& mesh,
                                 mevr::GlassLinkedFragmentCheck& out,
                                 mevr::GlassSurfaceHit* matched = nullptr) {
        if (!mevr::IsBrokenGlassFragmentMesh(mesh.c_str())) return false;
        float origin[3] = {};
        if (!ReadLoc(eng, fragment, origin)) return false;
        const DWORD now = GetTickCount();
        for (const auto& pending : pendingGlassBreaks_) {
            if (pending.actor == fragment) continue;
            const DWORD age = now - pending.started;
            // Свежесть связи: обычные записи — прежние 500 мс; запись ограниченного позднего
            // повтора (probeMiss>0 + зафиксированные при выдаче повтора sourceProven/нативное
            // скрытие/живая цепь) — продление до предела повтора с запасом тика
            // (GlassFragmentLinkAgeOk), иначе повтор находил осколок, но завершал только
            // коллизию fallback'ом без штатного TakeDamage — жизненный цикл не доходил.
            const bool boundedLate = pending.probeMiss > 0 && pending.lateHideProven &&
                mevr::GlassFragmentLinkAgeOk(int(age), true);
            if (!mevr::GlassFragmentLinkAgeOk(int(age), boundedLate)) continue;   // свежее окно связи
            if (!pending.sourceProven &&
                (!ObjAlive(eng, pending.actor) || !ProvenGlassModel(ReadMeshName(eng, pending.actor)))) continue;
            const auto& c = pending.contact;
            double offset = 0;
            for (int k = 0; k < 3; ++k)
                offset += ((double)origin[k] - c.point[k]) * c.inward[k];
            if (std::abs(offset) >= 8) continue;
            double from[3], to[3];   // та же поточная трасса, что в pending-страховке
            for (int k = 0; k < 3; ++k) {
                from[k] = c.point[k] - c.inward[k] * 70;
                to[k] = c.point[k] + c.inward[k] * 70;
            }
            const auto hit = tr_.Trace({from[1] / 100, from[2] / 100, -from[0] / 100},
                                       {to[1] / 100, to[2] / 100, -to[0] / 100}, {.23, .40, .23});
            if (hit.hit && tr_.LastHitActor(eng) == fragment) {
                out.fromProvenHit = out.onHitPlane = true;
                if (matched) *matched = c;
                return true;
            }
        }
        return false;
    }
    bool GlassSourceProven(EngineLink& eng, uint32_t actor, const std::string& mesh) {
        const bool staticModel = StaticProvenModel(mesh);
        return mevr::GlassModelProvenForRelease(ProvenGlassModel(mesh), staticModel,
            staticModel && GlassDirectBreakChainLive(eng, actor));
    }
    // Строгое доказательство связи + открытие коллизии + ОДИН штатный урон завершения
    // жизненного цикла осколка (T-16F6A5F3, hmd-102924: цепь SeqEvent_TakeDamage осколка —
    // дамп 29.719, факты 57.938->58.844, 57.531->58.453, 80.406->81.313, все fallback=0).
    // recordPending: торс-путь регистрирует pending-запись для [glass-result]; путь поздней
    // страховки BargeTick НЕ может — там идёт обход pendingGlassBreaks_ с итератором,
    // push в эту vector во время обхода запрещён (инвалидация).
    bool FinishLinkedFragment(EngineLink& eng, uint32_t pawn, uint32_t fragment,
                              const std::string& mesh, bool recordPending) {
        if (!fragment || GlassFragmentFinished(fragment)) return false;
        mevr::GlassLinkedFragmentCheck check{};
        mevr::GlassSurfaceHit contact;
        if (!LinkedFragmentConfirmed(eng, fragment, mesh, check, &contact)) return false;
        check.brokenGlassMesh = true;
        check.ownChainWired = GlassDamageChainWired(eng, fragment);
        // Гейт полной связи ДО открытия коллизии — как и раньше (ревью 25.11);
        // mevr::GlassLinkedFragmentFinishDamage ниже добавляет только «не завершён/не скрыт».
        if (!mevr::GlassLinkedFragmentReleaseConfirmed(check) || !OpenGlassCollision(eng, fragment))
            return false;
        // Уже скрытый нативом не трогаем (ToggleHidden в цепи переключает видимость). При
        // НЕпринятом уроне отметки «завершён» нет — ручной удар по осколку остаётся возможен.
        const bool hidden = PaneHidden(eng, fragment);
        if (!mevr::GlassLinkedFragmentFinishDamage(check, false, hidden)) {
            MevrGameLog("[glass-release] actor=%08X меш=%s — коллизия осколка связанной панели выключена; штатный урон не потребовался (уже скрыт нативом)", fragment, mesh.c_str());
            return true;
        }
        const float hitP[3] = {float(contact.point[0]), float(contact.point[1]), float(contact.point[2])};
        const float dir[3] = {float(contact.inward[0] * 50000), float(contact.inward[1] * 50000),
                              float(contact.inward[2] * 50000)};
        const bool damaged = CallTakeDamage(eng, pawn, fragment, hitP, dir, 400, glassDt_);
        if (damaged) {
            // Отметка живёт 900 мс (окно pending-страховки — дальше его цепь скрыла осколок):
            // raw actor ID может переиспользоваться, вечный список запрещён.
            glassFinishedFragments_.push_back({fragment, GetTickCount()});
            if (recordPending && pendingGlassBreaks_.size() < 32)
                pendingGlassBreaks_.push_back({fragment, GetTickCount(), GetTickCount() - 25, contact, false});
        }
        MevrGameLog("[glass-release] actor=%08X меш=%s — коллизия осколка связанной панели выключена; штатный урон %s, жизненный цикл — субъект его цепи SeqEvent_TakeDamage",
            fragment, mesh.c_str(), damaged ? "принят" : "НЕ принят — отметки завершения нет");
        return true;
    }
    bool ReleaseLinkedFragment(EngineLink& eng, uint32_t pawn, uint32_t fragment) {
        if (!fragment || pendingGlassBreaks_.empty()) return false;
        return FinishLinkedFragment(eng, pawn, fragment, ReadMeshName(eng, fragment), true);
    }
    // Поздняя страховка BargeTick (55.235/72.953/76.141: fragmentOpened здесь закрывал
    // только коллизию — жизненный цикл оставался незакрытым, а торс ReleaseLinkedFragment
    // блокера уже не увидит). То же строгое доказательство и одно завершение нативной цепи;
    // push в pendingGlassBreaks_ не делается — идёт обход этой vector.
    bool FragmentFinishBarge(EngineLink& eng, uint32_t pawn, uint32_t fragment, const std::string& mesh) {
        return FinishLinkedFragment(eng, pawn, fragment, mesh, false);
    }    // T-16F6A5F3 (24.11, спека ME_VR_FEEDBACK_2026_11_24 §36): удар в воздухе по разбиваемому
    // стеклу обнулял скорость в том же тике — ядро core_->step и WriteVelocity шли раньше
    // обработки стекла (урон после записи скорости перебивался штатным откликом на урон).
    // Кандидат: ТОЛЬКО зарегистрированная разбиваемая панель — первый реальный нативный
    // блокер объёма тела; контакт торса решаем ДО единственного шага ядра, штатное
    // повреждение применяем здесь, коллизию объёма перепроверяем после урона
    // (mevr::GlassTorsoVerdictAfterDamage). Событие регистрируется только если трасса
    // объёма до урона упёрлась первым блокером именно в эту зарегистрированную панель —
    // косяк/сосед не разбивают цель и не расходуют torsoSpent. Если нативная коллизия
    // сохраняется — скорость не восстанавливаем произвольно, позицию не пишем, стену
    // не игнорируем; здесь скорость и позицию pawn не пишем вовсе, шаг ядра дальше
    // идёт по нативному состоянию мира. Синхронное освобождение (25.11, ревью): при всех
    // подтверждениях (урон принят, панель всё ещё первый блокер, живое событие урона,
    // модель панели доказана нативным разрушением в этом сеансе — по умолчанию НЕ
    // доказана) коллизию ТОЛЬКО этой панели выключаем штатно в тот же тик — до
    // единственного шага ядра, чтобы шаг прошёл проём без остановки.
    // Щедрый контакт тела (26.11): одна поломка на панель за заход (флаг торса панели в
    // GlassBreak), коллизия панели снимается сразу — без доказательства модели: пользователь
    // явно предпочёл «ломается, когда не собирался» стопу/воллклаймбу. Уже битую нами
    // (pending) панель повторно не бьём, только открываем. Раз открытую не трогаем повторно.
    std::vector<uint32_t> glassTouchOpened_;
    bool GlassBodyContactBreak(EngineLink& eng, uint32_t pawn, const mevr::GlassSurfaceHit& touch) {
        const uint32_t pane = touch.pane;
        if (!ObjAlive(eng, pane) || PaneHidden(eng, pane) || GlassFragmentFinished(pane)) return false;
        const bool pending = std::any_of(pendingGlassBreaks_.begin(), pendingGlassBreaks_.end(),
            [&](const PendingGlassBreak& p) { return p.actor == pane; });
        const auto ev = glass_.RegisterSurface(touch, -1, false, GetTickCount64() / 1000.0);
        const std::string mesh = ReadMeshName(eng, pane);
        bool damaged = false;
        if (!pending && ev.type != mevr::GlassEv::None) {
            const float hitP[3] = {float(touch.point[0]), float(touch.point[1]), float(touch.point[2])};
            const float dir[3] = {float(touch.inward[0] * 50000), float(touch.inward[1] * 50000), float(touch.inward[2] * 50000)};
            const bool modelProven = GlassSourceProven(eng, pane, mesh);
            damaged = CallTakeDamage(eng, pawn, pane, hitP, dir, 400, glassDt_);
            const bool openedNow = OpenGlassCollision(eng, pane);
            // Запись pending и при непринятом уроне: иначе открытая панель осталась бы
            // видимой целой без коллизии — страховка 900 мс скроет её (только по контакту).
            if ((damaged || openedNow) && pendingGlassBreaks_.size() < 32)
                pendingGlassBreaks_.push_back({pane, GetTickCount(), GetTickCount() - 25, touch, modelProven});
        }
        const bool opened = OpenGlassCollision(eng, pane);
        if (opened) { if (glassTouchOpened_.size() > 64) glassTouchOpened_.clear(); glassTouchOpened_.push_back(pane); }
        MevrGameLog("[glass-touch] панель %08X меш=%s контакт тела: урон=%s коллизия=%s точка=(%.0f,%.0f,%.0f)",
            pane, mesh.c_str(), pending ? "уже был" : damaged ? "принят" : "НЕ принят", opened ? "снята" : "НЕ снята",
            touch.point[0], touch.point[1], touch.point[2]);
        return opened;
    }
    void GlassTorsoPreStep(EngineLink& eng, uint32_t pawn, const mevr::DriveObs& before, double dt) {
        if (!(dt > 0 && dt < 0.1)) return;
        // A fragment from a recent hand or torso impact can block the body even
        // when there is no intact pane left to select as a new ram target.
        if (!pendingGlassBreaks_.empty()) {
            bool blocked = false;
            const uint32_t first = GlassBodyProbe(eng, before, dt, blocked);
            if (blocked && ReleaseLinkedFragment(eng, pawn, first)) return;
        }
        if (glassList_.empty()) return;
        BuildLiveGlassSurfaces(eng);
        const auto* surfaces = liveGlassSurfaces_.data();
        const int surfaceCount = int(liveGlassSurfaces_.size());
        const double torsoSpeed = std::hypot(before.vx, before.vy, before.vz) * 100;
        glass_.ObserveTorsoSpeed(torsoSpeed);   // флаг торса снимается только ниже walk: урон не дублируется
        {   // 26.11 (T-16F6A5F3, фидбек «стопает при беге», «Climb делаю», «пусть лучше ломается»):
            // контакт ОБЪЁМА тела со стеклом — порог walk, а не ram, с упреждением 0.12 с.
            // Панель бьётся и её коллизия снимается ДО шага ядра: шаг идёт насквозь, ни стопа,
            // ни воллклаймба/хвата по стеклу. Только по контакту; видимость — штатная цепь,
            // страховка pending (900 мс) — как у остальных ударов.
            const double center[] = {-before.z * 100, before.x * 100, (before.feet + curHH_ / 100) * 100};
            const double vel[] = {-before.vz * 100, before.vx * 100, before.vy * 100};
            std::vector<mevr::GlassSurface> closed;   // уже открытые контактом панели — мимо (следующая за ней бьётся)
            for (int i = 0; i < surfaceCount; ++i)
                if (std::find(glassTouchOpened_.begin(), glassTouchOpened_.end(), surfaces[i].id) == glassTouchOpened_.end())
                    closed.push_back(surfaces[i]);
            const auto touch = mevr::GlassBodyContact(closed.data(), int(closed.size()), center, curR_, curHH_, vel,
                                                      glassPar_.walk, 0.12, 15);
            if (touch.pane && GlassBodyContactBreak(eng, pawn, touch)) return;
        }
        if (torsoSpeed < glassPar_.ram) return;
        const double bodySpeed[] = {-before.vz*100, before.vx*100, before.vy*100};
        const double chest[] = {-before.z*100, before.x*100, (before.feet+curHH_/100+0.25)*100};
        const double reach[] = {30,30,18};
        const double end[] = {chest[0]+bodySpeed[0]*dt, chest[1]+bodySpeed[1]*dt, chest[2]+bodySpeed[2]*dt};
        mevr::GlassSurfaceHit contact;
        // Трасса объёма тела (read-only) ДО шага ядра: факт первого блокера нужен и узкому
        // fallback'у ниже, и подтверждением цели события; данные последнего свипа (точка,
        // нормаль) переиспользуются — повторной трассы нет.
        bool blockedBefore = false;
        mevr::TraceHit bodyHit;
        const uint32_t first = GlassBodyProbe(eng, before, dt, blockedBefore, &bodyHit);
        const auto swept = mevr::SweepGlassSurface(surfaces, surfaceCount, chest, end, reach);
        if (swept.pane && bodySpeed[swept.axis] * swept.sign >= glassPar_.ram && GlassClearToSurface(eng, chest, swept))
            contact = swept;
        if (!contact.pane) contact = GlassTraceWall(eng, chest, end, reach, bodySpeed, glassPar_.ram);
        // Узкий fallback (T-16F6A5F3, вечер 25.11): узкий chest sweep/trace цели не нашёл,
        // но трасса объёма тела упёрлась первым блокером в зарегистрированное живое
        // стекло — контакт по факту блокера (mevr::GlassTorsoBlockerFallback: боковая
        // нормаль + скорость внутрь; рама/косяк раньше стекла, пол и движение вдоль мимо).
        if (!contact.pane && blockedBefore && first) {
            const auto pane = std::find_if(glassList_.begin(), glassList_.end(),
                [&](const GlassPane& g) { return g.a == first; });
            if (pane != glassList_.end() && !GlassFragmentFinished(first) &&
                ObjAlive(eng, first) && !PaneHidden(eng, first)) {
                const double outward[] = {-bodyHit.n.z, bodyHit.n.x, bodyHit.n.y};   // trav -> game, как в GlassTraceWall
                // Реальные размеры трассы тела GlassBodyProbe (game-раскладка x,y,z):
                // радиус капсулы по горизонтали, curHH_ вертикально — не chest reach.
                const double bodyExtent[] = {curR_, curR_, curHH_};
                const double support = std::abs(outward[0]) * bodyExtent[0] + std::abs(outward[1]) * bodyExtent[1] +
                                       std::abs(outward[2]) * bodyExtent[2];
                const double point[] = {-bodyHit.loc.z * 100 - support * outward[0],
                                         bodyHit.loc.x * 100 - support * outward[1],
                                         bodyHit.loc.y * 100 - support * outward[2]};
                contact = mevr::GlassTorsoBlockerFallback(first, true, point, outward, bodySpeed, glassPar_.ram);
            } else if (pane == glassList_.end()) {
                // Различающая проба (hmd-102924 33.547/36.610/40.344): факт трассы без
                // утверждений — первым блокером была не зарегистрированная панель.
                static DWORD blockLogT = 0;
                if (GetTickCount() - blockLogT > 1000) { blockLogT = GetTickCount();
                    MevrGameLog("[glass-block] трасса объёма: первый блокер %08X меш=%s — не зарегистрированная панель, события стекла нет",
                        first, ReadMeshName(eng, first).c_str()); }
                // 25.11 (hmd-201949 80.219): стеклоподобный незарегистрированный блокер —
                // разовый дамп цепочки; живая цепочка -> регистрация целью; без цепочки
                // только явный лог-факт, видимость не трогаем.
                HandleUntrackedGlassBlocker(eng, first);
            }
        }
        if (!contact.pane) return;
        // Первый реальный нативный блокер объёма тела: до регистрации события трасса объёма
        // обязана упереться именно в эту панель — косяк или соседняя панель не разбивают цель
        // и не расходуют torsoSpent. Для fallback-контакта first == contact.pane по построению.
        if (!blockedBefore || first != contact.pane) return;
        const auto ev = glass_.RegisterSurface(contact, -1, false, GetTickCount64() / 1000.0);
        if (ev.type == mevr::GlassEv::None || !ev.breakNow) return;   // торс-рам — немедленное разбитие, без счётчика «стоя 2»
        // Адресный зонд САМОЙ цели (ревью 25.11): разовый дамп на панель — меш, события
        // SeqEvent_TakeDamage и ближайшие реальные действия цепочки (KismetChainProbe ->
        // [chain] … SeqAct_*). Ничего не решает и не пишет: копит данные для консервативного
        // критерия модели (меш тараненной панели в native-glass-02 не логировался).
        const std::string paneMesh = ReadMeshName(eng, ev.pane);
        static const bool watchPass = [] { const char* value = std::getenv("MEVR_GLASS_PASS_TRACE"); return value && value[0] == '1'; }();
        if (watchPass && glassTargetDumped_ != ev.pane) {
            glassTargetDumped_ = ev.pane;
            MevrGameLog("[glass-target] панель %08X меш=%s", ev.pane, paneMesh.c_str());
            auto& rf = eng.refl();
            const uint32_t ac = rf.FindClass("Actor");
            const int eo = ac ? rf.PropOffset(ac, "GeneratedEvents") : -1;
            uint32_t data = 0, num = 0;
            bool anyEvent = false;
            if (eo >= 0 && rf.U32(ev.pane + eo, &data) && rf.U32(ev.pane + eo + 4, &num) && num <= 32) {
                const uint32_t td = rf.FindClass("SeqEvent_TakeDamage");
                for (uint32_t i = 0; i < num && data; ++i) {
                    uint32_t event = 0;
                    if (!rf.U32(data + 4 * i, &event) || !event || !td || !rf.IsA(rf.ClassOf(event), td)) continue;
                    anyEvent = true;
                    MevrGameLog("[glass-target] событие %s %08X", rf.ObjName(event).c_str(), event);
                    KismetChainProbe(eng, event);   // ближайшие реальные действия цепочки
                }
            }
            if (!anyEvent) MevrGameLog("[glass-target] живого SeqEvent_TakeDamage на панели не найдено");
        }
        const float hitP[3] = {float(ev.contact[0]), float(ev.contact[1]), float(ev.contact[2])};
        const float dir[3] = {float(contact.inward[0] * 50000), float(contact.inward[1] * 50000),
                              float(contact.inward[2] * 50000)};
        const bool modelProven = GlassSourceProven(eng, ev.pane, paneMesh);
        const bool ok = CallTakeDamage(eng, pawn, ev.pane, hitP, dir, 400, glassDt_);
        if (ok && pendingGlassBreaks_.size() < 32)
            pendingGlassBreaks_.push_back({ev.pane, GetTickCount(), GetTickCount() - 25, contact, modelProven});
        const bool paneGone = !ObjAlive(eng, ev.pane) || PaneHidden(eng, ev.pane);
        bool blockedAfter = false;
        const uint32_t next = GlassBodyProbe(eng, before, dt, blockedAfter);     // повторная проверка после штатного повреждения
        const auto verdict = mevr::GlassTorsoVerdictAfterDamage({blockedBefore, blockedAfter, paneGone});
        // Синхронное освобождение до одного core step (native-glass-02: post=1/та же панель,
        // hidden=0 — нативная цепочка отрабатывает только через 47 мс). Консервативный гейт
        // (ревью 25.11): урон принят + панель всё ещё первый блокер + живое событие урона на
        // месте (необходимо, НЕ доказательство) + МОДЕЛЬ доказана: изучена нативным скрытием
        // в этом сеансе (glassProvenMeshes_) ИЛИ статически (native-learned-glass-01:
        // точный меш + живые прямые связи события урона с ToggleHidden и ActorFactory у
        // самого актёра — первая панель подтверждается без второго контакта). Освобождаем
        // только ту же первую панель; видимость/осколок остаются нативной цепочке, скрытую
        // панель не трогаем, скорость и позицию не пишем.
        const bool stillFirst = blockedAfter && next == ev.pane;
        const bool chainWired = ok && stillFirst && !paneGone && GlassDamageChainWired(eng, ev.pane);
        const bool releaseDecided = mevr::GlassReleaseConfirmedOnImpact({ok, stillFirst, chainWired, paneGone, modelProven});
        bool releasedNow = false, blockedReleased = true;
        uint32_t afterRelease = 0;
        if (releaseDecided) {
            releasedNow = OpenGlassCollision(eng, ev.pane);
            if (releasedNow) afterRelease = GlassBodyProbe(eng, before, dt, blockedReleased);
        }
        // На том же ударном тике после принятого урона первый блокер мог смениться на осколок
        // штатной цепи (first сменился): та же уборка ДО шага ядра, только SetCollision, без
        // повторного TakeDamage; живой осколок остаётся видимым, очистка — субъект Kismet.
        const uint32_t fragment = releasedNow ? afterRelease : next;
        const bool fragmentReleasedNow = ok && fragment != ev.pane && ReleaseLinkedFragment(eng, pawn, fragment);
        if (fragmentReleasedNow) afterRelease = GlassBodyProbe(eng, before, dt, blockedReleased);
        static int passSamples = 0;
        if (watchPass && passSamples < 8) { ++passSamples;
            MevrGameLog("[glass-pass] tick=%ld pane=%08X damage=%d pre=%d/%08X post=%d/%08X hidden=%d verdict=%u speedIn=%.2f released=%d open=%d/%08X",
                ticks, ev.pane, int(ok), int(blockedBefore), first, int(blockedAfter), next, int(paneGone),
                unsigned(verdict), std::hypot(before.vx, before.vz), int(releasedNow || fragmentReleasedNow), int(!blockedReleased), afterRelease); }
        if (releasedNow) MevrGameLog("[glass-release] actor=%08X меш=%s доказательство=%s — коллизия выключена штатно в тик удара; трасса объёма после освобождения: %s",
            ev.pane, paneMesh.c_str(), ProvenGlassModel(paneMesh) ? "обучение: нативное скрытие в этом сеансе"
            : "статическая модель + живые прямые связи ToggleHidden/ActorFactory",
            blockedReleased ? "ПЕРЕКРЫТА другим объёмом — ничего не пишем" : "СВОБОДНА, шаг ядра идёт через проём");
        MevrGameLog("[glass-hit] surface actor=%08X type=torso hit=%d point=(%.0f,%.0f,%.0f) damage=%d verdict=%u chain=%d released=%d меш=%s",
            ev.pane, ev.hits, hitP[0], hitP[1], hitP[2], int(ok), unsigned(verdict), int(chainWired), int(releasedNow || fragmentReleasedNow),
            paneMesh.c_str());
    }
    void BargeTick(EngineLink& eng, uint32_t pawn, const mevr::DriveOut& o, const mevr::DriveObs& before, double dt) {
        float pl[3] = {}; if (!eng.mem().Read(pawn + eng.locOffset(), pl, 12)) return;
        const DWORD nw = GetTickCount();
        for (auto it = pendingGlassBreaks_.begin(); it != pendingGlassBreaks_.end();) {
            const DWORD elapsed = nw - it->started;
            if (nw - it->lastProbe < 25) { ++it; continue; }
            const uint32_t actor = it->actor;
            const bool alive = ObjAlive(eng, actor);
            const bool hidden = alive && PaneHidden(eng, actor);
            if (elapsed < 900 && alive && !hidden) { ++it; continue; }
            it->lastProbe = nw;
            const auto openCollision = [&](uint32_t piece) {   // ТОЛЬКО коллизия: видимость, эффект и очистка — субъект Kismet
                return OpenGlassCollision(eng, piece);
            };
            const auto openGlass = [&](uint32_t piece) {   // коллизия + скрытие: страховка ПАНЕЛИ (нативная цепь не сработала)
                auto& rf = eng.refl();
                const uint32_t hide = rf.FindFunction(rf.ClassOf(piece), "SetHidden");
                uint32_t vt = 0, pe = 0;
                if (rf.U32(piece, &vt) && vt) rf.U32(vt + 61 * 4, &pe);
                if (!hide || !EngineLink::IsExecutable(pe)) return false;
                if (!OpenGlassCollision(eng, piece)) return false;
                uint32_t params[16] = {};
                params[0] = 1;
                return RawCall(pe, piece, hide, params);
            };
            const auto& contact = it->contact;
            const auto probe = [&]() {
                double from[3], to[3];
                std::memcpy(from, contact.point, sizeof from);
                std::memcpy(to, contact.point, sizeof to);
                for (int k = 0; k < 3; ++k) {
                    from[k] -= contact.inward[k] * 70;
                    to[k] += contact.inward[k] * 70;
                }
                const auto hit = tr_.Trace({from[1]/100, from[2]/100, -from[0]/100},
                                           {to[1]/100, to[2]/100, -to[0]/100}, {.23,.40,.23});
                return hit.hit ? tr_.LastHitActor(eng) : 0u;
            };
            uint32_t blocker = probe();
            // Осколочный остаток страховку о скрытии не получает: он остаётся видимым, субъект
            // очистки — Kismet; мы снимаем только коллизию. Поздняя страховка (>=900 мс) может
            // скрыть панель, но не уже освобождённый живой осколок штатного эффекта.
            const std::string entryMesh = ReadMeshName(eng, actor);
            const bool entryIsFragment = mevr::IsBrokenGlassFragmentMesh(entryMesh.c_str());
            // Поздний путь (55.235/72.953/76.141): строгое доказательство и одно завершение
            // нативной цепи там, где раньше был только openCollision; без push в
            // pendingGlassBreaks_ (идёт обход этой vector с итератором). При строгом промахе —
            // прежнее поведение: только коллизия, без урона.
            const bool entryFragmentFinished = alive && blocker == actor && entryIsFragment &&
                FragmentFinishBarge(eng, pawn, actor, entryMesh);
            const bool opened = alive && (blocker == actor || (!entryIsFragment && elapsed >= 900 && !hidden)) &&
                mevr::IsGlassMeshName(entryMesh.c_str()) &&
                (entryIsFragment ? (entryFragmentFinished || openCollision(actor)) : openGlass(actor));
            if (opened) blocker = probe();
            bool fragmentOpened = false;
            if (blocker && blocker != actor && ObjAlive(eng, blocker)) {
                const auto mesh = ReadMeshName(eng, blocker);
                float origin[3] = {};
                if (mevr::IsBrokenGlassFragmentMesh(mesh.c_str()) && ReadLoc(eng, blocker, origin)) {
                    double offset = 0;
                    for (int k = 0; k < 3; ++k) offset += (origin[k] - contact.point[k]) * contact.inward[k];
                    // Доказательство связи использует живую трассу: сначала проверяем
                    // и завершаем цепочку, пока осколок ещё отвечает на трассу.
                    if (std::abs(offset) < 8)
                        fragmentOpened = FragmentFinishBarge(eng, pawn, blocker, mesh) || openCollision(blocker);
                }
            }
            if (elapsed < 900 && !opened && !fragmentOpened) { ++it; continue; }
            // Позднее нативное скрытие у самого 900-мс предела (T-16F6A5F3, hmd-191424
            // 174.250): проба не нашла осколок, остаток оставался с коллизией. Та же запись
            // pending (тот же actor ID и контакт) получает ограниченный повтор пробы —
            // только при положительных фактах и живой цепи панели; скрытие/сила не меняются.
            if (!opened && !fragmentOpened && !entryIsFragment) {
                const mevr::GlassLateFinishReprobe rp{true, alive, hidden, it->sourceProven,
                    GlassDamageChainWired(eng, actor), entryIsFragment, opened, fragmentOpened, it->probeMiss};
                if (mevr::GlassFragmentReprobeOnLateHide(rp)) { ++it->probeMiss; it->lateHideProven = true; ++it; continue; }
            }
            // Доказательство модели (ревью 25.11): hidden прочитан ДО наших действий этой
            // итерации, elapsed<900 — fallback-страховка ещё не могла скрыть панель сама,
            // значит скрытие сделала штатная цепочка после нашего урона.
            if (elapsed < 900 && hidden) RememberProvenGlassModel(ReadMeshName(eng, actor));
            MevrGameLog("[glass-result] actor=%08X alive=%d hiddenAfter=%d fallback=%d blocker=%08X fragmentOpened=%d elapsed=%lu",
                actor, int(alive), int(alive && PaneHidden(eng, actor)), int(opened), blocker, int(fragmentOpened), elapsed);
            it = pendingGlassBreaks_.erase(it);
        }
        static const bool refreshNear = [] { const char* e = std::getenv("MEVR_BARGE_REFRESH"); return e && e[0] == '1'; }();
        if (doorActor_ && !ObjAlive(eng, doorActor_)) { doorActor_ = 0; bargeHits_ = 0; doorIsGlass_ = false; doorMesh_.clear(); glassChainDone_ = 0; if (refreshNear) { doorKickT_ = 0; barge_.TargetChanged(); } }
        { float cp[3] = {}; const bool have = doorActor_ && ReadLoc(eng, doorActor_, cp);   // нет двери или она далеко — ищем ближайшую (любая карта, не только туториал)
          const double far2 = have ? (double)(cp[0] - pl[0]) * (cp[0] - pl[0]) + (double)(cp[1] - pl[1]) * (cp[1] - pl[1]) : 1e18;
          if ((!have || far2 > (doorIsGlass_ ? 350.0 * 350.0 : 900.0 * 900.0) || refreshNear || (doorIsGlass_ && glassList_.empty())) && nw - doorFindT_ > 2000 && (nw - doorFindT_ > 10000 || (pl[0] - doorFindPos_[0]) * (pl[0] - doorFindPos_[0]) + (pl[1] - doorFindPos_[1]) * (pl[1] - doorFindPos_[1]) > (doorIsGlass_ ? 250.0f * 250.0f : 400.0f * 400.0f))) { doorFindT_ = nw; doorFindPos_[0] = pl[0]; doorFindPos_[1] = pl[1]; const uint32_t prev = doorActor_; doorActor_ = FindDoorActor(eng, pl); if (doorActor_ != prev) { bargeHits_ = 0; if (refreshNear) { doorKickT_ = 0; barge_.TargetChanged(); } }
            float p[3] = {}; if (doorActor_) ReadLoc(eng, doorActor_, p);
            if (doorActor_ != prev) MevrGameLog("[barge] ближайшая дверь: %s %08X (%.0f,%.0f,%.0f) меш=%s%s", doorActor_ ? "найдена" : "не найдена", doorActor_, p[0], p[1], p[2], doorMesh_.empty() ? "-" : doorMesh_.c_str(), doorIsGlass_ ? " СТЕКЛО (автопинок выключен, бьётся руками)" : ""); } }
        {   // 26.11: список стекла обновляется сам, без привязки к двери (mevr::GlassRescanDue)
            const double moved = std::hypot(double(pl[0] - glassScanPos_[0]), double(pl[1] - glassScanPos_[1]), double(pl[2] - glassScanPos_[2]));
            if (mevr::GlassRescanDue(double(nw - glassScanT_), moved)) {
                const size_t before = glassList_.size();
                ScanGlassPanes(eng, pl);
                if (glassList_.size() != before) MevrGameLog("[glass-scan] панелей стекла рядом: %zu (было %zu)", glassList_.size(), before);
            }
        }
        {   // Стекло (лог 23:48): цель — панель, которой игрок смотрит и бьёт (точка перед лицом на высоте кистей),
            // а не ближайшая к пешке по 3D — иначе урон летит в нижний битый остаток, пока игрок бьёт целую панель.
            if (!glassList_.empty()) {
                double pz = pl[2] + 85.0; int hn = 0; double hz = 0;   // высота кистей в UE z, дефолт ~уровень удара
                for (int h = 0; h < 2; ++h) if (core_->handWorldOk[h]) { hz += core_->handWorld[h].y * 100.0; ++hn; }
                if (hn) pz = std::clamp(hz / hn, double(pl[2]), double(pl[2] + 300.0));
                const double fx = -o.fwdZ, fy = o.fwdX;   // курс головы в раскладке UE (-z, x), как ниже в bi
                const double px = pl[0] + fx * 180.0, py = pl[1] + fy * 180.0;
                const GlassPane* pick = nullptr; double bestScore = 1e18;
                for (const auto& g : glassList_) {
                    if (!ObjAlive(eng, g.a) || PaneHidden(eng, g.a)) continue;   // разбитые (скрытые) — не цель
                    const double tdx = g.p[0] - pl[0], tdy = g.p[1] - pl[1], td = std::hypot(tdx, tdy);
                    const double cs = td > 1e-3 ? (fx * tdx + fy * tdy) / td : 1.0;
                    if (cs < 0.35) continue;   // только панели перед лицом
                    const double dx = g.p[0] - px, dy = g.p[1] - py, dz = (double)g.p[2] - pz;
                    double score = dx * dx + dy * dy + dz * dz;
                    if (g.a == doorActor_ && doorIsGlass_) score -= 9000.0;   // гистерезис ~95 uu: цель не прыгает при замахе
                    if (score < bestScore) { bestScore = score; pick = &g; }
                }
                if (pick && pick->a != doorActor_) {
                    doorActor_ = pick->a; doorMesh_ = pick->mesh; doorIsGlass_ = true; bargeHits_ = 0; doorKickT_ = 0; glassChainDone_ = 0;
                    float np[3] = {}; ReadLoc(eng, doorActor_, np);
                    if (nw - glassSelT_ > 400) { glassSelT_ = nw; MevrGameLog("[glass] цель: панель %08X (%.0f,%.0f,%.0f) меш=%s — та, перед которой игрок", doorActor_, np[0], np[1], np[2], doorMesh_.c_str()); }
                }
            }
        }
        if (!dmgTypeTried_) { dmgTypeTried_ = true; dmgTypeCls_ = FindBargeDamageType(eng); MevrGameLog("[barge] DamageType для удара: %08X%s", dmgTypeCls_, dmgTypeCls_ ? "" : " (нет, null)"); }
        if (!glassDtTried_ && (doorIsGlass_ || !glassList_.empty())) {   // стекло: нативная трещина идёт от физики урона (пуля трескает панель, наш синтетический Barge — нет, лог 23:17);
            // тип урона пули ищем и при стеклянной цели, и когда панели просто рядом (контактное ядро бьёт их и у дверной цели)
            glassDtTried_ = true; glassDt_ = FindDmgTypeByName(eng, "TdDmgType_Bullet");
            MevrGameLog("[glass] DamageType пули для стекла: %08X%s", glassDt_, glassDt_ ? "" : " (не найден, бьём прежним Barge)");
        }
        mevr::BargeIn bi; bi.dt = dt; bi.enabled = true; bi.airborne = !o.grounded;
        float dp[3] = {}; bi.doorKnown = doorActor_ && ReadLoc(eng, doorActor_, dp);
        { // Read-only, opt-in witness for the selected door and its actual transform.
            static const bool probe = [] { const char* e=std::getenv("MEVR_BARGE_PROBE"); return e && e[0]=='1'; }();
            static DWORD last=0; static unsigned count=0;
            if (probe && bi.doorKnown && nw-last>=200 && count<150) { last=nw; ++count; auto& rf=eng.refl();
                const uint32_t ac=rf.FindClass("Actor"); const int ro=ac?rf.PropOffset(ac,"Rotation"):-1; int32_t rot[3]={};
                const bool ok=ro>=0 && rf.ReadBytes(doorActor_+ro,rot,sizeof rot);
                MevrGameLog("[barge-probe] actor=%08X name=%s loc=(%.1f,%.1f,%.1f) rotValid=%d rot=(%d,%d,%d) pawn=(%.1f,%.1f,%.1f)",
                    doorActor_,rf.ObjName(doorActor_).c_str(),dp[0],dp[1],dp[2],int(ok),rot[0],rot[1],rot[2],pl[0],pl[1],pl[2]);
                static uint32_t owner=0, nearby[16]={}; static unsigned nearbyCount=0;
                if (owner!=doorActor_) { owner=doorActor_; nearbyCount=0; const uint32_t cls=rf.FindClass("InterpActor");
                    for(uint32_t j=0;j<rf.NumObjects() && nearbyCount<16;++j){const uint32_t ob=rf.Obj(j);if(!ob||ob==doorActor_||rf.ClassOf(ob)!=cls)continue;float p[3]={};
                        if(ReadLoc(eng,ob,p)&&std::hypot(p[0]-dp[0],p[1]-dp[1])<120.f&&std::fabs(p[2]-dp[2])<300.f)nearby[nearbyCount++]=ob;}
                }
                for(unsigned j=0;j<nearbyCount;++j){float p[3]={};int32_t r[3]={};const uint32_t ob=nearby[j];
                    if(ObjAlive(eng,ob)&&ReadLoc(eng,ob,p)&&ro>=0&&rf.ReadBytes(ob+ro,r,sizeof r))
                        MevrGameLog("[barge-neighbor] actor=%08X name=%s loc=(%.1f,%.1f,%.1f) rot=(%d,%d,%d)",ob,rf.ObjName(ob).c_str(),p[0],p[1],p[2],r[0],r[1],r[2]);}
                const int eo=ac?rf.PropOffset(ac,"GeneratedEvents"):-1; uint32_t data=0,num=0;
                if(eo>=0 && rf.U32(doorActor_+eo,&data) && rf.U32(doorActor_+eo+4,&num) && num<=32) {
                    const uint32_t se=rf.FindClass("SequenceEvent"), td=rf.FindClass("SeqEvent_TakeDamage");
                    for(uint32_t i=0;i<num && data;++i){uint32_t ev=0;if(!rf.U32(data+4*i,&ev)||!ev||!td||!rf.IsA(rf.ClassOf(ev),td))continue;
                        auto integer=[&](uint32_t c,const char* key){int32_t v=-999;const int off=c?rf.PropOffset(c,key):-1;if(off>=0)rf.ReadBytes(ev+off,&v,4);return v;};
                        auto number=[&](const char* key){float v=-999.f;const int off=rf.PropOffset(td,key);if(off>=0)rf.ReadBytes(ev+off,&v,4);return v;};
                        auto bit=[&](uint32_t c,const char* key){uint32_t a=0,m=0;uint8_t v=0;return c&&rf.BoolLoc(ev,c,key,&a,&m)&&a&&rf.ReadBytes(a,&v,1)?int((v&m)!=0):-1;};
                        MevrGameLog("[barge-event] actor=%08X event=%08X name=%s enabled=%d playerOnly=%d count=%d max=%d damage=%.1f threshold=%.1f min=%.1f",doorActor_,ev,rf.ObjName(ev).c_str(),bit(se,"bEnabled"),bit(se,"bPlayerOnly"),integer(se,"TriggerCount"),integer(se,"MaxTriggerCount"),number("CurrentDamage"),number("DamageThreshold"),number("MinDamageAmount"));
                    }
                }
            }
        }
        bi.headFwd[0] = -o.fwdZ; bi.headFwd[1] = o.fwdX;   // курс головы в раскладке UE (-z, x)
        {   // Режимы и живые пороги (21.11): doorkick.off — «двери только руками», glass.ini — пороги контакта стекла.
            if (nw - modeFileT_ > 500) {
                modeFileT_ = nw;
                const bool punchOnly = FileExists(L"\\MeVR\\doorkick.off");
                if (punchOnly != doorPunchOnly_) { doorPunchOnly_ = punchOnly; MevrGameLog("[door] режим «двери только руками»: %s (автопинок ногой %s)", punchOnly ? "ВКЛ (doorkick.off)" : "ВЫКЛ", punchOnly ? "выключен" : "разрешён"); }
                wchar_t iniP[MAX_PATH]; if (GetEnvironmentVariableW(L"LOCALAPPDATA", iniP, MAX_PATH)) {
                    wcscat_s(iniP, L"\\MeVR\\glass.ini");
                    FILE* f = nullptr; if (_wfopen_s(&f, iniP, L"r") == 0 && f) {
                        char buf[1024] = {}; const size_t rd = std::fread(buf, 1, sizeof buf - 1, f); std::fclose(f); buf[rd] = 0;
                        mevr::GlassBreakParams p; const int nApplied = mevr::ParseGlassIni(buf, p);
                        glassPar_ = p;   // пустой/битый файл = дефолты
                        if (!glassIniTried_) { glassIniTried_ = true;
                            if (nApplied > 0) MevrGameLog("[glass] пороги из glass.ini: contactR=%.0f punch=%.0f txy=%.0f/%.2f ext=%.2f/%.0f enteredWin=%.2f ram=%.0f/%.2f handStill=%.0f walk=%.0f cd=%.2f holdReset=%.1f", glassPar_.contactR, glassPar_.punch, glassPar_.txyMin, glassPar_.txyFrac, glassPar_.extFrac, glassPar_.extNear, glassPar_.enteredWin, glassPar_.ram, glassPar_.ramHold, glassPar_.handStill, glassPar_.walk, glassPar_.cooldown, glassPar_.holdReset); }
                    } else glassIniTried_ = true;
                }
                glass_.SetParams(glassPar_);
            }
        }
        for (int k = 0; k < 3; ++k) { bi.door[k] = dp[k]; bi.pawn[k] = pl[k]; }
        bi.bodyVel[0] = -o.vel.z * 100.0; bi.bodyVel[1] = o.vel.x * 100.0; bi.bodyVel[2] = o.vel.y * 100.0;   // та же раскладка, что у tl: UE(X,Y,Z) = (-z, x, y)
        for (int h = 0; h < 2; ++h) { bi.handOk[h] = core_->handWorldOk[h];
            bi.hand[h][0] = -core_->handWorld[h].z * 100.0; bi.hand[h][1] = core_->handWorld[h].x * 100.0; bi.hand[h][2] = core_->handWorld[h].y * 100.0; }
        mevr::GlassPaneIn gp[40]; int gn = 0;
        BuildLiveGlassSurfaces(eng);
        for (const auto& g : glassList_) {
            if (!ObjAlive(eng, g.a) || PaneHidden(eng, g.a)) continue;
            if (gn < 40) gp[gn++] = {g.a, {g.p[0], g.p[1], g.p[2]}};
        }
        const auto* surfaces = liveGlassSurfaces_.data();
        const int surfaceCount = int(liveGlassSurfaces_.size());

        mevr::GlassSurfaceHit contact;
        int handIndex = -1;
        for (int h = 0; h < 2; ++h) {
            auto& history = glassHands_[h];
            if (dt <= 0 || dt >= 0.1 || !core_->handWorldOk[h] || core_->trv().holding(h)) {
                history.tracked = false; history.quiet = 0;
                continue;
            }
            const auto& w = core_->handWorldRaw[h];
            const double tip[] = {-w.z*100, w.x*100, w.y*100};
            if (history.tracked) {
                double speed[3];
                for (int k = 0; k < 3; ++k) speed[k] = (tip[k]-history.prev[k])/dt-bi.bodyVel[k];
                const double magnitude = std::hypot(speed[0],speed[1],speed[2]);
                history.quiet = magnitude <= glassPar_.handStill ? history.quiet+dt : 0;
                if (history.quiet >= 0.045) history.spent = false;
                if (!contact.pane && !glassList_.empty() && !history.spent &&
                    magnitude >= glassPar_.punch && magnitude <= glassPar_.teleport) {
                    const double point[] = {0,0,0}, handTraceExtent[] = {1,1,1};
                    const auto hit = mevr::SweepGlassSurface(surfaces, surfaceCount, history.prev, tip, point);
                    const double minToward = glassPar_.punch * 0.65;
                    if (hit.pane && speed[hit.axis]*hit.sign >= minToward && GlassClearToSurface(eng, history.prev, hit)) {
                        contact = hit;
                    }
                    if (!contact.pane) contact = GlassTraceWall(eng, history.prev, tip, handTraceExtent, speed, minToward);
                    if (contact.pane && GlassFragmentFinished(contact.pane)) contact = {};   // завершённый связанный осколок: коллизии нет, повторного урона нет (57.938)
                    if (contact.pane) handIndex = h;
                    else if (magnitude >= glassPar_.punch && magnitude <= glassPar_.teleport && !liveGlassSurfaces_.empty()) {
                        // Различающая проба верхнего удара (T-16F6A5F3, hmd-102924): кисть била
                        // с силой, цели нет — где кисть относительно AABB ближайшей панели.
                        // Только лог, ничего не решает; отличает «выше AABB» от рамы/косяка.
                        static DWORD handMissLogT = 0;
                        if (nw - handMissLogT > 1000) { handMissLogT = nw;
                            const mevr::GlassSurface* near_ = nullptr; double nd2 = 1e18;
                            for (const auto& g : liveGlassSurfaces_) {
                                const double dx = g.center[0] - tip[0], dy = g.center[1] - tip[1], dz = g.center[2] - tip[2];
                                const double d2 = dx*dx + dy*dy + dz*dz;
                                if (d2 < nd2) { nd2 = d2; near_ = &g; }
                            }
                            const GlassPane* paneRec = nullptr;
                            for (const auto& g : glassList_)
                                if (near_ && g.a == near_->id) { paneRec = &g; break; }
                            if (paneRec) MevrGameLog("[glass-handmiss] кисть=(%.0f,%.0f,%.0f) панель %08X AABB x=[%.0f..%.0f] y=[%.0f..%.0f] z=[%.0f..%.0f] меш=%s — замах мимо поверхности",
                                tip[0], tip[1], tip[2], paneRec->a,
                                paneRec->surface.center[0] - paneRec->surface.half[0],
                                paneRec->surface.center[0] + paneRec->surface.half[0],
                                paneRec->surface.center[1] - paneRec->surface.half[1],
                                paneRec->surface.center[1] + paneRec->surface.half[1],
                                paneRec->surface.center[2] - paneRec->surface.half[2],
                                paneRec->surface.center[2] + paneRec->surface.half[2], paneRec->mesh.c_str());
                        }
                    }
                }
            }
            std::memcpy(history.prev, tip, sizeof tip);
            history.tracked = true;
        }

        const bool moving = std::hypot(bi.bodyVel[0],bi.bodyVel[1],bi.bodyVel[2]) >= glassPar_.walk;
        const bool airborne = !o.grounded && !core_->trv().holding(0) && !core_->trv().holding(1);
        const auto ev = glass_.RegisterSurface(contact, handIndex, moving || airborne, GetTickCount64()/1000.0);
        if (ev.type != mevr::GlassEv::None) {
            if (handIndex >= 0) glassHands_[handIndex].spent = true;
            if (ev.breakNow) {
                const float hit[3] = {float(ev.contact[0]), float(ev.contact[1]), float(ev.contact[2])};
                const float dir[3] = {float(contact.inward[0] * 50000), float(contact.inward[1] * 50000),
                                      float(contact.inward[2] * 50000)};
                const bool modelProven = GlassSourceProven(eng, ev.pane, ReadMeshName(eng, ev.pane));
                const bool ok = CallTakeDamage(eng, pawn, ev.pane, hit, dir, 400, glassDt_);
                if (ok && pendingGlassBreaks_.size() < 32) pendingGlassBreaks_.push_back({ev.pane, nw, nw - 25, contact, modelProven});
                MevrGameLog("[glass-hit] surface actor=%08X hand=%d hit=%d point=(%.0f,%.0f,%.0f) damage=%d",
                    ev.pane, ev.hand, ev.hits, hit[0], hit[1], hit[2], int(ok));
            } else {
                MevrGameLog("[glass-hold] surface actor=%08X", ev.pane);
            }
            if (handIndex >= 0) HapticOut::Fire(1u << handIndex, ev.breakNow ? 1.f : .45f, ev.breakNow ? 120.f : 60.f);
        }
        { const double ddx = dp[0] - pl[0], ddy = dp[1] - pl[1], dd = std::hypot(ddx, ddy); const double cs = dd > 1e-3 ? (bi.headFwd[0] * ddx + bi.headFwd[1] * ddy) / dd : 1.0;
          // воллклаймб по стеклу недоступен (21.11); 26.11: по поверхности живой панели в 1.5 м,
          // без учёта взгляда (прежняя отсечка до origin + cos>=0.5 мигала и пропускала стекло)
          const double bodyC[3] = {pl[0], pl[1], pl[2]};
          const bool nearGlass = mevr::GlassNearBody(liveGlassSurfaces_.data(), int(liveGlassSurfaces_.size()), bodyC, curHH_, 200.0, 400.0);   // 28.11: радиус 2 м и запас по высоте на этаж — фасад из панелей друг над другом
          SetKickNearDoor((bi.doorKnown && dd < 200.0 && cs >= 0.5) || nearGlass); }   // у двери и лицом — как было (разбор 19.11, отказ 14), плюс стекло
        {   // удар ногой по двери из прыжка/подката (31.10): клип сразу, TakeDamage по двери ближе к концу клипа (как у ботов: прыжок 0.46 с, подкат 0.54 с);
            // 21.11: режим «двери только руками» (doorkick.off) запрещает автопинок политикой door_punch_policy.hpp
            const double ddx = dp[0] - pl[0], ddy = dp[1] - pl[1], dd = std::hypot(ddx, ddy); const bool air = !o.grounded, sl = core_->trv().slidingNow();
            const auto polKick = mevr::DoorPunchPolicy({doorPunchOnly_, doorIsGlass_, mevr::DoorOpenSource::AutoKick});
            if (doorKickT_) { if (!bi.doorKnown || doorIsGlass_ || !polKick.kickAllowed) doorKickT_ = 0;   // стекло ногами не бьём (19.11); в режиме «только руками» автопинок запрещён
                else if (nw >= doorKickT_) { doorKickT_ = 0; const float hit[3] = {dp[0], dp[1], pl[2]}; float dir[3] = {(float)ddx, (float)ddy, 0.f}; if (dd > 1e-3) { dir[0] *= (float)(600.0 / dd); dir[1] *= (float)(600.0 / dd); }
                    const bool ok = DoorDamage(eng, pawn, doorActor_, hit, dir); MevrGameLog("[barge] удар ногой по двери -> TakeDamage(100) на %08X: %s", doorActor_, ok ? "вызов без исключения" : "ОШИБКА/ИСКЛЮЧЕНИЕ"); HapticOut::Fire(3u, 1.0f, 120.f); } }
            else if (bi.doorKnown && !doorIsGlass_ && polKick.kickAllowed && (air || sl) && nw >= doorKickCd_ && dd > 1.0 && dd <= 520.0) {
                bool botNear = false; if (fistTarget_ && ObjAlive(eng, fistTarget_)) { float tp[3] = {}; if (ReadLoc(eng, fistTarget_, tp) && std::hypot(tp[0] - pl[0], tp[1] - pl[1]) < 450.0) botNear = true; }
                const double toward = (bi.bodyVel[0] * ddx + bi.bodyVel[1] * ddy) / dd, cs = (bi.headFwd[0] * ddx + bi.headFwd[1] * ddy) / dd;
                const double ttc = std::max(0.0, dd - 150.0) / std::max(toward, 1.0);   // время до контакта: клип стартует за ~0.75 с до двери, удар — к концу клипа
                if (!botNear && toward >= 250.0 && cs >= 0.35 && ttc <= 0.75) { const bool kAir = air && !sl; doorKickT_ = nw + (DWORD)(std::clamp(ttc, 0.35, 0.75) * 1000.0 + (kAir ? 0 : 80)); doorKickCd_ = nw + 2500; if (kAir) strikeAirF_ = true; else strikeSlideF_ = true;
                    MevrGameLog("[barge] %s по двери: клип запущен, удар через %.2f с (сближение %.0f см/с, до двери %.0f)", kAir ? "прыжок" : "подкат", (double)(doorKickT_ - nw) / 1000.0, toward, dd); } }
            {   // Рам двери (21.11, только в режиме «двери только руками»): тело в дверь ≥ram при статичной кисти в контакте
                int ramHand = -1;
                if (doorPunchOnly_ && bi.doorKnown && !doorIsGlass_ && nw >= doorRamCd_) {
                    if (dd > 1e-3) {
                        const double bodyToward = (bi.bodyVel[0] * ddx + bi.bodyVel[1] * ddy) / dd;
                        if (bodyToward >= glassPar_.ram) {
                            for (int h = 0; h < 2 && ramHand < 0; ++h) {
                                if (!bi.handOk[h] || !handRamHave_[h]) continue;
                                double vel[3]; for (int k = 0; k < 3; ++k) vel[k] = (bi.hand[h][k] - handRamPrev_[h][k]) / dt - bi.bodyVel[k];
                                const double spd = std::sqrt(vel[0] * vel[0] + vel[1] * vel[1] + vel[2] * vel[2]);
                                if (spd > glassPar_.teleport) continue;
                                const double hx = dp[0] - bi.hand[h][0], hy = dp[1] - bi.hand[h][1], hz = dp[2] - bi.hand[h][2];
                                const double hd = std::sqrt(hx * hx + hy * hy + hz * hz);
                                if (hd <= 120.0 && spd <= glassPar_.handStill) ramHand = h;   // дверь — точка, не плоскость: контакт 120 см от центра створки
                            } } }
                }
                for (int h = 0; h < 2; ++h) { for (int k = 0; k < 3; ++k) handRamPrev_[h][k] = bi.hand[h][k]; handRamHave_[h] = bi.handOk[h]; }
                if (ramHand >= 0) {
                    doorRamCd_ = nw + 800;
                    const float hit[3] = {bi.hand[ramHand][0], bi.hand[ramHand][1], bi.hand[ramHand][2]};
                    float dir[3] = {(float)ddx, (float)ddy, 0.f};
                    if (dd > 1e-3) { dir[0] *= (float)(600.0 / dd); dir[1] *= (float)(600.0 / dd); }
                    const bool ok = DoorDamage(eng, pawn, doorActor_, hit, dir);
                    MevrGameLog("[door-ram] врезание в дверь %08X рукой %d -> TakeDamage(100): %s", doorActor_, ramHand, ok ? "вызов без исключения" : "ОШИБКА");
                    HapticOut::Fire(1u << ramHand, 0.7f, 90.f);
                }
            }
        }
        { // Стекло (19.11): разовый дамп цепочек SeqEvent_TakeDamage выбранной панели. Факт сессии 22:50: оба события панели
            // получают урон от нашего TakeDamage(100, Barge) — count 0->1, CurrentDamage 99->..., — но панель визуально не бьётся.
            // Недостающее наблюдение — что стоит за выходами события (SeqAct_*) и меняется ли меш после удара.
            if (doorIsGlass_ && doorActor_ && glassChainDone_ != doorActor_) {
                glassChainDone_ = doorActor_;
                auto& rf = eng.refl();
                const uint32_t ac = rf.FindClass("Actor");
                const int eo = ac ? rf.PropOffset(ac, "GeneratedEvents") : -1;
                MevrGameLog("[glass-chain] панель %08X меш=%s: дамп цепочек SeqEvent_TakeDamage", doorActor_, doorMesh_.c_str());
                uint32_t data = 0, num = 0;
                if (eo >= 0 && rf.U32(doorActor_ + eo, &data) && rf.U32(doorActor_ + eo + 4, &num) && num <= 32) {
                    const uint32_t td = rf.FindClass("SeqEvent_TakeDamage");
                    for (uint32_t i = 0; i < num && data; ++i) {
                        uint32_t ev = 0; if (!rf.U32(data + 4 * i, &ev) || !ev || !td || !rf.IsA(rf.ClassOf(ev), td)) continue;
                        MevrGameLog("[glass-chain] событие %s %08X", rf.ObjName(ev).c_str(), ev);
                        KismetChainProbe(eng, ev);
                    }
                } else MevrGameLog("[glass-chain] GeneratedEvents не прочитать (off=%d num=%u)", eo, num);
            }
        }
        const mevr::BargeOut r = barge_.Step(bi);
        if (doorIsGlass_) return;   // стекло ведает контактное ядро (21.11): шаг выше поддерживает свежую историю кистей
        if (!r.fire && r.dbgValid && r.dbgPd < 500.0 && std::max(r.dbgS[0], r.dbgS[1]) >= 150.0) { static DWORD tm = 0; if (nw - tm > 300) { tm = nw;   // 13.11: взмах у двери без удара — по какому условию отказ
            MevrGameLog("[barge-промах] до двери %.0f (≤304) лицом=%.2f (≥0.35) пауза=%.2f попаданий=%d | рука0: до двери %.0f (≤208) dz=%.0f (≤260) вынос=%.0f (≥35) v=%.0f (≥250) к двери=%.0f | рука1: %.0f %.0f %.0f v=%.0f к двери=%.0f",
                r.dbgPd, r.dbgFacing, r.dbgCd, bargeHits_, r.dbgD[0], r.dbgDz[0], r.dbgExt[0], r.dbgS[0], r.dbgToward[0], r.dbgD[1], r.dbgDz[1], r.dbgExt[1], r.dbgS[1], r.dbgToward[1]); } }
        const auto polHand = mevr::DoorPunchPolicy({doorPunchOnly_, doorIsGlass_, r.push ? mevr::DoorOpenSource::Push : mevr::DoorOpenSource::Punch});
        if (!r.fire || bargeHits_ >= 8 || !polHand.openAllowed) return;   // 8 ударов на дверь; в режиме «только руками» удар/толчок/рам руки разрешены политикой
        ++bargeHits_; const float hit[3] = {(float)r.hit[0], (float)r.hit[1], (float)r.hit[2]};
        float dir[3] = {(float)(dp[0] - r.hit[0]), (float)(dp[1] - r.hit[1]), 0.f};
        { const float L = std::sqrt(dir[0] * dir[0] + dir[1] * dir[1]);
          if (L > 1e-3f) { dir[0] *= 600.f / L; dir[1] *= 600.f / L; } }
        const bool ok = DoorDamage(eng, pawn, doorActor_, hit, dir);
        MevrGameLog("[barge] удар рукой=%d v=%.0f см/с воздух=%d %s -> TakeDamage(100, Barge) на %08X: %s", r.hand, r.speed, int(r.air), r.push ? "(толчок)" : "",
            doorActor_, ok ? "вызов без исключения" : "ОШИБКА/ИСКЛЮЧЕНИЕ");
        HapticOut::Fire(1u << r.hand, 0.6f, 90.f);
    }
    bool kickOff_ = false;
    void SetKickNearDoor(bool on) {
        if (!core_) return; trav::Params p = core_->trv().params();
        if (on && p.wallKickEnabled) { p.wallKickEnabled = false; core_->trv().setParams(p); if (!kickOff_) MevrGameLog("[barge] воллклаймб выключен у двери"); kickOff_ = true; }
        else if (!on && kickOff_) { kickOff_ = false; if (!p.wallKickEnabled) { p.wallKickEnabled = true; core_->trv().setParams(p); } MevrGameLog("[barge] воллклаймб возвращён"); }
    }
    mevr::SpeedVaultCredit speedVault_; int svMove_ = -2, svEvt_ = -2;
    // Номер значения cooked-энума (UEnum.Names — TArray<FName>); -1 — не найден
    static int EnumValue(EngineLink& eng, const char* en, const char* val) {
        auto& rf = eng.refl(); uint32_t eo = 0;
        for (uint32_t i = 0; i < rf.NumObjects() && !eo; ++i) { const uint32_t o = rf.Obj(i); if (o && rf.ObjName(o) == en && rf.ClassName(o) == "Enum") eo = o; }
        if (!eo) return -1;
        for (uint32_t off = 0x2C; off <= 0x60; off += 4) { uint32_t dat = 0, num = 0, i0 = 0;
            if (!rf.U32(eo + off, &dat) || !rf.U32(eo + off + 4, &num) || !dat || num < 3 || num > 255 || !rf.U32(dat, &i0)) continue;
            const std::string n0 = rf.Name(i0); if (n0.size() < 4 || n0.find('_') > 4) continue;
            for (uint32_t q = 0; q < num; ++q) { uint32_t ix = 0; if (rf.U32(dat + 8 * q, &ix) && rf.Name(ix) == val) return int(q); }
            return -1; }
        return -1;
    }
    mevr::TutorialMap tutMap_; bool rollLow_ = false; double rollBase_ = 2.0; double climbNotifyT_ = 0; int climbMv_ = -2; double swFlyT_ = 0; int tutActive_ = -1, tutActiveOff_ = -2; uint32_t tutGame_ = 0, tutGameCls_ = 0; DWORD tutActT_ = 0, tutFindT_ = 0;
    void TutActiveUpdate(EngineLink& eng) {   // ActiveMovementChallenge (EMC) игры-туториала, раз в 300 мс; экземпляр ищется не чаще раза в 2 с
        const DWORD nw = GetTickCount(); if (nw - tutActT_ < 300) return; tutActT_ = nw; auto& rf = eng.refl();
        if (!tutGameCls_) { tutGameCls_ = rf.FindClass("TdSPTutorialGame"); tutActiveOff_ = tutGameCls_ ? rf.PropOffset(tutGameCls_, "ActiveMovementChallenge") : -1; }
        if (!tutGameCls_ || tutActiveOff_ < 0) return;
        if (!tutGame_ || !rf.IsA(rf.ClassOf(tutGame_), tutGameCls_)) { if (nw - tutFindT_ < 6000) return; tutFindT_ = nw; tutGame_ = rf.FindInstanceDerived(tutGameCls_); if (!tutGame_) { tutActive_ = -1; return; } }
        uint8_t v = 0; if (!rf.ReadBytes(tutGame_ + tutActiveOff_, &v, 1)) return;
        if (v != tutActive_) { MevrGameLog("[puppet] обучение: активное задание EMC=%d", (int)v); tutActive_ = v; }
    }
    uint32_t tutCls_ = 0; int tutOff_ = -2, tutCalls_ = 0; unsigned char tutBuf_[128] = {};
    uint32_t fnPlay_ = 0; int playOff_ = -1, oCues_ = -1, playCalls_ = 0; unsigned char playBuf_[256] = {};
    double stepPx_ = 0, stepPz_ = 0, stepSp_ = 0; bool stepHave_ = false;
    mevr::RollSounds rollSnd_; mevr::MoveSounds steps_; uint32_t fnStep_ = 0; int stepOff_ = -1, stepCalls_ = 0; unsigned char stepBuf_[256] = {};
    uint32_t fnLanded_ = 0; float hardLanding_ = 1.0e9f, hardDmg_ = 15.f; bool fallDmg_ = false; int landedOffN_ = -1, landedOffA_ = -1; unsigned char lbuf_[64]; float groundZ_ = 0, fallFromZ_ = 0; bool haveGroundZ_ = false, zipFall_ = false, killTried_ = false; DWORD killT_ = 0; int32_t dmgHold_ = 0; DWORD dmgHoldUntil_ = 0;      // размеры цилиндра pawn, которые мы выставили (uu)
    int oColl_ = -1, oCH_ = -1, oCR_ = -1;     // Actor.CollisionComponent -> CylinderComponent.CollisionHeight/Radius
    static inline int sFpMode_ = 0, sFpGround_ = 0; static inline float sFpSpeed_ = 0;   // контекст для [fingerpose]
    uint32_t lastPawn_ = 0, lastJump_ = 0; long long last_ = 0; long stepUps_ = 0, sinceFirst_ = 0; ULONGLONG liveStamp_ = 0; double bodyBackDefault_ = 0.0; int oMesh_ = -1, oTrans_ = -1; uint32_t meshPawn_ = 0, meshObj_ = 0; bool haveTr0_ = false; float meshTr0_[3] = {0, 0, 0}, meshBack_ = 10.f, meshBackDefault_ = 10.f; bool seenDrive_ = false; ULONGLONG badSince_ = 0, stuckT_ = 0, stableSince_ = 0; uint32_t stablePawn_ = 0; bool lastGrounded_ = false, haveTgt_ = false; double tgtY_ = 0, prevVy_ = 0; bool stuckLogged_ = false;
    UeTrace tr_; std::vector<trav::Box> bars_; std::vector<mevr::pipe::Pipe> pipes_; std::unique_ptr<mevr::TraceWorld> world_; std::unique_ptr<mevr::DriveCore> core_;
    // Отодвигание головы от стены: ядро копит смещение, сюда пишется уже применённая к цели часть (для дельты) и прошлая голова.
    mevr::HeadWall headWall_; trav::V3 headW_{}; trav::V3 appliedHeadOff_{}; bool haveHeadW_ = false; DWORD headFileT_ = 0; bool headFileOff_ = false;
    float stuckX_ = 0, stuckZ_ = 0; bool haveStuckRef_ = false; int stuckTicks_ = 0; DWORD stuckLogT_ = 0;
    double ventLowT_ = -1.0; bool ventLowFired_ = false;   // [vent] низкой посадки: счётчик сжатых секунд на земле после посадки (-1 = не следим), строка 0.6 с — один раз на посадку
    // Живые параметры: %LOCALAPPDATA%\MeVR\params_live.txt (строки «имя = значение», как профиль Traversal; плюс bodyBack_cm). Перечитывается раз в секунду при смене времени файла;
    // удалили файл — вернулись параметры ME по умолчанию. Позволяет подбирать wallKick*, grip*, bodyBack_cm без перезапуска игры.
    static void LoadArmCalibration(const std::string& text){sHandCalibration_=mevr::ParseHandCalibration(text);sArmPinCm_=sHandCalibration_.armPinCm;}
    static inline std::atomic<bool> sButtonDirect{true};   // 29.11: params_live «button.direct = 0» — кнопки идут штатным путём (проверка лифта после босса)
    void PollLiveParams() {
        static DWORD tl = 0; const DWORD nw = GetTickCount(); if (nw - tl < 100 || !core_) return; tl = nw;
        wchar_t pth[MAX_PATH]; if (!GetEnvironmentVariableW(L"LOCALAPPDATA", pth, MAX_PATH)) return; wcscat_s(pth, L"\\MeVR\\params_live.txt");
        WIN32_FILE_ATTRIBUTE_DATA fa; ULONGLONG stamp = 0;
        if (GetFileAttributesExW(pth, GetFileExInfoStandard, &fa)) stamp = ((ULONGLONG)fa.ftLastWriteTime.dwHighDateTime << 32) | fa.ftLastWriteTime.dwLowDateTime;
        if (stamp == liveStamp_) return; liveStamp_ = stamp;
        trav::Params p = mevr::DriveCore::MeParams(); double back = bodyBackDefault_ * 100; double mback = meshBackDefault_; mevr::LocoParams lp; bool runGuardOn = true; int bodyModeLive = 0; bool leftyLive = false;   /* 07.12: нет строки — умолчание */
        std::string liveText;   // D28: сначала читаем содержимое, потом сбрасываем — при ошибке чтения калибровка рук и параметры не сбрасываются
        if (stamp) {
            FILE* f = nullptr; _wfopen_s(&f, pth, L"rb");
            if (!f) { liveStamp_ = 0; return; }   // D28: файл занят — не сбрасывать калибровку рук, повторить на следующем опросе
            char b[2048]; size_t n; while ((n = fread(b, 1, sizeof b, f)) > 0) liveText.append(b, n);
            const bool readErr = ferror(f) != 0; fclose(f);
            if (readErr) { liveStamp_ = 0; return; }   // D28: ошибка чтения — тоже без сброса, повтор позже
            if (liveText.compare(0, 3, "\xEF\xBB\xBF") == 0) liveText.erase(0, 3);   // BOM (Notepad UTF-8) ломал первый параметр строки — прогон run3-d28: 'loco.turnScale' считался неизвестным
        }
        { const bool nav = mevr::NavArrowOnBFromLive(liveText); if (nav != g_navArrowOnB.load()) MevrGameLog("[nav-arrow] nav.arrowOnB=%d", (int)nav); g_navArrowOnB.store(nav); }   // 07.12: стрелка на B (нет файла/строки — 1)
        LoadArmCalibration("");WeaponProbe::ResetParams();hangBody_=true;zipVisUpLive_.clear();zipVisUpDef_=std::numeric_limits<double>::quiet_NaN(); // The menu omits default values; restore them before applying overrides.
        if (stamp) {
            const std::string& text = liveText;
            std::string line;   // объявлена до specialNumber: лямбда пишет имя строки в лог пропусков
            LoadArmCalibration(text);
            // Compare before narrowing: finite double alone may overflow a float parameter.
            auto specialNumber = [&](const char* value, double& out) {
                const double parsed = std::strtod(value, nullptr);
                if (!std::isfinite(parsed) || std::fabs(parsed) > (std::numeric_limits<float>::max)()) {
                    MevrGameLog("[params_live] nonfinite/float overflow, skipped: %s", line.c_str());
                    return false;
                }
                out = parsed; return true;
            };
            std::string keep; size_t pos = 0;
            while (pos <= text.size()) {
                size_t e = text.find('\n', pos); if (e == std::string::npos) e = text.size();
                line = text.substr(pos, e - pos); pos = e + 1;
                const size_t eq = line.find('=');
                if (eq != std::string::npos && line.compare(0, 5, "turn.") == 0) continue; // профиль поворота применяем к turner после разбора
                if (WeaponProbe::ParseParam(line)) continue;   // weapon.<Класс>.* — смещение хвата оружия (game/weapon_probe.hpp)
                if (eq != std::string::npos && line.compare(0, 17, "button.fixTrigger") == 0) { double bp = 0; if (specialNumber(line.c_str() + eq + 1, bp)) sFixTrigger = bp > 0.5; continue; }
                if (eq != std::string::npos && line.compare(0, 16, "button.fixSwitch") == 0) { double bp = 0; if (specialNumber(line.c_str() + eq + 1, bp)) sFixSwitch = bp > 0.5; continue; }
                if (eq != std::string::npos && line.compare(0, 13, "button.direct") == 0) { double bp = 0; if (specialNumber(line.c_str() + eq + 1, bp)) { const bool nv = true; (void)bp;   /* 30.11: кнопки всегда прямым путём без анимации (лифт идёт через обход LiftRescue); старое значение 0 из params_live игнорируется */ if (nv != sButtonDirect.load()) MevrGameLog("[params_live] button.direct = %d (0 — штатный путь кнопок с анимацией подхода)", (int)nv); sButtonDirect = nv; } continue; }
                if (eq != std::string::npos && line.compare(0, 5, "loco.") == 0) {   // параметры локомоции (core/vr_loco.hpp)
                    double parsed = 0; if (!specialNumber(line.c_str() + eq + 1, parsed)) continue;
                    const float lv = static_cast<float>(parsed);
                    if (line.rfind("loco.runGuard", 0) == 0) runGuardOn = lv > 0.5f;   // 01.12 страж бега: 0 — выкл
                    else if (line.rfind("loco.turnMax", 0) == 0) lp.turnMax = lv;
                    else if (line.rfind("loco.turnScale", 0) == 0) lp.turnScale = lv;
                    else if (line.rfind("loco.turnFloor", 0) == 0) lp.turnFloor = lv;
                    else if (line.rfind("loco.blockPress", 0) == 0) lp.blockPress = lv;
                    else if (line.rfind("loco.frictionPull", 0) == 0) lp.frictionPull = lv;
                    else if (line.rfind("loco.accelUp", 0) == 0) lp.accelUp = lv;
                    else if (line.rfind("loco.runSmoothTau", 0) == 0) lp.runSmoothTau = lv;
                    else if (line.rfind("loco.strongSwing", 0) == 0) lp.strongSwing = lv;
                    else if (line.rfind("loco.strongGain", 0) == 0) lp.strongGain = lv;
                    else if (line.rfind("loco.memWindow", 0) == 0) lp.memWindow = lv;
                    else if (line.rfind("loco.memAccel", 0) == 0) lp.memAccel = lv;
                    else if (line.rfind("loco.stickExpo", 0) == 0) lp.stickExpo = lv;
                    else if (line.rfind("loco.gateIn", 0) == 0) lp.gateIn = lv;
                    else if (line.rfind("loco.gateOut", 0) == 0) lp.gateOut = lv;
                    else if (line.rfind("loco.magExpo", 0) == 0) lp.magExpo = lv;
                    else if (line.rfind("loco.targetSlew", 0) == 0) lp.targetSlew = lv;
                    else if (line.rfind("loco.alignRate", 0) == 0) lp.alignRate = lv;
                    else if (line.rfind("loco.turnNear", 0) == 0) lp.turnNear = lv;
                    else if (line.rfind("loco.turnFar", 0) == 0) lp.turnFar = lv;
                    else if (line.rfind("loco.turnRefTop", 0) == 0) lp.turnRefTop = lv;
                    else if (line.rfind("loco.turnRefLow", 0) == 0) lp.turnRefLow = lv;   // 26.11: 3 — спад 19.11, 0 — кривая 22.11
                    else if (line.rfind("loco.sideDamp", 0) == 0) lp.sideDamp = std::clamp(lv, 0.0f, 1.0f);   // 26.11: гашение малого бока (24.11), 0 — выкл
                    else if (line.rfind("loco.turnCurvePow", 0) == 0) lp.turnCurvePow = lv;
                    else if (line.rfind("loco.headPushR", 0) == 0) lp.headPushR = std::clamp(lv, 0.05f, 0.4f);   // headPushR раньше headPush: префикс совпадает
                    else if (line.rfind("loco.headPush", 0) == 0) lp.headPush = lv;
                    else if (line.rfind("loco.headReturn", 0) == 0) lp.headReturn = std::max(0.0f, lv);
                    else if (line.rfind("loco.headLeanDepth", 0) == 0) lp.headLeanDepth = std::max(0.0f, lv);
                    continue; }
                if (eq != std::string::npos && line.compare(0, 13, "grip.shift_cm") == 0) {   // сдвиг окна выпрямления хвата, см над плечом (меню «Механики»)
                    double parsed = 0; if (specialNumber(line.c_str() + eq + 1, parsed)) sGripShiftM_ = std::clamp(parsed, -20.0, 20.0) / 100.0; continue; }
                if (eq != std::string::npos && (line.compare(0, 5, "anim.") == 0 || line.compare(0, 5, "fall.") == 0)) {   // анимации тела (core/body_anim.hpp): высота меша в трос/воздух, проседание на мягком мате, выключатели
                    double parsed = 0; if (!specialNumber(line.c_str() + eq + 1, parsed)) continue;
                    if (line.rfind("anim.zip_drop_cm", 0) == 0) zipDropUU_ = std::clamp(parsed, -30.0, 80.0);
                    else if (line.rfind("anim.air_drop_cm", 0) == 0) airDropUU_ = std::clamp(parsed, -30.0, 40.0);
                    else if (line.rfind("anim.softdip_cm", 0) == 0) softDipM_ = std::clamp(parsed, 0.0, 80.0) / 100.0;
                    else if (line.rfind("anim.hang", 0) == 0) animHangOn_ = parsed > 0.5;
                    else if (line.rfind("anim.wall_push_cm", 0) == 0) wallPushUU_ = std::clamp(parsed, -40.0, 40.0);
                    else if (line.rfind("anim.leg_bias_cm", 0) == 0) legBiasUU_ = std::clamp(parsed, -20.0, 30.0);
                    else if (line.rfind("anim.leg_lag", 0) == 0) legLagFr_ = std::clamp(parsed, 0.0, 4.0);
                    else if (line.rfind("anim.balance", 0) == 0) animBalOn_ = parsed > 0.5;
                    else if (line.rfind("anim.vault", 0) == 0) animVaultOn_ = parsed > 0.5;
                    else if (line.rfind("fall.fx", 0) == 0) fallFxOn_ = parsed > 0.5;
                    continue; }
                if (eq != std::string::npos && line.compare(0, 5, "legs.") == 0) {   // 21.11 «ноги в камере» (спека ME_LEGS_IN_CAMERA_2026_11_21): клэмп ног у глаз и предел поправки уровня таза
                    double parsed = 0; if (!specialNumber(line.c_str() + eq + 1, parsed)) continue;
                    if (line.rfind("legs.eyeClearCm", 0) == 0) sLegEyeR_ = (float)std::clamp(parsed, 0.0, 40.0);   // 0 = выкл
                    else if (line.rfind("legs.keepBelowCm", 0) == 0) sLegBelowR_ = (float)std::clamp(parsed, 0.0, 60.0);   // 22.11: 0 = выкл
                    else if (line.rfind("legs.hardGapCm", 0) == 0) legHardGapUU_ = std::clamp(parsed, 15.0, 60.0);   // 22.11: жёсткий пол таза
                    else if (line.rfind("legs.corrMaxCm", 0) == 0) legCorrMaxUU_ = std::clamp(parsed, 40.0, 200.0);
                    continue; }
                if (eq != std::string::npos && line.rfind("zip.visup", 0) == 0) {   // высота видимого троса над сплайном, м: zip.visup = глобально, zip.visup.<карта> = per-map (Stormdrain_p 0, Escape_p 0.35 калибровка 15.11)
                    double parsed = 0; if (specialNumber(line.c_str() + eq + 1, parsed)) { parsed = std::clamp(parsed, -1.5, 1.5);
                        const std::string key = line.substr(0, eq); MevrGameLog("[params_live] %s = %.2f", key.c_str(), parsed);
                        if (key.size() > 9) zipVisUpLive_[key.substr(9)] = parsed; else zipVisUpDef_ = parsed; } continue; }
                if (eq != std::string::npos && line.rfind("meshBack_cm", 0) == 0) { double parsed = 0; if (specialNumber(line.c_str() + eq + 1, parsed)) mback = parsed; continue; }
                if (eq != std::string::npos && line.rfind("arms.eyeCm", 0) == 0) { double parsed = 100; if (specialNumber(line.c_str() + eq + 1, parsed)) {   // 27.11 (пользователь): ручная высота глаз стоя; <=104 (умолчание 100) = авто-пик; смена значения пересчитывает рост с нуля
                    const double nf = parsed >= 105 ? std::clamp(parsed, 105.0, 220.0) * 0.01 : 0.0; if (nf != eyeFixM_) { eyeFixM_ = nf; userEye_ = 0; MevrGameLog("[body] высота глаз стоя: %s, замер заново", nf > 0 ? "вручную" : "авто"); } } continue; }
                if (eq != std::string::npos && line.rfind("meshScale", 0) == 0) { double parsed = 0; if (specialNumber(line.c_str() + eq + 1, parsed)) meshScaleFix_ = parsed; continue; }
                if(eq!=std::string::npos && (line.rfind("armPin_cm",0)==0 || line.rfind("arms.length_pct",0)==0 || line.rfind("arms.shoulderHeight_cm",0)==0 || line.rfind("arms.neckBack_cm",0)==0 || line.rfind("arms.neckDown_cm",0)==0 || line.rfind("arms.ikSpeed_pct",0)==0 || line.rfind("arms.yawFree_deg",0)==0 || line.rfind("arms.raise_cm",0)==0 || line.rfind("arms.reachSoft_pct",0)==0 || line.rfind("arms.recenter_s",0)==0 || line.rfind("arms.elbowFollow_pct",0)==0 || line.rfind("arms.bend_pct",0)==0 || line.rfind("arms.bendLag_pct",0)==0 || line.rfind("hands.",0)==0 || line.rfind("handL.",0)==0 || line.rfind("handR.",0)==0 || line.rfind("handOff",0)==0 || line.rfind("handScale_pct",0)==0 || line.rfind("armRoll_deg",0)==0))continue;
                if (eq != std::string::npos && line.rfind("slideFx", 0) == 0) { double parsed = 1; if (specialNumber(line.c_str() + eq + 1, parsed)) slideFxEnabled_ = parsed > 0.5; continue; }
                if (eq != std::string::npos && line.rfind("armSlack", 0) == 0) { double parsed = 102; if (specialNumber(line.c_str() + eq + 1, parsed)) sSlack_ = (float)std::min(140.0, std::max(100.0, parsed)) * 0.01f; continue; }
                if (eq != std::string::npos && line.rfind("hangBody", 0) == 0) { double parsed = 1; if (specialNumber(line.c_str() + eq + 1, parsed)) hangBody_ = parsed > 0.5; continue; }
                if (eq != std::string::npos && line.rfind("armLag_x10", 0) == 0) continue; // obsolete prediction; retained only for old profiles
                if (eq != std::string::npos && line.rfind("dmgFx", 0) == 0) { double parsed = 2; if (specialNumber(line.c_str() + eq + 1, parsed)) { const int m = (int)(parsed + 0.5); mevr_game::DamageFlash::enabled.store((m & 1) != 0); dmgNative_ = (m & 2) != 0; } continue; }
                if (eq != std::string::npos && line.rfind("runBack_cm", 0) == 0) { double parsed = 0; if (specialNumber(line.c_str() + eq + 1, parsed)) runBackUU_ = parsed; continue; }
                if (eq != std::string::npos && line.compare(0, 4, "nav.") == 0) continue;   // nav.arrowOnB разобран выше (core/nav_arrow.hpp), не параметр Traversal
                if (eq != std::string::npos && line.rfind("bodyBack_cm", 0) == 0) { double parsed = 0; if (specialNumber(line.c_str() + eq + 1, parsed)) back = parsed; continue; }
                // 07.12 настройки VR Settings: перекат (в Params Traversal), режим тела и левша (ведущая рука для выданного/отобранного оружия)
                if (eq != std::string::npos && line.rfind("roll.mode", 0) == 0) { double parsed = 0; if (specialNumber(line.c_str() + eq + 1, parsed)) { char rb[48]; std::snprintf(rb, sizeof rb, "rollMode = %d\n", trav::rollModeOf(parsed)); keep += rb; } continue; }
                if (eq != std::string::npos && line.rfind("body.mode", 0) == 0) { double parsed = 0; if (specialNumber(line.c_str() + eq + 1, parsed)) bodyModeLive = mevr::BodyModeOf(parsed); continue; }
                if (eq != std::string::npos && line.rfind("input.swapSticks", 0) == 0) { double parsed = 0; if (specialNumber(line.c_str() + eq + 1, parsed)) leftyLive = parsed > 0.5; continue; }   // стики меняет хост; игре — только ведущая рука по умолчанию
                keep += line; keep += '\n';
            }
            std::vector<std::string> errs; trav::applyProfile(p, keep, &errs);
            for (const std::string& er : errs) MevrGameLog("[params_live] %s", er.c_str());
            MevrGameLog("[params_live] применено (ошибок %d), bodyBack=%.0f см", (int)errs.size(), back);
            {   // свидетель калибровки рук (26.11: сессия, запущенная из MSIX-контекста, читала теневой профиль без рук -> длина 100%%, сдвиги 0)
                const auto& hc = sHandCalibration_.hand[0];
                MevrGameLog("[armcal] профиль %zu байт: arms.length=%.0f%% hands.off F/N/S=%.1f/%.1f/%.1f см pitch/yaw/roll=%.0f/%.0f/%.0f scale=%.0f%% pin=%.0f см",
                    text.size(), sHandCalibration_.armLengthScale * 100.0, hc.value[0], hc.value[1], hc.value[2], hc.value[3], hc.value[4], hc.value[5], hc.value[6], sHandCalibration_.armPinCm);
            }
        } else MevrGameLog("[params_live] файл удалён — параметры ME по умолчанию");
        core_->trv().setParams(p); vrTurnBase_ = liveText; core_->ApplyTurnProfile(liveText); core_->bodyBack = back / 100.0; meshBack_ = (float)mback; core_->loco.p = lp; core_->runGuardOn = runGuardOn;
        if (bodyModeLive != bodyMode_) MevrGameLog("[params_live] body.mode = %d (%s)", bodyModeLive, bodyModeLive == 1 ? "только руки с IK" : "всё тело");
        bodyMode_ = bodyModeLive; WeaponProbe::sLeftyDefault.store(leftyLive);
    }
    static bool FileExists(const wchar_t* rel) {   // постоянный флаг: файл не удаляется
        wchar_t p[MAX_PATH]; if (!GetEnvironmentVariableW(L"LOCALAPPDATA", p, MAX_PATH)) return false;
        wcscat_s(p, rel); return GetFileAttributesW(p) != INVALID_FILE_ATTRIBUTES;
    }
    static bool FileFlag(const wchar_t* rel) {
        wchar_t p[MAX_PATH]; if (!GetEnvironmentVariableW(L"LOCALAPPDATA", p, MAX_PATH)) return false;
        wcscat_s(p, rel); if (GetFileAttributesW(p) == INVALID_FILE_ATTRIBUTES) return false;
        DeleteFileW(p); return true;
    }
    // Диагностика геометрии: 16 направлений, стена на уровне груди, верх стены ниже/выше — где есть кромка для хвата
    void LedgeScan(const mevr::DriveObs& o) {
        if (!world_) return;
        for (int k = 0; k < 16; ++k) {
            const double a = k * 3.14159265358979 / 8.0, dx = std::cos(a), dz = std::sin(a);
            trav::V3 A{o.x, o.feet + 1.0, o.z}, B{o.x + dx * 4.0, o.feet + 1.0, o.z + dz * 4.0}, wp{}, wn{};
            if (!world_->rayFirst(A, B, wp, wn)) { MevrGameLog("[scan] %5.1f° свободно 4 м", a * 57.2958); continue; }
            const double dist = std::hypot(wp.x - A.x, wp.z - A.z);
            const double top = world_->groundTop(wp.x + dx * 0.15, wp.z + dz * 0.15, 0.02, o.feet + 4.0);
            MevrGameLog("[scan] %5.1f° стена %.2f м, n=(%.2f,%.2f,%.2f), верх на %.2f м над ногами", a * 57.2958, dist, wn.x, wn.y, wn.z, top - o.feet);
        }
    }
    // Цилиндр pawn = капсула Traversal (подкат/поджатие). Нативный Actor.SetCollisionSize через ProcessEvent размер не меняет (проверено чтением памяти),
    // поэтому пишем CollisionHeight/Radius компонента напрямую: физика ME берёт их при каждой трассе/движении. Низ цилиндра остаётся на месте — центр сдвигаем.
    void ApplyCylinder(EngineLink& eng, uint32_t pawn, double r, double hh, float* loc = nullptr) {
        if (oColl_ < 0 || !(r > 5 && hh > 8)) return;
        uint32_t comp = 0; auto& rf = eng.refl();
        if (!rf.U32(pawn + oColl_, &comp) || !comp) return;
        { float ah = 0, ar = 0;   // ME сама меняет цилиндр (вставание/EnlargeCollision) — сверяем с живым значением, а не с кэшем
          if (rf.ReadBytes(comp + oCH_, &ah, 4) && rf.ReadBytes(comp + oCR_, &ar, 4) && (std::fabs(ah - curHH_) > 0.5 || std::fabs(ar - curR_) > 0.5)) {
              static DWORD tdr = 0; if (GetTickCount() - tdr > 300) { tdr = GetTickCount(); MevrGameLog("[puppet] ME сама изменила цилиндр: r=%.0f h=%.0f (мы ставили r=%.0f h=%.0f; нужно r=%.0f h=%.0f; климб=%d)", ar, ah, curR_, curHH_, r, hh, (int)core_->trv().body.climbing); }
              ++cylFights_; curR_ = ar; curHH_ = ah; } }
        if (std::fabs(r - curR_) < 0.5 && std::fabs(hh - curHH_) < 0.5) return;
        const float fr = (float)r, fh = (float)hh;
        eng.mem().Write(comp + oCH_, &fh, 4); eng.mem().Write(comp + oCR_, &fr, 4);
        if (loc) { loc[2] += (float)(hh - curHH_); eng.mem().Write(pawn + eng.locOffset() + 8, &loc[2], 4); }
        MevrGameLog("[puppet] цилиндр pawn: r=%.0f h=%.0f (было r=%.0f h=%.0f)", r, hh, curR_, curHH_);
        curR_ = r; curHH_ = hh;
    }
    // Урон/смерть от падения: Traversal-посадки ME не видит (pawn всё время Flying), поэтому при приземлении с высоты > HardLandingHeight
    // зовём штатный TdPlayerPawn.Landed (TakeFallingDamage: урон, при >= FallingUncontrolledHeight смерть). EnterFallingHeight держится на последней опоре.
    void InitLanded(EngineLink& eng) {
        fnLanded_ = 0; hardLanding_ = 1.0e9f; fallDmg_ = false;
        auto& rf = eng.refl();
        const uint32_t pc = rf.FindClass("TdPlayerPawn"); if (!pc) return;
        fnLanded_ = rf.FindFunction(pc, "Landed");
        const uint32_t lc = rf.FindClass("TdMove_Landing"); const uint32_t li = lc ? rf.FindInstanceDerived(lc) : 0; const int ho = lc ? rf.PropOffset(lc, "HardLandingHeight") : -1;
        if (li && ho >= 0) rf.ReadBytes(li + ho, &hardLanding_, 4);
        { const int hd = lc ? rf.PropOffset(lc, "HardLandingDamage") : -1; hardDmg_ = 15.f; if (li && hd >= 0) rf.ReadBytes(li + hd, &hardDmg_, 4); }
        landedOffN_ = landedOffA_ = -1; int total = 0;
        if (fnLanded_) { uint32_t head = 0; rf.U32(fnLanded_ + 0x4C, &head);
            for (uint32_t c = head, n = 0; c && n < 8; ++n) { const std::string nm = rf.ObjName(c); uint32_t off = 0, es = 0; rf.U32(c + 0x64, &off); rf.U32(c + 0x48, &es);
                if (rf.ClassName(c).find("Property") == std::string::npos) break;
                if (nm == "aNormal") landedOffN_ = (int)off; else if (nm == "anActor") landedOffA_ = (int)off;
                total = (int)(off + es) > total ? (int)(off + es) : total; uint32_t nx = 0; if (!rf.U32(c + 0x40, &nx)) break; c = nx; } }
        fallDmg_ = fnLanded_ && landedOffN_ >= 0 && landedOffA_ >= 0 && total <= (int)sizeof lbuf_ && hardLanding_ < 1.0e8f && !GetEnvironmentVariableW(L"MEVR_NOFALLDMG", nullptr, 0);
        MevrGameLog("[puppet] падение: Landed=%08x aNormal@%d anActor@%d всего %d HardLandingHeight=%.0f -> урон от падения %s", (unsigned)fnLanded_, landedOffN_, landedOffA_, total, hardLanding_, fallDmg_ ? "включён" : "выключен");
    }
    // Звук шага: TdPawn.PlayFootStepSound(int FootDown) (минус — левая, плюс — правая); сама анимация шагов в режиме марионетки не идёт.
    void InitStep(EngineLink& eng) {
        fnStep_ = 0; stepOff_ = -1; stepBuf_[0] = 0;
        if (GetEnvironmentVariableW(L"MEVR_NOSTEPS", nullptr, 0)) return;
        auto& rf = eng.refl(); const uint32_t pc = rf.FindClass("TdPawn"); if (!pc) return;
        const uint32_t fn = rf.FindFunction(pc, "PlayFootStepSound"); if (!fn) return;
        uint32_t head = 0; rf.U32(fn + 0x4C, &head); int total = 0;
        for (uint32_t c = head, n = 0; c && n < 8; ++n) { const std::string nm = rf.ObjName(c); uint32_t off = 0, es = 0; rf.U32(c + 0x64, &off); rf.U32(c + 0x48, &es);
            if (rf.ClassName(c).find("Property") == std::string::npos) break;
            if (nm == "FootDown") stepOff_ = (int)off;
            total = (int)(off + es) > total ? (int)(off + es) : total; uint32_t nx = 0; if (!rf.U32(c + 0x40, &nx)) break; c = nx; }
        if (stepOff_ >= 0 && total <= (int)sizeof stepBuf_) fnStep_ = fn;
        MevrGameLog("[puppet] шаги: PlayFootStepSound=%08x FootDown@%d всего %d -> %s", (unsigned)fn, stepOff_, total, fnStep_ ? "звук шагов по пройденному пути" : "выкл");
    }
    // Звуки усилия: Actor.PlaySound(SoundCue) с кьюсами из TdPawn.CharacterSoundCues (19..21 напряжение, 23 хват, 16..18 удар). Отложенный поиск, если кьюсы ещё не загружены.
    void InitCue(EngineLink& eng) {
        fnPlay_ = 0; playOff_ = -1; oCues_ = -1;
        if (GetEnvironmentVariableW(L"MEVR_NOCUES", nullptr, 0)) return;
        auto& rf = eng.refl(); const uint32_t ac = rf.FindClass("Actor"), pc = rf.FindClass("TdPawn"); if (!ac || !pc) return;
        oCues_ = rf.PropOffset(pc, "CharacterSoundCues");
        const uint32_t fn = rf.FindFunction(ac, "PlaySound"); if (!fn) return;
        uint32_t head = 0; rf.U32(fn + 0x4C, &head); int total = 0;
        for (uint32_t c = head, n = 0; c && n < 12; ++n) { const std::string nm = rf.ObjName(c); uint32_t off = 0, es = 0; rf.U32(c + 0x64, &off); rf.U32(c + 0x48, &es);
            if (rf.ClassName(c).find("Property") == std::string::npos) break;
            if (n == 0) playOff_ = (int)off;   // первый параметр = SoundCue (имя в движке другое, не ASound)
            total = (int)(off + es) > total ? (int)(off + es) : total; uint32_t nx = 0; if (!rf.U32(c + 0x40, &nx)) break; c = nx; }
        if (playOff_ >= 0 && oCues_ >= 0 && total <= (int)sizeof playBuf_) fnPlay_ = fn;
        MevrGameLog("[puppet] звуки: Actor.PlaySound=%08x ASound@%d всего %d CharacterSoundCues@%d -> %s", (unsigned)fn, playOff_, total, oCues_, fnPlay_ ? "усилие/хват/посадка" : "выкл");
    }
    // ---- обучение (TdTutorialPawn): родное SetMove/OnTutorialEvent у нас не вызываются (pawn ведётся скоростью), поэтому прогресс челленджей
    // сообщаем слушателю сами: TdSPTutorialGame.OnPlayerSetMove(EMovement, pawn) / OnTutorialEvent(int, pawn). Функции лежат В СОСТОЯНИИ слушателя
    // (WalkThrough и др.), ProcessEvent с функцией базового класса их не вызовет — ищем функцию в UState из StateFrame объекта.
    struct TutFn { uint32_t fn = 0; int pArg = -1, pPawn = -1; int total = 0; };
    uint32_t StateOf(EngineLink& eng, uint32_t obj) {
        auto& rf = eng.refl();
        for (uint32_t off : {0x18u, 0x14u, 0x1Cu}) { uint32_t sf = 0, st = 0; if (rf.U32(obj + off, &sf) && sf && rf.U32(sf + 4, &st) && st && rf.ClassName(st) == "State") return st; }
        return 0;
    }
    TutFn FindTutFn(EngineLink& eng, uint32_t listener, const char* name, const char* arg) {
        auto& rf = eng.refl(); TutFn r; uint32_t fn = 0;
        if (const uint32_t st = StateOf(eng, listener)) { uint32_t c = 0; rf.U32(st + 0x4C, &c);
            for (int n = 0; c && n < 400; ++n) { if (rf.ObjName(c) == name && rf.ClassName(c) == "Function") { fn = c; break; } uint32_t nx = 0; if (!rf.U32(c + 0x40, &nx)) break; c = nx; } }
        if (!fn) fn = rf.FindFunction(rf.ClassOf(listener), name);
        if (!fn) return r;
        uint32_t head = 0; rf.U32(fn + 0x4C, &head);
        for (uint32_t c = head, n = 0; c && n < 8; ++n) { const std::string nm = rf.ObjName(c); uint32_t off = 0, es = 0; rf.U32(c + 0x64, &off); rf.U32(c + 0x48, &es);
            if (rf.ClassName(c).find("Property") == std::string::npos) break;
            if (nm == arg) r.pArg = (int)off; else if (nm == "Pawn") r.pPawn = (int)off;
            r.total = (int)(off + es) > r.total ? (int)(off + es) : r.total; uint32_t nx = 0; if (!rf.U32(c + 0x40, &nx)) break; c = nx; }
        if (r.pArg >= 0 && r.pPawn >= 0 && r.total <= (int)sizeof tutBuf_) r.fn = fn;
        return r;
    }
    // Экран задач миссии: штатный exec TdPlayerController.OpenInGameMenu открывает сцену целей (в туториале — TdChallengeObjectives); событие ETE_ObjectivesShown(20)
    // игра шлёт сама при её закрытии (TdUIScene_ChallengeObjectives.OnCloseScene), поэтому прямой TutorialEvent(20) не нужен. Закрывать — кнопкой B/«назад» геймпада.
    // Активные UI-сцены игры: PlayerController.Player(LocalPlayer).ViewportClient.UIController.SceneClient.ActiveScenes (как в TdHUD.OpenInGameMenu)
    bool ActiveScenes(EngineLink& eng, std::vector<uint32_t>& out) {
        auto& rf = eng.refl(); const uint32_t ctrl = eng.ctrl(); if (!ctrl) return false;
        const int oPl = rf.PropOffset(rf.FindClass("PlayerController"), "Player"), oVC = rf.PropOffset(rf.FindClass("LocalPlayer"), "ViewportClient"), oUI = rf.PropOffset(rf.FindClass("GameViewportClient"), "UIController"),
                  oSC = rf.PropOffset(rf.FindClass("UIInteraction"), "SceneClient"), oAS0 = rf.PropOffset(rf.FindClass("GameUISceneClient"), "ActiveScenes"), oAS = oAS0 >= 0 ? oAS0 : rf.PropOffset(rf.FindClass("UISceneClient"), "ActiveScenes");
        { static bool lg = false; if (!lg) { lg = true; MevrGameLog("[puppet] ActiveScenes: Player@%d ViewportClient@%d UIController@%d SceneClient@%d ActiveScenes@%d", oPl, oVC, oUI, oSC, oAS); } }
        if (oPl < 0 || oVC < 0 || oUI < 0 || oSC < 0 || oAS < 0) return false;
        uint32_t pl = 0, vc = 0, ui = 0, sc = 0, dat = 0, num = 0;
        rf.U32(ctrl + oPl, &pl); if (pl) rf.U32(pl + oVC, &vc); if (vc) rf.U32(vc + oUI, &ui); if (ui) rf.U32(ui + oSC, &sc);
        { static int lg2 = 0; if (lg2++ < 3) MevrGameLog("[puppet] ActiveScenes: Player=%08x(%s) VC=%08x(%s) UI=%08x(%s) SC=%08x(%s)", (unsigned)pl, rf.ClassName(pl).c_str(), (unsigned)vc, rf.ClassName(vc).c_str(), (unsigned)ui, rf.ClassName(ui).c_str(), (unsigned)sc, rf.ClassName(sc).c_str()); }
        if (!pl || !vc || !ui || !sc) return false;
        rf.U32(sc + oAS, &dat); rf.U32(sc + oAS + 4, &num); if (num > 32) return false; if (!dat) return true;
        for (uint32_t i = 0; i < num; ++i) { uint32_t s = 0; if (rf.U32(dat + 4 * i, &s) && s) out.push_back(s); }
        return true;
    }
    mevr::NativeScene SceneKind(EngineLink& eng,uint32_t scene) {
        auto& rf=eng.refl();const auto pause=rf.FindClass("TdUIScene_Pause");
        return mevr::ClassifyNativeScene(rf.ClassName(scene),pause&&rf.IsA(rf.ClassOf(scene),pause));
    }
    static std::string rfSceneName(EngineLink& eng,uint32_t scene){return eng.refl().ClassName(scene);}
    template<typename Visit>
    static void ForNativeWidgetChildren(EngineLink& eng, uint32_t owner, Visit visit) {
        auto& rf = eng.refl();
        const auto cls = rf.ClassOf(owner);
        const auto prop = rf.FindProp(cls, "Children");
        const int offset = rf.PropOffset(cls, "Children");
        uint32_t data = 0, count = 0, capacity = 0;
        if (!prop || rf.ClassName(prop) != "ArrayProperty" || offset < 0 ||
            !rf.U32(owner + offset, &data) || !rf.U32(owner + offset + 4, &count) ||
            !rf.U32(owner + offset + 8, &capacity) || !data || count > capacity || count > 128) return;
        for (uint32_t i = 0; i < count; ++i) {
            uint32_t child = 0;
            if (rf.U32(data + i * 4, &child) && child) visit(child);
        }
    }
    // 25.11: рекурсивный обход дерева UIObject, аналог FindChild(true) в сценах (TdUIScene_MainMenu.uc
    // FindChild('GamepadButton', true), TdUIScene_PauseOptions.uc FindChild('GamepadSettingsButton', true)):
    // прежний фильтр брал только прямых детей панели — при вложенных кнопках video оставался нулём и
    // фильтр молча выходил (hmd-191424: при верном стеке сцен нет ни одной строки [native-settings]/caption=).
    // Спускаемся в каждого ребёнка UIScreenObject; бюджет списывается за КАЖДЫЙ посещённый объект, поэтому
    // ход по вложенным панелям действительно ограничен; глубина 4 дополнительно страхует.
    template<typename Visit>
    static void CollectNativeWidgets(EngineLink& eng, uint32_t owner, uint32_t screenClass,
                                     unsigned depth, unsigned& budget, Visit visit) {
        auto& rf = eng.refl();
        ForNativeWidgetChildren(eng, owner, [&](uint32_t child) {
            if (!budget) return;
            --budget;                       // бюджет за каждый посещённый объект, включая панели
            visit(child);
            if (depth < 4 && rf.IsA(rf.ClassOf(child), screenClass))
                CollectNativeWidgets(eng, child, screenClass, depth + 1, budget, visit);
        });
    }
    static uint32_t FindNativeOptionsPanel(EngineLink& eng, uint32_t owner, uint32_t panelClass,
                                            const char* name, unsigned depth, unsigned& budget) {
        // 26.11: спуск в любой UIScreenObject (корни сцен — UISafeRegionPanel, не UIPanel) —
        // mevr::FindNativePanelInTree, тест native_settings_panel_found_through_safe_region_containers.
        auto& rf = eng.refl();
        const uint32_t screenClass = rf.FindClass("UIScreenObject");
        mevr::NativeTreeAccess t;
        t.children = [&](uint32_t o) { std::vector<uint32_t> v; ForNativeWidgetChildren(eng, o, [&](uint32_t c) { v.push_back(c); }); return v; };
        t.name = [&](uint32_t o) { return rf.ObjName(o); };
        t.isPanel = [&](uint32_t o) { return rf.IsA(rf.ClassOf(o), panelClass); };
        t.isScreenObject = [&](uint32_t o) { return screenClass && rf.IsA(rf.ClassOf(o), screenClass); };
        return mevr::FindNativePanelInTree(t, owner, name, depth, budget);
    }
    void FilterNativeSettings(EngineLink& eng, uint32_t scene, const std::string& sceneClass) {
        const auto* layout = mevr::NativeSettingsForScene(sceneClass);
        if (!layout) return;
        auto& rf = eng.refl();
        const auto panelClass = rf.FindClass("UIPanel");
        const auto buttonClass = rf.FindClass("UILabelButton");
        const auto screenClass = rf.FindClass("UIScreenObject");
        if (!panelClass || !buttonClass || !screenClass) {
            // Тихий выход теперь виден: без этих классов обход дерева невозможен.
            static uint32_t loggedCls = 0;
            if (loggedCls != scene) { loggedCls = scene;
                MevrGameLog("[vr-entry] probe scene=%s классы не найдены: UIPanel=%08X UILabelButton=%08X UIScreenObject=%08X",
                            sceneClass.c_str(), panelClass, buttonClass, screenClass); }
            return;
        }
        unsigned childBudget = 256;
        const uint32_t panel = FindNativeOptionsPanel(eng, scene, panelClass, layout->panel, 4, childBudget);
        // Рекурсивный сбор (см. CollectNativeWidgets) + одноразовый на сцену probe: где живой маршрут
        // молчит — классы, панель, список найденных кнопок. Диагноз тишины hmd-191424.
        std::vector<uint32_t> buttons;
        { unsigned budget = 128; CollectNativeWidgets(eng, panel ? panel : scene, screenClass, 0, budget, [&](uint32_t b) { buttons.push_back(b); }); }
        { static uint32_t logged = 0;
          if (logged != scene) { logged = scene;
              std::string names;
              for (const uint32_t b : buttons) { names += rf.ObjName(b); names += ' '; }
              MevrGameLog("[vr-entry] probe scene=%s панель=%s кнопок=%u [%s]", sceneClass.c_str(),
                          panel ? "ok" : "НЕ НАЙДЕНА", (unsigned)buttons.size(), names.c_str()); } }
        uint32_t video = 0, vrEntry = 0;
        std::vector<uint32_t> remove;
        for (const uint32_t child : buttons) {
            if (!rf.IsA(rf.ClassOf(child), buttonClass)) continue;
            const auto name = rf.ObjName(child);
            if (name == layout->video) video = child;
            switch (mevr::NativeSettingsRole(sceneClass, name)) {
                case mevr::NativeVrEntryRole::Hide: remove.push_back(child); break;
                case mevr::NativeVrEntryRole::VrEntry: vrEntry = child; break;
                case mevr::NativeVrEntryRole::Keep: break;
            }
        }
        if (!video) return;
        const std::string panelName = panel ? rf.ObjName(panel) : std::string("-");
        for (const auto widget : remove) {
            uint32_t address = 0, mask = 0, bits = 0;
            uint64_t enabled = 0, focused = 0;
            if (!rf.BoolLoc(widget, rf.ClassOf(widget), "bHidden", &address, &mask) || !rf.U32(address, &bits) ||
                !CallNamed(eng, widget, "IsEnabled", {}, &enabled) ||
                !CallNamed(eng, widget, "IsFocused", {}, &focused)) continue;
            const bool hidden = (bits & mask) != 0;
            if (hidden && !enabled && !focused) continue;
            // Keep a valid selection before removing a focused widget.
            if (focused) {
                uint64_t moved = 0;
                if (!CallNamed(eng, panel, "SetFocusToChild", {{"ChildToFocus", video, 4}}, &moved) || !moved) continue;
            }
            if (enabled && (!CallNamed(eng, widget, "SetEnabled", {{"bEnabled", 0, 4}}) ||
                !CallNamed(eng, widget, "IsEnabled", {}, &enabled) || enabled)) continue;
            if (!hidden && !CallNamed(eng, widget, "SetVisibility", {{"bIsVisible", 0, 4}})) continue;
            if (rf.U32(address, &bits) && (bits & mask) &&
                CallNamed(eng, widget, "IsEnabled", {}, &enabled) && !enabled)
                MevrGameLog("[native-settings] scene=%s panel=%s hidden=%s", sceneClass.c_str(), panelName.c_str(), rf.ObjName(widget).c_str());
        }
        // T-829798AE + предложение пользователя (20:19 00:34): «одну не убирать, а у неё текст поменять».
        // Кнопка VR — геймпад-кнопка («Gamepad Setup»): её нативный клик ОБЕИХ панелей ведёт ровно в
        // TdUIScene_ControlsSettings (MainMenu.OnGamepadSettings / PauseOptions.OnOpenGamepadSettings;
        // проверено живым логом 19:01 — [vr-entry] click), в отличие от Controls-кнопки, которая на ПК
        // открывает TdKeyMappings (MainMenu.uc:679, не-консольная ветка). Видимость НЕ зависит от
        // SetDataStoreBinding: без применившейся подписи кнопка остаётся видимой с прежним текстом
        // «Gamepad Setup» (хуже было бы отсутствие VR-пункта — именно это увидел пользователь 20:19).
        // Подпись ретраится раз в 2 с; нативные колбэки (UpdateGamepadSettingVis) могут вернуть скрытие —
        // цикл 250 мс возвращает. Единый источник подписи — kVrEntryCaption.
        if (vrEntry) {
            const uint64_t now = GetTickCount64();
            uint32_t address = 0, mask = 0, bits = 0;
            uint64_t enabled = 0;
            const bool haveHidden = rf.BoolLoc(vrEntry, rf.ClassOf(vrEntry), "bHidden", &address, &mask) && rf.U32(address, &bits);
            const bool hidden = haveHidden && (bits & mask) != 0;
            if (!CallNamed(eng, vrEntry, "IsEnabled", {}, &enabled)) return;
            static uint32_t captionObj = 0, logObj = 0; static bool captionOk = false; static uint64_t lastFail = 0;
            if (captionObj != vrEntry) { captionObj = vrEntry; logObj = 0; captionOk = false; lastFail = 0; }
            if (!captionOk && now - lastFail >= 2000) {
                lastFail = now;
                captionOk = CallNamedWide(eng, vrEntry, "SetDataStoreBinding", mevr::kDataStoreBindingParam, mevr::kVrEntryCaption);
                if (captionOk || logObj != vrEntry) {
                    logObj = vrEntry;
                    MevrGameLog("[vr-entry] scene=%s button=%s %s",
                                sceneClass.c_str(), rf.ObjName(vrEntry).c_str(),
                                captionOk ? "caption=VR Settings (SetDataStoreBinding)"
                                          : "SetDataStoreBinding недоступен — кнопка остаётся видимой (клик ведёт в VR-настройки)");
                }
            }
            bool changed = false;
            if (hidden && CallNamed(eng, vrEntry, "SetVisibility", {{"bIsVisible", 1, 4}})) changed = true;
            if (!enabled && CallNamed(eng, vrEntry, "SetEnabled", {{"bEnabled", 1, 4}})) changed = true;
            if (changed)
                MevrGameLog("[vr-entry] scene=%s button=%s shown (hidden=%d enabled=%d captionOk=%d)",
                            sceneClass.c_str(), rf.ObjName(vrEntry).c_str(), (int)hidden, (int)(enabled != 0), (int)captionOk);
        }
    }
    // Текст флаг-файла %LOCALAPPDATA%\MeVR\<rel> (пусто, если файла нет)
    static std::string ReadFlagText(const wchar_t* rel, size_t maxBytes = 4096) {
        wchar_t p[MAX_PATH]; if (!GetEnvironmentVariableW(L"LOCALAPPDATA", p, MAX_PATH)) return {};
        wcscat_s(p, rel); FILE* f = nullptr; if (_wfopen_s(&f, p, L"rb") != 0 || !f) return {};
        std::string s; char b[512]; size_t n;
        while (s.size() < maxBytes && (n = fread(b, 1, std::min(sizeof b, maxBytes - s.size()), f)) > 0)
            s.append(b, n);
        fclose(f); return s;
    }
    // Штатный слайдер: SetValue(NewValue) (UE3 UISlider), при отказе — запись SliderValue.CurrentValue; проверка чтением.
    bool SetNativeSlider(EngineLink& eng, uint32_t slider, float want) {
        auto& rf = eng.refl();
        const int o = slider ? rf.PropOffset(rf.ClassOf(slider), "SliderValue") : -1;
        if (o < 0) return false;
        uint32_t bits = 0; std::memcpy(&bits, &want, 4);
        if (!CallNamed(eng, slider, "SetValue", {{"NewValue", bits, 4}})) eng.mem().Write(slider + o, &want, 4);
        float cur = 0;
        return rf.ReadBytes(slider + o, &cur, 4) && std::fabs(cur - want) < 1e-3f;
    }
    // Штатное сохранение профиля на диск: UIDataStore_OnlinePlayerData.SaveProfileData() (как OptionMenu.uc:234-239)
    bool SaveNativeProfileData(EngineLink& eng) {
        auto& rf = eng.refl();
        const uint32_t cls = rf.FindClass("UIDataStore_OnlinePlayerData");
        if (!cls) { MevrGameLog("[vr-settings] SaveProfileData: класс UIDataStore_OnlinePlayerData не найден"); return false; }
        uint32_t store = 0; int found = 0;
        for (uint32_t i = 0; i < rf.NumObjects(); ++i) {
            const uint32_t ob = rf.Obj(i); if (!ob) continue; const uint32_t c = rf.ClassOf(ob);
            if (!c || !rf.IsA(c, cls) || rf.ObjName(ob).rfind("Default__", 0) == 0) continue;
            ++found; if (!store) store = ob;
        }
        uint64_t ok = 0;
        const bool called = store && CallNamed(eng, store, "SaveProfileData", {}, &ok);
        MevrGameLog("[vr-settings] SaveProfileData: хранилищ=%d вызов=%d результат=%d", found, (int)called, (int)(ok != 0));
        return called && ok != 0;
    }
    // Нативный экран VR Settings на 4 штатных строках TdUIScene_ControlsSettings (core/native_vr_settings.hpp,
    // T-829798AE; решение пользователя 26.11 после плейтеста 20:46 — скрытых строк в SettingsPanel нет).
    // Сцена остаётся родной: навигация/фокус/Accept/Cancel/возврат — игровая UIScene. Строки переподписаны (их
    // дочерний TdUIFocusLabel), значения — наши ключи (kNativeVrRows), ControllerConfOption скрыт.
    // Отсечение записи в стоковый профиль — ДО любой смены значений (обоснование по UC — в native_vr_settings.hpp):
    // OptionObjects.Num=0, делегаты OnValueChanged строк = none, ButtonBar Reset выключен, X гасит хост (owns).
    // Значения: turn.* применяются немедленно (ApplyTurnProfile поверх vrTurnBase_), все — сигналом
    // \MeVR\nativevr.set; params_live.txt пишет ТОЛЬКО хост (menu_host.hpp, ParseNativeVrSignal).
    void RunNativeVrSettings(EngineLink& eng, uint32_t vrScene, bool msgBoxActive) {
        static mevr::NativeVrScreenProto proto;
        static uint32_t lastScene = 0, rows[mevr::kNativeVrRowCount] = {}, focusedRow = 0, descLabel = 0;
        static unsigned neutralized = 0;
        static bool choiceOk[mevr::kNativeVrRowCount] = {};   // физическая строка: список значений текущей страницы подменён и подтверждён чтением
        static int page = 0;                                  // 07.12: текущая страница-категория (core: kNativeVrPages)
        static float slotY[mevr::kNativeVrRowCount] = {}; static bool slotYOk = false;   // Y-места строк сверху вниз (замер на Setup)
        static uint32_t listStore = 0;
        static bool prepared = false, abandoned = false;   // abandoned: Setup неполный, сцена закрывается — строки не читаем
        auto& rf = eng.refl();
        const uint32_t panelClass = rf.FindClass("UIPanel");
        const uint32_t rowClass = rf.FindClass("UITdOptionButton"), sliderClass = rf.FindClass("UISlider");
        std::string inventory;
        const char* panelSrc = "-";
        uint32_t panel = 0;
        double values[mevr::kNativeVrValueCount] = {};
        for (int i = 0; i < mevr::kNativeVrValueCount; ++i) values[i] = mevr::NativeVrLiveValue(vrTurnBase_, mevr::kNativeVrRows[i]);
        // Слайдер: штатный диапазон UIRangeData {CurrentValue, MinValue, MaxValue, ...} свойства SliderValue
        auto sliderRange = [&](uint32_t s, float* cur, float* lo, float* hi, float* nudge) {
            const int o = s ? rf.PropOffset(rf.ClassOf(s), "SliderValue") : -1;
            float f[4] = {};   // UIRangeData: CurrentValue, MinValue, MaxValue, NudgeValue
            if (o < 0 || !rf.ReadBytes(s + o, f, sizeof f)) return false;
            *cur = f[0]; *lo = f[1]; *hi = f[2]; *nudge = f[3];
            return true;
        };
        // Пункт i читается только со своей физической строки и только если он на текущей странице (иначе — значение модели).
        auto readRowValue = [&](int i, double* out) {
            const auto& spec = mevr::kNativeVrRows[i];
            const int slot = mevr::NativeVrItemSlot(i);
            if (slot < 0 || mevr::NativeVrPageItem(page, slot) != i || !rows[slot] || !choiceOk[slot]) return false;
            if (spec.kind == mevr::NativeVrRowKind::Choice) {
                uint64_t idx = 0;
                if (!CallNamed(eng, rows[slot], "GetCurrentIndex", {}, &idx)) return false;
                *out = mevr::NativeVrFromChoiceIndex(spec, (int)(int32_t)idx);
                return true;
            }
            float cur = 0, lo = 0, hi = 0, nudge = 0;
            if (!sliderRange(rows[slot], &cur, &lo, &hi, &nudge)) return false;
            *out = mevr::NativeVrFromSlider(spec, cur, lo, hi);
            return true;
        };
        if (vrScene && lastScene != vrScene) {   // новый заход: всё по объектам этой сцены
            lastScene = vrScene; prepared = abandoned = false; neutralized = 0; focusedRow = 0; descLabel = 0;
            for (auto& r : rows) r = 0;
            for (auto& c : choiceOk) c = false;
            page = 0; slotYOk = false; listStore = 0;
        }
        if (vrScene) {
            // SettingsPanel — свойство сцены (TdUIScene_OptionMenu.uc:6), имя в дереве — запасной путь
            const int oSP = rf.PropOffset(rf.ClassOf(vrScene), mevr::NativeVrRow::kPanelProp);
            if (oSP >= 0 && rf.U32(vrScene + oSP, &panel) && panel && panelClass && rf.IsA(rf.ClassOf(panel), panelClass)) panelSrc = "prop";
            else panel = 0;
            if (!panel) {
                unsigned childBudget = 256;
                panel = panelClass ? FindNativeOptionsPanel(eng, vrScene, panelClass, mevr::NativeVrRow::kPanel, 4, childBudget) : 0;
                if (panel) panelSrc = "name";
            }
            if (panel && !prepared) {
                std::vector<mevr::NativeVrRowInfo> inv;
                ForNativeWidgetChildren(eng, panel, [&](uint32_t child) {
                    const bool isRow = rowClass && rf.IsA(rf.ClassOf(child), rowClass);
                    const bool isSlider = sliderClass && rf.IsA(rf.ClassOf(child), sliderClass);
                    if (!isRow && !isSlider) return;
                    const std::string name = rf.ObjName(child);
                    uint32_t address = 0, mask = 0, bits = 0;
                    const bool hidden = rf.BoolLoc(child, rf.ClassOf(child), "bHidden", &address, &mask) && rf.U32(address, &bits) && (bits & mask) != 0;
                    inv.push_back({name, isRow, hidden});
                    const int i = mevr::FindNativeVrRowSpec(name);
                    if (i >= 0 && (i == mevr::kNativeVrSlotSlider) == isSlider) rows[i] = child;
                });
                inventory = mevr::NativeVrRowInventory(inv);
                bool allRows = true;
                for (const auto r : rows) allRows = allRows && r != 0;
                if (allRows) {
                    // 1) снимок значений строк ДО любых действий (строки = профиль: InitWidgets -> BackupWidgetValues ->
                    //    RefreshSubscriberValue, OptionMenu.uc:51-80)
                    auto readStock = [&]() {
                        mevr::NativeVrStockSnapshot s; s.valid = true;
                        uint64_t idx = 0;
                        if (CallNamed(eng, rows[0], "GetCurrentIndex", {}, &idx)) s.vibration = (int)(int32_t)idx; else s.valid = false;
                        if (CallNamed(eng, rows[1], "GetCurrentIndex", {}, &idx)) s.invert = (int)(int32_t)idx; else s.valid = false;
                        if (CallNamed(eng, rows[3], "GetCurrentIndex", {}, &idx)) s.conf = (int)(int32_t)idx; else s.valid = false;
                        { float c = 0, lo = 0, hi = 0, n = 0; if (sliderRange(rows[2], &c, &lo, &hi, &n)) s.sensitivity = c; else s.valid = false; }
                        return s;
                    };
                    const mevr::NativeVrStockSnapshot snap = readStock();
                    // Эталон стокового профиля: файл \MeVR\stock_gamepad_ref.txt, иначе встроенный (21:38 до нашей записи)
                    static mevr::NativeVrStockSnapshot ref; static bool refLoaded = false;
                    if (!refLoaded) {
                        refLoaded = true;
                        const std::string text = ReadFlagText(L"\\MeVR\\stock_gamepad_ref.txt");
                        if (mevr::ParseNativeVrStockRef(text, ref)) {
                            MevrGameLog("[vr-settings] эталон стокового профиля из файла: V=%d I=%d C=%d S=%.4f", ref.vibration, ref.invert, ref.conf, ref.sensitivity);
                        } else {
                            ref = mevr::NativeVrStockBuiltinReference();
                            const bool w = WriteFlagFileAtomic(L"\\MeVR\\stock_gamepad_ref.txt", mevr::NativeVrStockRefText(ref).c_str());
                            MevrGameLog("[vr-settings] эталон стокового профиля встроенный (21:38, до записи): V=%d I=%d C=%d S=%.4f, файл записан=%d",
                                        ref.vibration, ref.invert, ref.conf, ref.sensitivity, (int)w);
                        }
                    }
                    // 2) OptionObjects.Num = 0: SaveWidgetValues/ResetWidgetValues/Accept/CancelChanges не видят строк
                    const int oOO = rf.PropOffset(rf.ClassOf(vrScene), "OptionObjects");
                    if (oOO >= 0) {
                        const uint32_t zero = 0; uint32_t num = 1;
                        eng.mem().Write(vrScene + oOO + 4, &zero, 4);
                        if (rf.U32(vrScene + oOO + 4, &num) && num == 0) neutralized |= (unsigned)mevr::NativeVrNeutralize::OptionObjects;
                    }
                    // 3) делегат OnValueChanged строк = none: ControlsSettings.OnOptionValueChanged не пишет ControllerConf
                    int delegatesOk = 0;
                    for (const auto r : rows) {
                        const uint32_t cls = rf.ClassOf(r);
                        const uint32_t prop = rf.FindProp(cls, "__OnValueChanged__Delegate");
                        const int off = rf.PropOffset(cls, "__OnValueChanged__Delegate");
                        uint32_t es = 0;
                        if (!prop || off < 0 || !rf.U32(prop + 0x48, &es) || es < 8 || es > 16) continue;
                        const unsigned char z[16] = {};
                        eng.mem().Write(r + off, z, es);
                        unsigned char back[16] = {1};
                        if (rf.ReadBytes(r + off, back, es) && std::memcmp(back, z, es) == 0) ++delegatesOk;
                    }
                    if (delegatesOk == mevr::kNativeVrRowCount) neutralized |= (unsigned)mevr::NativeVrNeutralize::Delegates;
                    // 4) Восстановление стокового профиля, если он отличается от эталона: строки ещё привязаны к
                    //    datastore — ставим эталонные значения строкам и публикуем их штатным SaveSubscriberValue
                    //    (тот же путь, что ControlsSettings.uc:155 / OptionMenu.uc:414), затем один SaveProfileData.
                    const bool spoiled = mevr::NativeVrStockNeedsRestore(ref, snap);
                    int restoredRows = -1; bool saved = false; mevr::NativeVrStockSnapshot after = snap;
                    if (spoiled && (neutralized & 3u) == 3u) {
                        restoredRows = 0;
                        const int idxs[4] = {ref.vibration, ref.invert, -1, ref.conf};
                        for (int i = 0; i < mevr::kNativeVrRowCount; ++i) {
                            bool ok = false;
                            if (i == 2) ok = SetNativeSlider(eng, rows[i], (float)ref.sensitivity);
                            else ok = CallNamed(eng, rows[i], "SetCurrentIndex", {{"NewIndex", (uint32_t)idxs[i], 4}});
                            uint64_t pub = 0;
                            if (ok && CallNamed(eng, rows[i], "SaveSubscriberValue", {{"BindingIndex", 0xFFFFFFFFu, 4}}, &pub)) ++restoredRows;
                        }
                        after = readStock();
                        if (restoredRows == mevr::kNativeVrRowCount && mevr::NativeVrStockUnchanged(ref, after)) saved = SaveNativeProfileData(eng);
                    }
                    // 5) отвязка всех 4 строк от datastore (ClearBoundDataStores, UITdOptionButton.uc:52): после неё
                    //    смена значений строк и закрытие сцены публиковать некуда (21:38 — причина порчи профиля)
                    int unbound = 0;
                    for (const auto r : rows) if (CallNamed(eng, r, "ClearBoundDataStores", {})) ++unbound;
                    if (unbound == mevr::kNativeVrRowCount) neutralized |= (unsigned)mevr::NativeVrNeutralize::Unbound;
                    // 5б) 27.11: свои списки значений строкам-переключателям. Только ПОСЛЕ отвязки от профиля: новая привязка —
                    //     к UIDataStore_TdStringList (в профиль ничего не публикует). Не удалось — строка остаётся на штатном
                    //     списке (0/1 = Off/On по индексу), а угол снапа (длинный список) скрывается.
                    if ((neutralized & (unsigned)mevr::NativeVrNeutralize::Unbound) != 0) {
                        listStore = FindStringListStore(eng);
                        std::string why = listStore ? "" : "хранилище UIDataStore_TdStringList не найдено";
                        choiceOk[mevr::kNativeVrSlotCategory] = listStore && RebindChoiceRow(eng, listStore, rows[mevr::kNativeVrSlotCategory], mevr::kNativeVrCategorySpec, &why);
                        MevrGameLog("[vr-settings] список категорий: %s", choiceOk[mevr::kNativeVrSlotCategory] ? "ok" : ("НЕТ(" + why + ")").c_str());
                    }
                    // 6) Reset в ButtonBar (индекс 2, OptionMenu.uc:120-130): DoReset пишет профиль мимо OptionObjects
                    const int oBB = rf.PropOffset(rf.ClassOf(vrScene), "ButtonBar");
                    uint32_t bar = 0;
                    if (oBB >= 0 && rf.U32(vrScene + oBB, &bar) && bar &&
                        CallNamed(eng, bar, "DisableButton", {{"ButtonIndex", 2, 4}, {"bDisable", 1, 4}}))
                        neutralized |= (unsigned)mevr::NativeVrNeutralize::ResetButton;
                    MevrGameLog("[vr-settings] stock-check: %s (эталон V=%d I=%d C=%d S=%.4f, при открытии V=%d I=%d C=%d S=%.4f)%s",
                                !spoiled ? "стоковый профиль НЕ изменился" : "СТОКОВЫЙ ПРОФИЛЬ ОТЛИЧАЛСЯ",
                                ref.vibration, ref.invert, ref.conf, ref.sensitivity, snap.vibration, snap.invert, snap.conf, snap.sensitivity,
                                spoiled ? "" : "");
                    if (spoiled)
                        MevrGameLog("[vr-settings] stock-restore: строк опубликовано=%d/4, после V=%d I=%d C=%d S=%.4f совпало=%d SaveProfileData=%d",
                                    restoredRows, after.vibration, after.invert, after.conf, after.sensitivity,
                                    (int)mevr::NativeVrStockUnchanged(ref, after), (int)saved);
                    MevrGameLog("[vr-settings] нейтрализация: OptionObjects=%d делегаты=%d/%d отвязка=%d/%d Reset=%d -> %s",
                                (int)((neutralized & 1u) != 0), delegatesOk, mevr::kNativeVrRowCount, unbound, mevr::kNativeVrRowCount,
                                (int)((neutralized & 4u) != 0),
                                mevr::NativeVrNeutralizedEnough(neutralized) ? "ok" : "НЕДОСТАТОЧНО (экран не открываем)");
                }
                prepared = true;
            }
            if (prepared && !abandoned && mevr::NativeVrNeutralizedEnough(neutralized) && proto.OwnsScene()) {
                for (int i = 0; i < mevr::kNativeVrValueCount; ++i) values[i] = proto.Values()[i];   // пункты других страниц — как были
                for (int i = 0; i < mevr::kNativeVrValueCount; ++i) { double v = 0; if (readRowValue(i, &v)) values[i] = v; }
            }
        }
        bool ready = prepared && mevr::NativeVrNeutralizedEnough(neutralized);
        for (const auto r : rows) ready = ready && r != 0;
        mevr::NativeVrScreenProto::Tick tick{vrScene != 0, msgBoxActive, ready, {}};
        for (int i = 0; i < mevr::kNativeVrValueCount; ++i) tick.values[i] = values[i];
        if (!vrScene) lastScene = 0;
        const auto act = proto.Step(tick);
        auto signal = [&](const double (&v)[mevr::kNativeVrValueCount]) {
            const std::string s = mevr::NativeVrSignal(v);
            if (core_) core_->ApplyTurnProfile(vrTurnBase_ + s);    // turn.* — сразу; прочее — после записи хоста (≤1 с)
            WriteFlagFileAtomic(L"\\MeVR\\nativevr.set", s.c_str());
            return s;
        };
        // Зависимые пункты (core: NativeVrRowEnabled): скорость — только при Smooth, угол — только при Snap
        auto applyEnabled = [&](double turnSmooth) {
            for (int slot = 0; slot < mevr::kNativeVrRowCount; ++slot) {
                const int item = mevr::NativeVrPageItem(page, slot);
                if (item < 0 || !choiceOk[slot]) continue;
                CallNamed(eng, rows[slot], "SetEnabled", {{"bEnabled", mevr::NativeVrRowEnabled(item, turnSmooth) ? 1u : 0u, 4}});
            }
        };
        // 07.12 страница-категория: строки перепривязываются под пункты страницы (подпись, список, значение), лишние скрываются,
        // Y-места раздаются по видимому порядку, навигация вверх/вниз — по нему же (по кругу). Возвращает число готовых строк.
        auto applyPage = [&](int pg, const double (&v)[mevr::kNativeVrValueCount]) {
            page = mevr::NativeVrClampPage(pg);
            const uint32_t focusLabelClass = rf.FindClass("TdUIFocusLabel"), labelClass = rf.FindClass("UILabel");
            auto caption = [&](uint32_t row, const wchar_t* text) {
                uint32_t label = 0;
                ForNativeWidgetChildren(eng, row, [&](uint32_t c) {
                    if (!label && ((focusLabelClass && rf.IsA(rf.ClassOf(c), focusLabelClass)) || (labelClass && rf.IsA(rf.ClassOf(c), labelClass)))) label = c;
                });
                return label && CallNamedWide(eng, label, "SetDataStoreBinding", mevr::kDataStoreBindingParam, text);
            };
            int nReady = 0, captions = 0; std::string why;
            for (int slot = 0; slot < mevr::kNativeVrRowCount; ++slot) {
                if (slot == mevr::kNativeVrSlotCategory) {
                    if (caption(rows[slot], mevr::kNativeVrCategorySpec.caption)) ++captions;
                    if (choiceOk[slot] && CallNamed(eng, rows[slot], "SetCurrentIndex", {{"NewIndex", (uint32_t)page, 4}})) ++nReady;
                    continue;
                }
                const int item = mevr::NativeVrPageItem(page, slot);
                choiceOk[slot] = false;
                if (item >= 0) {
                    const auto& spec = mevr::kNativeVrRows[item];
                    bool ok = false;
                    if (spec.kind == mevr::NativeVrRowKind::Choice) {
                        std::string w;
                        ok = listStore && RebindChoiceRow(eng, listStore, rows[slot], spec, &w) &&
                             CallNamed(eng, rows[slot], "SetCurrentIndex", {{"NewIndex", (uint32_t)mevr::NativeVrChoiceIndexOf(spec, v[item]), 4}});
                        if (!ok) why += std::string(spec.key) + ":" + (w.empty() ? "SetCurrentIndex" : w) + " ";
                    } else {
                        float cur = 0, lo = 0, hi = 0, nudge = 0;
                        ok = sliderRange(rows[slot], &cur, &lo, &hi, &nudge) && SetNativeSlider(eng, rows[slot], (float)mevr::NativeVrSliderSetPoint(spec, v[item], lo, hi, nudge));
                        if (!ok) why += std::string(spec.key) + ":slider ";
                    }
                    if (ok) {
                        choiceOk[slot] = true; ++nReady;
                        if (caption(rows[slot], spec.caption)) ++captions;
                        CallNamed(eng, rows[slot], "SetVisibility", {{"bIsVisible", 1, 4}});
                        CallNamed(eng, rows[slot], "SetEnabled", {{"bEnabled", 1, 4}});
                        continue;
                    }
                }
                CallNamed(eng, rows[slot], "SetEnabled", {{"bEnabled", 0, 4}});   // пусто на странице или не перепривязалась: строку не показываем и не читаем
                CallNamed(eng, rows[slot], "SetVisibility", {{"bIsVisible", 0, 4}});
            }
            int order[mevr::kNativeVrRowCount]; const int n = mevr::NativeVrVisibleOrder(page, order);
            int moved = 0, nav = 0;
            if (slotYOk) {   // видимые — на верхние места по порядку страницы, скрытые — на оставшиеся
                bool used[mevr::kNativeVrRowCount] = {}; int k = 0;
                auto place = [&](int slot) { uint32_t bits; std::memcpy(&bits, &slotY[k++], 4); used[slot] = true;
                    if (CallNamed(eng, rows[slot], "SetPosition", {{"NewValue", bits, 4}, {"Face", 1, 1}, {"InputType", 1, 1}})) ++moved; };
                for (int j = 0; j < n; ++j) place(order[j]);
                for (int slot = 0; slot < mevr::kNativeVrRowCount; ++slot) if (!used[slot]) place(slot);
            }
            for (int j = 0; j < n; ++j) {   // UIObject.SetForcedNavigationTarget(Face, NavTarget): 1 = UIFACE_Top, 3 = UIFACE_Bottom
                const int sl = order[j], up = mevr::NativeVrNavNeighbor(page, sl, false), dn = mevr::NativeVrNavNeighbor(page, sl, true);
                if (up >= 0 && CallNamed(eng, rows[sl], "SetForcedNavigationTarget", {{"Face", 1, 1}, {"NavTarget", rows[up], 4}})) ++nav;
                if (dn >= 0 && CallNamed(eng, rows[sl], "SetForcedNavigationTarget", {{"Face", 3, 1}, {"NavTarget", rows[dn], 4}})) ++nav;
            }
            const bool upd = CallNamed(eng, vrScene, "RequestSceneUpdate", {{"bDockingStackChanged", 1, 4}, {"bScenePositionsUpdated", 1, 4}, {"bNavLinksUpdated", 1, 4}, {"bWidgetStylesUpdated", 0, 4}});
            for (int r = 0; r < mevr::kNativeVrRowCount; ++r) CallNamed(eng, rows[r], "RefreshPosition", {});
            applyEnabled(v[0]);
            focusedRow = 0;   // описание перепишется на ближайшем такте
            MevrGameLog("[vr-settings] страница %d (%ls): строк готово=%d/%d подписи=%d места=%d/4 навигация=%d/%d пересчёт=%d%s%s", page,
                        mevr::kNativeVrPages[page].name, nReady, n, captions, moved, nav, 2 * n, (int)upd, why.empty() ? "" : " отказ: ", why.c_str());
            return nReady;
        };
        switch (act) {
        case mevr::NativeVrScreenProto::Act::Setup: {
            int set = 0, wantSet = 0;
            {   // 30.11 порядок строк (решение пользователя) -> 07.12 страницы: Y-места 4 строк (Position.Value[1], пиксели, EVALPOS_PixelOwner=1; Face TOP=1)
                // замеряются один раз за открытие и сортируются сверху вниз; applyPage раздаёт их по видимому порядку страницы
                // (Category сверху, затем пункты страницы, скрытые — вниз). Сортировка идемпотентна при повторном открытии.
                bool okRead = true;
                for (int i = 0; i < mevr::kNativeVrRowCount; ++i) {
                    const uint32_t rc = rf.ClassOf(rows[i]); const int oP = rc ? rf.PropOffset(rc, "Position") : -1;
                    if (!rows[i] || oP < 0 || !rf.ReadBytes(rows[i] + oP + 4, &slotY[i], 4) || !(slotY[i] > 0.f)) okRead = false;
                }
                if (okRead) std::sort(slotY, slotY + mevr::kNativeVrRowCount);
                slotYOk = okRead;
                if (!okRead) MevrGameLog("[native-vr-order] Position строк не прочитан, порядок не меняется");
            }
            {   int order[mevr::kNativeVrRowCount]; wantSet = mevr::NativeVrVisibleOrder(0, order); }
            set = choiceOk[mevr::kNativeVrSlotCategory] ? applyPage(0, proto.Values()) : 0;   // без списка категорий страницы не переключить
            if (std::getenv("MEVR_VRSETTINGS_INV")) LogVrSettingsInventory(eng, vrScene);   // 07.12: [vr-settings-inv] для будущей подложки, по умолчанию выкл.
            // Заголовок и картинка геймпада (ControlsSettings.uc:9-12): заголовок — VR Settings, панель геймпада прячем
            uint32_t obj = 0; int o = -1;
            const bool titleOk = (o = rf.PropOffset(rf.ClassOf(vrScene), "TitleLabel")) >= 0 && rf.U32(vrScene + o, &obj) && obj &&
                                 CallNamedWide(eng, obj, "SetDataStoreBinding", mevr::kDataStoreBindingParam, mevr::kNativeVrTitle);
            int hiddenPad = 0;
            for (const char* pn : {"ControllerPanel", "ControllerImage"})
                if ((o = rf.PropOffset(rf.ClassOf(vrScene), pn)) >= 0 && rf.U32(vrScene + o, &obj) && obj &&
                    CallNamed(eng, obj, "SetVisibility", {{"bIsVisible", 0, 4}})) ++hiddenPad;
            {   // свидетель для «большой картинки» (21:38): видимые UIImage сцены после скрытия панели геймпада
                const uint32_t imageClass = rf.FindClass("UIImage"), screenClass = rf.FindClass("UIScreenObject");
                std::string images; unsigned budget = 256;
                if (imageClass && screenClass)
                    CollectNativeWidgets(eng, vrScene, screenClass, 0, budget, [&](uint32_t w) {
                        if (!rf.IsA(rf.ClassOf(w), imageClass)) return;
                        uint32_t a = 0, m = 0, b = 0;
                        const bool h = rf.BoolLoc(w, rf.ClassOf(w), "bHidden", &a, &m) && rf.U32(a, &b) && (b & m) != 0;
                        images += rf.ObjName(w); images += h ? ":h " : ":v ";
                    });
                MevrGameLog("[vr-settings] панель геймпада скрыта=%d/2; картинки сцены=[%s]", hiddenPad, images.c_str());
            }
            {   // DescriptionLabel — по имени в дереве сцены (как FindChild('DescriptionLabel', true) в UC)
                mevr::NativeTreeAccess t;
                const uint32_t screenClass = rf.FindClass("UIScreenObject");
                t.children = [&](uint32_t x) { std::vector<uint32_t> v; ForNativeWidgetChildren(eng, x, [&](uint32_t c) { v.push_back(c); }); return v; };
                t.name = [&](uint32_t x) { return rf.ObjName(x); };
                t.isPanel = [](uint32_t) { return true; };
                t.isScreenObject = [&](uint32_t x) { return screenClass && rf.IsA(rf.ClassOf(x), screenClass); };
                unsigned budget = 256;
                descLabel = mevr::FindNativePanelInTree(t, vrScene, "DescriptionLabel", 6, budget);
            }
            uint64_t focused = 0;
            const bool focusOk = CallNamed(eng, panel, "SetFocusToChild", {{"ChildToFocus", rows[mevr::kNativeVrSlotCategory], 4}}, &focused) && focused != 0;
            applyEnabled(proto.Values()[0]);
            MevrGameLog("[vr-settings] setup: строки страницы=%d/%d (%s) заголовок=%d фокус=%d описание=%d панель=%s",
                        set, wantSet, mevr::NativeVrValuesText(proto.Values()).c_str(), (int)titleOk, (int)focusOk, (int)(descLabel != 0), panelSrc);
            if (set < wantSet) {
                // строки показывают стоковые значения, а не наши: следующий такт принял бы их за выбор игрока и
                // перезаписал наши ключи. Закрываем штатно, без сигнала (закрытие без бокса = Finished, не Mirror).
                abandoned = true;
                const bool closed = CallNamed(eng, vrScene, "OnCloseScene", {});
                MevrGameLog("[vr-settings] setup неполный (значения=%d/%d): сцена закрыта=%d, наши ключи не тронуты", set, wantSet, (int)closed);
            }
            break; }
        case mevr::NativeVrScreenProto::Act::Mirror: {
            const std::string s = signal(proto.Values());
            CallNamed(eng, vrScene, "OnChange", {});   // штатный bChanged=true: Accept (A/Enter) заработает
            applyEnabled(proto.Values()[0]);           // скорость — только для Smooth, угол — только для Snap
            MevrGameLog("[vr-settings] применено: %s, сигнал хосту записан", mevr::NativeVrValuesText(proto.Values()).c_str());
            break; }
        case mevr::NativeVrScreenProto::Act::Revert:
            signal(proto.Values());   // Values() уже откачены к открытию
            MevrGameLog("[vr-settings] отмена (WillNotSave): возврат %s, сигнал хосту записан", mevr::NativeVrValuesText(proto.Values()).c_str());
            break;
        case mevr::NativeVrScreenProto::Act::Finished:
            MevrGameLog("[vr-settings] закрытие сцены: значения остаются (%s)", mevr::NativeVrValuesText(proto.Values()).c_str());
            break;
        case mevr::NativeVrScreenProto::Act::Blocked: {
            // Тестовую плашку пользователь отверг (26.11): сцену закрываем штатно, хост-оверлей НЕ открываем.
            const bool closed = CallNamed(eng, vrScene, "OnCloseScene", {});
            MevrGameLog("[vr-settings] BLOCKED: строки/нейтрализация не готовы (нейтрализация=%u), OnCloseScene=%s, оверлей не открывается; панель=%s(%s) инвентарь=[%s]",
                        neutralized, closed ? "ok" : "НЕ ПРОШЁЛ", panel ? "ok" : "НЕ НАЙДЕНА", panelSrc, inventory.c_str());
            break; }
        default: break;
        }
        // 07.12 смена страницы: строка Category изменила индекс -> перепривязать строки (значения не меняются, сигнал не пишется).
        // Значения со строк на этом такте уже прочитаны по старой странице и учтены proto выше.
        if (vrScene && ready && proto.OwnsScene() && !abandoned && act != mevr::NativeVrScreenProto::Act::Setup && choiceOk[mevr::kNativeVrSlotCategory]) {
            uint64_t idx = 0;
            if (CallNamed(eng, rows[mevr::kNativeVrSlotCategory], "GetCurrentIndex", {}, &idx)) {
                const int want = mevr::NativeVrClampPage((int)(int32_t)idx);
                if (want != page) applyPage(want, proto.Values());
            }
        }
        // Описание под фокусом: штатный UpdateFocusLabelState пишет своё (ControlsSettings.uc:162-193; для InvertAxisOption — это строка
        // Category — стоковый текст инверсии при каждом входе фокуса) — перекрываем нашим текстом при смене фокуса, на строке Category
        // каждый такт (250 мс), на остальных раз в ~1 с.
        if (vrScene && ready && proto.OwnsScene() && descLabel) {
            static uint64_t lastDesc = 0;
            uint32_t now = 0; int nowSlot = -1;
            for (int i = 0; i < mevr::kNativeVrRowCount; ++i) { uint64_t f = 0; if (CallNamed(eng, rows[i], "IsFocused", {}, &f) && f) { now = rows[i]; nowSlot = i; } }
            const uint64_t t = GetTickCount64();
            if (now && (now != focusedRow || nowSlot == mevr::kNativeVrSlotCategory || t - lastDesc >= 1000)) {
                focusedRow = now; lastDesc = t;
                const int item = mevr::NativeVrPageItem(page, nowSlot);
                const wchar_t* hint = nowSlot == mevr::kNativeVrSlotCategory ? mevr::kNativeVrCategorySpec.hint : item >= 0 ? mevr::kNativeVrRows[item].hint : nullptr;
                if (hint) CallNamedWide(eng, descLabel, "SetDataStoreBinding", mevr::kDataStoreBindingParam, hint);
            }
        }
        // Reset (X) обезврежен, пока экран владеет сценой: флаг-файл для хоста — X не проходит в игру
        // (vpad/ViGEm), путь полностью обратим (флаг снят при выходе из сцены, ≤250 мс на стороне хоста).
        static bool ownsWritten = false;
        const bool owns = proto.OwnsScene();
        if (owns != ownsWritten) {
            if (owns) WriteFlagFileAtomic(L"\\MeVR\\nativevr.owns", "1");
            else DeleteFlagFile(L"\\MeVR\\nativevr.owns");
            ownsWritten = owns;
            MevrGameLog("[vr-settings] owns-флаг %s (Reset/X обезврежен, пока сцена открыта)", owns ? "выставлен" : "снят");
        }
    }
    // ---- 07.12 днём: VR Settings на сцене Video (core/native_vr_settings.hpp, «VR Settings на сцене видео-настроек») ----
    // Снимок списка UIDataStore_TdStringList.StringData[поле].Strings из памяти. EStringListData = 52 байта: Tag FName 8,
    // ColumnHeaderText FString 12, CurrentValue FString 12, DefaultValueIndex 4, Strings TArray<FString> 12, DataProvider 4.
    // Раскладка подтверждается сверкой длины со штатным Num(FieldName); иначе false — экран не открываем.
    bool SnapshotStringList(EngineLink& eng, uint32_t store, uint32_t nameIdx, std::vector<std::wstring>& out) {
        auto& rf = eng.refl(); out.clear();
        const int off = rf.PropOffset(rf.ClassOf(store), "StringData"); if (off < 0 || !nameIdx) return false;
        uint32_t arr[3] = {}; if (!rf.ReadBytes(store + off, arr, 12) || !arr[0] || arr[1] == 0 || arr[1] > 64) return false;
        for (uint32_t i = 0; i < arr[1]; ++i) {
            const uint32_t e = arr[0] + i * 52; uint32_t tag[2] = {};
            if (!rf.ReadBytes(e, tag, 8)) return false;
            if (tag[0] != nameIdx || tag[1] != 0) continue;
            uint32_t st[3] = {}; if (!rf.ReadBytes(e + 36, st, 12) || st[1] > 64 || (st[1] && !st[0])) return false;
            for (uint32_t k = 0; k < st[1]; ++k) {
                uint32_t fs[3] = {}; if (!rf.ReadBytes(st[0] + k * 12, fs, 12) || !fs[0] || fs[1] == 0 || fs[1] > 128) return false;
                std::wstring w(fs[1] - 1, L'\0'); if (fs[1] > 1 && !rf.ReadBytes(fs[0], w.data(), (fs[1] - 1) * 2)) return false;
                out.push_back(w);
            }
            uint64_t num = 0;
            return CallNamed(eng, store, "Num", {{"FieldName", nameIdx, 8}}, &num) && (uint32_t)num == st[1];
        }
        return false;
    }
    bool RestoreStringList(EngineLink& eng, uint32_t store, uint32_t nameIdx, const std::vector<std::wstring>& v, int curIdx) {
        if (!CallNamed(eng, store, "Empty", {{"FieldName", nameIdx, 8}})) return false;
        for (const auto& w : v) if (!CallNameStr(eng, store, "AddStr", "FieldName", nameIdx, "NewString", w.c_str())) return false;
        if (curIdx >= 0) CallNamed(eng, store, "SetCurrentValueIndex", {{"FieldName", nameIdx, 8}, {"NewValueIndex", (uint32_t)curIdx, 4}});
        uint64_t num = 0;
        return CallNamed(eng, store, "Num", {{"FieldName", nameIdx, 8}}, &num) && (size_t)num == v.size();
    }
    // Экран: scene — наша сцена TdUIScene_VideoSettingsPC (открыта кнопкой VR Settings), 0 — закрыта.
    void RunNativeVrVideo(EngineLink& eng, uint32_t scene, bool msgBoxActive, uint32_t msgBoxScene = 0) {
        static uint32_t resetBox = 0;   // 08.12: окно подтверждения Reset, перехваченное нашей кнопкой Defaults
        static mevr::NativeVrScreenProto proto;
        static uint32_t lastScene = 0, store = 0, descLabel = 0, focused = 0, rowOf[mevr::kNativeVrValueCount] = {}; static uint32_t firstRow = 0, focusPanel = 0; static int focusTries = 0; static uint64_t focusT0 = 0;
        static std::vector<uint32_t> allRows; static std::vector<float> allY;
        static bool prepared = false, abandoned = false, ok[mevr::kNativeVrValueCount] = {};
        struct Snap { const char* tag; uint32_t idx; std::vector<std::wstring> strings; int cur; };
        static std::vector<Snap> snaps; static bool snapsDirty = false;
        auto& rf = eng.refl();
        auto restoreLists = [&](const char* why) {
            if (!snapsDirty || !store) return;
            int good = 0; for (const auto& sn : snaps) if (RestoreStringList(eng, store, sn.idx, sn.strings, sn.cur)) ++good;
            MevrGameLog("[vr-video] списки Video возвращены %d/%d (%s)", good, (int)snaps.size(), why);
            snapsDirty = false;
        };
        if (scene && lastScene != scene) {
            lastScene = scene; prepared = abandoned = false; descLabel = focused = 0;
            for (auto& r : rowOf) r = 0;
            for (auto& o : ok) o = false;
            allRows.clear(); allY.clear();
        }
        double values[mevr::kNativeVrValueCount] = {};
        for (int i = 0; i < mevr::kNativeVrValueCount; ++i) values[i] = mevr::NativeVrLiveValue(vrTurnBase_, mevr::kNativeVrRows[i]);
        auto sliderRange = [&](uint32_t s, float* cur, float* lo, float* hi, float* nudge) {
            const int o = s ? rf.PropOffset(rf.ClassOf(s), "SliderValue") : -1; float f[4] = {};
            if (o < 0 || !rf.ReadBytes(s + o, f, sizeof f)) return false;
            *cur = f[0]; *lo = f[1]; *hi = f[2]; *nudge = f[3]; return true;
        };
        // bChanged = false каждый такт: Accept (A/Enter) и Save не запустят ApplyVideoSettings по нашим спискам (OptionMenu.uc:357)
        auto lockAccept = [&]() {
            uint32_t a = 0, m = 0, b = 0;
            if (rf.BoolLoc(scene, rf.ClassOf(scene), "bChanged", &a, &m) && rf.U32(a, &b) && (b & m)) { b &= ~m; eng.mem().Write(a, &b, 4); }
        };
        if (scene && !prepared) {
            prepared = true;
            const uint32_t panelClass = rf.FindClass("UIPanel"), rowClass = rf.FindClass("UITdOptionButton"), sliderClass = rf.FindClass("UISlider");
            uint32_t panel = 0; const int oSP = rf.PropOffset(rf.ClassOf(scene), "SettingsPanel");
            if (!(oSP >= 0 && rf.U32(scene + oSP, &panel) && panel && panelClass && rf.IsA(rf.ClassOf(panel), panelClass))) panel = 0;
            std::vector<std::pair<float, uint32_t>> buttons, sliders; std::string inv;
            if (panel) ForNativeWidgetChildren(eng, panel, [&](uint32_t c) {
                const bool isB = rowClass && rf.IsA(rf.ClassOf(c), rowClass), isS = sliderClass && rf.IsA(rf.ClassOf(c), sliderClass);
                if (!isB && !isS) return;
                float y = 0; const int oP = rf.PropOffset(rf.ClassOf(c), "Position"); if (oP >= 0) rf.ReadBytes(c + oP + 4, &y, 4);
                (isB ? buttons : sliders).push_back({y, c}); allRows.push_back(c); allY.push_back(y);
                char yb[24]; std::snprintf(yb, sizeof yb, "@%.3f ", y); inv += rf.ObjName(c); inv += isB ? ":o" : ":s"; inv += yb;
            });
            std::sort(buttons.begin(), buttons.end()); std::sort(sliders.begin(), sliders.end()); std::sort(allY.begin(), allY.end());
            // нейтрализация: OptionObjects.Num=0, делегаты OnValueChanged=none, отвязка от datastore, Save/Defaults выключены, bChanged=false
            int deleg = 0, unbound = 0; bool oo = false, bar = false;
            const int oOO = rf.PropOffset(rf.ClassOf(scene), "OptionObjects");
            if (oOO >= 0) { const uint32_t z = 0; uint32_t n = 1; eng.mem().Write(scene + oOO + 4, &z, 4); oo = rf.U32(scene + oOO + 4, &n) && n == 0; }
            for (const auto r : allRows) {
                const uint32_t cls = rf.ClassOf(r); const uint32_t prop = rf.FindProp(cls, "__OnValueChanged__Delegate");
                const int off = rf.PropOffset(cls, "__OnValueChanged__Delegate"); uint32_t es = 0;
                if (prop && off >= 0 && rf.U32(prop + 0x48, &es) && es >= 8 && es <= 16) {
                    const unsigned char z[16] = {}; eng.mem().Write(r + off, z, es);
                    unsigned char back[16] = {1}; if (rf.ReadBytes(r + off, back, es) && std::memcmp(back, z, es) == 0) ++deleg;
                }
                if (CallNamed(eng, r, "ClearBoundDataStores", {})) ++unbound;
            }
            {   const int oBB = rf.PropOffset(rf.ClassOf(scene), "ButtonBar"); uint32_t bb = 0;
                // 08.12: Defaults (индекс 2) оставлен в главном меню — его окно подтверждения перехватываем и ставим умолчания пользователя
                // (штатный DoReset сбросил бы видео); в паузе штатный OnReset сцены Video ничего не делает — там кнопка выключена.
                // Cancel (индекс 0) подписан Back: изменения применяются сразу, отменять нечего.
                const bool menuMap = g_menuMap.load();
                if (oBB >= 0 && rf.U32(scene + oBB, &bb) && bb) {
                    bar = CallNamed(eng, bb, "DisableButton", {{"ButtonIndex", 1, 4}, {"bDisable", 1, 4}}) &&
                          (menuMap || CallNamed(eng, bb, "DisableButton", {{"ButtonIndex", 2, 4}, {"bDisable", 1, 4}}));
                    const int oBtns = rf.PropOffset(rf.ClassOf(bb), "Buttons"); uint32_t b0 = 0;
                    const bool back = oBtns >= 0 && rf.U32(bb + oBtns, &b0) && b0 && CallNamedWide(eng, b0, "SetDataStoreBinding", mevr::kDataStoreBindingParam, mevr::kNativeVrBackMarkup);
                    MevrGameLog("[vr-video] кнопки: Back=%d Defaults=%s", (int)back, menuMap ? "вкл (наш сброс)" : "выкл (пауза)");
                } }
            lockAccept();
            const int nRows = (int)allRows.size();
            const bool neutral = oo && bar && deleg == nRows && unbound == nRows && buttons.size() >= 6 && !sliders.empty();
            // снимок списков ДО подмены
            store = FindStringListStore(eng); snaps.clear(); int snapOk = 0;
            for (int i = 0; i < mevr::kNativeVrValueCount; ++i) {
                const char* t = mevr::NativeVrVideoList(i); if (!t) continue;
                const char* names[1] = {t}; uint32_t idx[1] = {}; rf.FindNameIndices(names, idx, 1);
                Snap sn{t, idx[0], {}, -1}; uint64_t cur = 0;
                if (store && idx[0] && SnapshotStringList(eng, store, idx[0], sn.strings)) {
                    ++snapOk;
                    if (CallNamed(eng, store, "GetCurrentValueIndex", {{"FieldName", idx[0], 8}}, &cur)) sn.cur = (int)(int32_t)cur;
                }
                snaps.push_back(sn);
            }
            const bool snapsAll = snapOk == (int)snaps.size() && snapOk > 0;
            int ready = 0, want = 0, captions = 0, moved = 0, nav = 0; bool titleOk = false; int minMax = 0; float firstPad = -1.f; bool firstPadOk = false; std::string why;
            if (neutral && snapsAll) {
                snapsDirty = true;
                const uint32_t focusLabelClass = rf.FindClass("TdUIFocusLabel"), labelClass = rf.FindClass("UILabel");
                auto caption = [&](uint32_t row, const wchar_t* text) {
                    uint32_t label = 0;
                    ForNativeWidgetChildren(eng, row, [&](uint32_t c) {
                        if (!label && ((focusLabelClass && rf.IsA(rf.ClassOf(c), focusLabelClass)) || (labelClass && rf.IsA(rf.ClassOf(c), labelClass)))) label = c; });
                    return label && CallNamedWide(eng, label, "SetDataStoreBinding", mevr::kDataStoreBindingParam, text);
                };
                size_t nb = 0, ns = sliders.size() >= 2 ? 1 : 0; std::vector<uint32_t> visible;   // верхний слайдер (Brightness) — скрытый якорь стыковки
                for (int k = 0; k < mevr::kNativeVrValueCount; ++k) {
                    const int it = mevr::kNativeVrVideoOrder[k]; const auto& spec = mevr::kNativeVrRows[it]; ++want;
                    uint32_t row = 0; bool good = false;
                    if (spec.kind == mevr::NativeVrRowKind::Slider) {
                        if (ns < sliders.size()) row = sliders[ns++].second;
                        float c = 0, lo = 0, hi = 0, nu = 0;
                        good = row && sliderRange(row, &c, &lo, &hi, &nu) && SetNativeSlider(eng, row, (float)mevr::NativeVrSliderSetPoint(spec, values[it], lo, hi, nu));
                        if (!good) why += std::string(spec.key) + ":slider ";
                    } else {
                        if (nb < buttons.size()) row = buttons[nb++].second;
                        mevr::NativeVrRowSpec vs = spec; vs.listTag = mevr::NativeVrVideoList(it); vs.fillList = true; std::string w;
                        good = row && vs.listTag && RebindChoiceRow(eng, store, row, vs, &w) &&
                               CallNamed(eng, row, "SetCurrentIndex", {{"NewIndex", (uint32_t)mevr::NativeVrChoiceIndexOf(spec, values[it]), 4}});
                        if (!good) why += std::string(spec.key) + ":" + (w.empty() ? "SetCurrentIndex" : w) + " ";
                    }
                    if (!good) continue;
                    rowOf[it] = row; ok[it] = true; ++ready; visible.push_back(row);
                    if (caption(row, spec.caption)) ++captions;
                    CallNamed(eng, row, "SetVisibility", {{"bIsVisible", 1, 4}});
                    CallNamed(eng, row, "SetEnabled", {{"bEnabled", 1, 4}});
                }
                std::vector<uint32_t> hidden;
                for (const auto r : allRows) if (std::find(visible.begin(), visible.end(), r) == visible.end()) {
                    hidden.push_back(r);
                    CallNamed(eng, r, "SetEnabled", {{"bEnabled", 0, 4}});
                    CallNamed(eng, r, "SetVisibility", {{"bIsVisible", 0, 4}});
                }
                // 07.12 проба: строки Video пристыкованы друг к другу (SetPosition не меняет картинку, лог [vr-video] 88.078) — скрытая строка
                // держала пустое место. Строку под скрытой пристыковываем верхом к низу ближайшей видимой строки выше (UIFACE Top=1, Bottom=3).
                // Порядок пунктов задаём цепочкой стыковки: верхняя строка (Brightness) скрыта и служит якорем, первая видимая строка
                // встаёт на её верх, каждая следующая — верхом к низу предыдущей (UIFACE Top=1, Bottom=3). Обработка по порядку показа
                // не даёт циклов: строка стыкуется только к уже обработанной. Имя параметра цели в ME не подтверждено — пробуем оба.
                // 08.12 журнал DockTargets: Brightness.Top -> MinLabel, MinLabel.Top/Bottom -> SettingsPanel.Top (отступ 0/25), MaxLabel -> MinLabel.
                // Первая видимая строка стыкуется прямо к верху панели (не к Brightness), иначе перенос MIN/MAX к ползунку замыкает цикл
                // MinLabel -> ползунок -> ... -> Brightness -> MinLabel (падение 0x008238c6 07.12).
                {   uint32_t panelTop = 0;
                    if (sliders.size() >= 2) { const int oD = rf.PropOffset(rf.ClassOf(sliders[0].second), "DockTargets"); if (oD >= 0) rf.U32(sliders[0].second + oD + 4, &panelTop); }
                    // Отступ первой строки = прежнее расстояние верха Brightness от верха панели (RenderBounds, пиксели, до перестыковки).
                    float padTop = -1.f;
                    if (panelTop) { const int oR = rf.PropOffset(rf.ClassOf(sliders[0].second), "RenderBounds"), oRp = rf.PropOffset(rf.ClassOf(panelTop), "RenderBounds");
                        float yb = 0, yp = 0; if (oR >= 0 && oRp >= 0 && rf.ReadBytes(sliders[0].second + oR + 4, &yb, 4) && rf.ReadBytes(panelTop + oRp + 4, &yp, 4)) padTop = yb - yp; }
                    firstPad = padTop;
                    uint32_t prev = panelTop; unsigned char prevFace = 1;
                    auto dock = [&](uint32_t row, uint32_t target, unsigned char face) {
                        uint64_t r = 0;
                        if (CallNamed(eng, row, "SetDockTarget", {{"SourceFace", 1, 1}, {"Target", target, 4}, {"TargetFace", face, 1}}, &r)) return r != 0;
                        r = 0; return CallNamed(eng, row, "SetDockTarget", {{"SourceFace", 1, 1}, {"DockTarget", target, 4}, {"TargetFace", face, 1}}, &r) && r != 0;
                    };
                    for (const auto row : visible) {
                        if (prev == panelTop && panelTop && padTop >= 0.f && padTop < 400.f) {
                            uint32_t pv = 0; std::memcpy(&pv, &padTop, 4);
                            if (CallNamed(eng, row, "SetDockParameters", {{"SourceFace", 1, 1}, {"Target", panelTop, 4}, {"TargetFace", 1, 1}, {"PaddingValue", pv, 4}})) { ++moved; firstPadOk = true; prev = row; prevFace = 3; continue; }
                        }
                        if (prev && dock(row, prev, prevFace)) ++moved;
                        prev = row; prevFace = 3;
                    }
                }
                const size_t n = visible.size();
                for (size_t j = 0; j < n; ++j) {
                    if (CallNamed(eng, visible[j], "SetForcedNavigationTarget", {{"Face", 1, 1}, {"NavTarget", visible[(j + n - 1) % n], 4}})) ++nav;
                    if (CallNamed(eng, visible[j], "SetForcedNavigationTarget", {{"Face", 3, 1}, {"NavTarget", visible[(j + 1) % n], 4}})) ++nav;
                }
                CallNamed(eng, scene, "RequestSceneUpdate", {{"bDockingStackChanged", 1, 4}, {"bPositionsChanged", 1, 4}, {"bNavLinksOutdated", 1, 4}, {"bWidgetStylesChanged", 0, 4}});
                for (const auto r : allRows) CallNamed(eng, r, "RefreshPosition", {});
                {   mevr::NativeTreeAccess t; const uint32_t screenClass = rf.FindClass("UIScreenObject");
                    t.children = [&](uint32_t x) { std::vector<uint32_t> v; ForNativeWidgetChildren(eng, x, [&](uint32_t c) { v.push_back(c); }); return v; };
                    t.name = [&](uint32_t x) { return rf.ObjName(x); };
                    t.isPanel = [](uint32_t) { return true; };
                    t.isScreenObject = [&](uint32_t x) { return screenClass && rf.IsA(rf.ClassOf(x), screenClass); };
                    unsigned budget = 256; descLabel = mevr::FindNativePanelInTree(t, scene, "DescriptionLabel", 6, budget);
                    budget = 256; const uint32_t title = mevr::FindNativePanelInTree(t, scene, "TitleLabel", 6, budget);   // у сцены Video это ребёнок, не свойство
                        titleOk = title && CallNamedWide(eng, title, "SetDataStoreBinding", mevr::kDataStoreBindingParam, mevr::kNativeVrTitle);
                    // MIN/MAX пристыкованы к верхнему слайдеру (теперь скрытый якорь) — переносим к видимому слайдеру пункта скорости.
                    const uint32_t sl = ok[2] ? rowOf[2] : 0;
                    // 07.12 проба: стыковка MIN/MAX к ползунку уронила игру (0x008238c6) — вероятно цикл стыковки (ползунок стыкуется к подписям).
                    // Журнал целей стыковки (DockTargets: 4 цели после OwnerWidget) — только с MEVR_VRSETTINGS_INV.
                    auto dumpDock = [&](uint32_t w, const char* nm) {
                        const int oD = w ? rf.PropOffset(rf.ClassOf(w), "DockTargets") : -1; if (oD < 0) return;
                        uint32_t d[12] = {}; rf.ReadBytes(w + oD, d, sizeof d); std::string s;
                        for (int q = 0; q < 12; ++q) { char tmp[96]; const std::string on = (d[q] > 0x10000 && q >= 1 && q <= 4) ? rf.ObjName(d[q]) : std::string();
                            std::snprintf(tmp, sizeof tmp, " %08X%s%s", d[q], on.empty() ? "" : "=", on.c_str()); s += tmp; }
                        MevrGameLog("[vr-video] dock %s(%s):%s", nm, rf.ObjName(w).c_str(), s.c_str());
                    };
                    if (std::getenv("MEVR_VRSETTINGS_INV")) {
                        for (const auto& sv : sliders) dumpDock(sv.second, "slider");
                        for (const char* nm : {"MinLabel", "MaxLabel"}) { budget = 256; dumpDock(mevr::FindNativePanelInTree(t, scene, nm, 6, budget), nm); } }
                    // MinLabel: верх и низ — к верху видимого ползунка (отступы 0/25 сохраняются); MaxLabel сам следует за MinLabel.
                    {   budget = 256; const uint32_t lab = sl ? mevr::FindNativePanelInTree(t, scene, "MinLabel", 6, budget) : 0;
                        uint64_t r1 = 0, r2 = 0;
                        // Подпись на 12 px выше верха ползунка (высота 25 сохраняется), иначе линия ползунка перечёркивает MIN/MAX (снимок 08.12).
                        const float up = -12.f, dn = 13.f; uint32_t pu = 0, pd = 0; std::memcpy(&pu, &up, 4); std::memcpy(&pd, &dn, 4);
                        if (lab && CallNamed(eng, lab, "SetDockParameters", {{"SourceFace", 1, 1}, {"Target", sl, 4}, {"TargetFace", 1, 1}, {"PaddingValue", pu, 4}}) &&
                            CallNamed(eng, lab, "SetDockParameters", {{"SourceFace", 3, 1}, {"Target", sl, 4}, {"TargetFace", 1, 1}, {"PaddingValue", pd, 4}})) minMax = 1;
                        (void)r1; (void)r2;
                    }
                    if (std::getenv("MEVR_VRSETTINGS_INV")) { budget = 256; dumpDock(mevr::FindNativePanelInTree(t, scene, "MinLabel", 6, budget), "MinLabel-after"); } }
                if (!visible.empty() && panel) CallNamed(eng, panel, "SetFocusToChild", {{"ChildToFocus", visible[0], 4}});
                firstRow = visible.empty() ? 0 : visible[0]; focusTries = 0; focusT0 = GetTickCount64(); focusPanel = panel;
                if (std::getenv("MEVR_VRSETTINGS_INV")) LogVrSettingsInventory(eng, scene);
            }
            MevrGameLog("[vr-video] setup: строки=[%s] OptionObjects=%d делегаты=%d отвязка=%d/%d Save/Defaults=%d; списки снято=%d/%d; пунктов=%d/%d подписи=%d перестыковка=%d навигация=%d описание=%d заголовок=%d min/max=%d отступ=%.1f/%d%s%s",
                        inv.c_str(), (int)oo, deleg, unbound, nRows, (int)bar, snapOk, (int)snaps.size(), ready, want, captions, moved, nav, (int)(descLabel != 0), (int)titleOk, minMax, firstPad, (int)firstPadOk,
                        why.empty() ? "" : " отказ: ", why.c_str());
            if (!(neutral && snapsAll) || ready < want) {
                // 08.12: сбой больше не навсегда — прежний экран на Controls пользователь видел «старым меню»; следующий заход
                // снова пробует Video (после двух сбоев подряд — прежний экран, чтобы не зациклиться на закрытии).
                abandoned = true; restoreLists("setup неполный"); vrVideoFailed_ = ++vrVideoFailStreak_ >= 2;
                const bool closed = CallNamed(eng, scene, "OnCloseScene", {});
                MevrGameLog("[vr-video] экран не готов — сцена закрыта=%d, наши ключи и видео-настройки не тронуты", (int)closed);
            } else vrVideoFailStreak_ = 0;
        }
        const bool ready = scene && prepared && !abandoned;
        if (ready) {
            lockAccept();
            for (int i = 0; i < mevr::kNativeVrValueCount; ++i) {
                if (!ok[i] || !rowOf[i]) continue;
                const auto& spec = mevr::kNativeVrRows[i];
                if (spec.kind == mevr::NativeVrRowKind::Slider) {
                    float c = 0, lo = 0, hi = 0, nu = 0;
                    if (sliderRange(rowOf[i], &c, &lo, &hi, &nu)) values[i] = mevr::NativeVrFromSlider(spec, c, lo, hi);
                } else {
                    uint64_t idx = 0;
                    if (CallNamed(eng, rowOf[i], "GetCurrentIndex", {}, &idx)) values[i] = mevr::NativeVrFromChoiceIndex(spec, (int)(int32_t)idx);
                }
            }
        }
        if (ready && msgBoxScene && g_menuMap.load() && msgBoxScene != resetBox) {
            // 08.12 Defaults: на нашем экране окно сообщения появляется только от Reset (Accept заперт, bChanged=false — WillNotSave нет).
            // Сначала отвязываем OnSelection (подтверждение не дойдёт до DoReset), закрываем окно и ставим строкам умолчания пользователя;
            // следующий такт прочтёт их со строк и сохранит обычным Mirror.
            resetBox = msgBoxScene;
            const uint32_t mc = rf.ClassOf(msgBoxScene); const uint32_t prop = rf.FindProp(mc, "__OnSelection__Delegate");
            const int off = rf.PropOffset(mc, "__OnSelection__Delegate"); uint32_t es = 0; bool unhooked = false;
            if (prop && off >= 0 && rf.U32(prop + 0x48, &es) && es >= 8 && es <= 16) {
                const unsigned char z[16] = {}; eng.mem().Write(msgBoxScene + off, z, es);
                unsigned char back[16] = {1}; unhooked = rf.ReadBytes(msgBoxScene + off, back, es) && std::memcmp(back, z, es) == 0;
            }
            bool closed = false, set = true;
            if (unhooked) {
                closed = CallNamed(eng, msgBoxScene, "Close", {{"bOverrideTimeDelay", 1, 4}}) || CallNamed(eng, msgBoxScene, "OnCloseScene", {});
                for (int i = 0; i < mevr::kNativeVrValueCount; ++i) {
                    if (!ok[i] || !rowOf[i]) continue;
                    const auto& spec = mevr::kNativeVrRows[i]; const double d = mevr::kNativeVrUserDefaults[i];
                    if (spec.kind == mevr::NativeVrRowKind::Slider) { float c = 0, lo = 0, hi = 0, nu = 0;
                        set = sliderRange(rowOf[i], &c, &lo, &hi, &nu) && SetNativeSlider(eng, rowOf[i], (float)mevr::NativeVrSliderSetPoint(spec, d, lo, hi, nu)) && set; }
                    else set = CallNamed(eng, rowOf[i], "SetCurrentIndex", {{"NewIndex", (uint32_t)mevr::NativeVrChoiceIndexOf(spec, d), 4}}) && set;
                }
            }
            MevrGameLog("[vr-video] Defaults: окно отвязано=%d закрыто=%d строки=%d (умолчания пользователя)", (int)unhooked, (int)closed, (int)(unhooked && set));
        }
        if (!msgBoxScene) resetBox = 0;
        if (msgBoxScene && msgBoxScene == resetBox) msgBoxActive = false;   // наше окно Reset — не WillNotSave, отката на закрытии не будет
        mevr::NativeVrScreenProto::Tick tick{scene != 0 && !abandoned, msgBoxActive, ready, {}};
        for (int i = 0; i < mevr::kNativeVrValueCount; ++i) tick.values[i] = values[i];
        if (!scene) { lastScene = 0; restoreLists("сцена закрыта"); }
        const auto act = proto.Step(tick);
        auto applyEnabled = [&](double turnSmooth) {
            for (int i = 0; i < mevr::kNativeVrValueCount; ++i)
                if (ok[i] && rowOf[i]) CallNamed(eng, rowOf[i], "SetEnabled", {{"bEnabled", mevr::NativeVrRowEnabled(i, turnSmooth) ? 1u : 0u, 4}});
        };
        if (act == mevr::NativeVrScreenProto::Act::Setup) {
            applyEnabled(proto.Values()[0]);
            MevrGameLog("[vr-video] открыт: %s", mevr::NativeVrValuesText(proto.Values()).c_str());
        }
        if (act == mevr::NativeVrScreenProto::Act::Mirror || act == mevr::NativeVrScreenProto::Act::Revert) {
            const std::string s = mevr::NativeVrSignal(proto.Values());
            if (core_) core_->ApplyTurnProfile(vrTurnBase_ + s);   // turn.* — сразу; прочее — после записи хоста (≤1 с)
            WriteFlagFileAtomic(L"\\MeVR\\nativevr.set", s.c_str());
            applyEnabled(proto.Values()[0]);
            MevrGameLog("[vr-video] применено и сохранено: %s", mevr::NativeVrValuesText(proto.Values()).c_str());
        }
        if (act == mevr::NativeVrScreenProto::Act::Finished) MevrGameLog("[vr-video] закрыт: %s", mevr::NativeVrValuesText(proto.Values()).c_str());
        if (ready && descLabel) {   // описание пункта под фокусом: обработчик сцены пишет стоковое — перекрываем при смене фокуса и раз в ~1 с
            static uint64_t lastDesc = 0; uint32_t now = 0; int item = -1;
            for (int i = 0; i < mevr::kNativeVrValueCount; ++i) { uint64_t f = 0; if (ok[i] && CallNamed(eng, rowOf[i], "IsFocused", {}, &f) && f) { now = rowOf[i]; item = i; } }
            const uint64_t t = GetTickCount64();
            // Фокус при открытии ставит сама сцена (после нашего setup) — переводим на первый пункт, не больше 3 попыток.
            // Окно 2 с от setup (сцена может назначить свой фокус позже нас); как только первый пункт в фокусе — больше не трогаем.
            if (now && firstRow && focusTries >= 0) {
                if (now == firstRow) focusTries = -1;
                else if (t - focusT0 < 2000) { ++focusTries; if (!focusPanel || !CallNamed(eng, focusPanel, "SetFocusToChild", {{"ChildToFocus", firstRow, 4}})) CallNamed(eng, firstRow, "SetFocus", {{"Sender", 0, 4}}); }
                else { MevrGameLog("[vr-video] фокус на первый пункт не встал (%d попыток)", focusTries); focusTries = -1; } }
            if (now && item >= 0 && (now != focused || t - lastDesc >= 1000)) {
                focused = now; lastDesc = t;
                const std::wstring h = std::wstring(mevr::kNativeVrRows[item].hint) + L" " + mevr::kNativeVrVideoSaveHint;
                CallNamedWide(eng, descLabel, "SetDataStoreBinding", mevr::kDataStoreBindingParam, h.c_str());
            }
        }
        static bool ownsWritten = false; const bool owns = proto.OwnsScene();
        if (owns != ownsWritten) { if (owns) WriteFlagFileAtomic(L"\\MeVR\\nativevr.owns", "1"); else DeleteFlagFile(L"\\MeVR\\nativevr.owns"); ownsWritten = owns; }
    }
    // Вызов с одним FString-параметром (wchar*): SetDataStoreBinding и т.п. FString = {wchar*, Num, Max}, счёт с терминатором
    // (тот же приём, что ConsoleCommand в OpenMainMenu). Тип параметра проверяем: StrProperty и ровно 12 байт.
    bool CallNamedWide(EngineLink& eng, uint32_t obj, const char* fname, const char* paramName, const wchar_t* text) {
        auto& rf = eng.refl(); const uint32_t fn = obj ? rf.FindFunction(rf.ClassOf(obj), fname) : 0; if (!fn) return false;
        uint32_t vt = 0, pe = 0; rf.U32(obj, &vt); rf.U32(vt + 61 * 4, &pe); if (!pe) return false;
        unsigned char buf[160] = {}; uint32_t head = 0; rf.U32(fn + 0x4C, &head); int off = -1;
        for (uint32_t c = head, n = 0; c && n < 16; ++n) {
            if (rf.ClassName(c).find("Property") == std::string::npos) break;
            const std::string nm = rf.ObjName(c); uint32_t o = 0, es = 0; rf.U32(c + 0x64, &o); rf.U32(c + 0x48, &es);
            if (nm == paramName) off = rf.ClassName(c) == "StrProperty" && es == 12 ? (int)o : -2;
            uint32_t nx = 0; if (!rf.U32(c + 0x40, &nx)) break; c = nx; }
        if (off < 0 || off + 12 > (int)sizeof buf) return false;
        const int n = (int)wcslen(text) + 1;
        const uint32_t fs[3] = {(uint32_t)(uintptr_t)text, (uint32_t)n, (uint32_t)n};
        std::memcpy(buf + off, fs, 12);
        return RawCall(pe, obj, fn, buf);
    }
    // Вызов с параметрами «FName + FString» (UIDataStore_TdStringList.AddStr(FieldName, NewString)); FName — индекс из GNames (Number=0).
    bool CallNameStr(EngineLink& eng, uint32_t obj, const char* fname, const char* nameParam, uint32_t nameIdx, const char* strParam, const wchar_t* text) {
        auto& rf = eng.refl(); const uint32_t fn = obj ? rf.FindFunction(rf.ClassOf(obj), fname) : 0; if (!fn || !nameIdx) return false;
        uint32_t vt = 0, pe = 0; rf.U32(obj, &vt); rf.U32(vt + 61 * 4, &pe); if (!pe) return false;
        unsigned char buf[160] = {}; uint32_t head = 0; rf.U32(fn + 0x4C, &head); int offN = -1, offS = -1;
        for (uint32_t c = head, n = 0; c && n < 16; ++n) {
            if (rf.ClassName(c).find("Property") == std::string::npos) break;
            const std::string nm = rf.ObjName(c); uint32_t o = 0, es = 0; rf.U32(c + 0x64, &o); rf.U32(c + 0x48, &es);
            if (nm == nameParam) offN = rf.ClassName(c) == "NameProperty" && es == 8 ? (int)o : -2;
            if (nm == strParam) offS = rf.ClassName(c) == "StrProperty" && es == 12 ? (int)o : -2;
            uint32_t nx = 0; if (!rf.U32(c + 0x40, &nx)) break; c = nx; }
        if (offN < 0 || offS < 0 || offN + 8 > (int)sizeof buf || offS + 12 > (int)sizeof buf) return false;
        const uint64_t nameArg = nameIdx;
        std::memcpy(buf + offN, &nameArg, 8);
        const int n = (int)wcslen(text) + 1;
        const uint32_t fs[3] = {(uint32_t)(uintptr_t)text, (uint32_t)n, (uint32_t)n};
        std::memcpy(buf + offS, fs, 12);
        return RawCall(pe, obj, fn, buf);
    }
    // Хранилище строковых списков UIDataStore_TdStringList (одно на игрока; Default__ не берём); 0 — не найдено
    // 08.12 (лог 12:14, второй вход VR Settings: списки снято=0/6): экземпляров UIDataStore_TdStringList бывает несколько,
    // первый по таблице объектов после закрытия сцен оказался не тем (в нём нет полей Video). Берём экземпляр, в StringData
    // которого есть поле VSync (его заполняет сцена Video); если такого нет — прежнее поведение (первый не-Default).
    uint32_t FindStringListStore(EngineLink& eng) {
        auto& rf = eng.refl(); rf.Refresh(); const uint32_t cls = rf.FindClass("UIDataStore_TdStringList"); if (!cls) return 0;
        const char* names[1] = {"VSync"}; uint32_t vs[1] = {}; rf.FindNameIndices(names, vs, 1);
        uint32_t first = 0, withTag = 0; int count = 0;
        for (uint32_t i = 0; i < rf.NumObjects(); ++i) {
            const uint32_t ob = rf.Obj(i); if (!ob) continue; const uint32_t c = rf.ClassOf(ob);
            if (!(c && rf.IsA(c, cls) && rf.ObjName(ob).rfind("Default__", 0) != 0)) continue;
            ++count; if (!first) first = ob;
            if (withTag || !vs[0]) continue;
            const int off = rf.PropOffset(c, "StringData"); uint32_t arr[3] = {};
            if (off < 0 || !rf.ReadBytes(ob + off, arr, 12) || !arr[0] || arr[1] > 64) continue;
            for (uint32_t k = 0; k < arr[1] && !withTag; ++k) { uint32_t tag[2] = {}; if (rf.ReadBytes(arr[0] + k * 52, tag, 8) && tag[0] == vs[0] && tag[1] == 0) withTag = ob; }
        }
        static int lastCount = -1; static uint32_t lastPick = 0; const uint32_t pick = withTag ? withTag : first;
        if (count != lastCount || pick != lastPick) {
            MevrGameLog("[vr-video] хранилище списков: экземпляров=%d, с полем VSync=%s, выбран=%08X%s", count, withTag ? "да" : "нет", pick, (withTag && withTag != first) ? " (не первый — прежний поиск взял бы чужой)" : "");
            lastCount = count; lastPick = pick; }
        return pick;
    }
    // Строка-переключатель получает свой список значений (core/native_vr_settings.hpp, «27.11»): при fillList список
    // перезаписывается (Empty+AddStr, как делает Video-экран для разрешений), затем строка перевешивается на
    // "<TdStringList:Поле>". Подтверждение — длина списка (Num) и чтение индекса последнего пункта обратно.
    bool RebindChoiceRow(EngineLink& eng, uint32_t store, uint32_t row, const mevr::NativeVrRowSpec& spec, std::string* why) {
        auto& rf = eng.refl();
        const char* names[1] = {spec.listTag}; uint32_t idx[1] = {}; rf.FindNameIndices(names, idx, 1);
        if (!idx[0]) { *why = "имя поля не найдено в GNames"; return false; }
        if (spec.fillList) {
            if (!CallNamed(eng, store, "Empty", {{"FieldName", idx[0], 8}})) { *why = "Empty не вызван"; return false; }
            for (int i = 0; i < spec.choiceCount; ++i)
                if (!CallNameStr(eng, store, "AddStr", "FieldName", idx[0], "NewString", spec.choiceText[i])) { *why = "AddStr не вызван"; return false; }
        }
        uint64_t num = 0;
        if (!CallNamed(eng, store, "Num", {{"FieldName", idx[0], 8}}, &num) || (int)(int32_t)num != spec.choiceCount) {
            *why = "длина списка " + std::to_string((int)(int32_t)num) + " != " + std::to_string(spec.choiceCount); return false; }
        const std::wstring markup = std::wstring(L"<TdStringList:") + std::wstring(spec.listTag, spec.listTag + std::strlen(spec.listTag)) + L">";
        if (!CallNamedWide(eng, row, "SetDataStoreBinding", mevr::kDataStoreBindingParam, markup.c_str())) { *why = "SetDataStoreBinding не вызван"; return false; }
        const uint32_t last = (uint32_t)(spec.choiceCount - 1);
        uint64_t back = 0;
        const bool okSet = CallNamed(eng, row, "SetCurrentIndex", {{"NewIndex", last, 4}});
        const bool okGet = CallNamed(eng, row, "GetCurrentIndex", {}, &back);
        CallNamed(eng, row, "SetCurrentIndex", {{"NewIndex", 0, 4}});
        if (!okSet || !okGet || (uint32_t)back != last) { *why = "индекс последнего пункта не читается обратно (список не подхвачен)"; return false; }
        return true;
    }
    // 07.12 [vr-settings-inv] (env MEVR_VRSETTINGS_INV, по умолчанию выкл.): дети сцены Controls — класс, видимость, позиция (Value[0..1]),
    // и есть ли у UIScreenObject функции создания/вставки виджетов (для подложки и клонирования строк, docs/research/ME_MENU_INTERNALS_2026_12_07.md).
    void LogVrSettingsInventory(EngineLink& eng, uint32_t scene) {
        auto& rf = eng.refl();
        const uint32_t screenClass = rf.FindClass("UIScreenObject");
        std::string fns;
        for (const char* fn : {"CreateWidget", "InsertChild", "RemoveChild", "SetForcedNavigationTarget"}) { fns += fn; fns += screenClass && rf.FindFunction(screenClass, fn) ? "=1 " : "=0 "; }
        const uint32_t sceneClass = rf.FindClass("UIScene");
        fns += std::string("UIScene.CreateWidget=") + (sceneClass && rf.FindFunction(sceneClass, "CreateWidget") ? "1" : "0");
        MevrGameLog("[vr-settings-inv] функции: %s; WidgetArchetype-свойство=%d", fns.c_str(), screenClass ? rf.PropOffset(screenClass, "WidgetArchetype") : -1);
        if (!screenClass) return;
        unsigned budget = 256; int n = 0;
        CollectNativeWidgets(eng, scene, screenClass, 0, budget, [&](uint32_t w) {
            const uint32_t c = rf.ClassOf(w); uint32_t a = 0, m = 0, b = 0;
            const bool h = rf.BoolLoc(w, c, "bHidden", &a, &m) && rf.U32(a, &b) && (b & m) != 0;
            const int oP = rf.PropOffset(c, "Position"); float pos[4] = {};
            if (oP >= 0) rf.ReadBytes(w + oP, pos, sizeof pos);
            if (n++ < 80) MevrGameLog("[vr-settings-inv] %s : %s %s pos=(%.0f,%.0f,%.0f,%.0f)", rf.ObjName(w).c_str(), rf.ClassName(w).c_str(), h ? "скрыт" : "виден", pos[0], pos[1], pos[2], pos[3]);
        });
        MevrGameLog("[vr-settings-inv] всего виджетов=%d", n);
    }
    // Флаг-файл для хоста (тот же каталог, что FileFlag: %LOCALAPPDATA% + rel)
    static void WriteFlagFile(const wchar_t* rel, const char* content) {
        wchar_t p[MAX_PATH]; if (!GetEnvironmentVariableW(L"LOCALAPPDATA", p, MAX_PATH)) return;
        wcscat_s(p, rel); CreateDirectoryW(std::wstring(p).substr(0, std::wstring(p).find_last_of(L'\\')).c_str(), nullptr);
        FILE* f = nullptr; if (_wfopen_s(&f, p, L"wb") != 0 || !f) return; if (content && *content) fputs(content, f); fclose(f);
    }
    // Атомарный вариант для сигналов, читаемых хостом: .pending + MoveFileExW — хост не видит полу-записи
    static bool WriteFlagFileAtomic(const wchar_t* rel, const char* content) {
        wchar_t p[MAX_PATH]; if (!GetEnvironmentVariableW(L"LOCALAPPDATA", p, MAX_PATH)) return false;
        wcscat_s(p, rel); CreateDirectoryW(std::wstring(p).substr(0, std::wstring(p).find_last_of(L'\\')).c_str(), nullptr);
        return mevr::WriteSignalFileAtomic(p, content ? content : "");
    }
    static void DeleteFlagFile(const wchar_t* rel) {
        wchar_t p[MAX_PATH]; if (!GetEnvironmentVariableW(L"LOCALAPPDATA", p, MAX_PATH)) return;
        wcscat_s(p, rel); DeleteFileW(p);
    }
    uint32_t lastSettingsScene_ = 0;
    uint64_t lastSettingsFilter_ = 0;
    mevr::NativeVrEntryRequest vrReq_{};   // T-829798AE: один клик = один запрос, троттлинг 1 с
    mevr::NativeButtonBarRestore buttonBarRestore_{};   // 08.12: красные подложки кнопок родных меню — когда возвращать (смена стека сцен + задержки)
    std::string barLogSig_; unsigned barFailLogged_ = 0;
    // T-2F1C9334 (журнал MEVR_SPAWNYAW_TRACE=1, только чтение): цепь стартового курса — drive_service:253 читает ControllerYawDeg
    // в тик перехвата -> core_->step -> drive_core:!started_ выравнивает риг по obs.hx/hz, поэтому старт = Rotation контроллера,
    // не ориентация спауна. Источник нативно не доказан (декомпил TdGame без тел) — различаем pawn Rotation / контроллер /
    // штатную камеру CameraCache.POV; см. чтение FRotator в WeaponProbe::AimShot.
    static bool SpawnYawTraceEnabled() {
        static const bool enabled = [] { const char* e = std::getenv("MEVR_SPAWNYAW_TRACE"); return e && e[0] == '1'; }();
        return enabled;
    }
    void SpawnYawTrace(EngineLink& eng, uint32_t pawn, const char* when) {
        static unsigned samples = 0;
        if (samples >= 48) return;
        ++samples;
        auto& rf = eng.refl(); static const int oPR = rf.PropOffset(rf.FindClass("TdPlayerPawn"), "Rotation"), oPC = rf.PropOffset(rf.FindClass("PlayerController"), "PlayerCamera"), oCC = rf.PropOffset(rf.FindClass("Camera"), "CameraCache");
        mevr::SpawnYawSample s; int32_t pr[3] = {0, 0, 0}; float cy = 0; uint32_t ctl = eng.ctrl(), pcam = 0;
        if (pawn && oPR >= 0 && rf.ReadBytes(pawn + oPR, pr, 12)) s.pawnDeg = pr[1] * (360.0 / 65536.0);
        if (eng.ReadControllerYawDeg(&cy)) s.ctrlDeg = cy;
        if (ctl && oPC >= 0) rf.U32(ctl + oPC, &pcam);
        int32_t camRot[3] = {};
        if (pcam && oCC >= 0 && rf.ReadBytes(pcam + oCC + 16, camRot, sizeof camRot)) {
            s.camPitch = std::remainder(camRot[0] * (360.0 / 65536.0), 360.0);
            s.camYaw = std::remainder(camRot[1] * (360.0 / 65536.0), 360.0);
            s.camRoll = std::remainder(camRot[2] * (360.0 / 65536.0), 360.0);
        }
        MevrGameLog("[ctrledge] %s pawnYaw=%.1f ctrlYaw=%.1f camPOV=(pitch %.1f, yaw %.1f, roll %.1f) | %s", when, s.pawnDeg, s.ctrlDeg, s.camPitch, s.camYaw, s.camRoll, s.Tag());
    }
    // T-DB19AD4B (тот же зонд MEVR_SPAWNYAW_TRACE, только чтение): на краях перехвата/отдачи управления
    // сопоставляем ФАКТ из PublishGameControl (g_gameCtl/g_gameCtlStamp, menu_state.hpp) и cineanchor
    // (g_cineNow) с почтой геймплея (m.gameplay = FOV-признак + стерео + свежесть C0, НЕ отдельный FOV).
    // Лимит строк: края редки, но кап 400 защищает лог при повторных переходах.
    void CtrlEdgeTrace(const char* when, bool mailGameplay, uint8_t phys, uint8_t move, bool nativeMove) {
        static int nLog = 0; if (nLog >= 400) return; ++nLog;
        const uint32_t gc = g_gameCtl.load();
        const uint64_t st = g_gameCtlStamp.load(), nw = GetTickCount64();
        const mevr::GameControl g = mevr::GameControlFromPacked(gc);
        const uint64_t age = st && nw >= st ? nw - st : ~0ull;
        const bool cine = g_cineNow.load();
        MevrGameLog("[ctrledge] %s почта-гп=%d move=%u phys=%u native=%d cine=%d fact(known=%d ig=%u vtPawn=%d cine=%d menu=%d) возраст=%llu мс | %s",
            when, (int)mailGameplay, (unsigned)move, (unsigned)phys, nativeMove ? 1 : 0, cine ? 1 : 0,
            (int)g.known, (unsigned)g.ignoreMove, (int)g.viewTargetPawn, g.cinematic, (int)g.menu,
            (unsigned long long)age, mevr::ControlEdgeTag(!mailGameplay, g, age, cine, nativeMove));
    }
    // 08.12 (P3 «красные подложки кнопок пропадают в шлеме, в sim-дампах есть»): TdUIButtonBar.uc:48-67 — при подключённом к слоту 0
    // геймпаде игра ставит SetOpacity(0) фоновым изображениям всех кнопок панели (QUIT GAME / FRIENDS в главном меню, DEFAULTS /
    // SAVE SETTINGS / CANCEL в настройках), без геймпада — 1. Хост в шлеме подключает vpad (headset_test.ps1: --vpad; журнал хоста
    // 07.12 18:56 «vpad: виртуальный Xbox-геймпад подключён»), хост в sim — нет (me_ctl.ps1: только --sim): это единственное различие,
    // стерео-путь меню ни при чём (классы и частоты draw главного меню в [menu-draws] совпадают, stereo.hpp/frame_out.hpp между
    // сборками DF8B9C93 и 259F94C8 не менялись). Игра ставит 0 в PostInitialize панели и в делегате смены контроллера
    // (TdUIScene.uc:165), поэтому подложки возвращаем сразу после смены стека активных сцен и с задержками (mevr::NativeButtonBarRestore),
    // а не каждый тик. Откат без пересборки: MEVR_BUTTON_BAR_BG=0.
    void RestoreButtonBarBackgrounds(EngineLink& eng, const std::vector<uint32_t>& scenes) {
        static const bool off = [] { const char* e = std::getenv("MEVR_BUTTON_BAR_BG"); return e && e[0] == '0'; }();
        if (off || scenes.empty()) return;
        auto& rf = eng.refl();
        const uint32_t sceneCls = rf.FindClass("TdUIScene"), barCls = rf.FindClass("TdUIButtonBar"), btnCls = rf.FindClass("TdUIButtonBarButton");
        static int oBar = -2, oButtons = -2, oBg = -2;
        if (oBar == -2) oBar = sceneCls ? rf.PropOffset(sceneCls, "ButtonBar") : -1;
        if (oButtons == -2) oButtons = barCls ? rf.PropOffset(barCls, "Buttons") : -1;
        if (oBg == -2) oBg = btnCls ? rf.PropOffset(btnCls, "BackgroundImageComponent") : -1;
        if (oBar < 0 || oButtons < 0 || oBg < 0) {
            if (barFailLogged_++ < 2) MevrGameLog("[button-bar] подложки не восстановлены: смещения ButtonBar@%d Buttons@%d BackgroundImageComponent@%d", oBar, oButtons, oBg);
            return;
        }
        auto alive = [&](uint32_t o) { uint32_t i = 0; return o && rf.U32(o + 4, &i) && rf.Obj(i) == o; };
        float one = 1.f; uint32_t bits = 0; std::memcpy(&bits, &one, 4);
        unsigned bars = 0, calls = 0, failed = 0;
        for (const uint32_t scene : scenes) {
            uint32_t bar = 0;
            if (!rf.IsA(rf.ClassOf(scene), sceneCls) || !rf.U32(scene + oBar, &bar) || !alive(bar)) continue;
            ++bars;
            for (uint32_t i = 0; i < 6; ++i) {
                uint32_t btn = 0, bg = 0;
                if (!rf.U32(bar + oButtons + 4 * i, &btn) || !alive(btn) || !rf.U32(btn + oBg, &bg) || !alive(bg)) continue;
                if (CallNamed(eng, bg, "SetOpacity", {{"NewOpacity", bits, 4}})) ++calls; else ++failed;
            }
        }
        if (calls && barLogSig_ != buttonBarRestore_.seen) {
            barLogSig_ = buttonBarRestore_.seen;
            MevrGameLog("[button-bar] подложки кнопок возвращены: сцен с панелью=%u вызовов SetOpacity(1)=%u неудач=%u", bars, calls, failed);
        } else if (failed && barFailLogged_++ < 4) MevrGameLog("[button-bar] SetOpacity(1) не вызван: неудач=%u", failed);
    }
    void RefreshNativeModal(EngineLink& eng) {
        std::vector<uint32_t> scenes;if(!ActiveScenes(eng,scenes)){tutorialHints_.Invalidate();lastSettingsScene_=0;g_nativePauseOverlayOwner=0;g_nativeModal=0;return;}
        uint32_t modal=0;for(auto scene:scenes)if(mevr::NativeCloseFunction(SceneKind(eng,scene))||rfSceneName(eng,scene)=="TdUIScene_MessageBox")modal=scene;   // MessageBox (конец обучения «продолжить») — тоже плашка в мире под указку: 31.10 кнопку нельзя было нажать
        std::string signature;for(auto scene:scenes)signature+=rfSceneName(eng,scene)+" ";
        tutorialHints_.Update(eng,scenes);
        const uint32_t settingsScene = scenes.empty() ? 0 : scenes.back();
        const uint64_t now = GetTickCount64();
        if (buttonBarRestore_.Step(signature, now)) RestoreButtonBarBackgrounds(eng, scenes);   // 08.12: красные подложки кнопок при подключённом vpad
        // T-829798AE: реальный клик по «Настройки VR» = игра открыла TdUIScene_ControlsSettings (classname
        // ровно из UC; rfSceneName() = ClassName) при активной исходной панели Main/Pause options.
        // Штатным OnCloseScene сцены закрываем её и просим хост открыть VR-настройки (флаг-файл).
        {
            std::vector<std::string> names; names.reserve(scenes.size());
            for (const auto scene : scenes) names.push_back(rfSceneName(eng, scene));
            std::vector<std::string_view> views; views.reserve(names.size());
            for (const auto& n : names) views.push_back(n);
            uint32_t vrScene = 0; const char* vrName = nullptr;
            if (mevr::NativeVrOptionsPanelActive(views))
                for (size_t i = 0; i < names.size() && !vrScene; ++i)
                    if (mevr::IsNativeVrEntryScene(names[i])) { vrScene = scenes[i]; vrName = names[i].c_str(); }
            if (mevr::NativeVrSettingsEnabled()) {
                // Прототип родного VR-экрана (по умолчанию ВЫКЛЮЧЕН, core/native_vr_settings.hpp): сцена не
                // закрывается и хост-оверлей не открывается; сохранение — сигнал \MeVR\nativevr.set, файл
                // params_live.txt остаётся за хостом. При Blocked внутри — прежний путь как аварийный.
                const bool msgBox = std::find(names.begin(), names.end(), "TdUIScene_MessageBox") != names.end();
                // 07.12 днём (пользователь: «сделай настройки VR по подобию Video»): кнопка VR Settings открывает штатно Controls —
                // закрываем её и открываем сцену Video тем же штатным вызовом, что кнопка Video (MainMenu.OnVideoSettings /
                // PauseOptions.OnOpenVideoSettings); эта сцена Video — наша (RunNativeVrVideo). Прежний экран на Controls —
                // MEVR_VR_CONTROLS=1 (откат без пересборки).
                static const bool useControls = std::getenv("MEVR_VR_CONTROLS") != nullptr;
                if (useControls || (vrVideoFailed_ && !videoOpen_)) RunNativeVrSettings(eng, vrScene, msgBox);
                else {
                    static uint32_t redirected = 0, videoScene = 0; static uint64_t videoPending = 0;
                    if (vrScene && vrScene != redirected) {
                        redirected = vrScene;
                        const bool closed = CallNamed(eng, vrScene, "OnCloseScene", {});
                        uint32_t parent = 0; const char* fn = nullptr;
                        for (size_t i = 0; i < names.size() && !parent; ++i) {
                            if (names[i] == "TdUIScene_PauseOptions") { parent = scenes[i]; fn = "OnOpenVideoSettings"; }
                            else if (names[i] == "TdUIScene_MainMenu") { parent = scenes[i]; fn = "OnVideoSettings"; }
                        }
                        const bool opened = parent && CallNamed(eng, parent, fn, {});
                        videoPending = opened ? now : 0;
                        MevrGameLog("[vr-video] вход: Controls закрыта=%d, Video открыта через %s=%d", (int)closed, fn ? fn : "-", (int)opened);
                    }
                    if (!vrScene) redirected = 0;   // следующий заход — снова перенаправить (адрес сцены может повториться)
                    uint32_t vs = 0;
                    for (size_t i = 0; i < names.size() && !vs; ++i)
                        if (names[i] == "TdUIScene_VideoSettingsPC" && (scenes[i] == videoScene || (videoPending && now - videoPending < 3000))) vs = scenes[i];
                    if (vs) { videoScene = vs; videoPending = 0; } else videoScene = 0;
                    if (videoPending && now - videoPending >= 3000) videoPending = 0;
                    videoOpen_ = videoScene != 0;
                    uint32_t msgBoxScene = 0; for (size_t i = 0; i < names.size(); ++i) if (names[i] == "TdUIScene_MessageBox") msgBoxScene = scenes[i];
                    RunNativeVrVideo(eng, videoScene, msgBox, msgBoxScene);
                }
            } else if (vrReq_.Step(vrScene != 0, vrScene, now) == mevr::NativeVrEntryRequest::Act::Request) {
                // OnCloseScene(optional SceneAnim) — опциональный параметр остаётся нулём в buf CallNamed.
                // Хосту запрос отправляем только если сцена закрылась: иначе под VR-меню осталась геймпад-сцена.
                const bool closed = CallNamed(eng, vrScene, "OnCloseScene", {});
                if (closed) WriteFlagFile(L"\\MeVR\\vrmenu.open", "1");
                MevrGameLog("[vr-entry] click: %s (панель контекста активна) OnCloseScene=%s vrmenu.open=%d",
                            vrName, closed ? "ok" : "НЕ ПРОШЁЛ", (int)closed);
            }
        }
        // Native controller/connect callbacks can restore the stock buttons.
        if (settingsScene && (settingsScene != lastSettingsScene_ || now - lastSettingsFilter_ >= 250)) {
            lastSettingsFilter_ = now;
            FilterNativeSettings(eng, settingsScene, rfSceneName(eng, settingsScene));
        }
        lastSettingsScene_ = settingsScene;
        const auto topName = settingsScene ? rfSceneName(eng, settingsScene) : std::string{};
        g_nativePauseOverlayOwner = topName == "TdUIScene_SPPause" || topName == "TdUIScene_PauseOptions" ? modal : 0;
        static std::string previous;if(signature!=previous){previous=signature;MevrGameLog("[native-ui] scenes=%s modal=%08X",signature.c_str(),modal);MenuButtonsProbe(eng);}
        if (SpawnYawTraceEnabled()) {
            static bool prevObj = false;
            bool obj = false;
            for (auto scene : scenes) if (SceneKind(eng, scene) == mevr::NativeScene::Objectives) { obj = true; break; }
            if (obj && !prevObj) SpawnYawTrace(eng, eng.pawn(), "objectives");
            prevObj = obj;
        }
        g_nativeModalStamp=GetTickCount64();g_nativeModal=modal;
    }
    void TogglePause(EngineLink& eng, bool pause) {
        auto& rf=eng.refl();std::vector<uint32_t> scenes;
        if(!ActiveScenes(eng,scenes)){MevrGameLog("[native-ui] refuse: ActiveScenes unreadable");return;}
        mevr::NativeMenuChoice choice;for(auto scene:scenes)choice.See(scene,SceneKind(eng,scene));
        const uint32_t top=choice.scene;
        if(!top){if(!choice.blocked)OpenNativeMenu(eng,pause);return;}
        const char* action=mevr::NativeCloseFunction(SceneKind(eng,top));
        const uint32_t fn=rf.FindFunction(rf.ClassOf(top),action);uint32_t vt=0,pe=0;rf.U32(top,&vt);if(vt)rf.U32(vt+61*4,&pe);
        if(!fn||!EngineLink::IsExecutable(pe)){MevrGameLog("[native-ui] refuse: missing %s",action);return;}
        unsigned char params[64]={};const bool called=RawCall(pe,top,fn,params);
        std::vector<uint32_t> after;const bool readable=ActiveScenes(eng,after);
        const bool removed=readable&&std::find(after.begin(),after.end(),top)==after.end();
        MevrGameLog("[native-ui] %s.%s called=%d removed_now=%d (transition may be pending)",rf.ClassName(top).c_str(),action,int(called),int(removed));
    }
    void OpenNativeMenu(EngineLink& eng, bool pause) {
        auto& rf = eng.refl(); const uint32_t ctrl = eng.ctrl(), pc = rf.FindClass("TdPlayerController");
        const char* action = pause ? "PauseGame" : "OpenInGameMenu";
        const uint32_t fn = pc ? rf.FindFunction(pc, action) : 0; uint32_t vt = 0, pe = 0;
        if (ctrl) { rf.U32(ctrl, &vt); rf.U32(vt + 61 * 4, &pe); }
        if (!ctrl || !fn || !EngineLink::IsExecutable(pe)) { MevrGameLog("[native-ui] %s: нет контроллера/функции (ctrl=%08X fn=%08X)", action, (unsigned)ctrl, (unsigned)fn); return; }
        unsigned char buf[16] = {};
        const bool ok = RawCall(pe, ctrl, fn, buf);
        MevrGameLog("[native-ui] %s called=%d", action, int(ok));
    }
    // «В главное меню»: PlayerController.ConsoleCommand("open TdMainMenu") (FString = {wchar*, Num, Max}); карта меню ME — TdMainMenu (в игре не проверено, результат пишется в лог)
    void OpenMainMenu(EngineLink& eng) {
        auto& rf = eng.refl(); const uint32_t ctrl = eng.ctrl(), pc = rf.FindClass("PlayerController");
        const uint32_t fn = pc ? rf.FindFunction(pc, "ConsoleCommand") : 0; uint32_t vt = 0, pe = 0;
        if (ctrl) { rf.U32(ctrl, &vt); rf.U32(vt + 61 * 4, &pe); }
        if (!ctrl || !fn || !pe) { MevrGameLog("[puppet] главное меню: нет контроллера/функции (ctrl=%08X fn=%08X)", (unsigned)ctrl, (unsigned)fn); return; }
        int oCmd = -1, total = 0; uint32_t head = 0; rf.U32(fn + 0x4C, &head);
        for (uint32_t c = head, n = 0; c && n < 8; ++n) { uint32_t off = 0, es = 0; rf.U32(c + 0x64, &off); rf.U32(c + 0x48, &es);
            if (rf.ClassName(c).find("Property") == std::string::npos) break;
            if (rf.ObjName(c) == "Command") oCmd = (int)off; total = (int)(off + es) > total ? (int)(off + es) : total; uint32_t nx = 0; if (!rf.U32(c + 0x40, &nx)) break; c = nx; }
        if (oCmd < 0 || total > 64) { MevrGameLog("[puppet] главное меню: странная сигнатура ConsoleCommand (Command@%d размер=%d)", oCmd, total); return; }
        static wchar_t cmd[] = L"open TdMainMenu"; unsigned char buf[64] = {};
        const uint32_t fs[3] = {(uint32_t)(uintptr_t)cmd, (uint32_t)(sizeof cmd / sizeof cmd[0]), (uint32_t)(sizeof cmd / sizeof cmd[0])}; std::memcpy(buf + oCmd, fs, 12);
        const bool ok = RawCall(pe, ctrl, fn, buf);
        MevrGameLog("[puppet] главное меню: ConsoleCommand(open TdMainMenu) -> %s", ok ? "вызов без исключения" : "ИСКЛЮЧЕНИЕ");
    }
    // Explicit one-shot opt-in; fixed whitelist destination only. Marker is consumed by FileFlag before any refusal.
    void OpenTutorialMap(EngineLink& eng) {
        auto& rf = eng.refl(); const uint32_t ctrl = eng.ctrl(), pc = rf.FindClass("PlayerController");
        const uint32_t fn = pc ? rf.FindFunction(pc, "ConsoleCommand") : 0; uint32_t vt = 0, pe = 0;
        if (ctrl) { rf.U32(ctrl, &vt); rf.U32(vt + 61 * 4, &pe); }
        if (!ctrl || !fn || !pe) { MevrGameLog("[tutorial-travel] отказ: нет PlayerController/ConsoleCommand (ctrl=%08X fn=%08X)", (unsigned)ctrl, (unsigned)fn); return; }
        int oCmd = -1, total = 0; uint32_t head = 0; rf.U32(fn + 0x4C, &head);
        for (uint32_t c = head, n = 0; c && n < 8; ++n) { uint32_t off = 0, es = 0; rf.U32(c + 0x64, &off); rf.U32(c + 0x48, &es);
            if (rf.ClassName(c).find("Property") == std::string::npos) break;
            if (rf.ObjName(c) == "Command") oCmd = (int)off; total = (int)(off + es) > total ? (int)(off + es) : total; uint32_t nx = 0; if (!rf.U32(c + 0x40, &nx)) break; c = nx; }
        if (oCmd < 0 || total > 64) { MevrGameLog("[tutorial-travel] отказ: неожиданный ConsoleCommand signature (Command@%d размер=%d)", oCmd, total); return; }
        const wchar_t* cmd = mevr::kTutorialTravelCommand; unsigned char buf[64] = {};
        const uint32_t fs[3] = {(uint32_t)(uintptr_t)cmd, (uint32_t)(sizeof mevr::kTutorialTravelCommand / sizeof mevr::kTutorialTravelCommand[0]), (uint32_t)(sizeof mevr::kTutorialTravelCommand / sizeof mevr::kTutorialTravelCommand[0])}; std::memcpy(buf + oCmd, fs, 12);
        const bool ok = RawCall(pe, ctrl, fn, buf);
        MevrGameLog("[tutorial-travel] ConsoleCommand(whitelisted Tutorial_p) -> %s; map/pawn still unverified", ok ? "invoked without exception" : "EXCEPTION");
    }
    // Прогон без игрока (MEVR_DEVCMD=1, по умолчанию выкл.): строка из \MeVR\devcmd.txt уходит в ConsoleCommand, файл удаляется; строка cpdump пишет чекпоинты уровня в лог [cp].
    // Отдельно от OpenTutorialMap: там намеренно белый список из одной команды, а здесь произвольная строка только за env-флагом.
    void DevNoDrive(EngineLink& eng, uint32_t pawn) {
        static DWORD t0 = 0; const DWORD nw = GetTickCount(); if (nw - t0 < 300) return; t0 = nw; DevCommandPoll(eng);
        wchar_t pth[MAX_PATH]; if (!GetEnvironmentVariableW(L"LOCALAPPDATA", pth, MAX_PATH)) return; wcscat_s(pth, L"\\MeVR\\tp.txt");
        FILE* f = _wfopen(pth, L"r"); if (!f) return; float t[3]; const int k = fscanf(f, "%f %f %f", &t[0], &t[1], &t[2]); fclose(f); DeleteFileW(pth);
        if (k == 3) { eng.mem().Write(pawn + eng.locOffset(), t, 12); const float z0[3] = {0, 0, 0}; eng.WriteVelocity(pawn, z0); MevrGameLog("[puppet] tp.txt: pawn перенесён в (%.0f,%.0f,%.0f) без управления телом", t[0], t[1], t[2]); }
    }
    void DevCommandPoll(EngineLink& eng) {
        wchar_t pth[MAX_PATH]; if (!GetEnvironmentVariableW(L"LOCALAPPDATA", pth, MAX_PATH)) return; wcscat_s(pth, L"\\MeVR\\devcmd.txt");
        FILE* f = _wfopen(pth, L"r"); if (!f) return; char line[240] = {}; const bool got = fgets(line, sizeof line, f) != nullptr; fclose(f); DeleteFileW(pth); if (!got) return;
        size_t n = strlen(line); while (n && (line[n - 1] == '\r' || line[n - 1] == '\n' || line[n - 1] == ' ')) line[--n] = 0; if (!n) return;
        auto& rf = eng.refl();
        if (!strcmp(line, "cpdump")) {
            const uint32_t cp = rf.FindClass("TdCheckpoint"); const int oName = cp ? rf.PropOffset(cp, "CheckpointName") : -1; int lines = 0;
            for (uint32_t i = 0; cp && i < rf.NumObjects() && lines < 80; ++i) {
                const uint32_t ob = rf.Obj(i); if (!ob) continue; const uint32_t c = rf.ClassOf(ob); if (!c || !rf.IsA(c, cp)) continue;
                const std::string nm = rf.ObjName(ob); if (nm.find("Default__") == 0) continue;
                uint32_t fs[2] = {}; wchar_t w[64] = {}; if (oName >= 0 && rf.ReadBytes(ob + oName, fs, 8) && fs[0] && fs[1] > 0 && fs[1] < 64) rf.ReadBytes(fs[0], w, fs[1] * 2);
                char a[64] = {}; for (int k = 0; k < 63 && w[k]; ++k) a[k] = w[k] < 128 ? (char)w[k] : '?';
                float p[3] = {}; ReadLoc(eng, ob, p); MevrGameLog("[cp] %s name=%s loc=(%.0f,%.0f,%.0f)", nm.c_str(), a, p[0], p[1], p[2]); ++lines;
            }
            MevrGameLog("[cp] итого %d (класс=%08x name@%d)", lines, (unsigned)cp, oName); return;
        }
        RunConsole(eng, line, "devcmd");
    }
    // Консольная команда движка через PlayerController.ConsoleCommand (ProcessEvent). tag — префикс лога.
    bool RunConsole(EngineLink& eng, const char* line, const char* tag) {
        auto& rf = eng.refl(); const size_t n = strlen(line); if (!n || n > 230) return false;
        const uint32_t ctrl = eng.ctrl(), pc = rf.FindClass("PlayerController"), fn = pc ? rf.FindFunction(pc, "ConsoleCommand") : 0; uint32_t vt = 0, pe = 0;
        if (ctrl) { rf.U32(ctrl, &vt); rf.U32(vt + 61 * 4, &pe); }
        if (!ctrl || !fn || !pe) { MevrGameLog("[%s] отказ: нет PlayerController/ConsoleCommand", tag); return false; }
        int oCmd = -1, total = 0; uint32_t head = 0; rf.U32(fn + 0x4C, &head);
        for (uint32_t c = head, k = 0; c && k < 8; ++k) { uint32_t off = 0, es = 0; rf.U32(c + 0x64, &off); rf.U32(c + 0x48, &es);
            if (rf.ClassName(c).find("Property") == std::string::npos) break;
            if (rf.ObjName(c) == "Command") oCmd = (int)off; total = (int)(off + es) > total ? (int)(off + es) : total; uint32_t nx = 0; if (!rf.U32(c + 0x40, &nx)) break; c = nx; }
        if (oCmd < 0 || total > 64) { MevrGameLog("[%s] отказ: сигнатура ConsoleCommand (Command@%d размер=%d)", tag, oCmd, total); return false; }
        static wchar_t cmd[240]; for (size_t k = 0; k <= n; ++k) cmd[k] = (wchar_t)(unsigned char)line[k];
        unsigned char buf[64] = {}; const uint32_t fs[3] = {(uint32_t)(uintptr_t)cmd, (uint32_t)(n + 1), (uint32_t)(n + 1)}; std::memcpy(buf + oCmd, fs, 12);
        const bool ok = RawCall(pe, ctrl, fn, buf); MevrGameLog("[%s] '%s' -> %s", tag, line, ok ? "вызван без исключения" : "ИСКЛЮЧЕНИЕ"); return ok;
    }
    void TutNotify(EngineLink& eng, uint32_t pawn, int move, int evt) {
        if (tutOff_ < 0 || !tutCls_) return;
        auto& rf = eng.refl();
        if (!rf.IsA(rf.ClassOf(pawn), tutCls_)) return;
        uint32_t listener = 0; if (!rf.U32(pawn + tutOff_, &listener) || !listener) return;
        uint32_t vt = 0, pe = 0; rf.U32(listener, &vt); rf.U32(vt + 61 * 4, &pe); if (!pe) return;
        for (int pass = 0; pass < 2; ++pass) {
            const int val = pass == 0 ? move : evt; if (val <= 0) continue;
            const TutFn f = FindTutFn(eng, listener, pass == 0 ? "OnPlayerSetMove" : "OnTutorialEvent", pass == 0 ? "NewMove" : "TutorialEvent");
            if (!f.fn) { MevrGameLog("[puppet] обучение: не нашёл %s в состоянии %s", pass == 0 ? "OnPlayerSetMove" : "OnTutorialEvent", rf.ObjName(StateOf(eng, listener)).c_str()); continue; }
            std::memset(tutBuf_, 0, sizeof tutBuf_); std::memcpy(tutBuf_ + f.pArg, &val, 4); std::memcpy(tutBuf_ + f.pPawn, &pawn, 4);
            tutorialTrace_.Notice("notice.before",pass==0?val:0,pass==1?val:0);
            const bool ok = RawCall(pe, listener, f.fn, tutBuf_);
            tutorialTrace_.Notice(ok?"notice.after":"notice.fault",pass==0?val:0,pass==1?val:0);
            if (++tutCalls_ <= 200) MevrGameLog("[puppet] обучение: %s(%d) состояние=%s -> %s", pass == 0 ? "SetMove" : "TutorialEvent", val, rf.ObjName(StateOf(eng, listener)).c_str(), ok ? "ok" : "ИСКЛЮЧЕНИЕ");
        }
    }
    void InitTutorial(EngineLink& eng) {
        auto& rf = eng.refl(); tutCls_ = rf.FindClass("TdTutorialPawn"); tutOff_ = tutCls_ ? rf.PropOffset(tutCls_, "TutorialListener") : -2;
        MevrGameLog("[puppet] обучение: TdTutorialPawn=%08x TutorialListener@%d", (unsigned)tutCls_, tutOff_);
    }
    static bool RawCall(uint32_t pe, uint32_t obj, uint32_t fn, void* buf) {
        using PE = void(__thiscall*)(void*, void*, void*, void*);
        __try { reinterpret_cast<PE>(static_cast<uintptr_t>(pe))(reinterpret_cast<void*>(static_cast<uintptr_t>(obj)), reinterpret_cast<void*>(static_cast<uintptr_t>(fn)), buf, nullptr); return true; }
        __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
    }
    // Звук и частицы подката: штатные TdPawn.StartSlideEffect/StopSlideEffect (AudioComponent + частицы от RightFoot, материал FootDown36 BodySlide); без параметров
    uint32_t fnSlideOn_ = 0, fnSlideOff_ = 0; bool slideFxTried_ = false, slideFxOn_ = false, slideFxEnabled_ = true; unsigned char slideBuf_[64] = {};
    void SlideFx(EngineLink& eng, uint32_t pawn, bool on) {
        if (!slideFxEnabled_ && on) return;
        auto& rf = eng.refl();
        if (!slideFxTried_) { slideFxTried_ = true; const uint32_t tp = rf.FindClass("TdPawn"); fnSlideOn_ = tp ? rf.FindFunction(tp, "StartSlideEffect") : 0; fnSlideOff_ = tp ? rf.FindFunction(tp, "StopSlideEffect") : 0;
            MevrGameLog("[puppet] подкат: StartSlideEffect=%08x StopSlideEffect=%08x", (unsigned)fnSlideOn_, (unsigned)fnSlideOff_); }
        const uint32_t fn = on ? fnSlideOn_ : fnSlideOff_; if (!fn || (!on && !slideFxOn_)) return;
        uint32_t vt = 0, pe = 0; rf.U32(pawn, &vt); rf.U32(vt + 61 * 4, &pe); if (!pe) return;
        std::memset(slideBuf_, 0, sizeof slideBuf_);
        if (!RawCall(pe, pawn, fn, slideBuf_)) { fnSlideOn_ = fnSlideOff_ = 0; MevrGameLog("[puppet] подкат: исключение %s, звук подката выключен", on ? "StartSlideEffect" : "StopSlideEffect"); return; }
        slideFxOn_ = on; MevrGameLog("[puppet] подкат: %s", on ? "звук/частицы вкл" : "звук/частицы выкл");
    }
    // Клипы тела ME слотом (как родные TdMove_*): TdPawn.PlayCustomAnim(slot, имя, ...) и StopCustomAnim(slot, blend). FName ищем сканом GNames, смещения параметров — по свойствам функций.
    // Список клипов, слоты и длины — core/body_anim.hpp (режиссёр решает, КОГДА играть; здесь только вызов игры).
    static constexpr int kClipN = (int)mevr::BodyClip::Count;
    uint32_t fnClip_ = 0, fnStopClip_ = 0, clipNames_[kClipN] = {}; int clipOff_[9] = {-1, -1, -1, -1, -1, -1, -1, -1, -1}; int stopOff_[2] = {-1, -1}; int clipSize_ = 0, stopSize_ = 0; bool clipTried_ = false; unsigned char clipBuf_[160] = {}, stopBuf_[32] = {};
    int clipLogN_ = 0;
    // Смещения параметров UFunction по именам (обход списка свойств функции); возвращает размер блока параметров
    int FnParams(EngineLink& eng, uint32_t fn, const char* const* names, int n, int* offs) {
        auto& rf = eng.refl(); uint32_t head = 0; int size = 0; if (!fn) return 0; rf.U32(fn + 0x4C, &head);
        for (uint32_t c = head, k = 0; c && k < 16; ++k) { if (rf.ClassName(c).find("Property") == std::string::npos) break; const std::string pnm = rf.ObjName(c); uint32_t off = 0, es = 0; rf.U32(c + 0x64, &off); rf.U32(c + 0x48, &es);
            for (int q = 0; q < n; ++q) if (pnm == names[q]) offs[q] = (int)off;
            size = (int)(off + es) > size ? (int)(off + es) : size; uint32_t nx = 0; if (!rf.U32(c + 0x40, &nx)) break; c = nx; }
        return size;
    }
    void InitClips(EngineLink& eng) {
        clipTried_ = true; auto& rf = eng.refl(); const char* nm[kClipN]; for (int k = 0; k < kClipN; ++k) nm[k] = mevr::ClipDef((mevr::BodyClip)k).name;
        rf.FindNameIndices(nm, clipNames_, kClipN);
        const uint32_t tp = rf.FindClass("TdPawn"); fnClip_ = tp ? rf.FindFunction(tp, "PlayCustomAnim") : 0; fnStopClip_ = tp ? rf.FindFunction(tp, "StopCustomAnim") : 0;
        static const char* pn[9] = {"Type", "AnimName", "Rate", "BlendInTime", "BlendOutTime", "bLooping", "bOverride", "bRootMotion", "bRootRotation"};
        clipSize_ = FnParams(eng, fnClip_, pn, 9, clipOff_);
        static const char* sn[2] = {"Type", "BlendOutTime"}; stopSize_ = FnParams(eng, fnStopClip_, sn, 2, stopOff_);
        int missing = 0; for (int k = 0; k < kClipN; ++k) if (!clipNames_[k]) { ++missing; MevrGameLog("[animclip] имя клипа %s не найдено в GNames (клип не будет играть)", nm[k]); }
        MevrGameLog("[animclip] PlayCustomAnim=%08x StopCustomAnim=%08x | Type@%d AnimName@%d Rate@%d In@%d Out@%d Loop@%d Override@%d Root@%d размер %d | Stop: Type@%d Out@%d размер %d | имён найдено %d из %d",
            (unsigned)fnClip_, (unsigned)fnStopClip_, clipOff_[0], clipOff_[1], clipOff_[2], clipOff_[3], clipOff_[4], clipOff_[5], clipOff_[6], clipOff_[7], clipSize_, stopOff_[0], stopOff_[1], stopSize_, kClipN - missing, kClipN);
        if (clipOff_[0] < 0 || clipOff_[1] < 0 || clipOff_[2] < 0 || clipOff_[3] < 0 || clipOff_[4] < 0 || clipOff_[5] < 0 || clipOff_[6] < 0 || clipSize_ > (int)sizeof clipBuf_) fnClip_ = 0;
        if (stopOff_[0] < 0 || stopOff_[1] < 0 || stopSize_ > (int)sizeof stopBuf_) fnStopClip_ = 0;
    }
    void PlayClip(EngineLink& eng, uint32_t pawn, mevr::BodyClip clip, float blendIn, float blendOut, float rate = 1.f) {
        auto& rf = eng.refl(); if (!clipTried_) InitClips(eng);
        const int ci = (int)clip; if (!fnClip_ || ci < 0 || ci >= kClipN || !clipNames_[ci]) return;
        uint32_t vt = 0, pe = 0; rf.U32(pawn, &vt); rf.U32(vt + 61 * 4, &pe); if (!pe) return;
        const mevr::BodyClipDef& cd = mevr::ClipDef(clip);
        std::memset(clipBuf_, 0, sizeof clipBuf_);
        clipBuf_[clipOff_[0]] = cd.slot;   // CustomNodeType: 2 FullBody, 3 FullBody_Dir
        const uint32_t nameIdx = clipNames_[ci], nameNum = 0; std::memcpy(clipBuf_ + clipOff_[1], &nameIdx, 4); std::memcpy(clipBuf_ + clipOff_[1] + 4, &nameNum, 4);
        std::memcpy(clipBuf_ + clipOff_[2], &rate, 4); std::memcpy(clipBuf_ + clipOff_[3], &blendIn, 4); std::memcpy(clipBuf_ + clipOff_[4], &blendOut, 4);
        const uint32_t one = 1, lp = cd.loop ? 1u : 0u; std::memcpy(clipBuf_ + clipOff_[5], &lp, 4); std::memcpy(clipBuf_ + clipOff_[6], &one, 4);   // bLooping по таблице, bOverride; корневое движение выключено (двигаем тело сами)
        if (!RawCall(pe, pawn, fnClip_, clipBuf_)) { fnClip_ = 0; MevrGameLog("[animclip] исключение PlayCustomAnim, клипы выключены"); return; }
        if (clipLogN_++ < 6000) MevrGameLog("[animclip] играю %s слот %d in=%.2f out=%.2f rate=%.2f%s", cd.name, (int)cd.slot, blendIn, blendOut, rate, cd.loop ? " цикл" : "");
    }
    void StopClip(EngineLink& eng, uint32_t pawn, int slot, float blendOut) {
        auto& rf = eng.refl(); if (!clipTried_) InitClips(eng); if (!fnStopClip_) return;
        uint32_t vt = 0, pe = 0; rf.U32(pawn, &vt); rf.U32(vt + 61 * 4, &pe); if (!pe) return;
        std::memset(stopBuf_, 0, sizeof stopBuf_); stopBuf_[stopOff_[0]] = (unsigned char)slot; std::memcpy(stopBuf_ + stopOff_[1], &blendOut, 4);
        if (!RawCall(pe, pawn, fnStopClip_, stopBuf_)) { fnStopClip_ = 0; MevrGameLog("[animclip] исключение StopCustomAnim, остановка клипов выключена"); return; }
        if (clipLogN_++ < 6000) MevrGameLog("[animclip] стоп слот %d out=%.2f", slot, blendOut);
    }
    // ---- Анимации тела (режиссёр — core/body_anim.hpp; здесь вход состояния и вызовы игры)
    int vrVideoFailStreak_ = 0;   // 08.12: подряд несобранных экранов Video; успех сбрасывает
    bool vrVideoFailed_ = false, videoOpen_ = false;   // 07.12: экран VR Settings на сцене Video не собрался — дальше прежний на Controls
    mevr::BodyAnim bodyAnim_; bool legPrevClimb_ = false, onPipe_ = false, zipNow_ = false, strikeAirF_ = false, strikeSlideF_ = false, strikeLowF_ = false;
    double zipDropUU_ = 0.0, airDropUU_ = 0.0, softDipM_ = 0.30; bool animHangOn_ = false, animBalOn_ = true, animVaultOn_ = true, fallFxOn_ = true; float extraDropSm_ = 0.f; double wallPushUU_ = 12.0; float wallPushSm_ = 0.f;   // воллран: меш уводится от стены (ноги не в стене), см; знак — сторона стены
    void BodyAnimTick(EngineLink& eng, uint32_t pawn, const mevr::DriveOut& o, const trav::Events& ev, double dt) {
        static DWORD tOff = 0; static bool off = false; const DWORD nw = GetTickCount(); if (nw - tOff > 500) { tOff = nw; off = FileExists(L"\\MeVR\\animclip.off"); }
        const auto& tb = core_->trv().body; const auto md = core_->trv().mode(); using M = trav::Traversal::Mode;
        mevr::BodyAnimIn bi; bi.dt = dt; bi.active = !off && o.active;
        bi.grounded = o.grounded; bi.tucked = tb.tucked; bi.climbing = tb.climbing; bi.onPipe = onPipe_; bi.zip = o.zipActive; bi.swing = o.swingActive; bi.balance = o.balActive; bi.sliding = core_->trv().slidingNow();
        bi.slopeSliding = core_->trv().slopeSlidingNow();
        bi.wallRun = md == M::WallRun; bi.wallRunRight = core_->trv().wallRunWallRight();
        bi.speed = std::hypot(tb.vx, tb.vz); bi.feetY = tb.c - tb.hh;
        if (!o.grounded && !tb.climbing && !o.zipActive && !o.swingActive && animVaultOn_) bi.surfaceBelow = core_->trv().surfaceBelowM();   // трасса вниз только в полёте
        bi.jumped = ev.jumped; bi.landed = ev.landed; bi.rolled = ev.rolled; bi.rollMesh = RollMeshFlag(); bi.slideBegan = ev.slideBegan; bi.slideEnded = ev.slideEnded; bi.wallKicked = ev.wallKicked; bi.wallJumped = ev.wallJumped; bi.hangJumped = ev.hangJumped;
        bi.tuckBegan = ev.tuckBegan; bi.tuckEnded = ev.tuckEnded; bi.zipEntered = o.zipEntered; bi.zipReleased = o.zipReleased; bi.grabbed = ev.grabbed[0] || ev.grabbed[1];
        bi.fallHeight = core_->trv().lastFallHeight(); const auto& rp = core_->trv().params(); bi.rollDur = std::max(rp.rollMinTime, rp.rollSpin ? rp.rollSpinTime : 0.0); bi.hardLandM = hardLanding_ / 100.0;
        bi.strikeAir = strikeAirF_; bi.strikeSlide = strikeSlideF_; bi.strikeLow = strikeLowF_; strikeAirF_ = strikeSlideF_ = strikeLowF_ = false;
        bi.coilZone = wrWrote_; bi.bounced = ev.bounced; bi.airCrouch = core_->trv().airCrouchActive(); bi.hangAnim = animHangOn_; bi.balanceAnim = animBalOn_; bi.vaultAnim = animVaultOn_;
        const bool vaultBefore = bodyAnim_.vaultNow();
        const mevr::AnimOut out = bodyAnim_.Step(bi);
        for (int i = 0; i < out.n; ++i) { const mevr::AnimCmd& c = out.cmd[i]; if (c.stop) StopClip(eng, pawn, c.slot, c.out); else PlayClip(eng, pawn, c.clip, c.in, c.out, c.rate); }
        if (bodyAnim_.vaultNow() && !vaultBefore) MevrGameLog("[bodyanim] волт: v=%.1f м/с, поверхность под ногами выше отрыва, ноги поджаты", bi.speed);
    }
    // Уровень таза: в воздухе (и на тросе) меш подгоняется так, чтобы расстояние «центр головы - таз» было как при стоянии на земле (запоминается само, пока игрок стоит/идёт).
    // Положение таза — GetBoneLocation(Pelvis|Hips|Root) компонента меша, высота головы — глаз из рига. Выкл.: файл \MeVR\legs.off.
    double legLagFr_ = 1.0, legBiasUU_ = 6.0, legCorrUU_ = 0.0, legRefGap_ = 0.0, legRollQuiet_ = 0.0; bool legHaveRef_ = false, legTried_ = false; uint32_t fnBone_ = 0, boneIdx_[3] = {}; int boneOffName_ = -1, boneRet_ = -1, boneSize_ = 0, boneUse_ = -1; unsigned char boneBuf_[64] = {}; DWORD legLogT_ = 0, legFileT_ = 0; bool legOff_ = false;
    bool legWasClimbing_ = false; double legCorrMaxUU_ = 200.0, legHardGapUU_ = 50.0; DWORD legSeedLogT_ = 0, legDbgT_ = 0;   // 21.11 «ноги в камере»: seed на входе в вис, клэмп -legs.corrMaxCm; 22.11: жёсткий пол таза legs.hardGapCm; 22.11 вечер: клэмп 200 (рывок требует >120), пол 50
    bool ReadPelvisZ(EngineLink& eng, uint32_t mesh, int which, double* z) {
        auto& rf = eng.refl(); uint32_t vt = 0, pe = 0; rf.U32(mesh, &vt); rf.U32(vt + 61 * 4, &pe); if (!pe || !boneIdx_[which]) return false;
        std::memset(boneBuf_, 0, sizeof boneBuf_); const uint32_t idx = boneIdx_[which], num = 0; std::memcpy(boneBuf_ + boneOffName_, &idx, 4); std::memcpy(boneBuf_ + boneOffName_ + 4, &num, 4);
        if (!RawCall(pe, mesh, fnBone_, boneBuf_)) { fnBone_ = 0; MevrGameLog("[legs] исключение GetBoneLocation, автоуровень ног выключен"); return false; }
        float v[3]; std::memcpy(v, boneBuf_ + boneRet_, 12); if (!std::isfinite(v[2]) || (v[0] == 0.f && v[1] == 0.f && v[2] == 0.f)) return false; *z = v[2]; return true;
    }
    void LegLevelTick(EngineLink& eng, uint32_t pawn, const mevr::DriveOut& o, double eyeZcm, double centerZcm, double dt) {   // eyeZcm — ЦЕНТР головы (не шлем), см
        const DWORD nw = GetTickCount(); if (nw - legFileT_ > 500) { legFileT_ = nw; legOff_ = FileExists(L"\\MeVR\\legs.off"); }
        auto& rf = eng.refl(); if (oMesh_ < 0) return;
        if (!legTried_) { legTried_ = true; static const char* nm[3] = {"Pelvis", "Hips", "Root"}; rf.FindNameIndices(nm, boneIdx_, 3);
            const uint32_t sc = rf.FindClass("SkeletalMeshComponent"); fnBone_ = sc ? rf.FindFunction(sc, "GetBoneLocation") : 0; int offs[4] = {-1, -1, -1, -1}; boneSize_ = FnParamsOrdered(eng, fnBone_, offs, 4, &boneRet_); boneOffName_ = offs[0];
            MevrGameLog("[legs] GetBoneLocation=%08x BoneName@%d возврат@%d размер %d; имена Pelvis=%u Hips=%u Root=%u", (unsigned)fnBone_, boneOffName_, boneRet_, boneSize_, boneIdx_[0], boneIdx_[1], boneIdx_[2]);
            if (boneOffName_ < 0 || boneRet_ < 0 || boneSize_ > (int)sizeof boneBuf_) fnBone_ = 0; }
        if (!fnBone_ || legOff_ || !o.active) { legCorrUU_ *= std::exp(-dt * 6.0); if (!o.grounded && nw - legLogT_ > 1000) { legLogT_ = nw; MevrGameLog("[legs] пропуск: fn=%u off=%d active=%d", (unsigned)fnBone_, (int)legOff_, (int)o.active); } return; }
        const auto& tb = core_->trv().body; const bool rolling = legRollQuiet_ > 0; legRollQuiet_ = std::max(0.0, legRollQuiet_ - dt); if (core_->events.rolled) legRollQuiet_ = 1.5;
        uint32_t mesh = 0; if (!rf.U32(pawn + oMesh_, &mesh) || !mesh) return;
        double pz = 0; bool ok = false;
        if (boneUse_ >= 0) ok = ReadPelvisZ(eng, mesh, boneUse_, &pz);
        else for (int k = 0; k < 3 && !ok; ++k) if (ReadPelvisZ(eng, mesh, k, &pz) && std::fabs(pz - centerZcm) < 300.0) { boneUse_ = k; ok = true; MevrGameLog("[legs] кость таза: %s (z=%.0f, центр pawn=%.0f)", k == 0 ? "Pelvis" : k == 1 ? "Hips" : "Root", pz, centerZcm); }
        if (!ok || !fnBone_) { legCorrUU_ *= std::exp(-dt * 6.0); if (!o.grounded && nw - legLogT_ > 1000) { legLogT_ = nw; MevrGameLog("[legs] кость не прочиталась (use=%d mesh=%08x)", boneUse_, (unsigned)mesh); } return; }
        pz += o.vel.y * 100.0 * dt * legLagFr_;   // кость читается с прошлого кадра анимации: при быстром падении она выше настоящей на v*dt — без поправки меш опускался слишком низко («ноги улетают вниз быстрее»)
        const double gap = eyeZcm - pz;
        const bool standing = o.grounded && !tb.tucked && !tb.climbing && !core_->trv().slidingNow() && curHH_ > 80.0 && !rolling;
        if (standing && gap > 40.0 && gap < 160.0) { legRefGap_ = legHaveRef_ ? legRefGap_ + (gap - legRefGap_) * std::min(1.0, dt / 1.5) : gap; legHaveRef_ = true; }
        const bool air = !o.grounded && !rolling && dipT_ < 0 && !core_->trv().slidingNow();   // воздух, трос и хват: одно правило — таз на эталонном расстоянии от головы   // при поджатии таз и так иначе относительно головы
        // 21.11 «ноги в камере»: закон — core/leg_level.hpp. Seed на входе в вис кладёт целевую поправку сразу (не разгон с нуля),
        // таз слишком близко — сход быстрее (до 30/с), клэмп вниз -legCorrMaxUU_ (логи: -75 не хватало). Земля: мгновенно 0 — ноги пристёгнуты к полу, разрыв гасит клэмп F2.
        const bool climbBegan = tb.climbing && !legWasClimbing_; legWasClimbing_ = tb.climbing;
        mevr::LegLevelIn li; li.dt = dt; li.grounded = o.grounded; li.air = air; li.climbingBegan = climbBegan; li.haveRef = legHaveRef_;
        li.gap = gap; li.refGap = legRefGap_; li.corr = legCorrUU_; li.biasUu = legBiasUU_; li.maxDownUu = legCorrMaxUU_; li.maxUpUu = 75.0; li.hardGapUu = legHardGapUU_;
        const mevr::LegLevelOut lo = mevr::LegLevelStep(li);
        if (lo.seeded && nw - legSeedLogT_ > 1000) { legSeedLogT_ = nw; MevrGameLog("[legs] вход в вис: seed поправки %.1f (глаз-таз=%.0f эталон=%.0f)", lo.corr, gap, legRefGap_); }
        if (lo.hardClamped && nw - legSeedLogT_ > 1000) { legSeedLogT_ = nw; MevrGameLog("[legs] жёсткий пол таза: поправка %.1f (глаз-таз=%.0f — рывок перехвата)", lo.corr, gap); }
        if (air && gap < 60.0 && nw - legDbgT_ > 100) { legDbgT_ = nw;   // 22.11 вечер: точная геометрия вторжений для разбора (если клэмпы снова не удержат)
            MevrGameLog("[legdbg] глаз=%.0f таз=%.0f gap=%.0f corr=%.1f упор=%s пол=%s hh=%.0f согнут=%d", eyeZcm, pz, gap, legCorrUU_, legCorrUU_ <= -legCorrMaxUU_ + 0.5 ? "ДА" : "нет", std::isfinite(sLegFloorZ_) ? "есть" : "нет", curHH_, (int)tb.tucked); }
        legCorrUU_ = lo.corr;
        if ((air || !o.grounded) && nw - legLogT_ > 250) { legLogT_ = nw; MevrGameLog("[legs] %s глаз=%.0f таз=%.0f центр=%.0f hh=%.0f голова-таз=%.0f эталон=%.0f поправка=%.1f режим=%d согнут=%d масштаб=%.2f", air ? "воздух" : "земля/прочее", eyeZcm, pz, centerZcm, curHH_, gap, legRefGap_, legCorrUU_, (int)core_->trv().mode(), (int)tb.tucked, bodyScale_); }
    }
    // Мат: спрашиваем нативный TdMove_Landing.IsLandingOnSoftObject (смотрит физ. материал под ногами, bEnableSoftLanding) у Moves[20] этого pawn.
    uint32_t fnSoftObj_ = 0; int oMvsM_ = -2, softRet_ = -1, softSize_ = 0; bool softObjTried_ = false;
    bool SoftSurfaceUnderfoot(EngineLink& eng, uint32_t pawn) {
        auto& rf = eng.refl();
        if (!softObjTried_) { softObjTried_ = true;
            const uint32_t tp = rf.FindClass("TdPawn"), lc = rf.FindClass("TdMove_Landing");
            oMvsM_ = tp ? rf.PropOffset(tp, "Moves") : -1; fnSoftObj_ = lc ? rf.FindFunction(lc, "IsLandingOnSoftObject") : 0;
            softSize_ = fnSoftObj_ ? FnParamsOrdered(eng, fnSoftObj_, nullptr, 0, &softRet_) : 0;
            MevrGameLog("[mat] Moves@%d IsLandingOnSoftObject=%08X размер=%d ret@%d", oMvsM_, fnSoftObj_, softSize_, softRet_); }
        if (!fnSoftObj_ || oMvsM_ < 0 || softRet_ < 0 || softRet_ + 4 > softSize_ || softSize_ > 16) return false;
        uint32_t data = 0, mv = 0, vt = 0, pe = 0;
        if (!rf.U32(pawn + oMvsM_, &data) || !data || !rf.U32(data + 20 * 4, &mv) || !mv || !rf.U32(mv, &vt) || !vt || !rf.U32(vt + 61 * 4, &pe) || !EngineLink::IsExecutable(pe)) return false;
        unsigned char buf[16] = {};
        if (!RawCall(pe, mv, fnSoftObj_, buf)) return false;
        uint32_t r = 0; std::memcpy(&r, buf + softRet_, 4);
        MevrGameLog("[mat] IsLandingOnSoftObject -> %u", r & 1u);
        return (r & 1u) != 0;
    }
    uint32_t dbIAddr_ = 0, dbIClr_ = 0, dbIMask_ = 0; DWORD dbRel_ = 0;
    std::vector<uint32_t> iwObjs_; DWORD iwNext_ = 0; int iwLeft_ = 0;
    uint32_t dbEv_ = 0, dbAddr_ = 0, dbBits_ = 0, dbImpMask_ = 0; DWORD dbT_ = 0;
    // Езда на подвижной базе (лифт): нативный TdInElevator ставит pawn.Base = кабина, но тело ведёт наш Traversal и платформу не замечает (лог 14.11: кнопка нажата, pawn стоит на z=3322).
    // Сдвигаем тело на приращение положения базы между тиками. Только InterpActor/Mover и только небольшие шаги.
    DWORD rideStopT_ = 0; int rideDump_ = 0; uint32_t rideBase_ = 0; float ridePrev_[3] = {}; bool rideHave_ = false; DWORD rideLogT_ = 0;
    void RideTick(EngineLink& eng, uint32_t pawn) {
        auto& rf = eng.refl(); static int oB = -2; static uint32_t clsI = 0;
        if (oB == -2) { const uint32_t pc = rf.FindClass("Actor"); oB = pc ? rf.PropOffset(pc, "Base") : -1; clsI = rf.FindClass("InterpActor"); }
        uint32_t base = 0; if (oB < 0 || !rf.U32(pawn + oB, &base) || !base || !clsI || !rf.IsA(rf.ClassOf(base), clsI)) { if (rideBase_) MevrGameLog("[ride] база снята (была %08X)", rideBase_); rideBase_ = 0; rideHave_ = false; return; }
        float p[3] = {}; if (!ReadLoc(eng, base, p)) { rideHave_ = false; return; }
        if (base == rideBase_ && rideHave_) {
            const float dx = p[0] - ridePrev_[0], dy = p[1] - ridePrev_[1], dz = p[2] - ridePrev_[2];
            if ((dx != 0 || dy != 0 || dz != 0) && std::fabs(dx) < 400 && std::fabs(dy) < 400 && std::fabs(dz) < 400) {
                rideStopT_ = 0; rideDump_ = 0; auto& b = core_->trv().body; b.x += dy / 100.0; b.z += -dx / 100.0; b.c += dz / 100.0;
                const DWORD nw = GetTickCount(); if (nw - rideLogT_ > 500) { rideLogT_ = nw; MevrGameLog("[ride] база %s %08X сдвиг за тик (%.1f,%.1f,%.1f) uu, база z=%.0f", rf.ObjName(base).c_str(), base, dx, dy, dz, p[2]); }
            }
            else {   // кабина стоит: через 1.5 и 5 с после остановки перечислить InterpActor рядом (двери лифта)
                const DWORD nw = GetTickCount(); if (!rideStopT_) rideStopT_ = nw ? nw : 1;
                const DWORD el = nw - rideStopT_;
                if ((rideDump_ == 0 && el > 1500) || (rideDump_ == 1 && el > 5000)) {
                    ++rideDump_; float pl[3], vl[3]; uint8_t ph = 0, mvs = 0; eng.ReadPawnBasic(pawn, pl, vl, &ph, &mvs);
                    MevrGameLog("[ride-end] кабина стоит %.1f с, pawn z=%.0f, база z=%.0f", el / 1000.f, pl[2], p[2]);
                    for (uint32_t i = 0; i < rf.NumObjects(); ++i) { const uint32_t o = rf.Obj(i); if (!o || rf.ClassOf(o) != clsI) continue; float q[3]; if (!ReadLoc(eng, o, q)) continue;
                        const float ddx = q[0] - pl[0], ddy = q[1] - pl[1], ddz = q[2] - pl[2]; if (ddx*ddx + ddy*ddy + ddz*ddz > 900.f*900.f) continue;
                        MevrGameLog("[ride-end]   %s %08X (%.0f,%.0f,%.0f) d=(%.0f,%.0f,%.0f)", rf.ObjName(o).c_str(), o, q[0], q[1], q[2], ddx, ddy, ddz); }
                }
            }
        } else MevrGameLog("[ride] pawn.Base = %s %08X (%.0f,%.0f,%.0f)", rf.ObjName(base).c_str(), base, p[0], p[1], p[2]);
        if (base != rideBase_) { rideStopT_ = 0; rideDump_ = 0; }
        rideBase_ = base; ridePrev_[0] = p[0]; ridePrev_[1] = p[1]; ridePrev_[2] = p[2]; rideHave_ = true;
    }   // отложенный импульс выхода 3 кнопки
    // Опоры, которые едут (T-25A14A44): тело ведёт наш Traversal при Physics=Flying, поэтому игровой Base от пола не приходит
    // и движущуюся опору надо догонять самим. Раз в 5 с собираем InterpActor уровня (bounds + компонент), каждый тик ищем
    // опору под ступнями и добавляем телу дельту её положения между тиками. Работает для любой такой опоры, не для этой балки.
    struct MoverRec { uint32_t actor = 0, comp = 0; mevr::SupportBox box; };
    std::vector<MoverRec> movers_; uint32_t moverPawn_ = 0; DWORD moverScanT_ = 0, moverLogT_ = 0; int moverPick_ = -2; bool moverAny_ = false;
    double moverCarry_[3] = {};   // сдвиг опоры за тик в осях UE, uu: добавляется к цели pawn
    void MoverScan(EngineLink& eng) {
        auto& rf = eng.refl(); const uint32_t cls = rf.FindClass("InterpActor");
        movers_.clear(); if (!cls) return;
        const uint32_t primCls = rf.FindClass("PrimitiveComponent");
        const int oBnd = primCls ? rf.PropOffset(primCls, "Bounds") : -1;
        const int oColl = rf.PropOffset(rf.FindClass("Actor"), "CollisionComponent"), oSmc = rf.PropOffset(cls, "StaticMeshComponent");
        if (oBnd < 0) return;
        for (uint32_t i = 0; i < rf.NumObjects() && movers_.size() < 400; ++i) {
            const uint32_t ob = rf.Obj(i); if (!ob) continue; const uint32_t c = rf.ClassOf(ob);
            if (!c || !rf.IsA(c, cls) || rf.ObjName(ob).find("Default__") == 0) continue;
            uint32_t comp = 0;
            if (!(oColl >= 0 && rf.U32(ob + oColl, &comp) && comp) && oSmc >= 0) rf.U32(ob + oSmc, &comp);
            if (!comp) continue;
            float b[7] = {}; if (!rf.ReadBytes(comp + oBnd, b, sizeof b) || !(b[3] > 0 && b[4] > 0 && b[5] > 0)) continue;
            movers_.push_back({ob, comp, {b[0], b[1], b[2], b[3], b[4], b[5]}});
        }
        MevrGameLog("[mover] опор-актёров уровня: %d", int(movers_.size()));
    }
    DWORD moverCarryT_ = 0, moverVelT_ = 0, moverAirT_ = 0, moverGroundT_ = 0; uint32_t moverStickActor_ = 0; bool moverVelDone_ = false; double moverVel_[3] = {};
    void MoverCarryTick(EngineLink& eng, uint32_t pawn, const mevr::DriveOut& o) {
        const DWORD nw = GetTickCount();
        if (pawn != moverPawn_ || nw - moverScanT_ > 5000) { moverPawn_ = pawn; moverScanT_ = nw; MoverScan(eng); moverPick_ = -2; }
        if (movers_.empty()) return;
        auto& rf = eng.refl(); static int oBnd = -2;
        if (oBnd == -2) { const uint32_t pc = rf.FindClass("PrimitiveComponent"); oBnd = pc ? rf.PropOffset(pc, "Bounds") : -1; }
        if (oBnd < 0) return;
        std::vector<mevr::SupportBox> cur(movers_.size());
        for (size_t i = 0; i < movers_.size(); ++i) {
            float b[7] = {}; mevr::SupportBox& s = cur[i]; s = movers_[i].box;
            if (rf.ReadBytes(movers_[i].comp + oBnd, b, sizeof b)) { s.cx = b[0]; s.cy = b[1]; s.cz = b[2]; s.ex = b[3]; s.ey = b[4]; s.ez = b[5]; }
        }
        const double feet[3] = {-o.feet.z * 100.0, o.feet.x * 100.0, o.feet.y * 100.0};
        // 29.11 (лог 21:41, у поезда 3 актёра: вагоны 4536BE00/4536FA00 и «нос» 45367800 с боксом на 1100 uu выше крыши): опора липкая — один актёр, пока ноги над ним; в полёте остаётся только последняя опора с земли (раньше допуск 300 uu подхватывал бокс носа, перенос шёл по его сдвигу)
        const auto overBox = [&](size_t i, double tol, double margin) { const mevr::SupportBox& b = cur[i];
            if (b.ex <= 0 || b.ey <= 0 || b.ez <= 0) return false;
            return std::fabs(feet[0] - b.cx) <= b.ex + margin && std::fabs(feet[1] - b.cy) <= b.ey + margin && std::fabs(feet[2] - (b.cz + b.ez)) <= tol; };
        int stickIdx = -1; if (moverStickActor_) for (size_t i = 0; i < movers_.size(); ++i) if (movers_[i].actor == moverStickActor_) { stickIdx = int(i); break; }
        int pick = -1;
        if (o.grounded) {
            if (stickIdx >= 0 && overBox(size_t(stickIdx), 10.0, 0.0)) pick = stickIdx;
            else pick = mevr::PickSupport(feet, cur.data(), int(cur.size()), 10.0);
            if (pick >= 0) { moverStickActor_ = movers_[pick].actor; moverGroundT_ = nw; }
        } else if (moverGroundT_ && nw - moverGroundT_ < 1500 && stickIdx >= 0 && overBox(size_t(stickIdx), 300.0, 50.0)) pick = stickIdx;
        if (pick != moverPick_) {
            moverPick_ = pick;
            if (pick >= 0) MevrGameLog("[mover] опора под ногами: %s %08X центр=(%.0f,%.0f,%.0f) полуразмеры=(%.0f,%.0f,%.0f)", rf.ObjName(movers_[pick].actor).c_str(), movers_[pick].actor, cur[pick].cx, cur[pick].cy, cur[pick].cz, cur[pick].ex, cur[pick].ey, cur[pick].ez);
        }
        moverCarry_[0] = moverCarry_[1] = moverCarry_[2] = 0.0;
        if (pick >= 0) {
            const auto cd = mevr::CarryDelta(movers_[pick].box, cur[pick], 200.0);
            if (cd.moved) {
                moverCarry_[0] = cd.dx; moverCarry_[1] = cd.dy; moverCarry_[2] = cd.dz;
                if (nw - moverLogT_ > 500) { moverLogT_ = nw; MevrGameLog("[mover] везёт %s: сдвиг за тик (%.1f,%.1f,%.1f) uu", rf.ObjName(movers_[pick].actor).c_str(), cd.dx, cd.dy, cd.dz); }
            }
        }
        { static DWORD dl = 0; if ((pick >= 0 || moverPick_ >= 0) && nw - dl > 250) { dl = nw;
            MevrGameLog("[mover-dbg] pick=%d актёр=%08X земля=%d carry=(%.1f,%.1f,%.1f) ноги=(%.0f,%.0f,%.0f) верх бокса=%.0f", pick, pick >= 0 ? movers_[pick].actor : 0u, int(o.grounded), moverCarry_[0], moverCarry_[1], moverCarry_[2], feet[0], feet[1], feet[2], pick >= 0 ? cur[pick].cz + cur[pick].ez : 0.0); } }
        for (size_t i = 0; i < movers_.size(); ++i) movers_[i].box = cur[i];
        moverAny_ = pick >= 0;
    }   // отложенный импульс выхода 3 кнопки
    uint32_t OutputLinkStride(EngineLink& eng) {
        auto& rf = eng.refl(); uint32_t st = 0;
        for (uint32_t i = 0; i < rf.NumObjects() && !st; ++i) { const uint32_t o = rf.Obj(i); if (!o || rf.ClassName(o) != "ScriptStruct" || rf.ObjName(o) != "SeqOpOutputLink") continue; for (const auto& m : rf.Members(o)) st = std::max(st, m.off + m.size); }
        return (st + 3) & ~3u;
    }
    void DirectButtonPending(EngineLink& eng) {
        SwitchWatch(eng);
        if (sdT1_ && (int)(GetTickCount() - sdT1_) >= 0) { sdT1_ = 0; StreamingDump(eng, "+4 с"); }
        if (sdT2_ && (int)(GetTickCount() - sdT2_) >= 0) { sdT2_ = 0; StreamingDump(eng, "+10 с"); }
        if (iwLeft_ > 0 && (int)(GetTickCount() - iwNext_) >= 0) {   // разведка лифта: проигрываются ли и заканчиваются ли Matinee (SeqAct_Interp) цепочки кнопки
            iwNext_ = GetTickCount() + 2000; --iwLeft_; auto& rf = eng.refl(); const uint32_t ic = rf.FindClass("SeqAct_Interp"); const int po = ic ? rf.PropOffset(ic, "Position") : -1, ro = ic ? rf.PropOffset(ic, "PlayRate") : -1;
            for (const uint32_t o : iwObjs_) { if (!ObjAlive(eng, o)) { MevrGameLog("[interp] %08x объект уже не жив", o); continue; }
                uint32_t pa = 0, pm = 0, ua = 0, um = 0, ra = 0, rm = 0, v = 0; float pos = -1.f, rate = -1.f; int pl = -1, pz = -1, rv = -1;
                if (rf.BoolLoc(o, ic, "bIsPlaying", &pa, &pm) && rf.U32(pa, &v)) pl = (v & pm) != 0; if (rf.BoolLoc(o, ic, "bPaused", &ua, &um) && rf.U32(ua, &v)) pz = (v & um) != 0; if (rf.BoolLoc(o, ic, "bReversePlayback", &ra, &rm) && rf.U32(ra, &v)) rv = (v & rm) != 0;
                if (po >= 0) rf.ReadBytes(o + po, &pos, 4); if (ro >= 0) rf.ReadBytes(o + ro, &rate, 4);
                MevrGameLog("[interp] %s (%08x) играет=%d пауза=%d назад=%d позиция=%.2f скорость=%.2f", rf.ObjName(o).c_str(), o, pl, pz, rv, pos, rate); }
            if (iwLeft_ <= 0) iwObjs_.clear(); }
        if (dbRel_ && (int)(GetTickCount() - dbRel_) >= 0) {   // отпускаем latent-событие кнопки
            dbRel_ = 0; uint32_t cur = 0;
            if (ObjAlive(eng, dbEv_) && eng.mem().Read(dbIAddr_, &cur, 4)) { cur &= ~dbIMask_; eng.mem().Write(dbIAddr_, &cur, 4);
                uint32_t imp = 0; const bool rd = eng.mem().Read(dbAddr_, &imp, 4);   // Kismet обработал выход 3 -> bHasImpulse сброшен
                MevrGameLog("[hand-button-direct] bInteract снят; импульс выхода 3 поглощён Kismet=%d", rd ? int(!(imp & dbImpMask_)) : -1); }
        }
        if (!dbT_ || (int)(GetTickCount() - dbT_) < 0) return; dbT_ = 0;
        if (!ObjAlive(eng, dbEv_)) return;
        bool viaFn = false;
        {   // настоящая активация выхода: ForceActivateOutput ставит связанные операции в очередь Kismet (простая запись бита этого не делает)
            auto& rf = eng.refl(); const uint32_t so = rf.FindClass("SequenceOp"); const uint32_t fn = so ? rf.FindFunction(so, "ForceActivateOutput") : 0;
            int arg = -1, ret = -1; unsigned char pr[64] = {}; const int sz = fn ? FnParamsOrdered(eng, fn, &arg, 1, &ret) : 0;
            uint32_t vt = 0, pe = 0; rf.U32(dbEv_, &vt); if (vt) rf.U32(vt + 61 * 4, &pe);
            if (fn && sz > 0 && sz <= (int)sizeof pr && arg >= 0 && arg + 4 <= sz && EngineLink::IsExecutable(pe)) { const int32_t idx = 3; std::memcpy(pr + arg, &idx, 4); viaFn = RawCall(pe, dbEv_, fn, pr); }
            MevrGameLog("[hand-button-direct] ForceActivateOutput(3): fn=%08x вызван=%d", fn, int(viaFn)); }
        const bool ok = viaFn ? true : eng.mem().Write(dbAddr_, &dbBits_, 4); MevrGameLog("[hand-button-direct] выход 3: импульс записан=%d", int(ok));
        dbRel_ = GetTickCount() + 600; if (!dbRel_) dbRel_ = 1;
    }
    // Разведка (только чтение): цепочка Kismet за событием кнопки — какие узлы связаны с выходами. Нужна, чтобы понять, почему прямой зачёт выхода 0 не запускает лифт.
    struct KismetLinkLayout {
        uint32_t outSt = 0, ioSt = 0; int opOut = -1;
        uint32_t linksOff = 0, outStride = 0, linkOpOff = 0, ioStride = 0, delayOff = 0;
        bool ok() const { return outSt && ioSt && opOut >= 0 && outStride && ioStride; }
    };
    KismetLinkLayout FindKismetLinkLayout(EngineLink& eng) {
        KismetLinkLayout lay;
        auto& rf = eng.refl();
        for (uint32_t i = 0; i < rf.NumObjects() && !(lay.outSt && lay.ioSt); ++i) { const uint32_t o = rf.Obj(i); if (!o || rf.ClassName(o) != "ScriptStruct") continue; const std::string n = rf.ObjName(o); if (n == "SeqOpOutputLink") lay.outSt = o; else if (n == "SeqOpOutputInputLink") lay.ioSt = o; }
        lay.opOut = rf.PropOffset(rf.FindClass("SequenceOp"), "OutputLinks");
        if (!lay.outSt || !lay.ioSt || lay.opOut < 0) return lay;
        for (const auto& m : rf.Members(lay.outSt)) { lay.outStride = std::max(lay.outStride, m.off + m.size); if (m.name == "Links") lay.linksOff = m.off; if (m.name == "ActivateDelay") lay.delayOff = m.off; }
        for (const auto& m : rf.Members(lay.ioSt)) { lay.ioStride = std::max(lay.ioStride, m.off + m.size); if (m.name == "LinkedOp") lay.linkOpOff = m.off; }
        lay.outStride = (lay.outStride + 3) & ~3u; lay.ioStride = (lay.ioStride + 3) & ~3u;
        return lay;
    }
    // Разведка (только чтение): цепочка Kismet за событием кнопки — какие узлы связаны с выходами. Нужна, чтобы понять, почему прямой зачёт выхода 0 не запускает лифт.
    // Разведка лифта: реальные стриминг-уровни мира (WorldInfo.StreamingLevels): пакет, нужно ли грузить/показывать, загружен ли уровень.
    void StreamingDump(EngineLink& eng, const char* tag) {
        auto& rf = eng.refl(); const uint32_t wc = rf.FindClass("WorldInfo"), lc = rf.FindClass("LevelStreaming"); if (!wc || !lc) { MevrGameLog("[stream] %s: нет классов WorldInfo/LevelStreaming", tag); return; }
        const int so = rf.PropOffset(wc, "StreamingLevels"); int shown = 0, wi = 0;
        for (uint32_t i = 0; i < rf.NumObjects() && wi < 3; ++i) { const uint32_t ob = rf.Obj(i); if (!ob || rf.ClassOf(ob) != wc) continue; const std::string nm = rf.ObjName(ob); if (nm.find("Default") != std::string::npos) continue; ++wi;
            uint32_t d = 0, n = 0; if (so >= 0) { rf.U32(ob + so, &d); rf.U32(ob + so + 4, &n); }
            MevrGameLog("[stream] %s: WorldInfo %s (%08x) StreamingLevels@%d число=%u", tag, nm.c_str(), ob, so, n);
            for (uint32_t k = 0; d && k < n && k < 40; ++k) { uint32_t lv = 0; if (!rf.U32(d + k * 4, &lv) || !lv) continue; ++shown;
                const uint32_t cls = rf.ClassOf(lv); const int po = rf.PropOffset(lc, "PackageName"); uint32_t pn = 0; if (po >= 0) rf.U32(lv + po, &pn);
                uint32_t a1 = 0, m1 = 0, a2 = 0, m2 = 0, v1 = 0, v2 = 0; const bool b1 = rf.BoolLoc(lv, lc, "bShouldBeLoaded", &a1, &m1) && rf.U32(a1, &v1), b2 = rf.BoolLoc(lv, lc, "bShouldBeVisible", &a2, &m2) && rf.U32(a2, &v2);
                const int lo = rf.PropOffset(lc, "LoadedLevel"); uint32_t ll = 0; if (lo >= 0) rf.U32(lv + lo, &ll);
                if (k == 2 || k == 3 || k == 8 || k == 13) { std::string fl; for (const auto& m : rf.Members(lc)) { if (m.cls != "BoolProperty") continue; uint32_t bv = 0; if (rf.U32(lv + m.off, &bv)) { fl += m.name; fl += (bv & m.mask) ? "=1 " : "=0 "; } } MevrGameLog("[stream]   [%u] флаги: %s", k, fl.c_str()); }
                MevrGameLog("[stream]   [%u] %s (%s) пакет '%s' грузить=%d видим=%d LoadedLevel=%08x", k, rf.ObjName(lv).c_str(), rf.ObjName(cls).c_str(), pn ? rf.Name(pn).c_str() : "-", b1 ? (int)((v1 & m1) != 0) : -1, b2 ? (int)((v2 & m2) != 0) : -1, ll); } }
        if (!wi) MevrGameLog("[stream] %s: живого WorldInfo не найдено", tag);
    }
    // Обход зависания лифта: первый узел MultiLevelStreaming остаётся активным, хотя его уровни уже выгружены (у пользователя; в харнессе завершается за 2 с).
    // Делаем за узлы: включаем загрузку уровней второго узла и после их загрузки запускаем событие Send_elevator_up штатным SequenceEvent.CheckActivate.
    uint32_t lrPawn_ = 0; DWORD lrStuck_ = 0, lrT_ = 0; int lrStage_ = 0; std::vector<uint32_t> lrMlsT_, lrEvs_; bool lrForce_ = false;   // 30.11: цели загрузки и события — списки (второй лифт: Avenue_Stream_Finished)
    void LiftRescue(EngineLink& eng) {
        auto& rf = eng.refl(); const DWORD nw = GetTickCount();
        const uint32_t so3 = rf.FindClass("SequenceOp"); uint32_t bo3 = 0, bm3 = 0; if (!so3 || !rf.BoolLoc(0, so3, "bActive", &bo3, &bm3)) return;
        auto act = [&](uint32_t o) { uint32_t v = 0; rf.U32(o + bo3, &v); return (v & bm3) != 0; };
        std::vector<uint32_t> mls, evs, evs2; const int eno = rf.PropOffset(rf.FindClass("SeqEvent_RemoteEvent"), "EventName");
        for (uint32_t o : cnNodes_) { if (!ObjAlive(eng, o)) continue; const std::string cn = rf.ObjName(rf.ClassOf(o)); if (cn.find("MultiLevel") != std::string::npos) mls.push_back(o);
            else if (cn.find("RemoteEvent") != std::string::npos && eno >= 0) { uint32_t ni = 0; if (rf.U32(o + eno, &ni) && ni && ni < 400000) { if (rf.Name(ni) == "Send_elevator_up") evs.push_back(o); else if (rf.Name(ni) == "Avenue_Stream_Finished") evs2.push_back(o); } } }
        if (evs.empty()) evs = evs2;   // 30.11: лифт на Avenue (Escape_St1): тот же зависший MLS, событие завершения — Avenue_Stream_Finished (чекпоинт + вторая анимация лифта)
        if (lrStage_ == 0) {
            if (mls.size() < 2 || evs.empty()) return;
            int stuckIdx = -1; for (size_t q = 0; q < mls.size(); ++q) if (act(mls[q])) { stuckIdx = (int)q; break; }
            if (stuckIdx >= 0 && !lrStuck_) { lrStuck_ = nw; if (!lrStuck_) lrStuck_ = 1; } if (stuckIdx < 0) lrStuck_ = 0;
            if (!lrForce_ && !(lrStuck_ && (int)(nw - lrStuck_) >= 4000)) return;
            lrMlsT_.clear(); for (size_t q = 0; q < mls.size(); ++q) if ((int)q != stuckIdx && !(stuckIdx < 0 && q == 0)) lrMlsT_.push_back(mls[q]);
            lrEvs_ = evs; lrStage_ = 1; lrT_ = nw; int set = 0;
            const uint32_t lcl = rf.FindClass("LevelStreaming");
            for (uint32_t m2n : lrMlsT_) { const int lo = rf.PropOffset(rf.ClassOf(m2n), "Levels"); uint32_t d = 0, n = 0; if (lo >= 0) { rf.U32(m2n + lo, &d); rf.U32(m2n + lo + 4, &n); }
                for (uint32_t q = 0; d && q < n && q < 40; ++q) { uint32_t lv = 0; rf.U32(d + q * 12, &lv); if (!lv || !ObjAlive(eng, lv)) continue;
                    for (const char* nm : {"bShouldBeLoaded", "bShouldBeVisible"}) { uint32_t a2 = 0, m2 = 0, v = 0; if (rf.BoolLoc(lv, lcl, nm, &a2, &m2) && rf.U32(a2, &v)) { v |= m2; eng.mem().Write(a2, &v, 4); ++set; } } } }
            MevrGameLog("[lift-rescue] узел стриминга завис (%s): зависший %08x, включаю загрузку уровней %d других узлов, событий завершения %d, записано флагов=%d", lrForce_ ? "тест" : "4 с", stuckIdx >= 0 ? mls[stuckIdx] : 0, (int)lrMlsT_.size(), (int)lrEvs_.size(), set); return; }
        if (lrStage_ == 1) {
            const uint32_t lcl = rf.FindClass("LevelStreaming"); const int ll = rf.PropOffset(lcl, "LoadedLevel"); int loaded = 0, total = 0;
            for (uint32_t m2n : lrMlsT_) { const int lo = rf.PropOffset(rf.ClassOf(m2n), "Levels"); uint32_t d = 0, n = 0; if (lo >= 0) { rf.U32(m2n + lo, &d); rf.U32(m2n + lo + 4, &n); }
                for (uint32_t q = 0; d && q < n && q < 40; ++q) { uint32_t lv = 0, l = 0; rf.U32(d + q * 12, &lv); if (!lv || !ObjAlive(eng, lv)) continue; ++total; if (ll >= 0 && rf.U32(lv + ll, &l) && l) ++loaded; } }
            if (!(loaded >= total && total) && (int)(nw - lrT_) < 20000) return;
            const uint32_t sec = rf.FindClass("SequenceEvent"); const uint32_t fn = sec ? rf.FindFunction(sec, "CheckActivate") : 0; int offs[5] = {-1, -1, -1, -1, -1}, ret = -1; unsigned char pr[128] = {};
            const int sz = fn ? FnParamsOrdered(eng, fn, offs, 5, &ret) : 0; bool ok = false; int nok = 0;
            for (uint32_t evo : lrEvs_) { if (!ObjAlive(eng, evo)) continue; uint32_t vt = 0, pe = 0; rf.U32(evo, &vt); if (vt) rf.U32(vt + 61 * 4, &pe); unsigned char pr2[128] = {};
                if (fn && sz > 0 && sz <= (int)sizeof pr2 && offs[0] >= 0 && EngineLink::IsExecutable(pe)) { std::memcpy(pr2 + offs[0], &lrPawn_, 4); if (offs[1] >= 0) std::memcpy(pr2 + offs[1], &lrPawn_, 4); if (RawCall(pe, evo, fn, pr2)) { ++nok; ok = true; std::memcpy(pr, pr2, sizeof pr); } } }
            MevrGameLog("[lift-rescue] уровни загружены %d из %d; CheckActivate(событие завершения): fn=%08x вызвано=%d из %d результат=%d", loaded, total, fn, nok, (int)lrEvs_.size(), (ok && ret >= 0 && ret < (int)sizeof pr) ? int(pr[ret]) : -1);
            lrStage_ = 2; }
    }
    DWORD sdT1_ = 0, sdT2_ = 0; DWORD mlsT_ = 0; std::vector<uint32_t> cnNodes_; std::vector<std::pair<uint32_t,uint32_t>> cnLast_;
    // Лифт после босса: Switch за кнопкой пропускает импульс только при подходящем значении своей переменной Index. Следим за значением (лог при смене) и, если оно не совпадает с Indices[0], выставляем (параметр button.fixSwitch, по умолчанию вкл.).
    uint32_t tdUsedEv_ = 0; static inline std::atomic<bool> sFixTrigger{true}; DWORD tuLogT_ = 0; uint32_t tuLast_[3] = {0xFFFFFFFF, 0xFFFFFFFF, 0xFFFFFFFF};
    std::vector<uint32_t> swfList_; DWORD swfScanT_ = 0, swfPollT_ = 0; int swfLast_[8] = {}; static inline std::atomic<bool> sFixSwitch{true};
    bool SwitchVar(EngineLink& eng, uint32_t sw, uint32_t* varObj, int* valOff, std::string* desc) {
        auto& rf = eng.refl(); static uint32_t st = 0, soc = 0; static int linkedOff = -1, descOff = -1, vlOff = -1; static uint32_t stride = 0;
        if (!st) { for (uint32_t i = 0; i < rf.NumObjects() && !st; ++i) { const uint32_t o = rf.Obj(i); if (o && rf.ClassName(o) == "ScriptStruct" && rf.ObjName(o) == "SeqVarLink") st = o; }
            if (st) { for (const auto& m : rf.Members(st)) { stride = std::max(stride, m.off + m.size); if (m.name == "LinkedVariables") linkedOff = (int)m.off; if (m.name == "LinkDesc") descOff = (int)m.off; } stride = (stride + 3) & ~3u; }
            soc = rf.FindClass("SequenceOp"); vlOff = soc ? rf.PropOffset(soc, "VariableLinks") : -1; }
        if (!st || linkedOff < 0 || vlOff < 0 || !stride) return false;
        uint32_t d = 0, n = 0; if (!rf.U32(sw + vlOff, &d) || !rf.U32(sw + vlOff + 4, &n) || !d || n > 8) return false;
        for (uint32_t k = 0; k < n; ++k) { const uint32_t base = d + k * stride; uint32_t ld = 0, ln = 0; rf.U32(base + linkedOff, &ld); rf.U32(base + linkedOff + 4, &ln);
            std::string ds; if (descOff >= 0) { uint32_t sp = 0, sn = 0; rf.U32(base + descOff, &sp); rf.U32(base + descOff + 4, &sn); for (uint32_t c = 0; sp && c + 1 < sn && c < 16; ++c) { uint16_t w = 0; if (!rf.ReadBytes(sp + c * 2, &w, 2)) break; ds += (char)(w < 128 ? w : '?'); } }
            for (uint32_t j = 0; ld && j < ln && j < 2; ++j) { uint32_t var = 0; if (!rf.U32(ld + j * 4, &var) || !var) continue; const uint32_t vc = rf.ClassOf(var); const int vo = rf.PropOffset(vc, "IntValue");
                if (vo >= 0 && (ds == "Index" || ds.empty())) { *varObj = var; *valOff = vo; if (desc) *desc = ds + "/" + rf.ObjName(vc); return true; } } }
        return false;
    }
    // Дамп узла Kismet: поля класса и родителей (до SequenceOp включительно, значения как int) и флаги выходов bHasImpulse/bDisabled.
    void OpDump(EngineLink& eng, uint32_t op, const char* tag) {
        auto& rf = eng.refl(); const KismetLinkLayout lay = FindKismetLinkLayout(eng); uint32_t outSt = lay.outSt;
        std::string line; int part = 0;
        for (uint32_t c = rf.ClassOf(op), depthC = 0; c && depthC < 6; ++depthC) { const std::string cn = rf.ObjName(c);
            for (const auto& m : rf.Members(c)) { if (m.size > 4 && m.name.find("Links") != std::string::npos) continue; if (m.size > 4) continue; uint32_t v = 0; rf.U32(op + m.off, &v); if (m.mask) v = (v & m.mask) != 0; char b[96]; snprintf(b, sizeof b, " %s.%s@%u=%d", cn.c_str(), m.name.c_str(), m.off, (int)v); line += b;
                if (line.size() > 700) { MevrGameLog("[opdump] %s%s", tag, line.c_str()); line.clear(); ++part; } }
            if (cn == "SequenceOp") break; uint32_t sup = 0; if (!rf.U32(c + 0x3C, &sup) || sup == c) break; c = sup; }
        if (!line.empty()) MevrGameLog("[opdump] %s%s", tag, line.c_str());
        if (!lay.ok() || !outSt) return; int hi = -1, di = -1; uint32_t hm = 0, dm = 0;
        for (const auto& m : rf.Members(outSt)) { if (m.name == "bHasImpulse") { hi = (int)m.off; hm = m.mask; } if (m.name == "bDisabled") { di = (int)m.off; dm = m.mask; } }
        uint32_t d = 0, n = 0; if (!rf.U32(op + lay.opOut, &d) || !rf.U32(op + lay.opOut + 4, &n) || !d || n > 16) return;
        for (uint32_t k = 0; k < n; ++k) { const uint32_t lo = d + k * lay.outStride; uint32_t vh = 0, vd = 0; if (hi >= 0) rf.U32(lo + hi, &vh); if (di >= 0) rf.U32(lo + di, &vd);
            uint32_t ln = 0; rf.U32(lo + lay.linksOff + 4, &ln); MevrGameLog("[opdump] %s out[%u]: связей=%u bHasImpulse=%d bDisabled=%d", tag, k, ln, hm ? (int)((vh & hm) != 0) : -1, dm ? (int)((vd & dm) != 0) : -1); }
    }
    // Однократный дамп Switch: свойства класса (имя/смещение/значение int) и все variable links с классами привязанных переменных.
    void SwitchDump(EngineLink& eng, uint32_t sw) {
        auto& rf = eng.refl(); const uint32_t sc = rf.ClassOf(sw);
        std::string props; for (const auto& m : rf.Members(sc)) { uint32_t v = 0; rf.U32(sw + m.off, &v); char b[96]; snprintf(b, sizeof b, " %s@%u=%d", m.name.c_str(), m.off, (int)v); props += b; }
        MevrGameLog("[switch] свойства %s:%s", rf.ObjName(sc).c_str(), props.c_str());
        OpDump(eng, sw, "Switch");
        {   // все операции, чей выход ведёт в этот Switch (кто ещё может его активировать)
            const KismetLinkLayout lay2 = FindKismetLinkLayout(eng); int inc = 0;
            for (uint32_t i = 0; lay2.ok() && i < rf.NumObjects() && inc < 12; ++i) { const uint32_t ob = rf.Obj(i); if (!ob || ob == sw) continue; const uint32_t oc = rf.ClassOf(ob); if (!oc) continue; const std::string cn = rf.ObjName(oc); if (cn.rfind("Seq", 0) != 0) continue;
                uint32_t od = 0, on = 0; if (!rf.U32(ob + lay2.opOut, &od) || !rf.U32(ob + lay2.opOut + 4, &on) || !od || on > 16) continue;
                for (uint32_t k = 0; k < on; ++k) { const uint32_t lo = od + k * lay2.outStride; uint32_t ld = 0, ln = 0; rf.U32(lo + lay2.linksOff, &ld); rf.U32(lo + lay2.linksOff + 4, &ln);
                    for (uint32_t j = 0; ld && j < ln && j < 8; ++j) { uint32_t lop = 0; rf.U32(ld + j * lay2.ioStride + lay2.linkOpOff, &lop); if (lop == sw) { ++inc; MevrGameLog("[switch] вход в Switch: %s %s (%08x).out[%u]", cn.c_str(), rf.ObjName(ob).c_str(), ob, k); } } } }
            if (!inc) MevrGameLog("[switch] входящих связей в Switch не найдено"); }
        {   // события TdUsed, у которых какой-либо выход ведёт в этот Switch
            const KismetLinkLayout lay = FindKismetLinkLayout(eng); int shown = 0;
            for (uint32_t i = 0; lay.ok() && i < rf.NumObjects() && shown < 3; ++i) { const uint32_t ob = rf.Obj(i); if (!ob) continue; const uint32_t oc = rf.ClassOf(ob); if (!oc || rf.ObjName(oc) != "SeqEvent_TdUsed") continue;
                uint32_t od = 0, on = 0; if (!rf.U32(ob + lay.opOut, &od) || !rf.U32(ob + lay.opOut + 4, &on) || !od || on > 16) continue; bool hit = false;
                for (uint32_t k = 0; k < on && !hit; ++k) { const uint32_t lo = od + k * lay.outStride; uint32_t ld = 0, ln = 0; rf.U32(lo + lay.linksOff, &ld); rf.U32(lo + lay.linksOff + 4, &ln);
                    for (uint32_t j = 0; ld && j < ln && j < 8; ++j) { uint32_t lop = 0; rf.U32(ld + j * lay.ioStride + lay.linkOpOff, &lop); if (lop == sw) hit = true; } }
                if (hit) { ++shown; char tg[48]; snprintf(tg, sizeof tg, "TdUsed %08x", ob); OpDump(eng, ob, tg); tdUsedEv_ = ob;
                    if (sFixTrigger.load()) { const uint32_t se = rf.FindClass("SequenceEvent"); const int mo = se ? rf.PropOffset(se, "MaxTriggerCount") : -1; uint32_t mv = 0;
                        if (mo >= 0 && rf.U32(ob + mo, &mv) && mv != 0) { const uint32_t z = 0; if (eng.mem().Write(ob + mo, &z, 4)) MevrGameLog("[switch] TdUsed %08x: MaxTriggerCount %u -> 0 (без лимита срабатываний)", ob, mv); } } } }
            if (!shown) MevrGameLog("[switch] события TdUsed, ведущие в этот Switch, не найдены"); }
        const uint32_t soc = rf.FindClass("SequenceOp"); const int vlOff = soc ? rf.PropOffset(soc, "VariableLinks") : -1; uint32_t st = 0;
        for (uint32_t i = 0; i < rf.NumObjects() && !st; ++i) { const uint32_t o = rf.Obj(i); if (o && rf.ClassName(o) == "ScriptStruct" && rf.ObjName(o) == "SeqVarLink") st = o; }
        if (!st || vlOff < 0) { MevrGameLog("[switch] SeqVarLink/VariableLinks не найдены (st=%08x off=%d)", st, vlOff); return; }
        uint32_t stride = 0; int linkedOff = -1, descOff = -1; std::string fields; for (const auto& m : rf.Members(st)) { stride = std::max(stride, m.off + m.size); if (m.name == "LinkedVariables") linkedOff = (int)m.off; if (m.name == "LinkDesc") descOff = (int)m.off; char b[64]; snprintf(b, sizeof b, " %s@%u/%u", m.name.c_str(), m.off, m.size); fields += b; }
        stride = (stride + 3) & ~3u; uint32_t d = 0, n = 0; rf.U32(sw + vlOff, &d); rf.U32(sw + vlOff + 4, &n);
        MevrGameLog("[switch] VariableLinks@%d данные=%08x число=%u шаг=%u поля:%s", vlOff, d, n, stride, fields.c_str());
        for (uint32_t k = 0; d && k < n && k < 8; ++k) { const uint32_t base = d + k * stride; uint32_t ld = 0, ln = 0; if (linkedOff >= 0) { rf.U32(base + linkedOff, &ld); rf.U32(base + linkedOff + 4, &ln); }
            std::string ds; if (descOff >= 0) { uint32_t sp = 0, sn = 0; rf.U32(base + descOff, &sp); rf.U32(base + descOff + 4, &sn); for (uint32_t c = 0; sp && c + 1 < sn && c < 24; ++c) { uint16_t w = 0; if (!rf.ReadBytes(sp + c * 2, &w, 2)) break; ds += (char)(w < 128 ? w : '?'); } }
            std::string vars; for (uint32_t j = 0; ld && j < ln && j < 4; ++j) { uint32_t var = 0; if (!rf.U32(ld + j * 4, &var) || !var) continue; const uint32_t vc = rf.ClassOf(var); int iv = -1; const int vo = rf.PropOffset(vc, "IntValue"); if (vo >= 0) { uint32_t t = 0; rf.U32(var + vo, &t); iv = (int)t; }
                char b[160]; snprintf(b, sizeof b, " [%s/%s IntValue@%d=%d]", rf.ObjName(var).c_str(), rf.ObjName(vc).c_str(), vo, iv); vars += b; }
            MevrGameLog("[switch]   link[%u] desc='%s' привязано=%u%s", k, ds.c_str(), ln, vars.c_str()); }
    }
    void SwitchWatch(EngineLink& eng) {
        const DWORD nw = GetTickCount(); if ((int)(nw - swfPollT_) < 0) return; swfPollT_ = nw + 1000; auto& rf = eng.refl();
        if (swfList_.empty() && (int)(nw - swfScanT_) >= 0) { swfScanT_ = nw + 20000; const uint32_t sc = rf.FindClass("SeqAct_Switch"); const KismetLinkLayout lay = FindKismetLinkLayout(eng);
            for (uint32_t i = 0; sc && lay.ok() && i < rf.NumObjects() && swfList_.size() < 8; ++i) { const uint32_t ob = rf.Obj(i); if (!ob || rf.ClassOf(ob) != sc) continue;
                uint32_t od = 0, on = 0; if (!rf.U32(ob + lay.opOut, &od) || !rf.U32(ob + lay.opOut + 4, &on) || !od || on == 0 || on > 16) continue;
                uint32_t ld = 0, ln = 0; rf.U32(od + lay.linksOff, &ld); rf.U32(od + lay.linksOff + 4, &ln); bool hit = false;
                for (uint32_t j = 0; ld && j < ln && j < 8; ++j) { uint32_t lop = 0; rf.U32(ld + j * lay.ioStride + lay.linkOpOff, &lop); if (lop && rf.ObjName(lop) == "Spaghetti_Box") hit = true; }
                if (hit) { swfList_.push_back(ob); MevrGameLog("[switch] найден Switch %08x -> Spaghetti_Box", ob); SwitchDump(eng, ob); if (tdUsedEv_) KismetChainProbe(eng, tdUsedEv_); } } }
        {   // состояние узлов цепочки лифта (ActivateCount/bActive): где именно она останавливается
            const uint32_t so3 = rf.FindClass("SequenceOp"); const int ac3 = so3 ? rf.PropOffset(so3, "ActivateCount") : -1; uint32_t bo3 = 0, bm3 = 0;
            if (ac3 >= 0 && rf.BoolLoc(0, so3, "bActive", &bo3, &bm3)) { if (cnLast_.size() != cnNodes_.size()) { std::vector<uint32_t> u; for (uint32_t o : cnNodes_) { if (!ObjAlive(eng, o)) continue; const std::string cn = rf.ObjName(rf.ClassOf(o)); if ((cn.find("MultiLevel") != std::string::npos || cn.find("RemoteEvent") != std::string::npos || cn.find("Interp") != std::string::npos || cn.find("InElevator") != std::string::npos || cn.find("DisableLoad") != std::string::npos) && std::find(u.begin(), u.end(), o) == u.end()) u.push_back(o); } cnNodes_ = u; } if (cnLast_.size() != cnNodes_.size()) cnLast_.assign(cnNodes_.size(), {0xFFFFFFFFu, 0xFFFFFFFFu});
                for (size_t i = 0; i < cnNodes_.size(); ++i) { const uint32_t o = cnNodes_[i]; if (!ObjAlive(eng, o)) continue; uint32_t ac = 0, bv = 0; rf.U32(o + ac3, &ac); rf.U32(o + bo3, &bv); bv = (bv & bm3) != 0;
                    if (bv && ac <= 100000 && rf.ObjName(rf.ClassOf(o)).find("MultiLevel") != std::string::npos && (int)(GetTickCount() - mlsT_) >= 0) { mlsT_ = GetTickCount() + 4000;   // узел стриминга активен: состояние его уровней
                        const uint32_t kc = rf.ClassOf(o), lcl = rf.FindClass("LevelStreaming"); const int lo2 = rf.PropOffset(kc, "Levels"); uint32_t d2 = 0, n2 = 0; if (lo2 >= 0) { rf.U32(o + lo2, &d2); rf.U32(o + lo2 + 4, &n2); }
                        for (uint32_t q = 0; d2 && q < n2 && q < 20; ++q) { uint32_t lv = 0, nmi = 0; rf.U32(d2 + q * 12, &lv); rf.U32(d2 + q * 12 + 4, &nmi); if (!lv || !ObjAlive(eng, lv)) continue; std::string fl; for (const auto& m : rf.Members(lcl)) { if (m.cls != "BoolProperty") continue; uint32_t bb = 0; if (rf.U32(lv + m.off, &bb)) { fl += m.name.substr(1); fl += (bb & m.mask) ? "=1 " : "=0 "; } }
                            const int ll = rf.PropOffset(lcl, "LoadedLevel"); uint32_t lvv = 0; if (ll >= 0) rf.U32(lv + ll, &lvv); MevrGameLog("[mls] %08x уровень '%s' LoadedLevel=%08x %s", o, nmi ? rf.Name(nmi).c_str() : "-", lvv, fl.c_str()); } }
                    if (ac > 100000) continue; if (cnLast_[i].first != ac || cnLast_[i].second != bv) { cnLast_[i] = {ac, bv}; MevrGameLog("[node] %s (%08x) ActivateCount=%u bActive=%u", rf.ObjName(o).c_str(), o, ac, bv); } } } }
        // 07.12 днём (лаги, мозговой штурм GLM/Codex по логу 18:56: [spike] gamectl 340 раз, ~5,6 мс ровно раз в 1 с): сводка ниже — чистая
        // диагностика (два полных прохода GObjects в секунду ради строк [watch]); по умолчанию выключена, MEVR_WATCH=1 — включить.
        static const bool watchDiag = std::getenv("MEVR_WATCH") != nullptr;
        if (watchDiag) {   // сводка стриминга крыши и играющих матинэ: лог только при изменении
            static int lastS = -1, lastP = -1; int sc2 = 0, pl2 = 0; const uint32_t lc = rf.FindClass("LevelStreaming"), ic = rf.FindClass("SeqAct_Interp");
            const int sb = lc ? rf.PropOffset(lc, "bShouldBeLoaded") : -1; const int pk = lc ? rf.PropOffset(lc, "PackageName") : -1; (void)sb; (void)pk;
            if (ic) { uint32_t bo = 0, bm = 0; if (rf.BoolLoc(0, ic, "bIsPlaying", &bo, &bm)) for (uint32_t i = 0; i < rf.NumObjects(); ++i) { const uint32_t ob = rf.Obj(i); if (!ob || rf.ClassOf(ob) != ic) continue; uint32_t v = 0; if (rf.U32(ob + bo, &v) && (v & bm)) ++pl2; } }
            if (pl2 != lastP) { lastP = pl2; MevrGameLog("[watch] играющих SeqAct_Interp: %d", pl2); }
            {   // сколько стриминг-уровней Convoy_Roof* реально загружено (LoadedLevel != 0): когда крыша подгружается в плоской игре и у нас
                static const uint32_t lkc = rf.FindClass("LevelStreamingKismet"); const int po = lc ? rf.PropOffset(lc, "PackageName") : -1, lo = lc ? rf.PropOffset(lc, "LoadedLevel") : -1; static int lastR = -1; int rl = 0, rt = 0;
                if (lkc && po >= 0 && lo >= 0) for (uint32_t i = 0; i < rf.NumObjects(); ++i) { const uint32_t ob = rf.Obj(i); if (!ob || rf.ClassOf(ob) != lkc) continue; uint32_t pn = 0, ll = 0; rf.U32(ob + po, &pn); rf.U32(ob + lo, &ll); if (!pn) continue; if (rf.Name(pn).find("Convoy_Roof") != 0) continue; ++rt; if (ll) ++rl; }
                if (rl != lastR) { lastR = rl; MevrGameLog("[watch] Convoy_Roof*: загружено %d из %d", rl, rt); } }
            (void)sc2; (void)lastS; (void)sb; (void)pk; }
        if (!swfList_.empty() && ObjAlive(eng, swfList_[0])) { const uint32_t so2 = rf.FindClass("SequenceOp"); const int ac2 = so2 ? rf.PropOffset(so2, "ActivateCount") : -1; uint32_t a3 = 0; if (ac2 >= 0) rf.U32(swfList_[0] + ac2, &a3);
            uint32_t od = 0, on = 0, hv = 0; const KismetLinkLayout lay3 = FindKismetLinkLayout(eng); if (lay3.ok() && rf.U32(swfList_[0] + lay3.opOut, &od) && rf.U32(swfList_[0] + lay3.opOut + 4, &on) && od && on) { int hi = -1; uint32_t hm = 0; for (const auto& m : rf.Members(lay3.outSt)) if (m.name == "bHasImpulse") { hi = (int)m.off; hm = m.mask; } if (hi >= 0) { rf.U32(od + hi, &hv); hv = (hv & hm) != 0; } }
            {   // Switch сработал (ActivateCount вырос), а выход 0 не дал импульса — Index не задан; принудительно активируем выход 0 (ведёт в Spaghetti_Box/стриминг/лифт)
                static uint32_t fSeen = 0, fDone = 0; static DWORD fT = 0;
                if (a3 > fSeen) { fSeen = a3; fT = GetTickCount() + 1200; if (!fT) fT = 1; }
                if (fT && (int)(GetTickCount() - fT) >= 0 && fDone < fSeen) { fT = 0; fDone = fSeen;
                    const uint32_t sw = swfList_[0]; const uint32_t soC = rf.FindClass("SequenceOp"); const uint32_t fn = soC ? rf.FindFunction(soC, "ForceActivateOutput") : 0;
                    int arg = -1, ret = -1; unsigned char pr[64] = {}; const int sz = fn ? FnParamsOrdered(eng, fn, &arg, 1, &ret) : 0; uint32_t vt = 0, pe = 0; rf.U32(sw, &vt); if (vt) rf.U32(vt + 61 * 4, &pe);
                    bool ok = false; if (fn && sz > 0 && sz <= (int)sizeof pr && arg >= 0 && arg + 4 <= sz && EngineLink::IsExecutable(pe)) { const int32_t idx = 0; std::memcpy(pr + arg, &idx, 4); ok = RawCall(pe, sw, fn, pr); }
                    MevrGameLog("[switch] принудительный выход 0 у Switch %08x: вызван=%d", sw, int(ok)); } }
            const uint32_t key = a3 * 2 + hv; static uint32_t lastKey = 0xFFFFFFFF; if (key != lastKey) { lastKey = key; MevrGameLog("[switch] Switch %08x: ActivateCount=%u out[0].bHasImpulse=%u", swfList_[0], a3, hv); if (a3) { sdT1_ = GetTickCount() + 4000; sdT2_ = GetTickCount() + 10000; StreamingDump(eng, "Switch сработал"); } } }
        if (tdUsedEv_ && ObjAlive(eng, tdUsedEv_)) { const uint32_t se = rf.FindClass("SequenceEvent"), so = rf.FindClass("SequenceOp"); const int tc = se ? rf.PropOffset(se, "TriggerCount") : -1, ac = so ? rf.PropOffset(so, "ActivateCount") : -1; uint32_t t = 0, a2 = 0, b2 = 0; if (tc >= 0) rf.U32(tdUsedEv_ + tc, &t); if (ac >= 0) rf.U32(tdUsedEv_ + ac, &a2);
            uint32_t bo = 0; if (so) { uint32_t ba = 0, bm = 0; if (rf.BoolLoc(tdUsedEv_, so, "bActive", &ba, &bm) && rf.U32(ba, &bo)) bo = (bo & bm) != 0; }
            if (t != tuLast_[0] || a2 != tuLast_[1] || bo != tuLast_[2]) { tuLast_[0] = t; tuLast_[1] = a2; tuLast_[2] = bo; MevrGameLog("[switch] TdUsed %08x: TriggerCount=%u ActivateCount=%u bActive=%u", tdUsedEv_, t, a2, bo); } }
        int idx = 0; for (const uint32_t sw : swfList_) { if (idx >= 8) break; if (!ObjAlive(eng, sw)) { swfList_.clear(); swfScanT_ = 0; return; }
            uint32_t var = 0, ind = 0, in0 = 0, inn = 0; int vo = 0; std::string desc; const uint32_t sc = rf.FindClass("SeqAct_Switch"); const int io = sc ? rf.PropOffset(sc, "Indices") : -1;
            if (io >= 0) { rf.U32(sw + io, &ind); rf.U32(sw + io + 4, &inn); if (ind && inn) rf.U32(ind, &in0); }
            if (!SwitchVar(eng, sw, &var, &vo, &desc)) { if (swfLast_[idx] != -12345) { swfLast_[idx] = -12345; MevrGameLog("[switch] %08x: переменная Index не найдена (Indices число=%u [0]=%u)", sw, inn, in0); } ++idx; continue; }
            uint32_t cur = 0; rf.U32(var + vo, &cur); if ((int)cur != swfLast_[idx]) { swfLast_[idx] = (int)cur; MevrGameLog("[switch] %08x Index(%s) = %d, Indices[0]=%d (чисел %u)", sw, desc.c_str(), (int)cur, (int)in0, inn); }
            if (sFixSwitch.load() && inn >= 1 && (int)cur != (int)in0 && (int)cur >= 0 && (int)cur < 1000) { const uint32_t nv = in0; if (eng.mem().Write(var + vo, &nv, 4)) { swfLast_[idx] = (int)nv; MevrGameLog("[switch] %08x: Index %d -> %d (совпадает с Indices[0])", sw, (int)cur, (int)nv); } }
            ++idx; }
    }
    void KismetChainProbe(EngineLink& eng, uint32_t ev, int depth = 0) {
        auto& rf = eng.refl();
        const KismetLinkLayout lay = FindKismetLinkLayout(eng);
        if (!lay.ok()) { MevrGameLog("[chain] структуры Kismet не найдены (out=%08x io=%08x OutputLinks@%d)", lay.outSt, lay.ioSt, lay.opOut); return; }
        if (depth == 0) { StreamingDump(eng, "в момент нажатия"); sdT1_ = GetTickCount() + 4000; sdT2_ = GetTickCount() + 10000; }
        std::vector<uint32_t> queue{ev}; std::vector<uint32_t> seen;
        for (size_t qi = 0; qi < queue.size() && qi < 40; ++qi) {
            const uint32_t op = queue[qi]; seen.push_back(op); uint32_t data = 0, num = 0; if (!rf.U32(op + lay.opOut, &data) || !rf.U32(op + lay.opOut + 4, &num) || !data || num > 16) { MevrGameLog("[chain] %s [%s]: выходов нет/не прочитать", rf.ObjName(op).c_str(), rf.ClassName(rf.ClassOf(op)).c_str()); KismetNodeDetail(eng, op, depth); continue; }
            for (uint32_t k = 0; k < num; ++k) {
                const uint32_t lo = data + k * lay.outStride; uint32_t ld = 0, ln = 0; float delay = 0; rf.U32(lo + lay.linksOff, &ld); rf.U32(lo + lay.linksOff + 4, &ln); if (lay.delayOff) rf.ReadBytes(lo + lay.delayOff, &delay, 4);
                for (uint32_t j = 0; ld && j < ln && j < 8; ++j) { uint32_t lop = 0, idx = 0; rf.U32(ld + j * lay.ioStride + lay.linkOpOff, &lop); rf.U32(ld + j * lay.ioStride + lay.linkOpOff + 4, &idx);
                    MevrGameLog("[chain] %s.out[%u] (delay %.2f) -> %s [%s] in[%u]", rf.ObjName(op).c_str(), k, delay, lop ? rf.ObjName(lop).c_str() : "-", lop ? rf.ObjName(rf.ClassOf(lop)).c_str() : "-", idx);
                    if (lop && std::find(queue.begin(), queue.end(), lop) == queue.end() && queue.size() < 40) queue.push_back(lop); } }
            KismetNodeDetail(eng, op, depth);
        }
    }
    // Разведка лифта: содержимое узла (имя удалённого события, параметры Switch) и цепочка приёмников SeqEvent_RemoteEvent с тем же именем.
    void KismetNodeDetail(EngineLink& eng, uint32_t op, int depth) {
        auto& rf = eng.refl(); const std::string cn = rf.ObjName(rf.ClassOf(op));
        if (cn == "SeqAct_ActivateRemoteEvent") {
            const int o = rf.PropOffset(rf.ClassOf(op), "EventName"); uint32_t idx = 0; if (o >= 0) rf.U32(op + o, &idx);
            MevrGameLog("[chain] %s EventName@%d idx=%u '%s'", rf.ObjName(op).c_str(), o, idx, idx ? rf.Name(idx).c_str() : "-");
            if (!idx || depth > 3) return;
            // Приёмники: любой объект с ObjName класса SeqEvent_*, у которого есть свойство EventName с тем же FName (класс ищем по имени объекта-класса: ClassName() даёт «Class»)
            int found = 0, scanned = 0; const uint32_t rc = rf.FindClass("SeqEvent_RemoteEvent"); std::string sample;
            for (uint32_t i = 0; i < rf.NumObjects(); ++i) { const uint32_t ob = rf.Obj(i); if (!ob) continue; const uint32_t oc = rf.ClassOf(ob); if (!oc) continue;
                const std::string cname = rf.ObjName(oc); if (cname.find("RemoteEvent") == std::string::npos || cname.rfind("SeqEvent_", 0) != 0) continue; ++scanned;
                const int eo = rf.PropOffset(oc, "EventName"); uint32_t ei = 0; if (eo < 0 || !rf.U32(ob + eo, &ei)) continue;
                if (sample.size() < 160) sample += rf.Name(ei) + ";";
                if (ei != idx || found >= 6) continue;
                cnNodes_.push_back(ob); ++found; MevrGameLog("[chain] приёмник %s (%08x) для '%s'", rf.ObjName(ob).c_str(), ob, rf.Name(idx).c_str()); KismetChainProbe(eng, ob, depth + 1); }
            MevrGameLog("[chain] поиск приёмников: класс SeqEvent_RemoteEvent=%08x, объектов RemoteEvent просмотрено %d, имена: %s", rc, scanned, sample.c_str());
            if (!found) {   // приёмника нет среди загруженных объектов: возможно, нужный подуровень не подгружен — смотрим стриминг-уровни
                const uint32_t lc = rf.FindClass("LevelStreaming"); int ln = 0;
                for (uint32_t i = 0; lc && i < rf.NumObjects() && ln < 40; ++i) { const uint32_t ob = rf.Obj(i); if (!ob || !rf.IsA(ob, lc)) continue; ++ln;
                    const int po = rf.PropOffset(lc, "PackageName"); uint32_t pn = 0; if (po >= 0) rf.U32(ob + po, &pn);
                    uint32_t a1 = 0, m1 = 0, a2 = 0, m2 = 0, v1 = 0, v2 = 0; const bool b1 = rf.BoolLoc(ob, lc, "bShouldBeLoaded", &a1, &m1) && rf.U32(a1, &v1), b2 = rf.BoolLoc(ob, lc, "bShouldBeVisible", &a2, &m2) && rf.U32(a2, &v2);
                    const int lo = rf.PropOffset(lc, "LoadedLevel"); uint32_t ll = 0; if (lo >= 0) rf.U32(ob + lo, &ll);
                    MevrGameLog("[chain] стриминг %s (%08x) пакет '%s' загрузить=%d видим=%d LoadedLevel=%08x", rf.ObjName(ob).c_str(), ob, pn ? rf.Name(pn).c_str() : "-", b1 ? (int)((v1 & m1) != 0) : -1, b2 ? (int)((v2 & m2) != 0) : -1, ll); }
                if (!ln) MevrGameLog("[chain] LevelStreaming объектов нет"); }
        } else if (cn == "Sequence" && depth < 3) {   // вложенная последовательность: что внутри и от каких входов что запускается (лифт после босса)
            const uint32_t sc = rf.FindClass("Sequence"); const int so = sc ? rf.PropOffset(sc, "SequenceObjects") : -1; uint32_t d = 0, n = 0;
            if (so < 0 || !rf.U32(op + so, &d) || !rf.U32(op + so + 4, &n) || !d || n > 200) { MevrGameLog("[chain] %s: SequenceObjects не прочитать (off=%d)", rf.ObjName(op).c_str(), so); return; }
            MevrGameLog("[chain] внутри %s: %u объектов", rf.ObjName(op).c_str(), n); int ev = 0;
            for (uint32_t i = 0; i < n && i < 120; ++i) { uint32_t o = 0; if (!rf.U32(d + i * 4, &o) || !o) continue; const std::string c = rf.ObjName(rf.ClassOf(o));
                if (c.rfind("SeqVar_", 0) == 0) continue;
                MevrGameLog("[chain]   [%u] %s (%08x) класс %s", i, rf.ObjName(o).c_str(), o, c.c_str());
                if (c.rfind("SeqEvent_", 0) == 0 && ev++ < 8) KismetChainProbe(eng, o, depth + 1); }
        } else if (cn == "SeqAct_MultiLevelStreaming") {
            const uint32_t k = rf.ClassOf(op); const int lo = rf.PropOffset(k, "Levels"); uint32_t d = 0, n = 0; if (lo >= 0) { rf.U32(op + lo, &d); rf.U32(op + lo + 4, &n); }
            if (d && n && n < 40) { std::string nm; for (uint32_t w = 0; w < n * 2 + 2; ++w) { uint32_t v = 0; if (!rf.U32(d + w * 4, &v)) break; nm += std::to_string(w) + ":" + std::to_string(v) + (v && v < 400000 ? "'" + rf.Name(v) + "'" : std::string()) + " "; } MevrGameLog("[chain] MLS %08x Levels слова: %s", op, nm.c_str()); }
            cnNodes_.push_back(op); MevrGameLog("[chain] узел MultiLevelStreaming %s (%08x): Levels@%d данных=%08x число=%u", rf.ObjName(op).c_str(), op, lo, d, n);
        } else if (cn == "SeqAct_Interp") {
            if (std::find(iwObjs_.begin(), iwObjs_.end(), op) == iwObjs_.end() && iwObjs_.size() < 12) iwObjs_.push_back(op);
            iwNext_ = GetTickCount() + 1000; iwLeft_ = 6;
            MevrGameLog("[chain] узел %s (%08x) класс SeqAct_Interp: слежу за проигрыванием", rf.ObjName(op).c_str(), op);
        } else if (cn == "SeqAct_Switch") {
            const uint32_t c = rf.ClassOf(op); const int lc = rf.PropOffset(c, "LinkCount"), ia = rf.PropOffset(c, "IncrementAmount"), lp = rf.PropOffset(c, "bLooping"), ix = rf.PropOffset(c, "Indices"), au = rf.PropOffset(c, "bAutoDisableLinks");
            int32_t v[3] = {-99, -99, -99}; if (lc >= 0) rf.ReadBytes(op + lc, &v[0], 4); if (ia >= 0) rf.ReadBytes(op + ia, &v[1], 4); if (ix >= 0) rf.ReadBytes(op + ix, &v[2], 4);
            MevrGameLog("[chain] %s Switch LinkCount@%d=%d IncrementAmount@%d=%d Indices@%d=%d bLooping@%d bAutoDisable@%d", rf.ObjName(op).c_str(), lc, v[0], ia, v[1], ix, v[2], lp, au);
        } else if (cn == "SeqAct_Delay" || cn == "SeqAct_FinishSequence" || cn.rfind("SeqAct_", 0) == 0) {
            cnNodes_.push_back(op); MevrGameLog("[chain] узел %s (%08x) класс %s", rf.ObjName(op).c_str(), op, cn.c_str());
        }
    }
    // Мягкая посадка (мат): клип FallingLandSoftLanding (1.5 с) опускает тело, а капсула стоит -> опускаем вид и руки вместе с клипом (core_->viewDip), потом возвращаем.
    double dipT_ = -1.0; bool dipArmed_ = true; int oMvS_ = -2, oMovesS_ = -1, oCurAnim_ = -1; uint32_t softNames_[2] = {};
    void SoftDipTick(EngineLink& eng, uint32_t pawn, double dt) {
        auto& rf = eng.refl();
        if (oMvS_ == -2) { const uint32_t tp = rf.FindClass("TdPawn"), mc = rf.FindClass("TdMove"); oMvS_ = tp ? rf.PropOffset(tp, "MovementState") : -1; oMovesS_ = tp ? rf.PropOffset(tp, "Moves") : -1; oCurAnim_ = mc ? rf.PropOffset(mc, "CurrentCustomAnimName") : -1;
            static const char* nm[2] = {"FallingLandSoftLanding", "fallinglandintosoftlanding"}; rf.FindNameIndices(nm, softNames_, 2);
            MevrGameLog("[softdip] MovementState@%d Moves@%d CurrentCustomAnimName@%d имена %u/%u, глубина %.0f см", oMvS_, oMovesS_, oCurAnim_, softNames_[0], softNames_[1], softDipM_ * 100.0); }
        uint8_t ms = 0; if (oMvS_ >= 0) rf.ReadBytes(pawn + oMvS_, &ms, 1);
        if (ms != 20) dipArmed_ = true;
        if (dipT_ < 0 && dipArmed_ && ms == 20 && oMovesS_ >= 0 && oCurAnim_ >= 0 && softDipM_ > 0.001) {
            uint32_t data = 0, mv = 0, nameIdx = 0; if (rf.U32(pawn + oMovesS_, &data) && data && rf.U32(data + 20 * 4, &mv) && mv && rf.U32(mv + oCurAnim_, &nameIdx) && nameIdx && (nameIdx == softNames_[0] || nameIdx == softNames_[1])) {
                dipT_ = 0; dipArmed_ = false; MevrGameLog("[softdip] посадка на мягкую поверхность: опускаю вид на %.0f см на 1.5 с", softDipM_ * 100.0); } }
        if (dipT_ >= 0) { dipT_ += dt; constexpr double T = 1.5; if (dipT_ >= T) { dipT_ = -1; core_->viewDip = 0; } else { const double sn = std::sin(3.14159265358979 * dipT_ / T); core_->viewDip = softDipM_ * sn * sn; } }
        else core_->viewDip = 0;
    }
    // Падение с большой высоты (пропасть): ветер (родной звук Death_Fall через CreateAudioComponent, с затуханием) и тёмная виньетка по краям глаз. Родной экранный эффект игры выключен для VR (SuppressScreenEffects).
    float fallLvl_ = 0.f; uint32_t windCue_ = 0, windComp_ = 0, fnMkAud_ = 0, fnFade_ = 0; int mkOff_[8] = {}, mkRet_ = -1, mkSize_ = 0, fadeOff_[2] = {-1, -1}, fadeSize_ = 0; bool windTried_ = false; int windFails_ = 0; DWORD windTry_ = 0; unsigned char mkBuf_[96] = {}, fadeBuf_[32] = {};
    int FnParamsOrdered(EngineLink& eng, uint32_t fn, int* offs, int maxN, int* retOff) {
        auto& rf = eng.refl(); uint32_t head = 0; int size = 0, n = 0; if (retOff) *retOff = -1; if (!fn) return 0; rf.U32(fn + 0x4C, &head);
        for (uint32_t c = head, k = 0; c && k < 16; ++k) { if (rf.ClassName(c).find("Property") == std::string::npos) break; uint32_t off = 0, es = 0; rf.U32(c + 0x64, &off); rf.U32(c + 0x48, &es);
            if (rf.ObjName(c) == "ReturnValue") { if (retOff) *retOff = (int)off; } else if (n < maxN) offs[n++] = (int)off;
            size = (int)(off + es) > size ? (int)(off + es) : size; uint32_t nx = 0; if (!rf.U32(c + 0x40, &nx)) break; c = nx; }
        return size;
    }
    void WindInit(EngineLink& eng, uint32_t pawn) {
        windTried_ = true; (void)pawn; auto& rf = eng.refl(); const uint32_t ac = rf.FindClass("Actor"), au = rf.FindClass("AudioComponent");
        fnMkAud_ = ac ? rf.FindFunction(ac, "CreateAudioComponent") : 0; fnFade_ = au ? rf.FindFunction(au, "FadeOut") : 0;
        mkSize_ = FnParamsOrdered(eng, fnMkAud_, mkOff_, 8, &mkRet_); int fo[2] = {-1, -1}; fadeSize_ = FnParamsOrdered(eng, fnFade_, fo, 2, nullptr); fadeOff_[0] = fo[0]; fadeOff_[1] = fo[1];
        for (uint32_t i = 0; i < rf.NumObjects() && !windCue_; ++i) { const uint32_t ob = rf.Obj(i); if (!ob) continue; if (rf.ObjName(ob) == "Death_Fall" && rf.ClassName(ob) == "SoundCue") windCue_ = ob; }
        MevrGameLog("[fallfx] CreateAudioComponent=%08x (параметры: куе@%d play@%d stop@%d, возврат@%d, размер %d) FadeOut=%08x (@%d,@%d) куе Death_Fall=%08x", (unsigned)fnMkAud_, mkOff_[0], mkOff_[1], mkOff_[2], mkRet_, mkSize_, (unsigned)fnFade_, fadeOff_[0], fadeOff_[1], (unsigned)windCue_);
        if (!windCue_ || !fnMkAud_ || mkRet_ < 0 || mkSize_ > (int)sizeof mkBuf_) { fnMkAud_ = 0; MevrGameLog("[fallfx] звук ветра недоступен (куе или функция не найдены) — только виньетка"); }
    }
    void WindStart(EngineLink& eng, uint32_t pawn) {
        const DWORD nwW = GetTickCount(); if (windComp_ || !fnMkAud_ || nwW - windTry_ < 1500) return; windTry_ = nwW; auto& rf = eng.refl(); uint32_t vt = 0, pe = 0; rf.U32(pawn, &vt); rf.U32(vt + 61 * 4, &pe); if (!pe) return;
        std::memset(mkBuf_, 0, sizeof mkBuf_); std::memcpy(mkBuf_ + mkOff_[0], &windCue_, 4); const uint32_t one = 1; std::memcpy(mkBuf_ + mkOff_[1], &one, 4); std::memcpy(mkBuf_ + mkOff_[2], &one, 4);
        if (mkOff_[5] > 0) std::memcpy(mkBuf_ + mkOff_[5], &one, 4);   // bAttachToSelf
        if (!RawCall(pe, pawn, fnMkAud_, mkBuf_)) { fnMkAud_ = 0; MevrGameLog("[fallfx] исключение CreateAudioComponent, ветер выключен"); return; }
        uint32_t raw = 0; std::memcpy(&raw, mkBuf_ + mkRet_, 4); windComp_ = raw; const bool alive = raw && eng.refl().ClassName(raw) == "AudioComponent";   // ObjAlive тут не годится: свежий компонент ещё не виден по индексу в GObjects
        MevrGameLog("[fallfx] ветер: CreateAudioComponent вернул %08x (объект жив: %d)", (unsigned)raw, (int)alive);
        if (!alive) { windComp_ = 0; if (++windFails_ >= 3) { fnMkAud_ = 0; MevrGameLog("[fallfx] ветер не создаётся — выключен"); } }
    }
    void WindStop(EngineLink& eng) {
        if (!windComp_) return; auto& rf = eng.refl(); const uint32_t comp = windComp_; windComp_ = 0;
        if (rf.ClassName(comp) != "AudioComponent" || !fnFade_ || fadeOff_[0] < 0) return;
        uint32_t vt = 0, pe = 0; rf.U32(comp, &vt); rf.U32(vt + 61 * 4, &pe); if (!pe) return;
        std::memset(fadeBuf_, 0, sizeof fadeBuf_); const float dur = 0.4f; std::memcpy(fadeBuf_ + fadeOff_[0], &dur, 4);   // FadeVolumeLevel = 0
        if (!RawCall(pe, comp, fnFade_, fadeBuf_)) { fnFade_ = 0; MevrGameLog("[fallfx] исключение FadeOut"); return; }
        MevrGameLog("[fallfx] ветер затухает");
    }
    void FallFxTick(EngineLink& eng, uint32_t pawn, const mevr::DriveOut& o, double dt) {
        const auto& tb = core_->trv().body; using M = trav::Traversal::Mode; const auto md = core_->trv().mode();
        const bool freeFall = o.active && fallFxOn_ && !o.grounded && !tb.climbing && !o.zipActive && !o.swingActive && md != M::Dive && md != M::Glide && md != M::Pull;
        const double down = -o.vel.y, target = freeFall ? std::clamp((down - 12.0) / 14.0, 0.0, 1.0) : 0.0;   // 12 м/с ≈ 1.2 с падения; полная сила на 26 м/с (родной порог эффекта 20 м/с)
        fallLvl_ += (float)((target - fallLvl_) * std::min(1.0, dt * (target > fallLvl_ ? 2.5 : 7.0)));
        mevr_game::FallVignette::level.store(0u);   // чёрная рамка при падении убрана по просьбе пользователя 25.10 (ветер остаётся)
        if (fallLvl_ > 0.12f) { if (!windTried_) WindInit(eng, pawn); WindStart(eng, pawn); }
        else if (fallLvl_ < 0.04f && windComp_) WindStop(eng);
        static DWORD tl = 0; const DWORD nw = GetTickCount(); if (fallLvl_ > 0.05f && nw - tl > 500) { tl = nw; MevrGameLog("[fallfx] падение vy=%.1f м/с, сила=%.2f ветер=%s", o.vel.y, (double)fallLvl_, windComp_ ? "да" : "нет"); }
    }
    // Штатная виньетка урона ME: TdPlayerController.ClientPlayTakeHit(HitLoc, Damage, DamageType=Fell) -> TdHUD.PlayTakeHit -> TdHudEffectManager.DisplayHit (post-process FallDamageEffect)
    uint32_t fnHit_ = 0; int hitOffLoc_ = -1, hitOffDmg_ = -1, hitOffType_ = -1, hitSize_ = 0; uint32_t fellClass_ = 0; bool hitTried_ = false, dmgNative_ = true; unsigned char hitBuf_[64] = {};
    void NativeHit(EngineLink& eng, int damage) {
        auto& rf = eng.refl(); const uint32_t ctrl = eng.ctrl(); if (!ctrl) return;
        if (!hitTried_) { hitTried_ = true; const uint32_t pc = rf.FindClass("TdPlayerController"); fnHit_ = pc ? rf.FindFunction(pc, "ClientPlayTakeHit") : 0; fellClass_ = rf.FindClass("DmgType_Fell");
            uint32_t head = 0; if (fnHit_) rf.U32(fnHit_ + 0x4C, &head);
            for (uint32_t c = head, n = 0; c && n < 8; ++n) { if (rf.ClassName(c).find("Property") == std::string::npos) break; const std::string nm = rf.ObjName(c); uint32_t off = 0, es = 0; rf.U32(c + 0x64, &off); rf.U32(c + 0x48, &es);
                if (nm == "HitLoc") hitOffLoc_ = (int)off; else if (nm == "Damage") hitOffDmg_ = (int)off; else if (nm == "DamageType") hitOffType_ = (int)off;
                hitSize_ = (int)(off + es) > hitSize_ ? (int)(off + es) : hitSize_; uint32_t nx = 0; if (!rf.U32(c + 0x40, &nx)) break; c = nx; }
            MevrGameLog("[puppet] виньетка урона: ClientPlayTakeHit=%08x HitLoc@%d Damage@%d DamageType@%d размер %d Fell=%08x", (unsigned)fnHit_, hitOffLoc_, hitOffDmg_, hitOffType_, hitSize_, (unsigned)fellClass_);
            if (hitOffDmg_ < 0 || hitOffType_ < 0 || !fellClass_ || hitSize_ > (int)sizeof hitBuf_) fnHit_ = 0; }
        if (!fnHit_) return;
        uint32_t vt = 0, pe = 0; rf.U32(ctrl, &vt); rf.U32(vt + 61 * 4, &pe); if (!pe) return;
        std::memset(hitBuf_, 0, sizeof hitBuf_); hitBuf_[hitOffDmg_] = (unsigned char)std::min(250, std::max(1, damage)); std::memcpy(hitBuf_ + hitOffType_, &fellClass_, 4);
        if (!RawCall(pe, ctrl, fnHit_, hitBuf_)) { fnHit_ = 0; MevrGameLog("[puppet] виньетка урона: исключение ClientPlayTakeHit, выключено"); return; }
        static int logged = 0; if (logged++ < 5) MevrGameLog("[puppet] виньетка урона: ClientPlayTakeHit(%d) вызван", damage);
    }
    void PlayCue(EngineLink& eng, uint32_t pawn, int idx, const char* why) {
        if (!fnPlay_ || idx < 0) return;
        auto& rf = eng.refl(); uint32_t data = 0, num = 0; rf.U32(pawn + oCues_, &data); rf.U32(pawn + oCues_ + 4, &num);
        if (!data || (uint32_t)idx >= num) return;
        uint32_t cue = 0; if (!rf.U32(data + 4 * idx, &cue) || !cue) return;
        std::memset(playBuf_, 0, sizeof playBuf_); std::memcpy(playBuf_ + playOff_, &cue, 4);
        uint32_t vt = 0, pe = 0; rf.U32(pawn, &vt); rf.U32(vt + 61 * 4, &pe); if (!pe) return;
        if (!RawCall(pe, pawn, fnPlay_, playBuf_)) { fnPlay_ = 0; MevrGameLog("[puppet] звуки: исключение PlaySound, выключено"); return; }
        ++playCalls_;
        if (playCalls_ <= 6 || playCalls_ % 50 == 0 || idx == 18) MevrGameLog("[puppet] звук #%d: %s (кьюс %d %s)", playCalls_, why, idx, rf.ObjName(cue).c_str());
    }
    void CallStep(EngineLink& eng, uint32_t pawn, int foot) {
        std::memset(stepBuf_, 0, sizeof stepBuf_); std::memcpy(stepBuf_ + stepOff_, &foot, 4);
        uint32_t vt = 0, pe = 0; auto& rf = eng.refl(); rf.U32(pawn, &vt); rf.U32(vt + 61 * 4, &pe); if (!pe) return;
        using PE = void(__thiscall*)(void*, void*, void*, void*);
        __try { reinterpret_cast<PE>(static_cast<uintptr_t>(pe))(reinterpret_cast<void*>(static_cast<uintptr_t>(pawn)), reinterpret_cast<void*>(static_cast<uintptr_t>(fnStep_)), stepBuf_, nullptr); ++stepCalls_; }
        __except (EXCEPTION_EXECUTE_HANDLER) { fnStep_ = 0; MevrGameLog("[puppet] шаги: исключение при вызове PlayFootStepSound, выключено"); }
        if (stepCalls_ == 1 || stepCalls_ % 100 == 0) MevrGameLog("[puppet] шаги: вызовов %d", stepCalls_);
    }
    void CallLanded(EngineLink& eng, uint32_t pawn) {
        if (!fallDmg_) return;
        std::memset(lbuf_, 0, sizeof lbuf_); const float nrm[3] = {0, 0, 1}; std::memcpy(lbuf_ + landedOffN_, nrm, 12);
        uint32_t vt = 0, pe = 0; auto& rf = eng.refl(); rf.U32(pawn, &vt); rf.U32(vt + 61 * 4, &pe); if (!pe) return;
        using PE = void(__thiscall*)(void*, void*, void*, void*);
        __try { reinterpret_cast<PE>(static_cast<uintptr_t>(pe))(reinterpret_cast<void*>(static_cast<uintptr_t>(pawn)), reinterpret_cast<void*>(static_cast<uintptr_t>(fnLanded_)), lbuf_, nullptr); }
        __except (EXCEPTION_EXECUTE_HANDLER) { fallDmg_ = false; MevrGameLog("[puppet] Landed упал — урон от падения отключён"); }
    }
    // Тело (меш) чуть позади камеры: сдвиг компонента Mesh назад в осях pawn (Translation, UU = см), капсула остаётся под головой. Оригинальный Translation запоминаем и возвращаем.
    mevr::WatchGesture watch_[2];
    bool haveScale0_ = false; float meshScale0_[3] = {1, 1, 1};
    int oScale3_ = -1; double eyeFixM_ = 0; double userEye_ = 0, bodyScale_ = 1.0, meshScaleFix_ = 0;   // масштаб тела по росту игрока: eye/1.65; meshScale в params_live (0 = авто)
    void UpdateBodyScale(const mevr::DriveIn& in) {
        const double eye = in.head.p.y + in.yShift;   // высота глаз над реальным полом
        if (eyeFixM_ > 0) userEye_ = eyeFixM_; else if (in.tracking && eye > 1.0 && eye < 2.4) userEye_ = std::max(userEye_ * 0.99999, eye);   // пик стоя, медленно убывает
        const double want = meshScaleFix_ > 0 ? meshScaleFix_ : (userEye_ > 0 ? std::clamp(userEye_ / 1.65, 0.85, 1.3) : 1.0);
        bodyScale_ += (want - bodyScale_) * 0.02;
        { static DWORD tl = 0; if (GetTickCount() - tl > 10000) { tl = GetTickCount(); MevrGameLog("[body] рост глаз=%.2f м, масштаб тела=%.3f (цель %.3f), цилиндр hh=%.0f", userEye_, bodyScale_, want, curHH_); } }
    }
    uint8_t animState_ = 0;   // что мы сейчас пишем в AnimationMovementState (0 — ничего)
    DWORD takeT_ = 0; bool takeWalk_ = false; bool everGrounded_ = false;
    double safeX_ = 0, safeY_ = 0, safeZ_ = 0; bool haveSafe_ = false;   // последняя надёжная опора (м, мир Traversal)
    double runBackUU_ = 18.0;   // добавка к meshBack на полной скорости бега, uu (см); живой ключ runBack_cm
    // Кувырок, вариант B: меш поворачивается вокруг головы тем же поворотом, что камера (core/roll_mesh.hpp). Флаг-файл MeVR/rollmesh.on, по умолчанию выкл.
    int oMeshRot_ = -1, oActRot_ = -1; int meshRot0_[3] = {0, 0, 0}; bool haveRot0_ = false, rollMeshWrote_ = false;
    volatile double rollPitch_ = 0, rollAxX_ = 0, rollAxZ_ = 0;
    bool RollMeshFlag() { static DWORD t = 0; static bool on = false; const DWORD nw = GetTickCount(); if (nw - t > 500) { t = nw; on = FileExists(L"\\MeVR\\rollmesh.on"); } return on; }
    void ApplyRollMesh(EngineLink& eng, uint32_t pawn, uint32_t mesh, float* t) {
        auto& rf = eng.refl();
        if (oMeshRot_ < 0) { const uint32_t prim = rf.FindClass("PrimitiveComponent"), ac = rf.FindClass("Actor"); oMeshRot_ = prim ? rf.PropOffset(prim, "Rotation") : -1; oActRot_ = ac ? rf.PropOffset(ac, "Rotation") : -1; }
        if (oMeshRot_ < 0 || oActRot_ < 0) return;
        if (!haveRot0_ || meshPawn_ != rotPawn_) { haveRot0_ = rf.ReadBytes(mesh + oMeshRot_, meshRot0_, 12); rotPawn_ = meshPawn_; }
        if (!haveRot0_) return;
        const double pitch = rollPitch_; const bool want = RollMeshFlag() && pitch > 0;
        if (!want) { if (rollMeshWrote_) { eng.mem().Write(mesh + oMeshRot_, meshRot0_, 12); rollMeshWrote_ = false; MevrGameLog("[rollmesh] конец: поворот меша возвращён"); } return; }
        int arot[3] = {0, 0, 0}; if (!rf.ReadBytes(pawn + oActRot_, arot, 12)) return;
        mevr::RollMeshIn in; in.axisTrav = {rollAxX_, 0, rollAxZ_}; in.pitch = pitch; in.actorYaw = arot[1]; in.head = {0, 0, curHH_ - 10.0};
        in.tr0 = {t[0], t[1], t[2]}; for (int k = 0; k < 3; ++k) in.rot0[k] = meshRot0_[k];
        const auto o = mevr::RollMeshPose(in); if (!o.valid) return;
        t[0] = (float)o.tr.x; t[1] = (float)o.tr.y; t[2] = (float)o.tr.z;
        eng.mem().Write(mesh + oMeshRot_, o.rot, 12);
        if (!rollMeshWrote_) MevrGameLog("[rollmesh] начало: ось=(%.2f,%.2f) rot0=(%d,%d,%d) yaw актёра=%d", rollAxX_, rollAxZ_, meshRot0_[0], meshRot0_[1], meshRot0_[2], arot[1]);
        rollMeshWrote_ = true;
        { static DWORD tl = 0; if (GetTickCount() - tl > 200) { tl = GetTickCount(); MevrGameLog("[rollmesh] pitch=%.2f rot=(%d,%d,%d) T=(%.0f,%.0f,%.0f)", pitch, o.rot[0], o.rot[1], o.rot[2], t[0], t[1], t[2]); } }
    }
    uint32_t rotPawn_ = 0;
    void ApplyMeshBack(EngineLink& eng, uint32_t pawn, bool on) {
        if (oMesh_ < 0 || oTrans_ < 0) return;
        uint32_t mesh = 0; auto& rf = eng.refl(); if (!rf.U32(pawn + oMesh_, &mesh) || !mesh) return;
        if (meshPawn_ != pawn || meshObj_ != mesh) { meshPawn_ = pawn; meshObj_ = mesh; haveTr0_ = rf.ReadBytes(mesh + oTrans_, meshTr0_, 12);
            haveScale0_ = oScale3_ >= 0 && rf.ReadBytes(mesh + oScale3_, meshScale0_, 12);
            if (haveScale0_) for (float value : meshScale0_) if (!std::isfinite(value)) haveScale0_ = false;
            MevrGameLog("[puppet] меш: класс=%s Translation=(%.1f,%.1f,%.1f)", rf.ClassName(mesh).c_str(), meshTr0_[0], meshTr0_[1], meshTr0_[2]); }
        if (!haveTr0_) return;
        // Центр pawn = низ цилиндра + hh; при сжатии цилиндра (хват, подкат, присед) ноги меша должны остаться на низе цилиндра, иначе тело ездит вместе с центром
        // На висе (хват, body.climbing) ноги НЕ пристёгиваем к низу капсулы: она сжата у рук, и ноги улетали вверх («тело поднимается при хвате»); тело должно висеть
        const float dzWant = (on && !meshHang_ && !(hangBody_ && core_->trv().body.climbing)) ? (float)(kHalfH - curHH_) : 0.f;
        { const DWORD nowT = GetTickCount(); const float dtS = dzT_ ? std::min(0.1f, (nowT - dzT_) * 0.001f) : 0.f; dzT_ = nowT; dzSmooth_ += (dzWant - dzSmooth_) * std::min(1.f, dtS * 12.f); if (!dzT0_) { dzSmooth_ = dzWant; dzT0_ = true; } }
        const float dz = dzSmooth_;
        // на бегу голова с наклоном уходит вперёд, а игровая анимация выносит тело вперёд ещё сильнее — отодвигаем меш назад пропорционально скорости
        const double sp = std::hypot(core_->trv().body.vx, core_->trv().body.vz); const float runBack = on ? (float)(std::min(sp / 6.0, 1.0) * runBackUU_) : 0.f;
        if (haveScale0_) { const float sc[3] = {(float)(on ? bodyScale_ : meshScale0_[0]), (float)(on ? bodyScale_ : meshScale0_[1]), (float)(on ? bodyScale_ : meshScale0_[2])}; eng.mem().Write(mesh + oScale3_, sc, 12); }
        // замер [feet] 24.10: на земле при hh=90 самая низкая кость (корень меша) стабильно на 9..10 uu ниже низа капсулы => тело утопает в полу; поднимаем меш на kMeshLiftUU
        // подкат: замер [feet] — самая низкая кость ещё на ~8 uu под полом даже после общего подъёма, и поза сидит слишком «назад» => плавно поднимаем и выдвигаем вперёд
        { const float want = (on && core_->trv().slidingNow()) ? 1.f : 0.f; const float k = 1.f - std::exp(-0.016f * 10.f); slideBlend_ += (want - slideBlend_) * k; }
        const float sb = slideBlend_;
        {   // трос: тело висит слишком высоко (пользователь 25.10) -> опускаем меш на anim.zip_drop_cm; в воздухе пристёжка к полу (+kMeshLiftUU) не нужна -> anim.air_drop_cm; плавно, ~8 1/с
            const auto& tbd = core_->trv().body; const float want = !on ? 0.f : zipNow_ ? (float)zipDropUU_ : meshHang_ ? 0.f : (!tbd.grounded && !tbd.climbing) ? (float)airDropUU_ : 0.f;
            extraDropSm_ += (want - extraDropSm_) * (1.f - std::exp(-0.016f * 8.f)); }
        { const bool wr = on && core_->trv().mode() == trav::Traversal::Mode::WallRun; const float want = wr ? (float)((core_->trv().wallRunWallRight() ? -1.0 : 1.0) * wallPushUU_) : 0.f; wallPushSm_ += (want - wallPushSm_) * (1.f - std::exp(-0.016f * 8.f)); }
        float t[3] = {meshTr0_[0] - (1.f - sb) * ((on ? meshBack_ : 0.f) + runBack) + sb * kSlideFwdUU, meshTr0_[1] + wallPushSm_, meshTr0_[2] + dz + (on ? kMeshLiftUU : 0.f) + sb * kSlideLiftUU - extraDropSm_ + (on ? (float)legCorrUU_ : 0.f)};
        ApplyRollMesh(eng, pawn, mesh, t);
        eng.mem().Write(mesh + oTrans_, t, 12);
    }
    void InitCylinder(EngineLink& eng) {
        auto& rf = eng.refl();
        const uint32_t cls = rf.FindClass("Actor"), cc = rf.FindClass("CylinderComponent");
        oColl_ = cls ? rf.PropOffset(cls, "CollisionComponent") : -1;
        oCH_ = cc ? rf.PropOffset(cc, "CollisionHeight") : -1; oCR_ = cc ? rf.PropOffset(cc, "CollisionRadius") : -1;
        if (oCH_ < 0 || oCR_ < 0) oColl_ = -1;
        InitLanded(eng);
        InitStep(eng); InitCue(eng); InitTutorial(eng); InitHandIK(eng);
        { const uint32_t pcl = rf.FindClass("Pawn"), prim = rf.FindClass("PrimitiveComponent");
          oMesh_ = pcl ? rf.PropOffset(pcl, "Mesh") : -1; oTrans_ = prim ? rf.PropOffset(prim, "Translation") : -1; oScale3_ = prim ? rf.PropOffset(prim, "Scale3D") : -1;
          MevrGameLog("[puppet] меш: Pawn.Mesh@%d PrimitiveComponent.Translation@%d", oMesh_, oTrans_); }
        MevrGameLog("[puppet] цилиндр: CollisionComponent@%d CollisionHeight@%d CollisionRadius@%d", oColl_, oCH_, oCR_);
    }
    // Диагностика объёмов движения уровня (лестницы, тросы, колючка...): класс, имя, Location
    // ИК рук игры: штатные TdPawn.SetLeft/RightHandWorldIKLocation(TargetLocation, ControllerBlendInTime) двигают кисти AT_C1P (WorldIK) в мировую точку.
    // Включается файлом %LOCALAPPDATA%/MeVR/handik.on или MEVR_HANDIK=1 (по умолчанию выкл). Цель — позиция контроллера, вращение кисти не трогаем.
    struct IkFn { uint32_t fn = 0; int oLoc = -1, oBlend = -1; };
    int ikCtl_[2] = {-1, -1}, ikJt_ = -1, ikJts_ = -1; bool ikElbow_ = false;
    IkFn ikL_, ikR_, ikOff_, ikOffH_[2]; bool ikActive_[2] = {false, false}; uint32_t ikPawn_ = 0;
    unsigned ikOffFailures_[2] = {}; DWORD ikOffFailTime_[2] = {};
    void IkMarkApplied(int h) { ikActive_[h] = true; ikOffFailures_[h] = 0; }
    void IkDisableHand(EngineLink& eng, uint32_t pawn, int h, const char* why) {
        if (!ikActive_[h]) return;
        const DWORD now = GetTickCount();
        if (ikOffFailures_[h] >= 2 || (ikOffFailures_[h] && now - ikOffFailTime_[h] < 250u)) return;
        auto& rf = eng.refl(); uint32_t vt = 0, pe = 0; rf.U32(pawn, &vt); rf.U32(vt + 61 * 4, &pe); if (!pe || !ikOffH_[h].fn || pawn != ikPawn_) return;
        std::memset(ikBuf_, 0, sizeof ikBuf_); if (ikOffH_[h].oBlend >= 0) { const float b = 0.2f; std::memcpy(ikBuf_ + ikOffH_[h].oBlend, &b, 4); }
        const bool ok = RawCall(pe, pawn, ikOffH_[h].fn, ikBuf_);
        if (ok) { ikActive_[h] = false; ikOffFailures_[h] = 0; }
        else { ++ikOffFailures_[h]; ikOffFailTime_[h] = GetTickCount(); }
        MevrGameLog("[ik] рука %d: отмена (%s) %s, ошибок=%u", h, why, ok ? "вызов завершён" : "не подтверждена", ikOffFailures_[h]);
    }
    void IkRelease(EngineLink& eng, uint32_t pawn, const char* why) { for (int h = 0; h < 2; ++h) IkDisableHand(eng, pawn, h, why); } unsigned char ikBuf_[128] = {}; bool ikOn_ = false, ikWas_ = false; int ikCalls_ = 0;
    IkFn FindIk(EngineLink& eng, const char* name) {
        IkFn r; auto& rf = eng.refl(); const uint32_t pc = rf.FindClass("TdPawn"); if (!pc) return r;
        const uint32_t fn = rf.FindFunction(pc, name); if (!fn) return r;
        uint32_t head = 0; rf.U32(fn + 0x4C, &head); int total = 0;
        for (uint32_t c = head, n = 0; c && n < 8; ++n) { const std::string nm = rf.ObjName(c); uint32_t off = 0, es = 0; rf.U32(c + 0x64, &off); rf.U32(c + 0x48, &es);
            if (rf.ClassName(c).find("Property") == std::string::npos) break;
            if (nm == "TargetLocation") r.oLoc = (int)off; if (nm == "ControllerBlendInTime") r.oBlend = (int)off;
            total = (int)(off + es) > total ? (int)(off + es) : total; uint32_t nx = 0; if (!rf.U32(c + 0x40, &nx)) break; c = nx; }
        if (total > (int)sizeof ikBuf_) return IkFn{};
        r.fn = fn; return r;
    }
    void InitHandIK(EngineLink& eng) {
        ikL_ = FindIk(eng, "SetLeftHandWorldIKLocation"); ikR_ = FindIk(eng, "SetRightHandWorldIKLocation"); ikOff_ = FindIk(eng, "DisableHandsWorldIK");
        ikOffH_[0] = FindIk(eng, "DisableLeftHandWorldIK"); ikOffH_[1] = FindIk(eng, "DisableRightHandWorldIK"); ikActive_[0] = ikActive_[1] = false; ikPawn_ = 0; ikOffFailures_[0] = ikOffFailures_[1] = 0;
        ikOn_ = true;   // по умолчанию включён; выкл — меню/файл handik.off
        { auto& rf = eng.refl(); const uint32_t tdp = rf.FindClass("TdPawn"), lim = rf.FindClass("SkelControlLimb");
          ikCtl_[0] = tdp ? rf.PropOffset(tdp, "LeftHandWorldIKController") : -1; ikCtl_[1] = tdp ? rf.PropOffset(tdp, "RightHandWorldIKController") : -1;
          ikJt_ = lim ? rf.PropOffset(lim, "JointTargetLocation") : -1; ikJts_ = lim ? rf.PropOffset(lim, "JointTargetLocationSpace") : -1; }
        MevrGameLog("[ik] SetLeft=%08x(loc@%d blend@%d) SetRight=%08x Disable=%08x; по умолчанию %s", (unsigned)ikL_.fn, ikL_.oLoc, ikL_.oBlend, (unsigned)ikR_.fn, (unsigned)ikOff_.fn, ikOn_ ? "включён" : "выкл (handik.on)");
    }
    void HandIk(EngineLink& eng, uint32_t pawn) {
        if(sArmOn_&&sPoseLease_.Allows(pawn,sMesh1p_,GetTickCount64())){IkRelease(eng,pawn,"post-pose writer owns hands");return;}
        static DWORD tf = 0; const DWORD nw = GetTickCount();
        static bool envOn = GetEnvironmentVariableW(L"MEVR_HANDIK", nullptr, 0) != 0;
        if (nw - tf > 500) { tf = nw; const bool v = envOn || FileExists(L"\\MeVR\\handik.on") || core_->trv().params().handIk > 0.5 || !FileExists(L"\\MeVR\\handik.off"); if (v != ikOn_) MevrGameLog("[ik] ИК рук -> %d (выключается файлом handik.off)", (int)v); ikOn_ = v; }
        auto& rf = eng.refl(); uint32_t vt = 0, pe = 0; rf.U32(pawn, &vt); rf.U32(vt + 61 * 4, &pe); if (!pe) return;
        if (pawn != ikPawn_) { ikActive_[0] = ikActive_[1] = false; ikPawn_ = pawn; ikOffFailures_[0] = ikOffFailures_[1] = 0; }   // другая пешка: старые контроллеры не трогаем
        if (!ikOn_) { IkRelease(eng, pawn, "флаг выкл"); ikWas_ = false; return; }
        ikWas_ = true;
        { static DWORD te = 0; if (nw - te > 500) { te = nw; ikElbow_ = FileExists(L"\\MeVR\\handik.elbow"); } }
        if (ikElbow_ && ikJt_ >= 0 && ikJts_ >= 0) {   // полюс локтя: JointTarget в мировом пространстве (по умолчанию у игры пространство кости-родителя и ноль)
            for (int h = 0; h < 2; ++h) {
                uint32_t c = 0; if (ikCtl_[h] < 0 || !rf.U32(pawn + ikCtl_[h], &c) || !c || !core_->elbowWorldOk[h]) continue;
                const trav::V3& e = core_->elbowWorld[h]; static bool pu = false; static DWORD tpu = 0; if (GetTickCount() - tpu > 500) { tpu = GetTickCount(); pu = FileExists(L"\\MeVR\\handik.pole"); }   // отладка: полюс заведомо вверх
                const float jt[3] = {(float)(-e.z * 100.0), (float)(e.x * 100.0), (float)(e.y * 100.0 + (pu ? 150.0 : 0.0))}; const uint8_t ws = 0;
                eng.mem().Write(c + ikJts_, &ws, 1); eng.mem().Write(c + ikJt_, jt, 12);
            }
        }
        const IkFn* fs[2] = {&ikL_, &ikR_};
        for (int h = 0; h < 2; ++h) {
            const IkFn& f = *fs[h]; if (!f.fn || f.oLoc < 0) continue;
            if (!core_->handWorldOk[h]) { IkDisableHand(eng, pawn, h, "трекинг руки потерян"); continue; }
            const trav::V3& w = core_->handWorld[h];   // Traversal (м) -> UE (uu): x=-z, y=x, z=y
            static bool up = false; static DWORD tup = 0; if (GetTickCount() - tup > 500) { tup = GetTickCount(); up = FileExists(L"\\MeVR\\handik.up"); }   // отладка: цель выше на 40 см — кость кисти должна уйти вверх
            const float t[3] = {(float)(-w.z * 100.0), (float)(w.x * 100.0), (float)(w.y * 100.0 + (up ? 40.0 : 0.0))};
            std::memset(ikBuf_, 0, sizeof ikBuf_); std::memcpy(ikBuf_ + f.oLoc, t, 12); if (f.oBlend >= 0) { const float b = 0.05f; std::memcpy(ikBuf_ + f.oBlend, &b, 4); }
            const bool ok = RawCall(pe, pawn, f.fn, ikBuf_); if (ok) IkMarkApplied(h);
            if (ikCalls_ < 3) { const uint32_t tdp = rf.FindClass("TdPawn"), sc = rf.FindClass("SkelControlBase"); const int oc = tdp ? rf.PropOffset(tdp, h ? "RightHandWorldIKController" : "LeftHandWorldIKController") : -1, oS = sc ? rf.PropOffset(sc, "ControlStrength") : -1, oT = sc ? rf.PropOffset(sc, "StrengthTarget") : -1, oB = sc ? rf.PropOffset(sc, "BlendTimeToGo") : -1;
                uint32_t c = 0; float a = -1, b = -1, d = -1; if (oc >= 0) rf.U32(pawn + oc, &c); if (c && oS >= 0) rf.ReadBytes(c + oS, &a, 4); if (c && oT >= 0) rf.ReadBytes(c + oT, &b, 4); if (c && oB >= 0) rf.ReadBytes(c + oB, &d, 4);
                MevrGameLog("[ik] сразу после вызова рука %d: контроллер=%08X сила=%.2f цель=%.2f blend=%.2f", h, (unsigned)c, a, b, d); }
            if (++ikCalls_ <= 3 || ikCalls_ % 500 == 0) MevrGameLog("[ik] рука %d -> UE (%.0f,%.0f,%.0f) %s (вызовов %d)", h, t[0], t[1], t[2], ok ? "ok" : "ИСКЛЮЧЕНИЕ", ikCalls_);
        }
    }
    // Общий дамп свойств по рефлексии (read-only): класс/структура cls по адресу addr; массивы и структуры рекурсивно (глубина/длина ограничены).
    void DumpProps(EngineLink& eng, uint32_t addr, uint32_t cls, int depth, const char* tag) {
        auto& rf = eng.refl(); if (!addr || !cls || depth > 4) return;
        std::string ind(depth * 2, ' ');
        for (uint32_t k = cls, kd = 0; k && kd < 12; ++kd) {
            if (rf.ObjName(k) == "Object" || rf.ObjName(k) == "Actor" || rf.ObjName(k) == "Info" || rf.ObjName(k) == "NavigationPoint") break;
            uint32_t c = 0; rf.U32(k + 0x4C, &c);
            for (int n = 0; c && n < 400; ++n) {
                const std::string cn = rf.ClassName(c), nm = rf.ObjName(c);
                if (cn.find("Property") != std::string::npos) {
                    uint32_t off = 0, es = 0; rf.U32(c + 0x64, &off); rf.U32(c + 0x48, &es); const uint32_t a = addr + off;
                    if (depth > 1 && cn != "ArrayProperty" && cn != "StructProperty") { uint8_t rb2[8] = {}; rf.ReadBytes(a, rb2, es < 8 ? es : 8); MevrGameLog("[%s] %s(поле %s тип %s смещ=%u размер=%u байт0=%d)", tag, ind.c_str(), nm.c_str(), cn.c_str(), off, es, (int)rb2[0]); }
                    if (cn == "ByteProperty" && es == 1) { uint8_t v = 0; rf.ReadBytes(a, &v, 1); MevrGameLog("[%s] %s%s=%d", tag, ind.c_str(), nm.c_str(), (int)v); }
                    else if (cn == "IntProperty") { int v = 0; rf.ReadBytes(a, &v, 4); MevrGameLog("[%s] %s%s=%d", tag, ind.c_str(), nm.c_str(), v); }
                    else if (cn == "FloatProperty") { float v = 0; rf.ReadBytes(a, &v, 4); MevrGameLog("[%s] %s%s=%.3f", tag, ind.c_str(), nm.c_str(), v); }
                    else if (cn == "ObjectProperty") { uint32_t v = 0; rf.U32(a, &v); MevrGameLog("[%s] %s%s=%s(%s)", tag, ind.c_str(), nm.c_str(), v ? rf.ObjName(v).c_str() : "None", v ? rf.ClassName(v).c_str() : ""); }
                    else if (cn == "BoolProperty" && depth > 0) { uint32_t m = 0, v = 0; rf.U32(c + 0x84, &m); rf.U32(a, &v); MevrGameLog("[%s] %s%s=%d", tag, ind.c_str(), nm.c_str(), (v & m) ? 1 : 0); }
                    else if (cn == "StructProperty") { uint32_t st = 0; for (uint32_t o2 = 0x68; o2 <= 0x90 && !st; o2 += 4) { uint32_t t = 0; if (rf.U32(c + o2, &t) && t && rf.ClassName(t).find("Struct") != std::string::npos && rf.ClassName(t).find("Property") == std::string::npos) st = t; }
                        MevrGameLog("[%s] %s%s: struct %s", tag, ind.c_str(), nm.c_str(), st ? rf.ObjName(st).c_str() : "?"); if (st && rf.ObjName(st) != "Vector" && rf.ObjName(st) != "Rotator") DumpProps(eng, a, st, depth + 1, tag); }
                    else if (cn == "ArrayProperty") { uint32_t dat = 0, num = 0; rf.U32(a, &dat); rf.U32(a + 4, &num); uint32_t inner = 0;
                        for (uint32_t o2 = 0x68; o2 <= 0x90 && !inner; o2 += 4) { uint32_t t = 0; if (rf.U32(c + o2, &t) && t && rf.Outer(t) == c && rf.ClassName(t).find("Property") != std::string::npos) inner = t; }
                        const std::string icn = inner ? rf.ClassName(inner) : ""; uint32_t ies = 0; if (inner) rf.U32(inner + 0x48, &ies);
                        MevrGameLog("[%s] %s%s: массив %s n=%u шаг=%u", tag, ind.c_str(), nm.c_str(), icn.c_str(), num, ies);
                        if (!dat || num == 0 || num > 64 || !ies) { ++n; uint32_t nx0 = 0; if (!rf.U32(c + 0x40, &nx0)) break; c = nx0; continue; }
                        for (uint32_t i = 0; i < num; ++i) { const uint32_t ea = dat + i * ies;
                            if (icn == "StructProperty") { uint32_t st = 0; for (uint32_t o2 = 0x68; o2 <= 0x90 && !st; o2 += 4) { uint32_t t = 0; if (rf.U32(inner + o2, &t) && t && rf.ClassName(t).find("Struct") != std::string::npos && rf.ClassName(t).find("Property") == std::string::npos) st = t; }
                                { uint8_t rb[16] = {}; rf.ReadBytes(ea, rb, ies < 16 ? ies : 16); char hx[40] = {}; for (uint32_t q = 0; q < (ies < 16 ? ies : 16); ++q) snprintf(hx + q * 2, 4, "%02X", rb[q]);
                                  MevrGameLog("[%s] %s  [%u] struct=%s байты=%s", tag, ind.c_str(), i, st ? rf.ObjName(st).c_str() : "?", hx); } if (st) DumpProps(eng, ea, st, depth + 2, tag); }
                            else if (icn == "ObjectProperty") { uint32_t v = 0; rf.U32(ea, &v); MevrGameLog("[%s] %s  [%u]=%s(%s)", tag, ind.c_str(), i, v ? rf.ObjName(v).c_str() : "None", v ? rf.ClassName(v).c_str() : ""); }
                            else if (icn == "ByteProperty") { uint8_t v = 0; rf.ReadBytes(ea, &v, 1); MevrGameLog("[%s] %s  [%u]=%d", tag, ind.c_str(), i, (int)v); }
                            else if (icn == "IntProperty") { int v = 0; rf.ReadBytes(ea, &v, 4); MevrGameLog("[%s] %s  [%u]=%d", tag, ind.c_str(), i, v); } } }
                }
                uint32_t nx = 0; if (!rf.U32(c + 0x40, &nx)) break; c = nx;
            }
            uint32_t sup = 0; if (!rf.U32(k + 0x3C, &sup)) break; k = sup;
        }
    }
    // Разведка туториала: игра (TdSPTutorialGame), ActiveMovementChallenge, NextCheckPoints и критерии каждого чекпоинта — лог [tut]
    void TutDump(EngineLink& eng) {
        auto& rf = eng.refl(); const uint32_t gc = rf.FindClass("TdSPTutorialGame"), cpc = rf.FindClass("TdTutorialCheckpoint");
        const uint32_t g = gc ? rf.FindInstanceDerived(gc) : 0;
        MevrGameLog("[tut] TdSPTutorialGame класс=%08X экземпляр=%08X (%s)", (unsigned)gc, (unsigned)g, g ? rf.ClassName(g).c_str() : "нет");
        if (g) { const int oA = rf.PropOffset(gc, "ActiveMovementChallenge"), oN = rf.PropOffset(gc, "NextCheckPoints"); uint8_t act = 0; if (oA >= 0) rf.ReadBytes(g + oA, &act, 1);
            uint32_t dat = 0, num = 0; if (oN >= 0) { rf.U32(g + oN, &dat); rf.U32(g + oN + 4, &num); }
            MevrGameLog("[tut] ActiveMovementChallenge@%d=%d NextCheckPoints@%d n=%u", oA, (int)act, oN, num);
            for (uint32_t i = 0; i < num && i < 16; ++i) { uint32_t cp = 0; rf.U32(dat + 4 * i, &cp); if (!cp) continue; MevrGameLog("[tut] следующий чекпоинт %u: %s", i, rf.ObjName(cp).c_str()); DumpProps(eng, cp, rf.ClassOf(cp), 1, "tut"); } }
        int n = 0; if (cpc) for (uint32_t i = 0; i < rf.NumObjects() && n < 200; ++i) { const uint32_t o = rf.Obj(i); if (!o || !rf.IsA(rf.ClassOf(o), cpc) || rf.ObjName(o).find("Default__") == 0) continue;
            ++n; MevrGameLog("[tut] чекпоинт #%d %s", n, rf.ObjName(o).c_str()); DumpProps(eng, o, rf.ClassOf(o), 1, "tut"); }
        {   // реальная нумерация EMovement/EMovementChallenge/ETutorialEvents из cooked-энумов (UEnum.Names — TArray<FName>)
            const char* ens[3] = {"EMovement", "EMovementChallenge", "ETutorialEvents"};
            for (const char* en : ens) { uint32_t eo = 0;
                for (uint32_t i = 0; i < rf.NumObjects() && !eo; ++i) { const uint32_t o = rf.Obj(i); if (o && rf.ObjName(o) == en && rf.ClassName(o) == "Enum") eo = o; }
                if (!eo) { MevrGameLog("[tut] enum %s не найден", en); continue; }
                for (uint32_t off = 0x2C; off <= 0x60; off += 4) { uint32_t dat = 0, num = 0; if (!rf.U32(eo + off, &dat) || !rf.U32(eo + off + 4, &num) || !dat || num < 3 || num > 200) continue;
                    uint32_t i0 = 0; rf.U32(dat, &i0); const std::string n0 = rf.Name(i0); if (n0.size() < 4 || n0.find('_') > 4) continue;   // MOVE_/EMC_/ETE_
                    std::string all; for (uint32_t q = 0; q < num; ++q) { uint32_t ix = 0; rf.U32(dat + 8 * q, &ix); all += std::to_string(q) + "=" + rf.Name(ix) + " "; }
                    MevrGameLog("[tut] enum %s: %s", en, all.c_str()); break; } }
        }
        MevrGameLog("[tut] конец: чекпоинтов %d", n);
    }
    // Хук позы (skel_hook.hpp): Tick только готовит данные, запись в кости — в OnPose после UpdateSkelPose.
    static inline volatile uint32_t sMesh1p_ = 0; static inline int sOffSB_ = -1; static inline volatile bool sPoke_ = false;
    static inline mevr::arm::ArmPoseLease sPoseLease_;
    static inline mevr::arm::ArmPoseHistory sPoseHistory_;
    static inline mevr::arm::ForearmTwistHistory sTwistHistory_[2];
    static inline uint64_t sTwistEpoch_=0;
    static inline mevr::arm::ControllerArmHistory sControllerHistory_[2];
    static inline long ticksForPose_=0;
    static inline int sPawnMeshOffset_=-1;
    struct LateArmPose {
        bool valid=false;uint32_t data=0;DWORD thread=0;
        mevr::ArmPoseWitness witness;
        mevr::arm::Bone source[74],guard[74];float matrix[16]={};mevr::arm::V3 pole[2];
    };
    static inline LateArmPose sLatePose_;
    static inline mevr::TorsoHeadingHistory sTorsoHeading_;
    static inline std::atomic<DWORD> sLateThread_{0};
    static void CancelArmPose(){sLatePose_.valid=false;sPoseLease_.Cancel();sMesh1p_=0;sTorsoHeading_.Reset();for(auto& arm:sArm_)arm.on=false;for(auto& twist:sTwistHistory_)twist.Reset();for(auto& history:sControllerHistory_)history.Reset();for(auto& e:sHandExtrap_)e.Reset();armPoseMail.Write({});}
    // Команда рукам из игрового тика (тот же поток, что и хук позы): мир UE, см
    // Поза кисти на хвате уступа (core/grip_pose.hpp): игровой поток считает, OnPose (render) и AfterNativeTransform читают. Выключатель: файл MeVR/grip.nopose
    struct GripMail { bool have = false, pipe = false; float lock = 0.f, wrist[3] = {}, fingers[3] = {}, palm[3] = {}, curl[5] = {}, js[4] = {1, 1, 1, 1}, axis[3] = {}, pipeR = 0.f; };   // pipe: ось трубы и радиус (UE, см) — ориентация кисти от контроллера
    static inline GripMail sGripMail_[2]; static inline volatile bool sPipeCtrlRot_ = true; static inline bool sGripPoseOn_ = true, sGripShapeOn_ = true; static inline double sGripShiftM_ = 0.0;   // сдвиг окна выпрямления, м (0 — окно 0…20 см над плечом)
    static_assert(int(trav::Traversal::GripPlane) == 1 && int(trav::Traversal::GripEdge) == 2, "grip_pose.hpp ждёт те же коды типов хвата");
    void UpdateGripPose() {
        static uint64_t last = 0; const uint64_t now = GetTickCount64();
        const double dt = last ? std::min(0.1, (now - last) * 0.001) : 0.0; last = now;
        mevr::grip::Params prm; prm.cornerAbove += sGripShiftM_; prm.flatAt += sGripShiftM_;
        for (int h = 0; h < 2; ++h) {
            GripMail g = sGripMail_[h]; const auto& t = core_->trv();
            bool hold = sGripPoseOn_ && t.holding(h) && core_->handWorldOk[h];
            if (hold) {
                const auto a = t.anchorOf(h); auto n = t.gripNormalOf(h); const auto n3t = t.gripNormal3Of(h); const mevr::grip::Vec n3v{n3t.x, n3t.y, n3t.z};
                if (t.gripKindOf(h) == trav::Traversal::GripEdge && core_->shoulderWorldOk[h]) {   // боковая грань → кисть внутрь предмета: сверяем с направлением на игрока и второй рукой
                    const int o = 1 - h; mevr::grip::Vec on{}; const bool oe = t.holding(o) && t.gripKindOf(o) == trav::Traversal::GripEdge;
                    if (oe) { const auto no = t.gripNormalOf(o); on = {no.x, no.y, no.z}; }
                    const auto& sh = core_->shoulderWorld[h];
                    const auto fixed = mevr::grip::SaneNormal({n.x, n.y, n.z}, {a.x, a.y, a.z}, {sh.x, sh.y, sh.z}, oe ? &on : nullptr, prm.minNormalCos);
                    if (fixed.x != n.x || fixed.z != n.z) { static int nl[2] = {-1, -1}; const int sg = int(std::lround(n.x * 100)) * 1000 + int(std::lround(n.z * 100)); if (nl[h] != sg) { nl[h] = sg; MevrGameLog("[gripPose] рука %d: нормаль хвата (%.2f,%.2f) поперёк игрока, заменена на (%.2f,%.2f)", h, n.x, n.z, fixed.x, fixed.z); } n = {fixed.x, n.y, fixed.z}; }
                }
                const double d = core_->shoulderWorldOk[h] ? a.y - core_->shoulderWorld[h].y : std::nan("");
                static double sm[2] = {0, 0};   // сглаженная прямизна: растёт не быстрее 1/straightSec
                const double raw = mevr::grip::Compute(int(t.gripKindOf(h)), {a.x, a.y, a.z}, {n.x, n.y, n.z}, d, prm).straight;
                sm[h] = g.lock > 0.f ? mevr::grip::RiseLimit(sm[h], raw, dt, prm.straightSec) : raw;
                auto p = mevr::grip::Compute(int(t.gripKindOf(h)), {a.x, a.y, a.z}, {n.x, n.y, n.z}, d, prm, sm[h], sGripShapeOn_ ? t.gripEdgeInfoOf(h).shape : 0, &n3v);
                if (t.gripKindOf(h) == trav::Traversal::GripPipe) {   // труба: ладонь обхватывает цилиндр на своей стороне (core/pipe_grip.hpp); сторона руки фиксируется на входе в позу
                    static mevr::grip::Vec side[2], toPl[2];
                    const int o = 1 - h; const auto& sh = core_->shoulderWorld[h]; const auto& so = core_->shoulderWorld[o];
                    if (g.lock <= 0.f) {
                        side[h] = core_->shoulderWorldOk[h] && core_->shoulderWorldOk[o] ? mevr::grip::Vec{sh.x - so.x, 0, sh.z - so.z} : mevr::grip::Vec{core_->handWorld[h].x - a.x, 0, core_->handWorld[h].z - a.z};
                        toPl[h] = core_->shoulderWorldOk[h] && core_->shoulderWorldOk[o] ? mevr::grip::Vec{(sh.x + so.x) * 0.5 - a.x, 0, (sh.z + so.z) * 0.5 - a.z} : mevr::grip::Vec{n.x, 0, n.z};
                    }
                    p = mevr::pipe::Compute({a.x, a.y, a.z}, {n.x, n.y, n.z}, t.params().pipeRadius, toPl[h], side[h]);
                    const double r = t.params().pipeRadius, nl = std::hypot(n.x, n.z);
                    if (nl > 1e-6) { const double axx = a.x - n.x / nl * r, axz = a.z - n.z / nl * r;   // Traversal (м) -> UE (см)
                        g.axis[0] = float(-axz * 100.0); g.axis[1] = float(axx * 100.0); g.axis[2] = float(a.y * 100.0); g.pipeR = float(r * 100.0); g.pipe = true; }
                } else g.pipe = false;
                if (p.on) {   // Traversal (м) -> UE (см): x=-z, y=x, z=y
                    g.wrist[0] = float(-p.wrist.z * 100.0); g.wrist[1] = float(p.wrist.x * 100.0); g.wrist[2] = float(p.wrist.y * 100.0);
                    g.fingers[0] = float(-p.fingers.z); g.fingers[1] = float(p.fingers.x); g.fingers[2] = float(p.fingers.y);
                    g.palm[0] = float(-p.palm.z); g.palm[1] = float(p.palm.x); g.palm[2] = float(p.palm.y);
                    for (int k = 0; k < 5; ++k) g.curl[k] = float(p.curl[k]); for (int k = 0; k < 4; ++k) g.js[k] = float(p.js[k]);
                    g.have = true;
                    if (g.lock <= 0.f) { const auto& hw = core_->handWorld[h]; MevrGameLog("[gripPose] старт рука %d: тип=%d якорь=(%.2f,%.2f,%.2f) кисть=(%.2f,%.2f,%.2f) расстояние кисть-якорь=%.0f см нормаль=(%.2f,%.2f) форма=%d толщина=%.0f см бока=%d", h, int(t.gripKindOf(h)), a.x, a.y, a.z, hw.x, hw.y, hw.z, 100.0 * std::sqrt((hw.x-a.x)*(hw.x-a.x)+(hw.y-a.y)*(hw.y-a.y)+(hw.z-a.z)*(hw.z-a.z)), n.x, n.z, t.gripEdgeInfoOf(h).shape, t.gripEdgeInfoOf(h).thick * 100.0, t.gripEdgeInfoOf(h).sides); }
                    static int logged[2] = {-1, -1}; const int sig = int(t.gripKindOf(h)) * 10 + int(p.straight * 9.0);
                    if (logged[h] != sig) { logged[h] = sig; MevrGameLog("[gripPose] рука %d: тип=%d прямизна=%.2f (якорь-плечо=%.2f м) нормаль=(%.2f,%.2f)", h, int(t.gripKindOf(h)), p.straight, d, n.x, n.z); }
                } else hold = false;
            }
            g.lock = float(mevr::grip::LockStep(g.lock, hold, dt, prm.blendSec));
            if (g.lock <= 0.f) g.have = false;
            sGripMail_[h] = g;
        }
    }
    static inline volatile bool sPinOn_[2] = {false, false}; static inline volatile float sPin_[2][3] = {};   // пин кисти (UE, uu) для render-пути OnPose
    struct ArmCmd { bool on = false, shOk = false; double shoulder[3] = {0, 0, 0}, wrist[3] = {0, 0, 0}, fingers[3] = {0, 0, 1}, palm[3] = {1, 0, 0}, pole[3]={0,0,-1}, head[3]={0,0,0}; };
    static inline float sPawnLoc_[3] = {0, 0, 0}, sPawnLocPrev_[3] = {0, 0, 0}, sPawnVel_[3] = {0, 0, 0};
    static inline mevr::HandCalibrationProfile sHandCalibration_;
    static inline float sTl_[3] = {0, 0, 0}, sTlPrev_[3] = {0, 0, 0}; static inline ArmCmd sArm_[2]; static inline int sOffL2W_ = -1; static inline bool sFistOn_ = true; static inline bool sArmOn_ = true, sArmRot_ = true, sArmPin_ = true; static inline float sArmPinCm_ = 15.f; static inline float sSlack_ = 1.02f;
    // 21.11 «ноги в камере» (F2, спека ME_LEGS_IN_CAMERA_2026_11_21): клэмп костей ног у глаз в OnPose.
    // Глаз/пол пишутся тиком драйва (тот же поток), читаются на каждом UpdateSkelPose; возраст глаза >500 мс — клэмп неактивен (меню/пауза).
    static inline float sLegEyeR_ = 20.f;   // legs.eyeClearCm, 0 = выкл
    static inline float sLegBelowR_ = 50.f; // legs.keepBelowCm, 0 = выкл: в воздухе/висе кости ног не выше «глаз − 50»
    static inline bool sLegAir_ = false;    // !grounded последнего тика драйва (плоскость имеет смысл только в воздухе)
    static inline ULONGLONG sLegAirStamp_ = 0;   // последний тик в воздухе: окно 0.35 с после посадки (переход вис→уступ)
    static inline float sLegEyeX_ = 0, sLegEyeY_ = 0, sLegEyeZ_ = 0; static inline bool sLegEyeOk_ = false; static inline ULONGLONG sLegEyeStamp_ = 0;
    static inline float sLegFloorZ_ = 0; static inline unsigned sLegClampCount_ = 0;
    // «Ноги за спину» (22.11, запрос пользователя): в воздухе при вторжении ноги в зону у глаз вся цепочка
    // мгновенно сдвигается назад (против взгляда) на backShift и плавно возвращается (blend ~8/с).
    static inline double sLegBackBlend_ = 0.0; static inline ULONGLONG sLegBackStamp_ = 0;
    static inline float sLegBackFwdX_ = 0, sLegBackFwdZ_ = 0;   // горизонтальный взгляд (UE), захваченный в кадре вторжения
    static inline float sLegFwdX_ = 0, sLegFwdZ_ = 0;           // свежий горизонтальный взгляд из тика драйва
    // 07.12 (спека ME_LEG_CLAMP_SWING_2026_12_07): кости больше не переносятся по одной (рвало меш — снимки пользователя
    // «ноги ломаются при поджатии», «тело тянется вперёд при посадке»). Таз у глаз — сдвиг всех 74 костей одним вектором;
    // нога — поворот целиком (позиции и оси костей) вокруг бедра «назад-вниз» на минимальный угол, ввод мгновенный, возврат ~8/с.
    // В кувырке и 0,35 с после посадки с падения клэмп молчит.
    static inline double sLegSwing_[2] = {0.0, 0.0};
    static inline ULONGLONG sLegRollT_ = 0, sLegLandT_ = 0; static inline double sLegRollDur_ = 1.27;
    static void LegEyeClamp(uint32_t self, uint32_t dat) {
        if (sLegEyeR_ <= 0.f || !sLegEyeOk_ || sOffL2W_ < 0 || IsBadReadPtr(reinterpret_cast<void*>(self + sOffL2W_), 64)) return;
        const ULONGLONG n64 = GetTickCount64();
        if (n64 - sLegEyeStamp_ > 500) return;   // свежий геймплейный тик
        if (mevr::LegClampQuiet(sLegRollT_ ? (n64 - sLegRollT_) * 0.001 : -1.0, sLegRollDur_, sLegLandT_ ? (n64 - sLegLandT_) * 0.001 : -1.0)) { sLegSwing_[0] = sLegSwing_[1] = 0.0; sLegBackStamp_ = n64; return; }
        const float* L = reinterpret_cast<const float*>(self + sOffL2W_);   // FMatrix LocalToWorld (как SolveArms)
        const float rx[3] = {L[0], L[1], L[2]}, ry[3] = {L[4], L[5], L[6]}, rz[3] = {L[8], L[9], L[10]}, T[3] = {L[12], L[13], L[14]};
        const float lx = rx[0] * rx[0] + rx[1] * rx[1] + rx[2] * rx[2], ly = ry[0] * ry[0] + ry[1] * ry[1] + ry[2] * ry[2], lz = rz[0] * rz[0] + rz[1] * rz[1] + rz[2] * rz[2];
        if (!(lx > 1e-3f && ly > 1e-3f && lz > 1e-3f) || !(std::isfinite(T[0]) && std::isfinite(T[1]) && std::isfinite(T[2]))) return;
        auto toW = [&](const float* f) { return mevr::LegEyePoint{T[0] + rx[0] * f[12] + ry[0] * f[13] + rz[0] * f[14], T[1] + rx[1] * f[12] + ry[1] * f[13] + rz[1] * f[14], T[2] + rx[2] * f[12] + ry[2] * f[13] + rz[2] * f[14]}; };
        auto dirW = [&](const float* a) { return mevr::LegEyePoint{rx[0] * a[0] + ry[0] * a[1] + rz[0] * a[2], rx[1] * a[0] + ry[1] * a[1] + rz[1] * a[2], rx[2] * a[0] + ry[2] * a[1] + rz[2] * a[2]}; };
        auto toC = [&](double dx, double dy, double dz, float* out) { out[0] = (float)((rx[0] * dx + rx[1] * dy + rx[2] * dz) / lx); out[1] = (float)((ry[0] * dx + ry[1] * dy + ry[2] * dz) / ly); out[2] = (float)((rz[0] * dx + rz[1] * dy + rz[2] * dz) / lz); };
        auto fin = [](const float* f) { return std::isfinite(f[12]) && std::isfinite(f[13]) && std::isfinite(f[14]); };
        const mevr::LegEyePoint eye{sLegEyeX_, sLegEyeY_, sLegEyeZ_};
        const bool airNow = sLegAir_ || (n64 - sLegAirStamp_ < 350);   // окно вис→уступ (посадку с падения глушит LegClampQuiet)
        mevr::LegSwingCfg cfg; cfg.r = sLegEyeR_; cfg.air = airNow && sLegBelowR_ > 0.f; cfg.keepBelow = sLegBelowR_;
        const DWORD nw = GetTickCount(); static DWORD logT = 0;
        // 1) таз: весь скелет одним сдвигом (ME74: 1 = Hips)
        double shiftLen = 0.0;
        { float* H = reinterpret_cast<float*>(dat + 64u * 1u);
          if (fin(H)) { const mevr::LegEyePoint d = mevr::LegHipsShift(toW(H), eye, cfg, sLegFloorZ_);
              shiftLen = std::sqrt(d.x * d.x + d.y * d.y + d.z * d.z);
              if (shiftLen > 1e-3 && std::isfinite(shiftLen)) { float c[3]; toC(d.x, d.y, d.z, c);
                  for (uint32_t id = 0; id < 74; ++id) { float* f = reinterpret_cast<float*>(dat + 64u * id); f[12] += c[0]; f[13] += c[1]; f[14] += c[2]; } }
              else shiftLen = 0.0; } }
        // 2) ноги: поворот целиком вокруг бедра (ME74: 4 LeftUpLeg, 5 Leg, 6 Foot, 7 Toe, 8 UpLegRoll; 9..13 правая)
        double dtB = 0.016; if (sLegBackStamp_) dtB = std::min(0.05, (n64 - sLegBackStamp_) * 0.001); sLegBackStamp_ = n64;
        const double fx = sLegFwdX_, fy = sLegFwdZ_;
        static const int kLegs[2][5] = {{4, 5, 6, 7, 8}, {9, 10, 11, 12, 13}};
        for (int lg = 0; lg < 2; ++lg) {
            float* fb[5]; bool ok = true; for (int k = 0; k < 5; ++k) { fb[k] = reinterpret_cast<float*>(dat + 64u * kLegs[lg][k]); ok = ok && fin(fb[k]); }
            if (!ok) continue;
            const mevr::LegEyePoint hip = toW(fb[0]); mevr::LegEyePoint pts[4]; for (int k = 0; k < 4; ++k) pts[k] = toW(fb[k + 1]);
            const double found = mevr::LegSwingAngle(hip, pts, 4, eye, fx, fy, cfg);
            double ang = std::max(found, sLegSwing_[lg] * std::exp(-dtB * 8.0)); if (ang < 0.005) ang = 0.0;
            sLegSwing_[lg] = ang; if (ang == 0.0) continue;
            for (int k = 0; k < 5; ++k) {
                float* f = fb[k];
                const mevr::LegEyePoint w = mevr::LegSwingRotate(k == 0 ? hip : pts[k - 1], hip, fx, fy, ang);
                toC(w.x - T[0], w.y - T[1], w.z - T[2], f + 12);
                for (int r = 0; r < 3; ++r) { const mevr::LegEyePoint a = mevr::LegSwingRotate(dirW(f + 4 * r), {0, 0, 0}, fx, fy, ang); toC(a.x, a.y, a.z, f + 4 * r); }
            }
            if (found > 0.0) ++sLegClampCount_;
        }
        if ((shiftLen > 0.0 || sLegSwing_[0] > 0.0 || sLegSwing_[1] > 0.0) && nw - logT > 250) { logT = nw;
            MevrGameLog("[legclamp] таз: сдвиг скелета %.0f uu | ноги: поворот L=%.0f° R=%.0f° | воздух=%d (всего %u)", shiftLen, sLegSwing_[0] * 57.2958, sLegSwing_[1] * 57.2958, (int)airNow, sLegClampCount_); }
    }
    // Затвор: кость Wep_Slide сдвигаем назад вдоль ствола (Wep_Slide -> Wep_Flash) на WeaponProbe::sSlideOff; покой берём из первых кадров без сдвига
    static void OnWeaponPose(uint32_t self) {
        if (sOffSB_ < 0 || IsBadReadPtr(reinterpret_cast<void*>(self + sOffSB_), 8)) return;
        const uint32_t dat = *reinterpret_cast<uint32_t*>(self + sOffSB_), num = *reinterpret_cast<uint32_t*>(self + sOffSB_ + 4);
        const int bs = WeaponProbe::sBoneSlide.load(), bf = WeaponProbe::sBoneFlash.load(), br = WeaponProbe::sBoneRoot.load();
        if (!dat || bs < 0 || bf < 0 || bs >= (int)num || bf >= (int)num || IsBadWritePtr(reinterpret_cast<void*>(dat), 64u * num)) return;
        float* S = reinterpret_cast<float*>(dat + 64u * bs + 48); const float* F = reinterpret_cast<const float*>(dat + 64u * bf + 48);
        const float* R = (br >= 0 && br < (int)num) ? reinterpret_cast<const float*>(dat + 64u * br + 48) : nullptr;
        static uint32_t seen = 0; static float rel[3]; static bool have = false;
        if (seen != self) { seen = self; have = false; }
        const float off = WeaponProbe::sSlideOff.load();
        if (!have && off < 0.01f) { for (int k = 0; k < 3; ++k) rel[k] = S[k] - (R ? R[k] : 0.f); have = true; }   // покой относительно корня (анимация могла сдвинуть корень)
        if (!have) return;
        float base[3]; for (int k = 0; k < 3; ++k) base[k] = (R ? R[k] : 0.f) + rel[k];
        float d[3] = {F[0] - base[0], F[1] - base[1], F[2] - base[2]}; const float l = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]); if (l < 1e-4f) return;
        for (int k = 0; k < 3; ++k) S[k] = base[k] - d[k] / l * off;
        static DWORD tl = 0; const DWORD nw = GetTickCount(); if (nw - tl > 3000 && off > 0.01f) { tl = nw; MevrGameLog("[слайд] смещение %.2f uu, ось (%.2f,%.2f,%.2f)", off, d[0] / l, d[1] / l, d[2] / l); }
    }
    static void OnPose(uint32_t self) {
        struct PoseTimer { LARGE_INTEGER q0; PoseTimer() { QueryPerformanceCounter(&q0); } ~PoseTimer() { LARGE_INTEGER q1, f; QueryPerformanceCounter(&q1); QueryPerformanceFrequency(&f); HookPerf::poseMs += 1000.0 * double(q1.QuadPart - q0.QuadPart) / double(f.QuadPart); ++HookPerf::poseN; } } poseTimer;
        if (self && self == WeaponProbe::sWMesh.load()) { OnWeaponPose(self); return; }
        if(!self||self!=sMesh1p_)return;sLateThread_.store(GetCurrentThreadId());sLatePose_.valid=false;
        if (sOffSB_ < 0 || IsBadReadPtr(reinterpret_cast<void*>(self + sOffSB_), 8)) return;
        armPoseMail.Write({});
        const uint32_t dat = *reinterpret_cast<uint32_t*>(self + sOffSB_), num = *reinterpret_cast<uint32_t*>(self + sOffSB_ + 4);
        if (!dat || num != 74 || IsBadWritePtr(reinterpret_cast<void*>(dat), 64u * 74u)) return;
        LegEyeClamp(self, dat);   // ноги вне объёма у глаз — до ранних выходов рук, работает и при выкл. руках
        mevr::ArmRenderMail render;
        const auto now=GetTickCount64();
        const bool both[2]={true,true};
        if(!sArmOn_){RestoreArmPose(dat,both);return;}
        if(!sPoseLease_.Allows(sPoseLease_.pawn(),self,now)||!armRenderMail.Read(&render)||!render.active||render.pawn!=sPoseLease_.pawn()||render.epoch!=sPoseLease_.epoch()||now<render.stamp_ms||now-render.stamp_ms>250){RestoreArmPose(dat,both);return;}
        // Свежесть кистей (спека ME_HAND_POSE_FRESHNESS_2026_11_21): поверх латча прошлого Present берём
        // последнюю публикацию хоста напрямую и доводим позы до момента показа; mail остаётся резервом.
        mevr::DriveIn in=render.in;uint64_t srcStamp=render.stamp_ms,srcFrame=render.source_frame;
        if(sViews_){
            mevr::ViewsPayload v;
            if(mevr::Read(sViews_,&v,now,250)==mevr::ReadStatus::Ok&&v.session_state==5&&v.host_time_ms>=render.stamp_ms){
                const auto tracking=mevr::ReadViewsTracking(v);
                if(tracking.known){
                    in.head=v.head;in.hand[0]=v.hand[0];in.hand[1]=v.hand[1];
                    in.tracking=tracking.head;in.handOk[0]=tracking.hand[0];in.handOk[1]=tracking.hand[1];
                    for(int h=0;h<2;++h)if(v.aim_valid&(1u<<h))in.aim[h]=v.aim_dir[h];
                    srcStamp=v.host_time_ms;srcFrame=v.frame_id;
                }
            }
        }
        sHandExtrap_[0].Feed({in.head.p,in.head.q},srcStamp,srcFrame);
        for(int h=0;h<2;++h)sHandExtrap_[1+h].Feed({in.hand[h].p,in.hand[h].q},srcStamp,srcFrame);
        if(sHandExtrapOn_){   // выключатель MeVR\handextrap.off
            const auto eh=sHandExtrap_[0].Apply(now,true);in.head.p=eh.pose.p;in.head.q=eh.pose.q;
            for(int h=0;h<2;++h){const auto er=sHandExtrap_[1+h].Apply(now,true);
                in.hand[h].p=er.pose.p;in.hand[h].q=er.pose.q;
                const float al=std::sqrt(in.aim[h].x*in.aim[h].x+in.aim[h].y*in.aim[h].y+in.aim[h].z*in.aim[h].z);
                if(er.shifted&&al>1e-6f){const mevr::Vec3 ar=mevr::Rotate(er.delta,in.aim[h]);in.aim[h]={ar.x/al,ar.y/al,ar.z/al};}}
        }
        const bool lost[2]={!in.handOk[0],!in.handOk[1]};RestoreArmPose(dat,lost);
        if(sTwistEpoch_!=render.epoch){sTorsoHeading_.Reset();for(auto& twist:sTwistHistory_)twist.Reset();for(auto& history:sControllerHistory_)history.Reset();for(auto& e:sHandExtrap_)e.Reset();sTwistEpoch_=render.epoch;}
        mevr::UpdateTorsoHeading(sTorsoHeading_,in.head,in.hand,in.handOk,srcFrame,now,sHandCalibration_.neckBackCm,sHandCalibration_.neckDownCm,sHandCalibration_.yawFreeDeg,sHandCalibration_.raiseCm,sHandCalibration_.recenterSec);
        if(!sArmRot_){for(auto& twist:sTwistHistory_)twist.Reset();for(auto& history:sControllerHistory_)history.Reset();}
        const float meshScale=MeshWorldScale(self);   // масштаб тела по росту: кисть растёт вокруг запястья -> сдвиг запястья от контроллера растёт так же (пивот на контроллере)
        const int heldMask = WeaponProbe::sHeldMask.load();
        const int leadHand = mevr::WeaponLeadHand(heldMask);
        for(int hi=0;hi<2;++hi) {const int h=leadHand ^ hi;   // Сначала ведущая кисть, затем опорная.
            auto& c=sArm_[h];c.on=in.handOk[h];if(!c.on)continue;
            const auto visual=mevr::VisualArmFromRig(render.rig,in.head,in.hand[h],in.aim[h],h,sHandCalibration_.shoulderHeightCm,sHandCalibration_.neckBackCm,sHandCalibration_.neckDownCm,&sTorsoHeading_.heading);
            mevr::arm::V3 w{(float)(-visual.wrist.z*100),(float)(visual.wrist.x*100),(float)(visual.wrist.y*100)},f{-visual.fingers.z,visual.fingers.x,visual.fingers.y},p{-visual.palm.z,visual.palm.x,visual.palm.y};
            if(sPinOn_[h]){w={sPin_[h][0],sPin_[h][1],sPin_[h][2]};}   // кисть приклеена к кисти Целесты: 31.10 render-путь брал сырой контроллер и игнорировал handWorld
            c.on=visual.valid&&CalibrateHandWeapon(mevr::ScaleHandOffsets(sHandCalibration_.hand[h],meshScale),w,f,p,h,false);if(!c.on)continue;
            c.wrist[0]=w.x;c.wrist[1]=w.y;c.wrist[2]=w.z;c.fingers[0]=f.x;c.fingers[1]=f.y;c.fingers[2]=f.z;c.palm[0]=p.x;c.palm[1]=p.y;c.palm[2]=p.z;
            {const GripMail g=sGripMail_[h];if(g.have&&g.lock>0.f){   // хват уступа: кисть снапится к точке хвата, ориентация задана опорой и не вращается от контроллера; вход/выход по lock
                const double L=g.lock;
                if(g.pipe&&sPipeCtrlRot_){   // 08.12 (2) труба: жёсткая поза хвата, единственная свобода — поворот вокруг оси трубы (UE z, «только yaw»).
                    // Угол — куда контроллер ушёл вокруг трубы от точки хвата, не больше 35°; ориентация от контроллера не берётся (кисть не выворачивается).
                    const double wb=7.0;
                    const double gx=g.wrist[0]+g.fingers[0]*wb-g.axis[0],gy=g.wrist[1]+g.fingers[1]*wb-g.axis[1];
                    const double cx=c.wrist[0]+c.fingers[0]*wb-g.axis[0],cy=c.wrist[1]+c.fingers[1]*wb-g.axis[1];
                    double ang=0;if(std::hypot(gx,gy)>1e-3&&std::hypot(cx,cy)>1e-3)ang=std::clamp(std::atan2(gx*cy-gy*cx,gx*cx+gy*cy),-0.6109,0.6109);
                    const double ca=std::cos(ang),sa=std::sin(ang);
                    double W[3]={g.wrist[0]-g.axis[0],g.wrist[1]-g.axis[1],g.wrist[2]},F[3]={g.fingers[0],g.fingers[1],g.fingers[2]},P[3]={g.palm[0],g.palm[1],g.palm[2]};
                    auto rz=[&](double* v){const double x=v[0]*ca-v[1]*sa,y=v[0]*sa+v[1]*ca;v[0]=x;v[1]=y;};rz(W);rz(F);rz(P);W[0]+=g.axis[0];W[1]+=g.axis[1];
                    for(int k=0;k<3;++k)c.wrist[k]+=(W[k]-c.wrist[k])*L;
                    const auto bf=mevr::grip::BlendDir({c.fingers[0],c.fingers[1],c.fingers[2]},{F[0],F[1],F[2]},L),bp=mevr::grip::BlendDir({c.palm[0],c.palm[1],c.palm[2]},{P[0],P[1],P[2]},L);
                    c.fingers[0]=bf.x;c.fingers[1]=bf.y;c.fingers[2]=bf.z;c.palm[0]=bp.x;c.palm[1]=bp.y;c.palm[2]=bp.z;
                }else{
                for(int k=0;k<3;++k)c.wrist[k]+=(g.wrist[k]-c.wrist[k])*L;
                const auto bf=mevr::grip::BlendDir({c.fingers[0],c.fingers[1],c.fingers[2]},{g.fingers[0],g.fingers[1],g.fingers[2]},L),bp=mevr::grip::BlendDir({c.palm[0],c.palm[1],c.palm[2]},{g.palm[0],g.palm[1],g.palm[2]},L);
                c.fingers[0]=bf.x;c.fingers[1]=bf.y;c.fingers[2]=bf.z;c.palm[0]=bp.x;c.palm[1]=bp.y;c.palm[2]=bp.z;}}}
            c.shOk=true;c.shoulder[0]=-visual.shoulder.z*100;c.shoulder[1]=visual.shoulder.x*100;c.shoulder[2]=visual.shoulder.y*100;
            c.pole[0]=-visual.elbowPole.z;c.pole[1]=visual.elbowPole.x;c.pole[2]=visual.elbowPole.y;
            c.head[0]=-visual.head.z*100;c.head[1]=visual.head.x*100;c.head[2]=visual.head.y*100;   // только для измерения расстояния локоть-голова в [armgeom]
        }
        const bool invalid[2]={!sArm_[0].on,!sArm_[1].on};RestoreArmPose(dat,invalid);
        {static uint64_t last=0;if(now-last>500){last=now;MevrGameLog("[armframe] xr=%llu rig_source=%llu rig_tick=%llu pose_tick=%ld epoch=%llu pawn=%08X mesh=%08X age=%llu src_age=%llu src_frame=%llu extrap=%d",render.source_frame,render.rig_source_frame,render.rig_tick,ticksForPose_,render.epoch,render.pawn,self,now-render.stamp_ms,now-srcStamp,srcFrame,(int)(sHandExtrapOn_&&sHandExtrap_[1].hasVelocity()));}}
        static int n = 0; ++n;
        if (sPoke_ && !sArmOn_) for (int id : {19, 48}) { float* t = reinterpret_cast<float*>(dat + 64u * id + 48); t[2] += 60.f; }
        mevr::ArmPoseWitness witness;render.in=in;render.stamp_ms=srcStamp;render.source_frame=srcFrame;witness.render=render;witness.calibration=sHandCalibration_;witness.stamp_ms=now;witness.mesh=self;
        static uint64_t poseSeq=0;witness.seq=++poseSeq;
        if (sArmOn_ && sOffL2W_ >= 0 && !IsBadReadPtr(reinterpret_cast<void*>(self + sOffL2W_), 64)) SolveArms(self, dat,&witness);
        else RestoreArmPose(dat,both);
        armPoseMail.Write(witness);
        CaptureLatePose(dat,witness);
        if (n % 600 == 1) MevrGameLog("[skelhook] вызовов %d, кость19 T=(%.1f,%.1f,%.1f) poke=%d рука=%d/%d", n, *reinterpret_cast<float*>(dat + 64 * 19 + 48), *reinterpret_cast<float*>(dat + 64 * 19 + 52), *reinterpret_cast<float*>(dat + 64 * 19 + 56), (int)sPoke_, (int)sArm_[0].on, (int)sArm_[1].on);
    }
    static void CaptureLatePose(uint32_t dat,const mevr::ArmPoseWitness& witness){
        if(!witness.solved[0]&&!witness.solved[1])return;
        auto& s=sLatePose_;s.data=dat;s.thread=GetCurrentThreadId();s.witness=witness;
        std::memcpy(s.matrix,(void*)(uintptr_t)(witness.mesh+sOffL2W_),64);
        for(int id=0;id<74;++id)s.guard[id]=s.source[id]=ReadBone(dat,id);
        for(int h=0;h<2;++h)s.pole[h]=sControllerHistory_[h].pole;s.valid=true;
    }
    // Мировой масштаб меша из LocalToWorld (= масштаб тела по росту); 1, если матрица недоступна/неравномерна.
    static float MeshWorldScale(uint32_t mesh){
        if(!mesh||sOffL2W_<0||IsBadReadPtr(reinterpret_cast<void*>(uintptr_t(mesh)+sOffL2W_),64))return 1.f;
        const float* m=reinterpret_cast<const float*>(uintptr_t(mesh)+sOffL2W_);if(!UniformMatrix(m))return 1.f;
        const float s=std::sqrt(m[0]*m[0]+m[1]*m[1]+m[2]*m[2]);return std::isfinite(s)&&s>.5f&&s<2.f?s:1.f;
    }
    static bool UniformMatrix(const float* m){
        using namespace mevr::arm;for(int k=0;k<16;++k)if(!std::isfinite(m[k]))return false;
        const V3 x{m[0],m[1],m[2]},y{m[4],m[5],m[6]},z{m[8],m[9],m[10]};const float n=Dot(x,x);
        return n>1e-5f&&std::fabs(Dot(y,y)-n)<n*.001f&&std::fabs(Dot(z,z)-n)<n*.001f&&
            std::fabs(Dot(x,y))<n*.001f&&std::fabs(Dot(x,z))<n*.001f&&std::fabs(Dot(y,z))<n*.001f;
    }
    static void AfterNativeTransformImpl(uint32_t self){
        if(GetCurrentThreadId()!=sLateThread_.load())return;
        using namespace mevr::arm;auto& s=sLatePose_;if(!s.valid||!self||self!=sMesh1p_||self!=s.witness.mesh||GetCurrentThreadId()!=s.thread)return;
        const auto now=GetTickCount64();const auto& render=s.witness.render;
        if(!sArmOn_||sOffSB_<0||sOffL2W_<0||!sPoseLease_.Allows(render.pawn,self,now)||render.epoch!=sPoseLease_.epoch()||now<render.stamp_ms||now-render.stamp_ms>250){s.valid=false;return;}
        mevr::ArmRenderMail current;if(!armRenderMail.Read(&current)||!current.active||current.pawn!=render.pawn||current.epoch!=render.epoch){s.valid=false;return;}
        for(int h=0;h<2;++h)if(s.witness.solved[h]&&!current.in.handOk[h]){s.valid=false;return;}
        uint32_t header[2];float matrix[16];InProcMem mem;
        if(!mem.Read(self+sOffSB_,header,8)||header[0]!=s.data||header[1]!=74||!mem.Read(self+sOffL2W_,matrix,64)||IsBadWritePtr((void*)(uintptr_t)s.data,74*64)){s.valid=false;return;}
        Bone pose[74];for(int id=0;id<74;++id){pose[id]=ReadBone(s.data,id);if(std::memcmp(&pose[id],&s.guard[id],sizeof(Bone))){s.valid=false;return;}}
        if(!UniformMatrix(s.matrix)||!UniformMatrix(matrix)){s.valid=false;return;}
        const V3 ox{s.matrix[0],s.matrix[1],s.matrix[2]},oy{s.matrix[4],s.matrix[5],s.matrix[6]},oz{s.matrix[8],s.matrix[9],s.matrix[10]},ot{s.matrix[12],s.matrix[13],s.matrix[14]};
        const V3 nx{matrix[0],matrix[1],matrix[2]},ny{matrix[4],matrix[5],matrix[6]},nz{matrix[8],matrix[9],matrix[10]},nt{matrix[12],matrix[13],matrix[14]};
        auto world=[&](V3 v){return ox*v.x+oy*v.y+oz*v.z;};
        auto inverse=[&](V3 v){return V3{Dot(v,nx)/Dot(nx,nx),Dot(v,ny)/Dot(ny,ny),Dot(v,nz)/Dot(nz,nz)};};
        auto vector=[&](V3 v){return inverse(world(v));};
        const bool written[2]={s.witness.solved[0],s.witness.solved[1]};
        for(int id=0;id<74;++id)if((written[0]&&MeArmOwned(0,id))||(written[1]&&MeArmOwned(1,id))){
            pose[id]=s.source[id];pose[id].t=inverse(ot+world(pose[id].t)-nt);for(auto& axis:pose[id].ax)axis=vector(axis);
            if(!ValidFrame(pose[id])){s.valid=false;return;}}
        float before[2]={},after[2]={};
        for(int h=0;h<2;++h)if(written[h]){const auto target=s.witness.targetUE[h];const V3 t{target.x,target.y,target.z};
            const auto b=s.guard[MeWrist(h)].t,a=pose[MeWrist(h)].t;
            before[h]=Len(nt+nx*b.x+ny*b.y+nz*b.z-t);after[h]=Len(nt+nx*a.x+ny*a.y+nz*a.z-t);}
        sPoseHistory_.Commit(pose,written);
        for(int id=0;id<74;++id)if((written[0]&&MeArmOwned(0,id))||(written[1]&&MeArmOwned(1,id)))WriteBone(s.data,id,pose[id]);
        // Controller pole history is world-oriented; late L2W changes only its representation, not its direction.
        for(int id=0;id<74;++id)s.guard[id]=pose[id];
        armPoseMail.Write(s.witness);
        static uint64_t last=0;if(now-last>=100){last=now;MevrGameLog("[armlate] seq=%llu xr=%llu epoch=%llu thread=%u before_cm=%.5f/%.5f after_cm=%.5f/%.5f",s.witness.seq,render.source_frame,render.epoch,s.thread,before[0],before[1],after[0],after[1]);}
    }
    static void AfterNativeTransform(uint32_t self){
        __try{AfterNativeTransformImpl(self);}__except(EXCEPTION_EXECUTE_HANDLER){if(GetCurrentThreadId()==sLateThread_.load())sLatePose_.valid=false;}
    }
    static mevr::arm::Bone ReadBone(uint32_t dat, int id) {
        const float* f = reinterpret_cast<const float*>(dat + 64u * id); mevr::arm::Bone b;
        b.ax[0] = {f[0], f[1], f[2]}; b.ax[1] = {f[4], f[5], f[6]}; b.ax[2] = {f[8], f[9], f[10]}; b.t = {f[12], f[13], f[14]}; return b;
    }
    static void WriteBone(uint32_t dat, int id, const mevr::arm::Bone& b) {
        float* f = reinterpret_cast<float*>(dat + 64u * id);
        f[0] = b.ax[0].x; f[1] = b.ax[0].y; f[2] = b.ax[0].z; f[4] = b.ax[1].x; f[5] = b.ax[1].y; f[6] = b.ax[1].z; f[8] = b.ax[2].x; f[9] = b.ax[2].y; f[10] = b.ax[2].z; f[12] = b.t.x; f[13] = b.t.y; f[14] = b.t.z;
    }
    static void RestoreArmPose(uint32_t dat,const bool hands[2]) {
        for(int h=0;h<2;++h)if(hands[h]){sTwistHistory_[h].Reset();sControllerHistory_[h].Reset();sHandExtrap_[1+h].Reset();}
        mevr::arm::Bone pose[74];for(int id=0;id<74;++id)pose[id]=ReadBone(dat,id);bool changed[74]={};
        sPoseHistory_.Restore(pose,hands,changed);for(int id=0;id<74;++id)if(changed[id])WriteBone(dat,id,pose[id]);
    }
    // Руки после UpdateSkelPose: плечо->локоть->кисть по двухкостному ИК в пространстве компонента, кисть по контроллеру, пальцы жёстко с кистью
    static void SolveArms(uint32_t self, uint32_t dat,mevr::ArmPoseWitness* witness) {
        using namespace mevr::arm;
        Bone pose[74];for(int id=0;id<74;++id)pose[id]=ReadBone(dat,id);
        // The history belongs to the mesh, not a temporary input lease: reacquire must not rescale its last output.
        sPoseHistory_.Prepare(pose,(uint64_t(sPoseLease_.pawn())<<32)|self);bool written[2]={false,false};
        bool poseProbeSample = false;
        { // Opt-in witness of native local rotations before our arm/finger solve.
            static const bool probe = [] { const char* e = std::getenv("MEVR_RIFLE_POSE_PROBE"); return e && e[0] == '1'; }();
            static std::atomic<ULONGLONG> last{0}; static std::atomic<unsigned> count{0}; const ULONGLONG now=GetTickCount64(); ULONGLONG old=last.load();
            if (probe && (WeaponProbe::sHeldMask.load() & 2) && mevr_game::WeaponShape::SupportWeight() > .9f && now-old>=300 && last.compare_exchange_strong(old,now) && count.fetch_add(1)<15) {
                poseProbeSample = true;
                for (const auto pair : {std::pair<int,int>{22,21},{34,33},{37,19}}) {
                    mevr::fingers::Mat3 child{}, parent{};
                    if (!fingerdetail::Basis(pose[pair.first],&child) || !fingerdetail::Basis(pose[pair.second],&parent)) continue;
                    const auto m=fingerdetail::Mul(child,fingerdetail::Tr(parent));
                    MevrGameLog("[rifle-pose] bone=%d local=(%.5f,%.5f,%.5f;%.5f,%.5f,%.5f;%.5f,%.5f,%.5f)",pair.first,
                        m.m[0][0],m.m[0][1],m.m[0][2],m.m[1][0],m.m[1][1],m.m[1][2],m.m[2][0],m.m[2][1],m.m[2][2]);
                }
            }
        }
        const float* L = reinterpret_cast<const float*>(self + sOffL2W_);   // FMatrix LocalToWorld: строки X,Y,Z (со масштабом), строка T
        const V3 rx{L[0], L[1], L[2]}, ry{L[4], L[5], L[6]}, rz{L[8], L[9], L[10]}, T{L[12],L[13],L[14]}; // invert the actual component transform, never a separately predicted one
        { static DWORD tl = 0; const DWORD nw = GetTickCount(); const float sp2 = sPawnVel_[0] * sPawnVel_[0] + sPawnVel_[1] * sPawnVel_[1];
          if (sp2 > 150.f * 150.f && nw - tl > 120) { tl = nw;   // диагностика отставания L2W: какое из (T-loc_сейчас) и (T-loc_прошлый_тик) постоянно при движении
            MevrGameLog("[armlag] v=%.0f uu/с T-loc_now=(%.1f,%.1f) T-loc_prev=(%.1f,%.1f) Δloc=(%.1f,%.1f)", std::sqrt(sp2), T.x - sPawnLoc_[0], T.y - sPawnLoc_[1], T.x - sPawnLocPrev_[0], T.y - sPawnLocPrev_[1], sPawnLoc_[0] - sPawnLocPrev_[0], sPawnLoc_[1] - sPawnLocPrev_[1]); } }
        const float lx = Dot(rx, rx), ly = Dot(ry, ry), lz = Dot(rz, rz); if (!(lx > 1e-3f && ly > 1e-3f && lz > 1e-3f) || !Finite(T)) {const bool both[2]={true,true};RestoreArmPose(dat,both);return;}
        auto toComp = [&](V3 w, bool point) { if (point) w = w - T; return V3{Dot(w, rx) / lx, Dot(w, ry) / ly, Dot(w, rz) / lz}; };
        const int heldMask = WeaponProbe::sHeldMask.load();
        const int leadHand = mevr::WeaponLeadHand(heldMask);
        for (int h = 0; h < 2; ++h) {
            const ArmCmd& c = sArm_[h]; if (!c.on) continue;
            const int sI = h ? 46 : 17, eI = h ? 47 : 18, wI = h ? 48 : 19, last = h ? 72 : 43;
            ArmIn in; in.shoulder = pose[sI]; in.elbow = pose[eI]; in.wrist = pose[wI];
            // якорь: плечо руки ME переносится в оценку реального плеча игрока (вся рука и пальцы едут вместе), а не тянется к кисти
            V3 shift{0, 0, 0}, want{0, 0, 0}; const V3 sh0 = in.shoulder.t;
            if (sArmPin_ && c.shOk) { want = toComp({(float)c.shoulder[0], (float)c.shoulder[1], (float)c.shoulder[2]}, true); shift = ClampShift(want - in.shoulder.t, 150.f); }   // потолок 150 см: при хвате капсула сжата, плечо игрока на 90+ см ниже плеча модели ME
            in.shoulder.t = in.shoulder.t + shift; in.elbow.t = in.elbow.t + shift; in.wrist.t = in.wrist.t + shift;
            in.target = toComp({(float)c.wrist[0], (float)c.wrist[1], (float)c.wrist[2]}, true);
            in.pole = Norm(toComp({float(c.pole[0]),float(c.pole[1]),float(c.pole[2])},false));
            in.slack = sSlack_;
            in.pinMax = sArmPin_ ? sArmPinCm_ : 0.f;   // недостижимая цель: плечо едет к руке игрока, а не рука тянется палкой из тела
            if (sArmRot_) {
                in.handFromController = true;
                in.fingers = toComp({(float)c.fingers[0], (float)c.fingers[1], (float)c.fingers[2]}, false);
                in.palm = toComp({(float)c.palm[0], (float)c.palm[1], (float)c.palm[2]}, false);
                // замер ME [armaxes]: пальцы вдоль +X (лев.) / -X (прав.), сторона загиба пальцев (ладонь) вдоль +Y (лев.) / -Y (прав.), большой палец на +Z / -Z
                in.fingersAxisSign = h ? V3{-1, 0, 0} : V3{1, 0, 0}; in.palmAxisSign = h ? V3{0, -1, 0} : V3{0, 1, 0};
            }
            {   // замер (только чтение): оси кисти и положения костей пальцев в локальной системе кисти — какая ось пальцы, какая нормаль ладони
                static int ax[2] = {0, 0}; if (ax[h]++ % 400 == 0 && ax[h] < 1500) {
                    const Bone w = in.wrist; char buf[900]; int n = snprintf(buf, sizeof buf, "[armaxes] рука %d: X=(%.2f,%.2f,%.2f) Y=(%.2f,%.2f,%.2f) Z=(%.2f,%.2f,%.2f) | дети кисти (лок. x,y,z, см):", h, w.ax[0].x, w.ax[0].y, w.ax[0].z, w.ax[1].x, w.ax[1].y, w.ax[1].z, w.ax[2].x, w.ax[2].y, w.ax[2].z);
                    for (int k = 1; k <= last - wI && k <= 24 && n < 800; ++k) { const Bone c = ReadBone(dat, wI + k); const V3 d = c.t - w.t; n += snprintf(buf + n, sizeof buf - n, " #%d(%.1f,%.1f,%.1f)", wI + k, Dot(d, w.ax[0]), Dot(d, w.ax[1]), Dot(d, w.ax[2])); }
                    MevrGameLog("%s", buf); } }
            {   // проба [fingerpose] (только чтение): нативная поза костей пальцев в системе кисти (оси X и Y кости, ×100) + контекст — для будущего кулака по grip и D35
                static DWORD tfp[2] = {0, 0}; static int nfp[2] = {0, 0}; const DWORD nf = GetTickCount();
                if (nf - tfp[h] > 2000 && nfp[h] < 600) { tfp[h] = nf; ++nfp[h]; const Bone w = in.wrist;
                    char buf[900]; int n = snprintf(buf, sizeof buf, "[fingerpose] рука %d режим=%d земля=%d v=%.1f #%d:", h, sFpMode_, sFpGround_, sFpSpeed_, nfp[h]);
                    for (int k = 1; k <= last - wI; ++k) { const Bone c = ReadBone(dat, wI + k);
                        n += snprintf(buf + n, sizeof buf - n, " %d(%d,%d,%d|%d,%d,%d)", wI + k, int(Dot(c.ax[0], w.ax[0]) * 100 / std::max(Len(c.ax[0]), 1e-4f)), int(Dot(c.ax[0], w.ax[1]) * 100 / std::max(Len(c.ax[0]), 1e-4f)), int(Dot(c.ax[0], w.ax[2]) * 100 / std::max(Len(c.ax[0]), 1e-4f)),
                            int(Dot(c.ax[1], w.ax[0]) * 100 / std::max(Len(c.ax[1]), 1e-4f)), int(Dot(c.ax[1], w.ax[1]) * 100 / std::max(Len(c.ax[1]), 1e-4f)), int(Dot(c.ax[1], w.ax[2]) * 100 / std::max(Len(c.ax[1]), 1e-4f)));
                        if (n > 780) { MevrGameLog("%s", buf); n = snprintf(buf, sizeof buf, "[fingerpose] рука %d продолжение:", h); } }
                    MevrGameLog("%s", buf); } }
            {   // замер (только чтение): «плечи уходят вверх» — сдвиг плеча к якорю и вклад pinMax по времени, пока сдвиг заметен
                static DWORD tsh[2] = {0, 0}; const DWORD nsh = GetTickCount();
                if (Len(shift) > 6.f && nsh - tsh[h] > 250) { tsh[h] = nsh;
                    MevrGameLog("[armshift] рука %d сдвиг=(%.1f,%.1f,%.1f) |%.1f| плечо ME=(%.1f,%.1f,%.1f) якорь=(%.1f,%.1f,%.1f) цель-плечо=%.1f кисть ME=(%.1f,%.1f,%.1f) L2W T.z=%.0f | центр.z тик=%.0f прошлый=%.0f T.z-тик=%.0f T.z-прошлый=%.0f",
                        h, shift.x, shift.y, shift.z, Len(shift), sh0.x, sh0.y, sh0.z, want.x, want.y, want.z, Len(in.target - in.shoulder.t), in.wrist.t.x - shift.x, in.wrist.t.y - shift.y, in.wrist.t.z - shift.z, T.z, sTl_[2], sTlPrev_[2], T.z - sTl_[2], T.z - sTlPrev_[2]); } }
            {   // проба [armbind] (только чтение): масштаб осей и длина костей нативной позы руки до решателя — L против R, гипотеза «скин/кости-хелперы»
                static int bd[2] = {0, 0};
                if (bd[h] < 2 && Len(in.target - in.shoulder.t) > 1.f) { ++bd[h];
                    const int first = h ? 46 : 17; char buf[900]; int n = snprintf(buf, sizeof buf, "[armbind] рука %d (нативная поза, оси |x|,|y|,|z| / расстояние до плеча, см):", h);
                    for (int id = first; id <= last; ++id) { const Bone b = ReadBone(dat, id); const float dd = Len(b.t - pose[sI].t);
                        n += snprintf(buf + n, sizeof buf - n, " #%d(%.2f,%.2f,%.2f/%.1f)", id, Len(b.ax[0]), Len(b.ax[1]), Len(b.ax[2]), dd);
                        if (n > 780) { MevrGameLog("%s", buf); n = snprintf(buf, sizeof buf, "[armbind] рука %d продолжение:", h); } }
                    MevrGameLog("%s", buf); } }
            const float lengthScale=sHandCalibration_.armLengthScale;
            // Length opt-in uses exact segment lengths, rather than the legacy slack extension.
            ArmIn exact=in;if(lengthScale!=1.f)exact.slack=1.f;
            const V3 componentAxes[3]={rx,ry,rz};
            const ArmOut o = sArmRot_ ? SolveControllerArmWorldAxes(in,h,lengthScale,GetTickCount64(),sControllerHistory_[h],componentAxes,sHandCalibration_.ikSpeedScale,sHandCalibration_.softReachPct,sHandCalibration_.elbowFollow,ArmBend{sHandCalibration_.bendPct,sHandCalibration_.bendLag}) : (lengthScale==1.f?Solve(in):SolveScaledArm(exact,lengthScale));
            static int dg[2] = {0, 0}; if (dg[h]++ % 600 == 0) MevrGameLog("[arm] рука %d ok=%d clamped=%d reach=%.1f цель(comp)=(%.1f,%.1f,%.1f) кисть было=(%.1f,%.1f,%.1f) стало=(%.1f,%.1f,%.1f) L2W T=(%.1f,%.1f,%.1f) s=(%.2f,%.2f,%.2f) сдвиг плеча=%.1f см плечо ME=(%.1f,%.1f,%.1f) якорь=(%.1f,%.1f,%.1f)", h, (int)o.ok, (int)o.clamped, o.reach, in.target.x, in.target.y, in.target.z, in.wrist.t.x, in.wrist.t.y, in.wrist.t.z, o.wrist.t.x, o.wrist.t.y, o.wrist.t.z, T.x, T.y, T.z, lx, ly, lz, Len(shift), sh0.x, sh0.y, sh0.z, want.x, want.y, want.z);
            { static int stO[2] = {-1, -1}; const int cur = o.ok ? 1 : 0; if (stO[h] != cur) { stO[h] = cur; MevrGameLog("[armstate] рука %d: решатель ok=%d", h, cur); } }
            if (!o.ok) continue;
            {   // проба [armcam]: решённые точки в мире для сравнения с камерой в Present
                const V3 ws = T + rx * o.shoulder.t.x + ry * o.shoulder.t.y + rz * o.shoulder.t.z, we = T + rx * o.elbow.t.x + ry * o.elbow.t.y + rz * o.elbow.t.z, ww = T + rx * o.wrist.t.x + ry * o.wrist.t.y + rz * o.wrist.t.z;
                float* g = sArmGeoWorld[h]; g[0] = ws.x; g[1] = ws.y; g[2] = ws.z; g[3] = we.x; g[4] = we.y; g[5] = we.z; g[6] = ww.x; g[7] = ww.y; g[8] = ww.z; sArmGeoStamp[h] = GetTickCount64();
            }
            {static uint64_t logged[2]={};const auto at=GetTickCount64();if(at-logged[h]>=500){logged[h]=at;
                auto worldPoint=[&](V3 p){return T+rx*p.x+ry*p.y+rz*p.z;};
                const auto a=worldPoint(in.shoulder.t),s=worldPoint(o.shoulder.t),e=worldPoint(o.elbow.t),w=worldPoint(o.wrist.t),target=worldPoint(in.target);
                MevrGameLog("[armgeom] hand=%d anchor=(%.3f,%.3f,%.3f) solvedS=(%.3f,%.3f,%.3f) E=(%.3f,%.3f,%.3f) W=(%.3f,%.3f,%.3f) target=(%.3f,%.3f,%.3f) pin_cm=%.4f lengths_cm=%.3f/%.3f source_cm=%.3f/%.3f reach=%.3f clamped=%d pole=(%.4f,%.4f,%.4f) scale_used=%.4f elbow_head_cm=%.1f",h,a.x,a.y,a.z,s.x,s.y,s.z,e.x,e.y,e.z,w.x,w.y,w.z,target.x,target.y,target.z,Len(s-a),Len(e-s),Len(w-e),Len(in.elbow.t-in.shoulder.t),Len(in.wrist.t-in.elbow.t),o.reach,int(o.clamped),float(c.pole[0]),float(c.pole[1]),float(c.pole[2]),o.scaleUsed,Len(e-V3{(float)c.head[0],(float)c.head[1],(float)c.head[2]}));
            }}
            written[h]=ApplyMeArmPose(pose,74,h,o,sHandCalibration_.hand[h].value[6]*.01f,sArmRot_,&sTwistHistory_[h],o.scaleUsed>=1.f?o.scaleUsed:lengthScale);
            { static int stW[2] = {-1, -1}; const int cur = written[h] ? 1 : 0; if (stW[h] != cur) { stW[h] = cur; MevrGameLog("[armstate] рука %d: ApplyMeArmPose записал=%d", h, cur); } }
            if(written[h]){static float fist[2]={0,0},idle[2]={0,0};static uint64_t ft[2]={0,0};const uint64_t fnow=GetTickCount64();const float fdt=ft[h]?std::min(0.1f,(fnow-ft[h])*.001f):0.f;ft[h]=fnow;
                const float tgt=sFistOn_?mevr::arm::gMeGripAnalog[h]:0.f;fist[h]+=(tgt-fist[h])*std::min(1.f,fdt*18.f);
                if(h==0&&(WeaponProbe::sHeldMask.load()&2)&&!sFpGround_){static uint64_t dl=0;const uint64_t dn=GetTickCount64();if(dn-dl>=200){dl=dn;int wj=-1;const float dev=mevr::arm::FingerNativeDeviation(pose,0,&wj);MevrGameLog("[freehand] в воздухе с оружием: левая кисть, родные пальцы отличаются от открытой кисти на %.0f° (сустав %d), грип=%.2f, v=%.1f",dev,wj,mevr::arm::gMeGripAnalog[0],sFpSpeed_);}}   // диагностика 30.10: сломанные пальцы свободной руки в прыжке
                const float runT=(sFistOn_&&sFpGround_&&sFpMode_==0)?std::clamp((sFpSpeed_-1.f)/1.5f,0.f,1.f):0.f;idle[h]+=(runT-idle[h])*std::min(1.f,fdt*8.f);   // на бегу — расслабленная кисть вместо родных кулаков
                if(heldMask&(1<<h)){if(WeaponProbe::sFingerMode.load()){float u5[5];for(int c=0;c<5;++c)u5[c]=WeaponProbe::sFing[c].load();mevr::arm::SetFingersChains(pose,h,u5,1.f);}else{const float iw=WeaponProbe::sIdxW.load(),tc=WeaponProbe::sThumbCurl.load();const float u5[5]={0,0,0,WeaponProbe::sIdxCurl.load(),tc<0.f?0.f:tc};const float ib=WeaponProbe::sIdxBase.load(),js[4]={ib,ib,1.f,1.f};if(WeaponProbe::sIkOn.load()){mevr::arm::IndexIkCfg ic;for(int q=0;q<3;++q)ic.off[q]=WeaponProbe::sIkOff[q].load();ic.a0=WeaponProbe::sIkA0.load();ic.b0=WeaponProbe::sIkB0.load();ic.travel=WeaponProbe::sIkTravel.load();ic.tiltDeg=WeaponProbe::sIkTilt.load();static mevr::arm::IndexIk ikSt[2];static ULONGLONG ikT[2]={};const ULONGLONG nowT=GetTickCount64();const double idt=ikT[h]?std::min(0.1,double(nowT-ikT[h])*0.001):1.0/72;ikT[h]=nowT;const float ta=mevr::arm::gMeTriggerAnalog[h];float dbg[12]={};if(!mevr::arm::SetIndexIk(pose,h,mevr::arm::IndexOnTrigger(mevr::arm::gMeTriggerTouch[h],ta),ta,ic,ikSt[h],idt,dbg)&&iw>0.001f)mevr::arm::SetFingersChains(pose,h,u5,iw,8,js);static ULONGLONG ikLog=0;if(nowT-ikLog>2000&&mevr::arm::IndexOnTrigger(mevr::arm::gMeTriggerTouch[h],ta)){ikLog=nowT;MevrGameLog("[weapon] ИК указательного: касание=%d триггер=%.2f сгиб основания=%.2f сустава=%.2f промах=%.2f | fwd=(%.2f,%.2f,%.2f) palm=(%.2f,%.2f,%.2f) точка спуска=(%.1f,%.1f,%.1f)",(int)mevr::arm::gMeTriggerTouch[h],ta,dbg[0],dbg[1],dbg[2],dbg[3],dbg[4],dbg[5],dbg[6],dbg[7],dbg[8],dbg[9],dbg[10],dbg[11]);}}else if(iw>0.001f)mevr::arm::SetFingersChains(pose,h,u5,iw,8,js);if(tc>=0.f)mevr::arm::SetFingersChains(pose,h,u5,1.f,16);}}   /* оружие в руке: поза пистолета (core/weapon_hold.hpp) */
                else{const float g=fist[h],rw=idle[h];static float air[2]={0,0};const bool freeAir=(heldMask && h!=leadHand)&&!sFpGround_;air[h]+=((freeAir?1.f:0.f)-air[h])*std::min(1.f,fdt*15.f);   /* свободная рука с оружием в воздухе: родная анимация (прыжок на месте — пальцы до 94° от открытой кисти, лог 31.10) заменена расслабленной кистью */
                    const float oh=(heldMask && h!=leadHand)?mevr_game::WeaponShape::OffhandWeight():0.f;   /* хват пистолета второй рукой: пальцы сжаты на weapon.offhand.curl */
                    const float ub=std::max(g+rw*0.20f*(1.f-g),0.25f*air[h]);   /* при хвате сжатие задаёт weapon.offhand.curl, а не грип (грип зажат всё время хвата — иначе был бы полный кулак) */
                    const float nativeWeight = heldMask && h!=leadHand ? mevr_game::WeaponShape::NativeOffhandWeight() : 0.f;
                    const float editWeight = std::max(std::max(std::max(rw,std::min(1.f,g*5.f)),air[h]),oh);
                    mevr::arm::SetFingers(pose,h,ub+(mevr_game::WeaponShape::sOffCurl.load()-ub)*oh,mevr::arm::NativeFingerEditWeight(editWeight,nativeWeight));}}
            if(written[h]){const GripMail g=sGripMail_[h];if(g.have&&g.lock>0.f){float u5[5];for(int k=0;k<5;++k)u5[k]=g.curl[k];mevr::arm::SetFingersChains(pose,h,u5,g.lock,31,g.js);}}   // сгиб пальцев хвата уступа (угол — крюк, плоскость — почти раскрытая ладонь)
            if (h==0 && written[h] && poseProbeSample) for (const auto pair : {std::pair<int,int>{22,21},{34,33},{37,19}}) {
                mevr::fingers::Mat3 child{}, parent{};
                if (!fingerdetail::Basis(pose[pair.first],&child) || !fingerdetail::Basis(pose[pair.second],&parent)) continue;
                const auto m=fingerdetail::Mul(child,fingerdetail::Tr(parent));
                MevrGameLog("[rifle-pose-after] bone=%d local=(%.5f,%.5f,%.5f;%.5f,%.5f,%.5f;%.5f,%.5f,%.5f)",pair.first,
                    m.m[0][0],m.m[0][1],m.m[0][2],m.m[1][0],m.m[1][1],m.m[1][2],m.m[2][0],m.m[2][1],m.m[2][2]);
            }
            if(witness&&written[h]){
                const auto actual=T+rx*pose[wI].t.x+ry*pose[wI].t.y+rz*pose[wI].t.z;
                witness->targetUE[h]={(float)c.wrist[0],(float)c.wrist[1],(float)c.wrist[2]};
                witness->solvedUE[h]={actual.x,actual.y,actual.z};witness->solved[h]=true;
            }
        }
        sPoseHistory_.Commit(pose,written);
        for(int id=0;id<74;++id)if((written[0]&&MeArmOwned(0,id))||(written[1]&&MeArmOwned(1,id)))WriteBone(dat,id,pose[id]);
        const bool failed[2]={!written[0],!written[1]};RestoreArmPose(dat,failed);
    }
    // Калибровка кисти с учётом оружия в руке: дельта настроек хвата (рука и пистолет двигаются вместе) и подгонка ствола под луч контроллера
    // (game/weapon_probe.hpp). sample — только игровой поток: набор замеров подгонки.
    static bool CalibrateHandWeapon(const mevr::HandCalibration& base, mevr::arm::V3& wrist, mevr::arm::V3& fingers, mevr::arm::V3& palm, int h, bool sample) {
        const int heldMask = WeaponProbe::sHeldMask.load();
        if (!heldMask) return mevr::CalibrateHand(base, wrist, fingers, palm, h);
        const int lead = mevr::WeaponLeadHand(heldMask);
        if (h != lead) {
            const bool ok = mevr::CalibrateHand(base, wrist, fingers, palm, h);
            if (ok) mevr_game::WeaponShape::AttachSupport(wrist, fingers, palm, sample, lead);
            return ok;
        }
        const int fs = WeaponProbe::sFitState.load(); const mevr::arm::V3 aim = fingers, palm0 = palm; mevr::HandCalibration c = base;
        if (fs != 1) for (int i = 0; i < 6; ++i) c.value[i] += WeaponProbe::sHandDelta[i].load();
        if (!mevr::CalibrateHand(c, wrist, fingers, palm, h)) return false;
        if (fs == 1) { if (sample) { const float a[3] = {aim.x, aim.y, aim.z}, f[3] = {fingers.x, fingers.y, fingers.z}, n[3] = {palm.x, palm.y, palm.z}; const mevr::arm::V3 cuv = mevr::arm::Norm(mevr::arm::Cross(aim, palm0)); const float cu[3] = {cuv.x, cuv.y, cuv.z}; WeaponProbe::FitSample(a, f, n, cu); } }
        else if (fs == 2) { const float r[3] = {WeaponProbe::sFitRot[0].load(), WeaponProbe::sFitRot[1].load(), WeaponProbe::sFitRot[2].load()}; mevr::ApplyLocalRotation(fingers, palm, r); }
        const auto weightInputF = fingers, weightInputP = palm;
        if (fs != 1) mevr_game::WeaponShape::Apply(wrist, fingers, palm, sample);   // вес/отдача (weapon.weight.on / weapon.recoil.on), по умолчанию выкл
        if (sample) { // Opt-in witness: input and output at the actual wrist call, no pose writes.
            static const bool probe = [] { const char* e = std::getenv("MEVR_WEIGHT_PROBE"); return e && e[0] == '1'; }();
            static ULONGLONG last = 0; static unsigned count = 0; const ULONGLONG now = GetTickCount64();
            if (probe && count < 350 && now - last >= 80) { last = now; ++count;
                MevrGameLog("[weight-probe] enabled=%d strength=%.2f fit=%d inputF=(%.4f,%.4f,%.4f) inputP=(%.4f,%.4f,%.4f) outputF=(%.4f,%.4f,%.4f) outputP=(%.4f,%.4f,%.4f) delta=%.2f",
                    int(mevr_game::WeaponShape::sWeightOn.load()), mevr_game::WeaponShape::sStrength.load(), fs,
                    weightInputF.x,weightInputF.y,weightInputF.z,weightInputP.x,weightInputP.y,weightInputP.z,
                    fingers.x,fingers.y,fingers.z,palm.x,palm.y,palm.z,mevr_game::WeaponShape::SupportAimAngleDeg()); }
        }
        mevr_game::WeaponShape::SetLeadFinal(wrist, fingers, palm);
        return true;
    }
    void PoseHookTick(EngineLink& eng, uint32_t pawn) {
        auto& rf = eng.refl(); const uint32_t tp = rf.FindClass("TdPlayerPawn"), skc = rf.FindClass("SkeletalMeshComponent");
        const int o1p = tp ? rf.PropOffset(tp, "Mesh1p") : -1; sOffSB_ = skc ? rf.PropOffset(skc, "SpaceBases") : -1; { const uint32_t prim = rf.FindClass("PrimitiveComponent"); sOffL2W_ = prim ? rf.PropOffset(prim, "LocalToWorld") : -1; }
        sPawnMeshOffset_=o1p;
        uint32_t m = 0; if (o1p >= 0) rf.U32(pawn + o1p, &m);
        if(!m||!ValidateArmRig(eng,pawn,m)){CancelArmPose();return;}
        sMesh1p_ = m;sPoseLease_.Begin(pawn,m,GetTickCount64());ticksForPose_=ticks;
        static DWORD tf = 0; if (GetTickCount() - tf > 500) { tf = GetTickCount(); sPoke_ = FileExists(L"\\MeVR\\skel.poke"); sPipeCtrlRot_ = !FileExists(L"\\MeVR\\pipe.rigid"); sArmOn_ = !FileExists(L"\\MeVR\\arm.off"); sFistOn_ = !FileExists(L"\\MeVR\\fist.off"); sArmRot_ = !FileExists(L"\\MeVR\\arm.norot"); sArmPin_ = !FileExists(L"\\MeVR\\arm.nopin"); sGripPoseOn_ = !FileExists(L"\\MeVR\\grip.nopose"); sGripShapeOn_ = !FileExists(L"\\MeVR\\grip.noshape"); sHandExtrapOn_ = !FileExists(L"\\MeVR\\handextrap.off"); }
        UpdateGripPose();
        const int leadHand = mevr::WeaponLeadHand(WeaponProbe::sHeldMask.load());
        for (int hi = 0; hi < 2; ++hi) { const int h = leadHand ^ hi;   // Цели OnPose из метров Traversal в сантиметры UE.
            ArmCmd& c = sArm_[h]; c.on = core_ && core_->handWorldOk[h]; { static int stC[2] = {-1, -1}; const int cur = c.on ? 1 : 0; if (stC[h] != cur) { stC[h] = cur; MevrGameLog("[armstate] рука %d: цель от контроллера есть=%d", h, cur); } } if (!c.on) continue;
            const auto& w = core_->handWorld[h]; const auto& f = core_->handFing[h]; const auto& pl = core_->handPalm[h];
            c.wrist[0] = -w.z * 100.0; c.wrist[1] = w.x * 100.0; c.wrist[2] = w.y * 100.0;
            c.shOk = core_->shoulderWorldOk[h]; if (c.shOk) { const auto& sh = core_->shoulderWorld[h]; c.shoulder[0] = -sh.z * 100.0; c.shoulder[1] = sh.x * 100.0; c.shoulder[2] = sh.y * 100.0; }
            c.fingers[0] = -f.z; c.fingers[1] = f.x; c.fingers[2] = f.y; c.palm[0] = -pl.z; c.palm[1] = pl.x; c.palm[2] = pl.y;
            mevr::arm::V3 wrist{(float)c.wrist[0],(float)c.wrist[1],(float)c.wrist[2]},fingers{(float)c.fingers[0],(float)c.fingers[1],(float)c.fingers[2]},palm{(float)c.palm[0],(float)c.palm[1],(float)c.palm[2]};
            if(h==leadHand){if(c.shOk)mevr_game::WeaponShape::SetOrigin(c.shoulder);else mevr_game::WeaponShape::ClearOrigin();}   // вес оружия считается относительно плеча
            if(!CalibrateHandWeapon(mevr::ScaleHandOffsets(sHandCalibration_.hand[h],MeshWorldScale(sMesh1p_)),wrist,fingers,palm,h,true)){c.on=false;continue;}   // тот же пивот на контроллере, что в render-пути
            c.wrist[0]=wrist.x;c.wrist[1]=wrist.y;c.wrist[2]=wrist.z;
            c.fingers[0]=fingers.x;c.fingers[1]=fingers.y;c.fingers[2]=fingers.z;c.palm[0]=palm.x;c.palm[1]=palm.y;c.palm[2]=palm.z;
        }
        if (!mevr_game::SkelHook::installed) mevr_game::SkelHook::Install(&DriveService::OnPose);
        if(!ArmTransformHook::installed){static uint64_t last=0;const auto now=GetTickCount64();if(now-last>1000){last=now;const bool ok=ArmTransformHook::Install(m,&DriveService::AfterNativeTransform);MevrGameLog("[armlate-hook] installed=%d mesh=%08X",int(ok),m);}}
    }
    uint32_t checkedArmPawn_=0,checkedArmMesh_=0,checkedArmSkeleton_=0;bool checkedArmValid_=false;uint64_t checkedArmAt_=0;
    bool ValidateArmRig(EngineLink& eng,uint32_t pawn,uint32_t mesh) {
        auto& rf=eng.refl();const uint32_t skc=rf.FindClass("SkeletalMeshComponent"),sk=rf.FindClass("SkeletalMesh");
        const int smOff=skc?rf.PropOffset(skc,"SkeletalMesh"):-1,rsOff=sk?rf.PropOffset(sk,"RefSkeleton"):-1;
        uint32_t skeleton=0;if(smOff<0||!rf.U32(mesh+smOff,&skeleton)||!skeleton)return false;
        const uint64_t now=GetTickCount64();
        if(checkedArmPawn_==pawn&&checkedArmMesh_==mesh&&checkedArmSkeleton_==skeleton&&(checkedArmValid_||now-checkedArmAt_<1000))return checkedArmValid_;
        checkedArmPawn_=pawn;checkedArmMesh_=mesh;checkedArmSkeleton_=skeleton;checkedArmAt_=now;checkedArmValid_=false;
        uint32_t data=0,count=0;mevr::arm::MeRigLayout layout;
        if(rsOff>=0&&rf.U32(skeleton+rsOff,&data)&&rf.U32(skeleton+rsOff+4,&count)&&data&&count==74) {
            std::string name;
            layout=mevr::arm::DiscoverMeRig74(data,count,[&](uint32_t address,uint32_t* value){return rf.U32(address,value);},[&](uint32_t index){name=rf.Name(index);return name.c_str();});
            checkedArmValid_=layout.valid;
        }
        MevrGameLog("[armrig] pawn=%08X mesh=%08X skeleton=%08X RefSkeleton@%d count=%u stride=%u parent=%u ME74=%d",pawn,mesh,skeleton,rsOff,count,layout.stride,layout.parentOffset,(int)checkedArmValid_);
        return checkedArmValid_;
    }
    // Иерархия костей (RefSkeleton.ParentIndex, шаг FMeshBone 92 байта — проверяется по дереву) и LocalToWorld компонента: нужны решателю ИК рук (read-only разведка)
    void SkelHier(EngineLink& eng, uint32_t pawn) {
        auto& rf = eng.refl(); const uint32_t tp = rf.FindClass("TdPlayerPawn"), sk = rf.FindClass("SkeletalMesh"), prim = rf.FindClass("PrimitiveComponent"), skc = rf.FindClass("SkeletalMeshComponent");
        const int o1p = tp ? rf.PropOffset(tp, "Mesh1p") : -1, oSM = skc ? rf.PropOffset(skc, "SkeletalMesh") : -1, oRS = sk ? rf.PropOffset(sk, "RefSkeleton") : -1, oL2W = prim ? rf.PropOffset(prim, "LocalToWorld") : -1;
        MevrGameLog("[skel] иерархия: Mesh1p@%d SkeletalMesh@%d RefSkeleton@%d LocalToWorld@%d", o1p, oSM, oRS, oL2W);
        uint32_t m = 0; if (o1p < 0 || !rf.U32(pawn + o1p, &m) || !m) return;
        if (oL2W >= 0) { float f[16] = {}; rf.ReadBytes(m + oL2W, f, 64); float pl[3] = {}; rf.ReadBytes(pawn + eng.locOffset(), pl, 12);
            MevrGameLog("[skel] LocalToWorld X=(%.3f,%.3f,%.3f) Y=(%.3f,%.3f,%.3f) Z=(%.3f,%.3f,%.3f) T=(%.1f,%.1f,%.1f) | pawn loc=(%.1f,%.1f,%.1f)", f[0], f[1], f[2], f[4], f[5], f[6], f[8], f[9], f[10], f[12], f[13], f[14], pl[0], pl[1], pl[2]); }
        uint32_t sm = 0; if (oSM < 0 || oRS < 0 || !rf.U32(m + oSM, &sm) || !sm) return;
        uint32_t dat = 0, num = 0; rf.U32(sm + oRS, &dat); rf.U32(sm + oRS + 4, &num);
        { uint32_t sb = 0, sn = 0; const int oSB = skc ? rf.PropOffset(skc, "SpaceBases") : -1, oLA = skc ? rf.PropOffset(skc, "LocalAtoms") : -1;
          if (oSB >= 0) { rf.U32(m + oSB, &sb); rf.U32(m + oSB + 4, &sn); }
          for (uint32_t i = 0; sb && i < sn && i < 80; ++i) { float f[16]; rf.ReadBytes(sb + 64 * i, f, 64); MevrGameLog("[bones] %u T=(%.2f,%.2f,%.2f)", i, f[12], f[13], f[14]); }
          uint32_t la = 0, ln = 0; if (oLA >= 0) { rf.U32(m + oLA, &la); rf.U32(m + oLA + 4, &ln); }
          for (uint32_t i = 0; la && i < ln && i < 80; ++i) { float f[8]; rf.ReadBytes(la + 32 * i, f, 32); MevrGameLog("[bonesL] %u pos=(%.2f,%.2f,%.2f) |p|=%.2f", i, f[4], f[5], f[6], std::sqrt(f[4] * f[4] + f[5] * f[5] + f[6] * f[6])); } }
        MevrGameLog("[skel] RefSkeleton: data=%08X num=%u", dat, num); if (!dat || num < 49 || num > 512) return;
        for (int stride : {92, 88, 96, 100}) {
            int par19 = -2, par48 = -2; rf.ReadBytes(dat + stride * 19 + 80, &par19, 4); rf.ReadBytes(dat + stride * 48 + 80, &par48, 4);
            MevrGameLog("[skel] шаг %d: parent[19]=%d parent[48]=%d", stride, par19, par48); }
        for (unsigned i = 0; i < num && i < 80; ++i) { int par = -2; uint32_t nm = 0; rf.ReadBytes(dat + 92 * i, &nm, 4); rf.ReadBytes(dat + 92 * i + 80, &par, 4);
            MevrGameLog("[skel] кость %u %s parent=%d", i, rf.Name(nm).c_str(), par); }
    }
    // Read-only разведка скелета: Mesh1p/Mesh pawn — класс, SkeletalMesh, массивы SpaceBases/LocalAtoms, позы костей рук (индексы ME: 16..19 левая, 45..48 правая)
    void SkelScan(EngineLink& eng, uint32_t pawn) {
        auto& rf = eng.refl();
        const uint32_t tp = rf.FindClass("TdPlayerPawn"), pw = rf.FindClass("Pawn"), skc = rf.FindClass("SkeletalMeshComponent"), prim = rf.FindClass("PrimitiveComponent");
        const int o1p = tp ? rf.PropOffset(tp, "Mesh1p") : -1, oMeshP = pw ? rf.PropOffset(pw, "Mesh") : -1;
        const int oSB = skc ? rf.PropOffset(skc, "SpaceBases") : -1, oLA = skc ? rf.PropOffset(skc, "LocalAtoms") : -1, oSM = skc ? rf.PropOffset(skc, "SkeletalMesh") : -1;
        const int oTr = prim ? rf.PropOffset(prim, "Translation") : -1, oRot = prim ? rf.PropOffset(prim, "Rotation") : -1, oSc = prim ? rf.PropOffset(prim, "Scale") : -1, oSc3 = prim ? rf.PropOffset(prim, "Scale3D") : -1;
        MevrGameLog("[skel] смещения: TdPlayerPawn.Mesh1p@%d Pawn.Mesh@%d SpaceBases@%d LocalAtoms@%d SkeletalMesh@%d Translation@%d Rotation@%d Scale@%d Scale3D@%d", o1p, oMeshP, oSB, oLA, oSM, oTr, oRot, oSc, oSc3);
        const int offs[2] = {o1p, oMeshP}; const char* nm[2] = {"Mesh1p", "Mesh"};
        for (int k = 0; k < 2; ++k) {
            uint32_t m = 0; if (offs[k] < 0 || !rf.U32(pawn + offs[k], &m) || !m) { MevrGameLog("[skel] %s: нет", nm[k]); continue; }
            uint32_t sm = 0; if (oSM >= 0) rf.U32(m + oSM, &sm);
            float tr[3] = {0, 0, 0}, rot[3] = {0, 0, 0}, sc3[3] = {1, 1, 1}, sc = 1; if (oTr >= 0) rf.ReadBytes(m + oTr, tr, 12); if (oRot >= 0) rf.ReadBytes(m + oRot, rot, 12); if (oSc3 >= 0) rf.ReadBytes(m + oSc3, sc3, 12); if (oSc >= 0) rf.ReadBytes(m + oSc, &sc, 4);
            MevrGameLog("[skel] %s: объект=%s класс=%s SkeletalMesh=%s Translation=(%.1f,%.1f,%.1f) Rotation(int)=(%.0f,%.0f,%.0f) Scale=%.2f Scale3D=(%.2f,%.2f,%.2f)", nm[k], rf.ObjName(m).c_str(), rf.ClassName(m).c_str(), rf.ObjName(sm).c_str(), tr[0], tr[1], tr[2], rot[0], rot[1], rot[2], sc, sc3[0], sc3[1], sc3[2]);
            const int arrs[2] = {oSB, oLA}; const char* an[2] = {"SpaceBases", "LocalAtoms"};
            for (int a = 0; a < 2; ++a) {
                if (arrs[a] < 0) continue; uint32_t dat = 0, num = 0, mx = 0; rf.U32(m + arrs[a], &dat); rf.U32(m + arrs[a] + 4, &num); rf.U32(m + arrs[a] + 8, &mx);
                MevrGameLog("[skel] %s.%s: data=%08X num=%u max=%u", nm[k], an[a], dat, num, mx);
                if (!dat || num == 0 || num > 512) continue;
                static const int idx[] = {0, 1, 16, 17, 18, 19, 45, 46, 47, 48};
                if (a == 0) {   // SpaceBases в этой сборке — FMatrix 4x4 (64 байта), а не FBoneAtom: печатаем матрицу и строку трансляции
                    static const int midx[] = {0, 1, 2, 16, 17, 18, 19, 45, 46, 47, 48};
                    for (int id : midx) { if ((uint32_t)id >= num) continue; float f[16] = {}; rf.ReadBytes(dat + 64 * id, f, 64);
                        MevrGameLog("[skel]   SpaceBases[%d] (FMatrix 64) X=(%.3f,%.3f,%.3f) Y=(%.3f,%.3f,%.3f) Z=(%.3f,%.3f,%.3f) T=(%.2f,%.2f,%.2f) w=%.2f", id, f[0], f[1], f[2], f[4], f[5], f[6], f[8], f[9], f[10], f[12], f[13], f[14], f[15]); }
                    continue; }
                for (int id : idx) { if ((uint32_t)id >= num) continue; float f[8] = {0, 0, 0, 0, 0, 0, 0, 0}; rf.ReadBytes(dat + 32 * id, f, 32);
                    MevrGameLog("[skel]   %s[%d] (шаг 32) quat=(%.3f,%.3f,%.3f,%.3f) pos=(%.2f,%.2f,%.2f) w=%.3f", an[a], id, f[0], f[1], f[2], f[3], f[4], f[5], f[6], f[7]); }
            }
        }
        {   // контроллеры WorldIK пешки: объект, класс, цель, сила
            const uint32_t tdp = rf.FindClass("TdPawn"), sc = rf.FindClass("SkelControlBase"), ik = rf.FindClass("SkelControlLimb");
            const char* nmz[2] = {"LeftHandWorldIKController", "RightHandWorldIKController"};
            const int oStr = sc ? rf.PropOffset(sc, "ControlStrength") : -1, oEff = ik ? rf.PropOffset(ik, "EffectorLocation") : -1, oSp = ik ? rf.PropOffset(ik, "EffectorLocationSpace") : -1;
            const int oBone = ik ? rf.PropOffset(ik, "EffectorSpaceBoneName") : -1, oStrT = sc ? rf.PropOffset(sc, "StrengthTarget") : -1, oBl = sc ? rf.PropOffset(sc, "BlendTimeToGo") : -1;
            MevrGameLog("[skel] SkelControlBase.ControlStrength@%d StrengthTarget@%d BlendTimeToGo@%d SkelControlLimb.EffectorLocation@%d Space@%d", oStr, oStrT, oBl, oEff, oSp);
            for (int h = 0; h < 2; ++h) {
                const int oc = tdp ? rf.PropOffset(tdp, nmz[h]) : -1; uint32_t c = 0; if (oc >= 0) rf.U32(pawn + oc, &c);
                float str = -1, tg = -1, bl = -1, ef[3] = {0, 0, 0}; uint8_t spc = 255; if (c && oStr >= 0) rf.ReadBytes(c + oStr, &str, 4); if (c && oStrT >= 0) rf.ReadBytes(c + oStrT, &tg, 4); if (c && oBl >= 0) rf.ReadBytes(c + oBl, &bl, 4); if (c && oEff >= 0) rf.ReadBytes(c + oEff, ef, 12); if (c && oSp >= 0) rf.ReadBytes(c + oSp, &spc, 1);
                { const int oJ = ik ? rf.PropOffset(ik, "JointTargetLocation") : -1, oJs = ik ? rf.PropOffset(ik, "JointTargetLocationSpace") : -1; float jt[3] = {0, 0, 0}; uint8_t js = 255; if (c && oJ >= 0) rf.ReadBytes(c + oJ, jt, 12); if (c && oJs >= 0) rf.ReadBytes(c + oJs, &js, 1);
                  MevrGameLog("[skel]   JointTargetLocation@%d=(%.1f,%.1f,%.1f) Space@%d=%d", oJ, jt[0], jt[1], jt[2], oJs, (int)js); }
                MevrGameLog("[skel] %s@%d объект=%08X имя=%s класс=%s сила=%.2f цель=%.2f blend=%.2f эффектор=(%.0f,%.0f,%.0f) пространство=%d", nmz[h], oc, (unsigned)c, rf.ObjName(c).c_str(), rf.ClassName(c).c_str(), str, tg, bl, ef[0], ef[1], ef[2], (int)spc);
            }
        }
        SkelHier(eng, pawn);
        MevrGameLog("[skel] конец разведки");
    }
    void VolumeScan(EngineLink& eng) {
        auto& rf = eng.refl();
        const uint32_t base = rf.FindClass("TdMovementVolume"); if (!base) { MevrGameLog("[vols] нет класса TdMovementVolume"); return; }
        const int oLoc = rf.PropOffset(rf.FindClass("Actor"), "Location");
        int n = 0;
        for (uint32_t i = 0; i < rf.NumObjects(); ++i) {
            const uint32_t o = rf.Obj(i); if (!o) continue;
            const uint32_t c = rf.ClassOf(o); if (!c || !rf.IsA(c, base)) continue;
            if (rf.ObjName(o).find("Default__") == 0) continue;
            float l[3] = {0, 0, 0}; if (oLoc >= 0) rf.ReadBytes(o + oLoc, l, 12);
            float bo[6] = {0, 0, 0, 0, 0, 0}; { const int oColl = rf.PropOffset(rf.FindClass("Actor"), "CollisionComponent"); uint32_t comp = 0;
                if (oColl >= 0 && rf.U32(o + oColl, &comp) && comp) { const int ob = rf.PropOffset(rf.ClassOf(comp), "Bounds"); if (ob >= 0) rf.ReadBytes(comp + ob, bo, 24); } }
            MevrGameLog("[vols] %s %s loc=(%.0f,%.0f,%.0f) bounds: центр=(%.0f,%.0f,%.0f) полуразмеры=(%.0f,%.0f,%.0f)", rf.ClassName(o).c_str(), rf.ObjName(o).c_str(), l[0], l[1], l[2], bo[0], bo[1], bo[2], bo[3], bo[4], bo[5]);
            if (rf.ClassName(o) == "TdLadderVolume") {
                const int oSteps = rf.PropOffset(c, "LadderSteps"), oPl = rf.PropOffset(c, "PawnLadderLocations"), oSh = rf.PropOffset(c, "StepHeight"), oLt = rf.PropOffset(c, "LadderType");
                uint32_t dat = 0, num = 0, dat2 = 0, num2 = 0; float sh = 0; uint8_t lt = 0;
                if (oSteps >= 0) { rf.U32(o + oSteps, &dat); rf.U32(o + oSteps + 4, &num); }
                if (oPl >= 0) { rf.U32(o + oPl, &dat2); rf.U32(o + oPl + 4, &num2); }
                if (oSh >= 0) rf.ReadBytes(o + oSh, &sh, 4); if (oLt >= 0) rf.ReadBytes(o + oLt, &lt, 1);
                float s0[3] = {0, 0, 0}, s1[3] = {0, 0, 0}, p0[3] = {0, 0, 0}, p1[3] = {0, 0, 0};
                if (dat && num > 0 && num < 500) { rf.ReadBytes(dat, s0, 12); rf.ReadBytes(dat + 12 * (num - 1), s1, 12); }
                if (dat2 && num2 > 0 && num2 < 500) { rf.ReadBytes(dat2, p0, 12); rf.ReadBytes(dat2 + 12 * (num2 - 1), p1, 12); }
                MevrGameLog("[vols]   лестница: тип=%d шаг=%.1f ступеней=%u первая=(%.0f,%.0f,%.0f) последняя=(%.0f,%.0f,%.0f) | поз.pawn=%u первая=(%.0f,%.0f,%.0f) последняя=(%.0f,%.0f,%.0f)", (int)lt, sh, num, s0[0], s0[1], s0[2], s1[0], s1[1], s1[2], num2, p0[0], p0[1], p0[2], p1[0], p1[1], p1[2]);
            }
            if (++n >= 80) break;
        }
        MevrGameLog("[vols] всего показано %d", n);
    }
    // Лестницы/трубы уровня -> стержни для хвата Traversal. Ступени TdLadderVolume.LadderSteps — позиции pawn на лестнице (UE, uu);
    // сторону стены ищем лучами от середины лестницы, стержень ставим в плоскости стены (ширина ±35 см), от нижней ступени до верхней.
    uint64_t ldSig_ = 0; DWORD ldSigT_ = 0;
    // отпечаток набора лестниц/труб уровня (тот же отбор, что в ScanLadders): меняется при смене карты и подгрузке части уровня
    uint64_t LadderSig(EngineLink& eng) {
        auto& rf = eng.refl(); const uint32_t base = rf.FindClass("TdLadderVolume"); if (!base) return 0;
        const int oSteps = rf.PropOffset(base, "LadderSteps"); if (oSteps < 0) return 0; uint64_t sg = 0;
        for (uint32_t i = 0; i < rf.NumObjects(); ++i) { const uint32_t o = rf.Obj(i); if (!o) continue;
            const uint32_t c = rf.ClassOf(o); if (!c || !rf.IsA(c, base) || rf.ObjName(o).find("Default__") == 0) continue;
            uint32_t dat = 0, num = 0; rf.U32(o + oSteps, &dat); rf.U32(o + oSteps + 4, &num); if (!dat || num < 2 || num > 500) continue;
            sg += (uint64_t)o * 2654435761ull + num; }
        return sg;
    }
    void ScanLadders(EngineLink& eng) {
        bars_.clear(); pipes_.clear(); ldSig_ = LadderSig(eng);
        auto& rf = eng.refl();
        const uint32_t base = rf.FindClass("TdLadderVolume"); if (!base || !world_) return;
        const int oSteps = rf.PropOffset(base, "LadderSteps"); if (oSteps < 0) return;
        const int oPawnLoc = rf.PropOffset(base, "PawnLadderLocations");
        for (uint32_t i = 0; i < rf.NumObjects() && bars_.size() < 48; ++i) {   // 16 обрезало часть труб/лестниц больших уровней (Edge_p)
            const uint32_t o = rf.Obj(i); if (!o) continue;
            const uint32_t c = rf.ClassOf(o); if (!c || !rf.IsA(c, base) || rf.ObjName(o).find("Default__") == 0) continue;
            uint32_t dat = 0, num = 0; rf.U32(o + oSteps, &dat); rf.U32(o + oSteps + 4, &num);
            if (!dat || num < 2 || num > 500) continue;
            float s0[3], s1[3], sm[3];
            if (!rf.ReadBytes(dat, s0, 12) || !rf.ReadBytes(dat + 12 * (num - 1), s1, 12) || !rf.ReadBytes(dat + 12 * (num / 2), sm, 12)) continue;
            const trav::V3 mid{sm[1] / 100.0, sm[2] / 100.0, -sm[0] / 100.0};
            double bestD = 0.9, bdx = 0, bdz = 0; bool found = false;
            // Нативная геометрия: PawnLadderLocations — где стоит тело при лазании (смещено от LadderSteps на XYOffset), направление «тело -> шаг» = нормаль к стене/трубе.
            // Рука должна упереться в то, что видно: луч от позиции тела к шагу, точка попадания (труба или стена) и есть место хвата. Сами LadderSteps — сплайн внутри стены.
            double nx = 0, nz = 0, plx = 0, plz = 0; bool haveN = false, hitSurf = false; trav::V3 hit{};
            if (oPawnLoc >= 0) { uint32_t pd = 0, pn = 0; rf.U32(o + oPawnLoc, &pd); rf.U32(o + oPawnLoc + 4, &pn);
                float pm[3];
                if (pd && pn >= 1 && pn <= 500 && rf.ReadBytes(pd + 12 * std::min(pn - 1, num / 2), pm, 12)) {
                    plx = pm[1] / 100.0; plz = -pm[0] / 100.0; const double dxx = mid.x - plx, dzz = mid.z - plz, dl = std::hypot(dxx, dzz);
                    if (dl > 0.2 && dl < 1.5) { nx = dxx / dl; nz = dzz / dl; haveN = true; } } }
            if (haveN) {
                trav::V3 wp{}, wn{}; const trav::V3 from{mid.x - nx * 0.8, mid.y, mid.z - nz * 0.8}, to{mid.x + nx * 0.3, mid.y, mid.z + nz * 0.3};
                if (world_->rayFirst(from, to, wp, wn)) { hit = wp; hitSurf = true; bdx = nx; bdz = nz; found = true; } }
            if (!found) {
            for (int k = 0; k < 16; ++k) {
                const double a = k * 3.14159265358979 / 8.0, dx = std::cos(a), dz = std::sin(a);
                trav::V3 wp{}, wn{};
                if (!world_->rayFirst(mid, {mid.x + dx * bestD, mid.y, mid.z + dz * bestD}, wp, wn)) continue;
                const double d = std::hypot(wp.x - mid.x, wp.z - mid.z);
                if (d < bestD) { bestD = d; bdx = dx; bdz = dz; found = true; }
            }
            if (!found) { bdx = 1; bdz = 0; bestD = 0.3; } }
            // 13.11: направление — WallNormal объёма (от стены к игроку), глубина по типу (core/ladder_bar.hpp). Веер лучей выше остаётся запасным путём, если нормаль не читается:
            // он ставил лестницы на 24-29 см глубже передней грани, а трубы первого уровня — плитой поперёк стены (замер [laddergeo]).
            bool byNormal = false; double barDepth = 0; uint8_t ladType = 0;
            {   const uint32_t mvc = rf.FindClass("TdMovementVolume"); const int oWn = rf.PropOffset(mvc, "WallNormal"), oLt = rf.PropOffset(base, "LadderType"); float wnv[3] = {};
                if (oLt >= 0) rf.ReadBytes(o + oLt, &ladType, 1);
                double tnx = 0, tnz = 0;
                if (oWn >= 0 && rf.ReadBytes(o + oWn, wnv, 12) && mevr::LadderNormalFromUe(wnv[0], wnv[1], &tnx, &tnz)) {
                    std::vector<mevr::LadderHit> hits;
                    for (int la = -10; la <= 10; ++la) { const double lat = 0.05 * la, lx = -tnz * lat, lz = tnx * lat; trav::V3 wp{}, wn2{};   // луч с 1.0 м со стороны игрока до 0.6 м за линию ступеней
                        if (world_->rayFirst({mid.x + lx + tnx * 1.0, mid.y, mid.z + lz + tnz * 1.0}, {mid.x + lx - tnx * 0.6, mid.y, mid.z + lz - tnz * 0.6}, wp, wn2)) hits.push_back({lat, (wp.x - mid.x - lx) * tnx + (wp.z - mid.z - lz) * tnz}); }
                    barDepth = mevr::LadderBarDepth(ladType, hits); bdx = tnx; bdz = tnz; byNormal = true; } }
            double cx = byNormal ? mid.x + bdx * barDepth : hitSurf ? hit.x - bdx * 0.03 : mid.x + bdx * (bestD - 0.22), cz = byNormal ? mid.z + bdz * barDepth : hitSurf ? hit.z - bdz * 0.03 : mid.z + bdz * (bestD - 0.22), halfW = 0.35;
            const double pipeLx = cx, pipeLz = cz;   // труба: линия хвата по сплайну ступеней (тело лезет по центру трубы), объём ниже её не сдвигает
            {   // объём TdLadderVolume (Bounds коллизии): центр и полуширина вдоль стены = настоящая ширина лестницы; ±35 см вокруг сплайна ступеней давали руки мимо перекладин (видео 25.10)
                const int oColl = rf.PropOffset(rf.FindClass("Actor"), "CollisionComponent"); uint32_t comp = 0; float bo[6] = {};
                if (oColl >= 0 && rf.U32(o + oColl, &comp) && comp) { const int obn = rf.PropOffset(rf.ClassOf(comp), "Bounds"); if (obn >= 0) rf.ReadBytes(comp + obn, bo, 24); }
                if (bo[3] > 0.f || bo[4] > 0.f) {
                    const double vcx = bo[1] / 100.0, vcz = -bo[0] / 100.0, vex = bo[4] / 100.0, vez = bo[3] / 100.0;   // центр и полуразмеры в мире Traversal (x=UE.y, z=-UE.x)
                    const double along = std::fabs(bdz) * vex + std::fabs(bdx) * vez;   // полуразмер вдоль плоскости стены (перпендикулярно нормали (bdx,bdz))
                    const double off = (vcx - cx) * (-bdz) + (vcz - cz) * bdx;           // смещение центра объёма от центра хвата вдоль плоскости стены
                    MevrGameLog("[puppet] лестница %s: объём центр=(%.2f,%.2f,%.2f) полуразмеры=(%.2f,%.2f,%.2f) вдоль стены полуширина=%.2f смещение=%.2f (ступени: центр хвата=(%.2f,%.2f))", rf.ObjName(o).c_str(), vcx, bo[2] / 100.0, vcz, vex, bo[5] / 100.0, vez, along, off, cx, cz);
                    if (along >= 0.2 && along <= 0.7 && std::fabs(off) < 0.6) { cx += -bdz * off; cz += bdx * off; halfW = std::min(halfW, along); }   // только сужаем: объёмы бывают шире самой лестницы (полуширина 0.64 у площадки)
                } }
            const double px = -bdz * halfW, pz = bdx * halfW;
            MevrGameLog("[puppet] лестница: нормаль из PawnLadderLocations=%d (%.2f,%.2f) шаг=(%.2f,%.2f) тело=(%.2f,%.2f) поверхность луча=%d хват=(%.2f,%.2f)", (int)haveN, nx, nz, mid.x, mid.z, plx, plz, (int)hitSurf, cx, cz);
            {   // проба [laddergeo] (только чтение, 13.11, раз на объём): нативные данные объёма, которых расчёт пока не использует (WallNormal, тип, отступы), и где по лучам вдоль WallNormal лежит видимая поверхность относительно линии ступеней
                const uint32_t mvc = rf.FindClass("TdMovementVolume"); const int oWn = rf.PropOffset(mvc, "WallNormal"), oMd = rf.PropOffset(mvc, "MoveDirection"), oRot = rf.PropOffset(rf.FindClass("Actor"), "Rotation");
                const int oLt = rf.PropOffset(base, "LadderType"), oXl = rf.PropOffset(base, "XYOffsetLadder"), oXp = rf.PropOffset(base, "XYOffsetPipe");
                float wnv[3] = {}, mdv[3] = {}, xl = 0, xp = 0, pmid[3] = {}; int32_t rot[3] = {}; uint8_t lt = 255;
                if (oWn >= 0) rf.ReadBytes(o + oWn, wnv, 12); if (oMd >= 0) rf.ReadBytes(o + oMd, mdv, 12); if (oRot >= 0) rf.ReadBytes(o + oRot, rot, 12);
                if (oLt >= 0) rf.ReadBytes(o + oLt, &lt, 1); if (oXl >= 0) rf.ReadBytes(o + oXl, &xl, 4); if (oXp >= 0) rf.ReadBytes(o + oXp, &xp, 4);
                if (oPawnLoc >= 0) { uint32_t pd = 0, pn = 0; rf.U32(o + oPawnLoc, &pd); rf.U32(o + oPawnLoc + 4, &pn); if (pd && pn >= 1 && pn <= 500) rf.ReadBytes(pd + 12 * std::min(pn - 1, num / 2), pmid, 12); }
                MevrGameLog("[laddergeo] %s %08X тип=%d (0 лестница, 1 труба) WallNormal(%d)=(%.2f,%.2f,%.2f) MoveDirection(%d)=(%.2f,%.2f,%.2f) Rotation=(%d,%d,%d) XYOffsetLadder=%.1f XYOffsetPipe=%.1f | ступень UE=(%.1f,%.1f,%.1f) поз.pawn UE=(%.1f,%.1f,%.1f) | старый расчёт: стена %.2f м в (%.2f,%.2f) найдена=%d",
                    rf.ObjName(o).c_str(), o, (int)lt, oWn, wnv[0], wnv[1], wnv[2], oMd, mdv[0], mdv[1], mdv[2], rot[0], rot[1], rot[2], xl, xp, sm[0], sm[1], sm[2], pmid[0], pmid[1], pmid[2], bestD, bdx, bdz, (int)found);
                const double wl = std::hypot((double)wnv[0], (double)wnv[1]);
                if (wl > 0.5) { const double tnx = wnv[1] / wl, tnz = -wnv[0] / wl;   // WallNormal в мире Traversal (x=UE.y, z=-UE.x)
                    std::string s; char bf[96];
                    for (int hy = -1; hy <= 1; ++hy) { std::snprintf(bf, sizeof bf, " | высота %+.1f м:", 1.0 * hy); s += bf;   // поперечный профиль: луч с 1.0 м со стороны нормали до 0.6 м за линию ступеней, вбок от -50 до +50 см шагом 5 см
                        for (int la = -10; la <= 10; ++la) { const double lx = -tnz * 0.05 * la, lz = tnx * 0.05 * la, py = mid.y + 1.0 * hy; trav::V3 wp{}, wn2{};
                            const trav::V3 from{mid.x + lx + tnx * 1.0, py, mid.z + lz + tnz * 1.0}, to{mid.x + lx - tnx * 0.6, py, mid.z + lz - tnz * 0.6};
                            if (world_->rayFirst(from, to, wp, wn2)) std::snprintf(bf, sizeof bf, " %+.0f", ((wp.x - mid.x - lx) * tnx + (wp.z - mid.z - lz) * tnz) * 100.0); else std::snprintf(bf, sizeof bf, " -"); s += bf; } }
                    MevrGameLog("[laddergeo] %s %08X профиль: первая поверхность, см вдоль WallNormal от линии ступеней (+ = к игроку, - = нет попадания), вбок от -50 до +50 см шагом 5 см%s", rf.ObjName(o).c_str(), o, s.c_str()); } }
            trav::Box b; b.bar = true;
            b.min = {std::min(cx - px, cx + px) - 0.02, std::min(s0[2], s1[2]) / 100.0 - 0.3, std::min(cz - pz, cz + pz) - 0.02};
            b.max = {std::max(cx - px, cx + px) + 0.02, std::max(s0[2], s1[2]) / 100.0 + 0.8, std::max(cz - pz, cz + pz) + 0.02};
            if (byNormal) b = mevr::LadderBarBox({cx, mid.y, cz}, bdx, bdz, 0.0, halfW, std::min(s0[2], s1[2]) / 100.0, std::max(s0[2], s1[2]) / 100.0);
            bars_.push_back(b);
            if (byNormal && ladType == 1) {   // труба: цилиндр захвата вокруг оси (core/pipe_grip.hpp), высота как у плиты стержня
                pipes_.push_back({pipeLx, pipeLz, bdx, bdz, std::min(s0[2], s1[2]) / 100.0 - 0.3, std::max(s0[2], s1[2]) / 100.0 + 0.8});
                MevrGameLog("[pipe] труба %s: линия хвата (%.2f,%.2f) нормаль (%.2f,%.2f) y[%.2f..%.2f] захват %.2f м от оси, радиус %.2f", rf.ObjName(o).c_str(), pipeLx, pipeLz, bdx, bdz, pipes_.back().yLo, pipes_.back().yHi, core_ ? core_->trv().params().pipeGrabR : -1.0, core_ ? core_->trv().params().pipeRadius : -1.0);
            }
            MevrGameLog("[puppet] лестница %s: по WallNormal=%d тип=%d (0 лестница, 1 труба) нормаль=(%.2f,%.2f) глубина от линии ступеней %.2f м", rf.ObjName(o).c_str(), (int)byNormal, (int)ladType, bdx, bdz, barDepth);
            MevrGameLog("[puppet] лестница %s: %u ступеней, стена %.2f м в (%.2f,%.2f), стержень x[%.2f..%.2f] y[%.2f..%.2f] z[%.2f..%.2f]", rf.ObjName(o).c_str(), num, bestD, bdx, bdz, b.min.x, b.max.x, b.min.y, b.max.y, b.min.z, b.max.z);
        }
        world_->setBars(&bars_); world_->setPipes(&pipes_);
    }
    bool Init(EngineLink& eng, uint32_t pawn) {
        static DWORD last = 0; const DWORD n = GetTickCount(); if (n - last < 1000) return false; last = n;
        if (!tr_.Init(eng, pawn)) { MevrGameLog("[puppet] UeTrace init не удался"); return false; }
        world_ = std::make_unique<mevr::TraceWorld>(&tr_);
        core_ = std::make_unique<mevr::DriveCore>(world_.get()); liveStamp_ = ~0ULL;   // новое ядро с умолчаниями: живой профиль применить заново, даже если файл не менялся (D28)
        core_->dynamicHooks = GetEnvironmentVariableW(L"MEVR_HOOK", nullptr, 0) > 0;
        { wchar_t bb[16] = {}; const DWORD length = GetEnvironmentVariableW(L"MEVR_BODY_BACK_CM", bb, _countof(bb));
          if (length > 0 && length < _countof(bb)) {
              const double value = std::wcstod(bb, nullptr);
              if (std::isfinite(value) && std::fabs(value) <= (std::numeric_limits<float>::max)()) core_->bodyBack = value / 100.0;
              else MevrGameLog("[params] invalid MEVR_BODY_BACK_CM skipped");
          } else if (length >= _countof(bb)) MevrGameLog("[params] oversized MEVR_BODY_BACK_CM skipped");
          bodyBackDefault_ = core_->bodyBack; MevrGameLog("[puppet] тело позади камеры на %.0f см (MEVR_BODY_BACK_CM)", core_->bodyBack * 100.0); }
        { const auto& pp = core_->trv().params(); MevrGameLog("[params] спрингборд: ступени %.2f..%.2f / %.2f..%.2f, промежуток %.2f..%.2f, окно отпрыга %.2f; клайм cos=%.2f; буфер прыжка %.2f (макс. высота %.2f)", pp.springH1Min, pp.springH1Max, pp.springH2Min, pp.springH2Max, pp.springGapMin, pp.springGapMax, pp.bounceWindow, pp.wallKickFaceCos, pp.jumpBufferTime, pp.jumpBufferMaxHeight); }
        ready_ = true; MevrGameLog("[puppet] ядро готово%s", core_->dynamicHooks ? " (хук в любую поверхность включён)" : ""); ScanLadders(eng); return true;
    }
    void Release(EngineLink& eng, uint32_t pawn, uint8_t phys, const float* loc, const char* why, bool preserveNativeMotion = false) {
        for (auto& button : handButtons_) button.Update(0, 0);
        if (pawn && pawn == lastPawn_ && fnStopClip_) { StopClip(eng, pawn, 2, 0.2f); StopClip(eng, pawn, 3, 0.2f); }   // отдаём тело игре: цикловые клипы (полёт, вис, трос) не должны остаться в слотах
        bodyAnim_.Reset(); if (core_) core_->viewDip = 0; dipT_ = -1.0; fallLvl_ = 0.f; mevr_game::FallVignette::level.store(0u); WindStop(eng);
        // Restore only a currently referenced mesh of this same pawn. Never dereference an old owner's mesh.
        if(pawn&&pawn==sPoseLease_.pawn()&&sPawnMeshOffset_>=0&&sOffSB_>=0) {
            uint32_t mesh=0,data=0,count=0;auto& rf=eng.refl();
            if(rf.U32(pawn+sPawnMeshOffset_,&mesh)&&mesh&&mesh==sMesh1p_&&rf.U32(mesh+sOffSB_,&data)&&rf.U32(mesh+sOffSB_+4,&count)&&count==74&&data&&!IsBadWritePtr((void*)(uintptr_t)data,64*74)) {
                const bool both[2]={true,true};RestoreArmPose(data,both);
            }
        }
        CancelArmPose();
        mevr::RigMail r; r.active = false; r.stamp_ms = GetTickCount64(); rigMail.Write(r);
        mevr::ViewRollRad().store(0.f);   // без управления крена нет
        if (!driving_) return;
        driving_ = false; ++releases;
        if (!preserveNativeMotion || pawn == lastPawn_) {
            SlideFx(eng, pawn, false);   // звук подката не должен пережить управление
            IkRelease(eng, pawn, "управление отдано");
            ApplyMeshBack(eng, pawn, false);
            float l3[3] = {loc[0], loc[1], loc[2]};
            ApplyCylinder(eng, pawn, 30.0, kHalfH, preserveNativeMotion ? nullptr : l3);
        } else {
            slideFxOn_ = false;
        }
        if (!preserveNativeMotion) {
            if (phys == 4) eng.WritePhysics(pawn, lastGrounded_ ? 1 : 2);   // Walking на земле, Falling в воздухе: дальше ходит/падает сама ME
            const float z[3] = {0, 0, 0}; eng.WriteVelocity(pawn, z);
        }
        { if (SpawnYawTraceEnabled()) {   // Зонд на крае отдачи.
            mevr::DriveInMail mm; inMail.Read(&mm);
            CtrlEdgeTrace(why, mm.gameplay, phys, lastMove_, lastMove_ == 93 || lastMove_ == 39); } }
        MevrGameLog("[puppet] управление отдано (%s): pos=(%.0f,%.0f,%.0f)", why, loc[0], loc[1], loc[2]);
    }
};
}  // namespace mevr_game
