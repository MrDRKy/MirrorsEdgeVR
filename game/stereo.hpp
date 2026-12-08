#pragma once
// Стерео-проход: матрица сцены c0 -> две матрицы глаз; draw-вызовы сцены дублируются в левую/правую половину viewport.
// Состояние держит прокси; поза глаз берётся из «кадровых» поз (cur), ровно тех, что уйдут хосту как used.
#include <cstdlib>
#include "../core/pose_tracking.hpp"
#include "../core/me_arm_pose.hpp"
#include "menu_state.hpp"
#include "../core/menu_eye_rect.hpp"
#include "../core/menu_quad.hpp"
#include "../core/native_menu.hpp"
#include <map>
#include <vector>
#include <algorithm>
#include <string>
#include <d3d9.h>
#include <windows.h>
#include <cstdint>
#include "../core/bob_filter.hpp"
#include "../core/eye_matrix.hpp"
#include "../core/scope_math.hpp"
#include "scope_pub.hpp"
#include "../core/scripted_detect.hpp"
#include "../core/cutscene_view.hpp"
#include "../core/cine_modes.hpp"
#include "../core/shm_protocol.hpp"
#include "../core/vr_view.hpp"
#include "../core/mailbox.hpp"
#include "../core/drive_mail.hpp"
#include "../core/arm_phase.hpp"
#include "../core/rig_eye.hpp"
#include "../core/view_roll.hpp"
#include "../src/shared/gestures/gestures.hpp"
#include "fov_force.hpp"
#include "../core/spectator_layout.hpp"
#include "../core/spectator_cam.hpp"
#include "../core/panel_uv.hpp"
#include "nav_arrow.hpp"

void MevrGameLog(const char* fmt, ...);
namespace mevr_game {
using SetVSF_t = HRESULT(WINAPI*)(IDirect3DDevice9*, UINT, const float*, UINT);

struct Stereo {
    bool enabled = false;           // MEVR_STEREO=1
    SetVSF_t setvsf = nullptr;      // оригинальный SetVertexShaderConstantF
    SetVSF_t setpsf = nullptr;      // оригинальный SetPixelShaderConstantF
    float psc[32][4] = {};          // последние значения PS-констант c0..c31 (их ставит игра)
    bool psScreen = false;          // текущий PS читает экранные текстуры по ScreenPositionScaleBias (c1): UV надо пересчитать под половину SBS
    bool psShadow = false;          // текущий PS восстанавливает мир по глубине (ScreenToWorld c10..c13, ScreenToShadowMatrix c14..c17)
    float uu_per_m = 100.f;
    // кадровые позы (латчатся при Present для следующего кадра)
    mevr::EyeView cur[2];
    mevr::Pose head;
    bool curValid = false;
    mevr::VrRef ref;
    bool refValid = false;
    // матрица сцены
    float c0[16] = {};
    bool c0ok = false;      // последняя загрузка c0..c3 была камерой (мгновенное; в конце кадра часто сбрасывается посторонним draw)
    ULONGLONG lastC0Ms = 0;  // когда последний раз пришла валидная камерная матрица
    bool c0recent() const { return lastC0Ms && GetTickCount64() - lastC0Ms < 300; }   // камера была недавно — по этому признаку судим о геймплее/базе, а не по c0ok на момент Present
    mevr::SceneCam cam, prevCam;
    float eyeMat[2][16] = {};
    bool eyeValid = false;
    // --- Линза снайперки (docs/specs/ME_SNIPER_LASER_SCOPE_2026_11_29.md п.2, дизайн T-SCOPE-DESIGN): третий проход сцены в маленькую текстуру, пока глаз у окуляра.
    // Вне режима стоимость нулевая: lensActive=false, в Dup ни одного лишнего вызова. Кадр линзы: камера на оси ствола перед дулом, узкий FOV; квад-апертура рисуется в FrameOut.
    mevr::EyeFrame eyeF[2]; bool eyeFOk = false;   // кадры глаз в мире игры (UU) последнего PrepareEyes
    bool lensEnabled = [] { char b[8]; return !(GetEnvironmentVariableA("MEVR_SCOPE", b, 8) && b[0] == '0'); }();
    bool lensActive = false, lensDirty = false, lensFail = false; int lensEye = -1; float lensAlpha[2] = {0, 0}; float lensMat[16] = {};
    mevr::Vec3 lensCenter{}, lensRight{}, lensUp{}; mevr::ScopeGate lensGate; float lensHalfFovDeg = 4.f;
    IDirect3DTexture9* lensTex = nullptr; IDirect3DSurface9* lensSurf = nullptr; IDirect3DSurface9* lensZ = nullptr;
    static constexpr UINT kLensRT = 512;
    // Спектатор-камера «раз в N кадров» (docs/specs/ME_SPECTATOR_FRAME_2026_10_25.md): на каждом N-м кадре вместо глаз рисуется вид из центра головы
    bool specMode = false; int specEvery = 4; uint64_t frameNo = 0; int frameSpecDraws = 0;   // frameNo растёт в FrameOut::OnPresent; frameSpecDraws — draw'ов спектатора в этом кадре
    bool specValid = false; mevr::EyeView specView; float specMat[16] = {};
    float specHFovDeg = 110.f;
    bool SpecFrame() const { return mevr::IsSpecFrame(frameNo, specEvery, specMode); }
    bool SpecFrameActive() const { return SpecFrame() && specValid; }
    const float* ViewMat(int v) const { return v < 2 ? eyeMat[v] : specMat; }
    // UV панели внутри цели сцены. Глаза — прежние точные половины; спектатор — панель 16:9 в левой половине.
    mevr::PanelUv PanelUvOf(int v) const {
        if (v < 2 || !sceneW || !sceneH) return mevr::PanelUv{0.5f * (float)v, 0.5f, 0.f, 1.f};
        return mevr::UvOf(mevr::SpecRectFor(mevr::PanelRect{0, 0, (int)sceneW, (int)sceneH}), (int)sceneW, (int)sceneH);
    }
    mevr::BobFilter bob;            // база по высоте без качания ходьбы
    mevr::BobFilter bobX, bobY;     // то же по горизонтали: боковое/продольное качание бега
    float baseZ = 0, baseX = 0, baseY = 0; bool baseValid = false;
    Stereo() { bobX.dead = 6.f; bobY.dead = 6.f; }
    FovForce fov;                   // расширенный FOV игры для отсечения (мир по краям глаза)
    mevr::ScriptedDetector scr;     // признак катсцены по FOV сцены
    mevr::SceneCam entryCam, hist[16]; int histN = 0, histI = 0; bool hostScr = false, hostBaseValid = false; float hostBase = 0;   // hist: геймплейные камеры последних кадров        // ориентация камеры при входе в катсцену (курс голове не навязывается)
    // прямое управление телом (game/body_service.hpp): сдвиг опорной точки на пройденное телом + признаки
    mevr::Vec3 bodyOff;             // STAGE, м: на сколько pawn уже «догнал» голову в комнате (ref_eff = ref.pos + bodyOff)
    mevr::Vec3 lastRefPos; bool haveLastRef = false;
    mevr::Pose hand[2]; bool gripHeld[2] = {false, false}, skateConsume[2] = {false, false}, gripLatch[2] = {false, false};   // руки/грипы хоста; skateConsume — грип занят доской (не отдавать игре)
    mevr::BoardState board;         // доска для хоста (пишет BodyService, уходит в FrameMeta)
    float moveStick[2] = {0, 0};    // левый стик (после масштаба жестов хоста): x вправо, y вперёд
    float anchorX = 0, anchorY = 0; bool anchorValid = false;   // база глаз от Location pawn (Stage 3b), UU мира
    bool pawnDrive = false;         // прокси пишет скорость pawn (хост гасит стик пада)
    // режим «марионетка»: ввод -> игровой поток (DriveService), риг глаз <- игровой поток
    mevr::Mailbox<mevr::DriveInMail>* inMail = nullptr; const mevr::Mailbox<mevr::RigMail>* rigMail = nullptr;
    mevr::Mailbox<mevr::ArmRenderMail>* armRenderMail=nullptr;
    const mevr::Mailbox<mevr::ArmPoseWitness>* armPoseMail=nullptr;
    mevr::ArmRenderMail latchedArms;uint64_t armPhaseLogMs=0;
    mevr::RigPose rig; bool rigActive = false, puppetWanted = false;
    mevr::NativeMenuRigLatch menuRigLatch_; mevr::RigPose menuRig_; bool menuRigHold_ = false;
    uint64_t nativeMenuSeenMs_ = 0;   // когда в последний раз было видно модальное меню (для грейса FOV-признака после закрытия)
    float turnStick = 0;           // правый стик X последнего латча (поворот базы)
    bool drive = false;             // прокси сейчас сам пишет курс тела (хост не должен вести его стиком)
    bool lastStereo = false;        // прошлый кадр нарисован стерео-проходом (геймплей)
    mevr::VrRef refEff() const { mevr::VrRef r = ref; r.pos.x += bodyOff.x; r.pos.y += bodyOff.y; r.pos.z += bodyOff.z; return r; }
    bool inDup = false;
    bool vsScene = false;           // текущий вершинный шейдер берёт позицию из c0..c3
    uint64_t curId = 0;             // frame_id запроса, чьи позы в cur
    long frameDup = 0;              // дубли сцены в текущем кадре (UI не считается)              // сколько draw продублировано в текущем кадре
    // [diag-black] различающая диагностика (чёрный фон меню после снятия/надевания шлема, 25.11): только счёт и лог,
    // правок захвата нет. Окно 20 с открывается (1) переходом XR-сессии в фокус (state <4 -> >=4) и
    // (2) состоянием «меню + identity-камера» (cam=(0,0,0), fx>0.9 — тот самый чёрный фон).
    // Маркеры строк: "[diag-black] окно ... открыто", "[diag-black] кадр ...".
    ULONGLONG diagUntilMs = 0, diagLastLogMs = 0;
    int diagPrevState = 0;
    long diagSceneDraws = 0, diagFullDraws = 0;
    // раз на кадр (DiagTick): активность окна и наблюдение cam=(0,0,0) — zeroOrigin это факт камеры, не вывод об identity;
    // валидность c0 смотрите отдельно: c0ok / c0отказ / camAge.
    bool diagActive = false;
    bool diagZeroOrigin = false;
    int diagZeroFrames = 0;
    long diagRawScene = 0, diagRawZ = 0;   // сырые draw игры 4 хуков до маршрутизации: все при vsScene, из них при вкл. глубине
    // счётчики (для лога)
    long dupDraws = 0, plainDraws = 0, c0Reject = 0;
    long scissorDraws = 0, scissorOn = 0;   // проба MEVR_SCISSOR: сколько дублей сцены и у скольких включён scissor игры
    UINT rtW = 0, rtH = 0;          // размер текущей цели рендера (SetRenderTarget 0)
    UINT sceneH = 0;
    float ui_scale = 0.7f;          // ширина панели HUD в доле ширины глаза
    float ui_depth_m = 2.0f;        // на каком расстоянии «висит» HUD (диспаритет)
    float menu_depth_m = 1.4f, menu_width_m = 1.5f;   // главное меню: расстояние и ширина плашки в мире, м (было 2 м и ~3.1 м — «по пояс в воде»)
    long uiDraws = 0;
    UINT sceneW = 0;                // ширина цели, в которую рисуется сцена (определяется по первой принятой c0)

    bool prevScr_ = false;
    mevr::CineViewSettings cineSettings;
    mevr::CutsceneView cineView;
    uint64_t cineTickMs=0; bool cineWasActive=false;
    bool fovScripted_ = false, fovBlipLogged_ = false;   // FOV-признак катсцены после поправки на факт управления игры
    bool fovScripted() const { return fovScripted_; }
    bool scriptedNow() const { return !g_cineGrabWindow.load() && (fovScripted_ || hostScr || g_cineNow.load()); }
    void DiagTick(const mevr::ViewsPayload& v) {
        const ULONGLONG now = GetTickCount64();
        const int st = (int)v.session_state;
        if (diagPrevState && diagPrevState < 4 && st >= 4) {
            diagUntilMs = now + 20000; diagLastLogMs = 0;
            MevrGameLog("[diag-black] окно 20с открыто: фокус %d->%d", diagPrevState, st);
        }
        diagPrevState = st;
        if (g_menuMap.load() && cam.fx > 0.9f && cam.pos.x == 0.f && cam.pos.y == 0.f && cam.pos.z == 0.f && now >= diagUntilMs) {
            diagUntilMs = now + 20000; diagLastLogMs = 0;
            MevrGameLog("[diag-black] окно 20с открыто: меню+zeroOrigin камера (cam=0,0,0 fx>0.9)");
        }
        diagActive = now < diagUntilMs;   // окно вычисляется раз на кадр, draw-хуки не зовут GetTickCount
        diagZeroOrigin = cam.fx > 0.9f && cam.pos.x == 0.f && cam.pos.y == 0.f && cam.pos.z == 0.f;
        if (diagZeroOrigin) { if (diagZeroFrames < 1000000) ++diagZeroFrames; } else diagZeroFrames = 0;
        if (!diagActive) { diagSceneDraws = 0; diagFullDraws = 0; diagRawScene = 0; diagRawZ = 0; return; }
        if (now - diagLastLogMs >= 500) {
            diagLastLogMs = now;
            // Вызывается из LatchPoses в OnPresent: счётчики к этому моменту описывают завершённый кадр.
            // zeroOrigin — только наблюдение нулевой камеры; валидность c0 видна по c0ok/c0отказ/camAge.
            MevrGameLog("[diag-black] кадр+%llu: raw=%ld rawZ=%ld dup=%ld full=%ld c0ok=%d c0отказ=%ld camAge=%llums cam=(%.1f,%.1f,%.1f) fx=%.3f zeroOrigin=%d zeroFrames=%d menu=%d script=%d state=%d eyes=%d lastStereo=%d",
                (unsigned long long)frameNo, diagRawScene, diagRawZ, diagSceneDraws, diagFullDraws, (int)c0ok, c0Reject, (unsigned long long)(lastC0Ms ? now - lastC0Ms : 0),
                cam.pos.x, cam.pos.y, cam.pos.z, cam.fx, (int)diagZeroOrigin, diagZeroFrames, (int)(g_menuMap.load() != 0), (int)scriptedNow(), st, (int)curValid, (int)lastStereo);
        }
        diagSceneDraws = 0; diagFullDraws = 0; diagRawScene = 0; diagRawZ = 0;
    }
    void DiagRawDraw(IDirect3DDevice9* d) {   // вызов в draw-хуке до маршрутизации (UiCandidate/MenuOverlay/ShouldDup)
        if (!diagActive || !vsScene) return;
        ++diagRawScene;
        DWORD ze = 0; d->GetRenderState(D3DRS_ZENABLE, &ze);
        if (ze) ++diagRawZ;
    }
    void LatchPoses(const mevr::ViewsPayload& v) {
        mevr::DriveInMail latchedInput;
        hostBaseValid = v.base_valid != 0; hostBase = v.base_yaw;
        hostScr = (v.flags & 4u) != 0;   // хост опознал скриптовое вращение камеры
        if (c0recent()) {   // FOV для отсечения: ищем контроллер в обычном геймплее, держим цель; признак катсцены считаем от ожидаемого fx
            const float expect = fov.addrs.empty() ? 1.0f : fov.TargetFx();
            if (std::fabs(scr.base_fx - expect) > 1e-4f) { scr.base_fx = expect; scr.Reset(); }
            const bool gp = !scriptedNow() && std::fabs(cam.fx - expect) <= scr.tol;
            fov.Tick(gp, &cam.pos.x, &cam.fwd.x);
            { static DWORD tcl = 0; const DWORD nw = GetTickCount(); if (nw - tcl > 2000) { tcl = nw; MevrGameLog("[cam] fx=%.3f ожидаемый=%.3f скрипт(fx)=%d скрипт(хост)=%d геймплей=%d адресов FOV=%d", cam.fx, expect, (int)fovScripted_, (int)hostScr, (int)gp, (int)fov.addrs.size()); } }
        }
        if (c0recent()) {   // раз в кадр: FOV-признак; кольцо геймплейных камер — вход в катсцену берёт ориентацию ~16 кадров назад
            const bool was = prevScr_;
            scr.Update(cam.fx);
            {   // FOV сменился, но игра управление не отнимала (подбор сумки 15.11) — не катсцена
                const uint32_t gc = g_gameCtl.load(); const uint64_t st = g_gameCtlStamp.load(), nw = GetTickCount64();
                const auto g = mevr::GameControlFromPacked(gc);
                const bool eff = mevr::EffectiveFovScripted(scr.scripted, g, (st && nw >= st) ? nw - st : ~0ull);
                if (eff != fovScripted_ || (scr.scripted && !eff && !fovBlipLogged_)) {
                    if (scr.scripted && !eff) { fovBlipLogged_ = true; MevrGameLog("[gp] FOV сменился (fx=%.3f), но игра управление не отнимала (ignoreMove=%u камера=пешка) — не катсцена", cam.fx, (unsigned)g.ignoreMove); }
                    if (!scr.scripted) fovBlipLogged_ = false;
                }
                if (!scr.scripted) fovBlipLogged_ = false;
                fovScripted_ = eff;
            }
            g_renderCamX.store(cam.pos.x); g_renderCamY.store(cam.pos.y); g_renderCamZ.store(cam.pos.z); { const mevr::VrRef re = refEff(); g_vrRefX.store(re.pos.x); g_vrRefY.store(re.pos.y); g_vrRefZ.store(re.pos.z); g_vrRefYaw.store(re.yaw); g_camFwdX.store(cam.fwd.x); g_camFwdY.store(cam.fwd.y); g_camRightX.store(cam.right.x); g_camRightY.store(cam.right.y); }
            if (!scriptedNow() && std::fabs(cam.fx - scr.base_fx) <= scr.tol) { hist[histI] = cam; histI = (histI + 1) % 16; if (histN < 16) ++histN; }
            if (scriptedNow() && !was) entryCam = histN >= 16 ? hist[histI] : (histN ? hist[0] : cam);
            prevScr_ = scriptedNow();
            CullProbe();
        }
        if (inMail) {   // ввод для игрового потока (Traversal): сырые позы/стик/жесты хоста
            mevr::DriveInMail m;
            m.in.head = v.head; m.in.hand[0] = v.hand[0]; m.in.hand[1] = v.hand[1];
            const auto tracking = mevr::ReadViewsTracking(v);   // валидность поз из хоста (биты 4..7 flags): потеря трекинга руки выключает ИК/хват этой руки
            m.in.tracking = tracking.known && tracking.head;
            m.in.handOk[0] = tracking.known && tracking.hand[0];
            m.in.handOk[1] = tracking.known && tracking.hand[1];
            for (int h = 0; h < 2; ++h) {
                if (v.aim_valid & (1u << h)) m.in.aim[h] = v.aim_dir[h];
                mevr::arm::gMeGripAnalog[h] = v.grip[h]; mevr::arm::gMeTriggerAnalog[h] = v.trigger[h]; mevr::arm::gMeTriggerTouch[h] = (v.flags & (h ? mevr::kViewsRightTriggerTouch : mevr::kViewsLeftTriggerTouch)) != 0; m.in.grip[h] = v.grip[h] > 0.5f && !skateConsume[h]; m.in.trigger[h] = v.trigger[h] > 0.5f;
            }
            m.in.stickL[0] = v.stick[0]; m.in.stickL[1] = v.stick[1]; m.in.stickR[0] = v.stick[2]; m.in.stickR[1] = v.stick[3];
            m.in.turnInputFrozen = (v.flags & 8u) != 0;
            m.in.yShift = (v.flags & 2u) ? 0.0 : 1.6;   // бит1 flags: пространство STAGE (пол = 0), иначе LOCAL
            m.in.stickClick = (v.buttons & 16u) != 0; m.in.crouchBtn = (v.buttons & 2u) != 0;
            g_navBtn.store((v.buttons & 4096u) != 0 && !(v.flags & 8u)); g_navBtnMs.store(GetTickCount64());   // физическая правая B -> стрелка «куда бежать» (game/nav_arrow.hpp); открыто VR-меню — нет
            m.in.runIntensity = v.run_intensity; m.in.headTurnFast = (v.gest_blocked & vrgest::BlockHeadTurnFast) != 0;
            m.jump_seq = v.jump_seq; m.gameplay = lastStereo && !fovScripted_ && c0recent(); m.stamp_ms = GetTickCount64();   // хостовый признак (быстрый разворот игры) не отнимает тело: быстрый поворот игрока принимался за катсцену; катсцены ловит FOV
            if (v.flags & 8u) { m.in.stickL[0] = m.in.stickL[1] = m.in.stickR[0] = m.in.stickR[1] = 0; m.in.stickClick = false; m.in.crouchBtn = false; m.in.runIntensity = 0; m.in.headTurnFast = false; m.in.grip[0] = m.in.grip[1] = m.in.trigger[0] = m.in.trigger[1] = false; }   // бит3 flags: открыто VR-меню хоста — тело остаётся у нас (камера не отваливается), ввод заморожен
            puppetWanted = m.gameplay;
            { static int prevGp = -1, prevSt = -1, prevScr = -1, prevC0 = -1; const int g = m.gameplay, s2 = lastStereo, sc = fovScripted_, c0 = c0recent();   // переходы признака геймплея: какой из трёх компонентов отнимает управление
              if (g != prevGp || s2 != prevSt || sc != prevScr || c0 != prevC0) { MevrGameLog("[gp] геймплей=%d lastStereo=%d скрипт(fx)=%d c0ok=%d fx=%.3f", g, s2, sc, c0, cam.fx); prevGp = g; prevSt = s2; prevScr = sc; prevC0 = c0; } }
            m.source_frame=v.frame_id;latchedInput=m;inMail->Write(m);
        }
        mevr::RigMail latchedRig;
        const bool rigRead = rigMail && rigMail->Read(&latchedRig);
        if (rigMail) { rigActive = rigRead && latchedRig.active && GetTickCount64() >= latchedRig.stamp_ms && GetTickCount64() - latchedRig.stamp_ms < 250; if (rigActive) rig = latchedRig.rig;
          if (rigActive && latchedRig.qpc_us) {   // сдвиг рига к моменту показа (выключатель: файл rigextrap.off)
              static DWORD tOff = 0; static bool off = false; const DWORD nw = GetTickCount();
              if (nw - tOff > 500) { tOff = nw; wchar_t p[MAX_PATH]; off = GetEnvironmentVariableW(L"LOCALAPPDATA", p, MAX_PATH) && !wcscat_s(p, L"\\MeVR\\rigextrap.off") && GetFileAttributesW(p) != INVALID_FILE_ATTRIBUTES; }
              LARGE_INTEGER qn, qf; QueryPerformanceCounter(&qn); QueryPerformanceFrequency(&qf);
              const double ageS = (double(qn.QuadPart) * 1e6 / double(qf.QuadPart) - double(latchedRig.qpc_us)) * 1e-6;
              static double sumA = 0, maxA = 0; static long nA = 0; static DWORD tA = 0; sumA += ageS; if (ageS > maxA) maxA = ageS; ++nA;
              if (!off) mevr::ExtrapolateRig(rig, latchedRig.vx, latchedRig.vz, ageS);
              if (nw - tA >= 5000) { if (tA) MevrGameLog("[rigage] 5с: возраст рига ср=%.1f мс макс=%.1f мс (сдвиг %s, v=%.1f м/с)", 1000.0 * sumA / nA, 1000.0 * maxA, off ? "ВЫКЛ" : "вкл", std::hypot(latchedRig.vx, latchedRig.vz)); tA = nw; sumA = maxA = 0; nA = 0; } } }
        {
            static const bool enabled = [] { const char* e = std::getenv("MEVR_MENU_RIG_HOLD"); return !e || e[0] != '0'; }();
            const uint64_t now = GetTickCount64(), stamp = g_nativeModalStamp.load();
            const bool menu = g_nativeModal.load() && now >= stamp && now - stamp < 500;
            const bool blocked = mevr::NativeMenuRigBlocked(enabled, g_menuMap.load() != 0, scriptedNow(), menu);
            const auto action = menuRigLatch_.Update(menu, rigActive, rigRead && latchedRig.active, blocked, now);
            if (action == mevr::NativeMenuRigAction::Capture) menuRig_ = rig;
            menuRigHold_ = action == mevr::NativeMenuRigAction::Hold;
        }
        if(armRenderMail) {
            mevr::ArmRenderMail arm;arm.rig=rig;arm.in=latchedInput.in;
            arm.stamp_ms=v.host_time_ms;arm.source_frame=v.frame_id;arm.rig_tick=latchedRig.tick;arm.rig_source_frame=latchedRig.source_frame;
            arm.epoch=latchedRig.arm_epoch;arm.pawn=latchedRig.pawn;arm.active=rigActive&&!scriptedNow()&&arm.in.tracking&&v.session_state==5;
            armRenderMail->Write(arm);
            latchedArms=arm;
        }
        cur[0] = v.eye[0]; cur[1] = v.eye[1]; head = v.head; curValid = true; for (int h = 0; h < 2; ++h) { ptrO[h] = v.hand[h].p; ptrD[h] = v.aim_dir[h]; ptrTrig[h] = v.trigger[h]; } ptrValid = v.aim_valid; turnStick = v.stick[2]; moveStick[0] = v.stick[0]; moveStick[1] = v.stick[1];
        hand[0] = v.hand[0]; hand[1] = v.hand[1]; gripHeld[0] = v.grip[0] > 0.5f; gripHeld[1] = v.grip[1] > 0.5f;
        if (v.ref_valid) {
            const float dx = v.ref_pos.x - lastRefPos.x, dz = v.ref_pos.z - lastRefPos.z;
            if (!haveLastRef || dx * dx + dz * dz > 1e-4f) bodyOff = {};   // рекалибровка на стороне хоста: опорная точка = голова, тело и голова совпали
            lastRefPos = v.ref_pos; haveLastRef = true;
            ref.pos = v.ref_pos; ref.yaw = v.ref_yaw; refValid = true;
        }   // опорную точку ведёт хост (движение от головы согласовано с картинкой)
        else if (!refValid) { ref.pos = v.head.p; ref.yaw = mevr::HeadYawXr(v.head.q); refValid = true; }
        {   // Риг погас (мод отдал тело игре: кнопка/MOVE_Interact, лифт): запасная ветка считает глаз от опоры хоста, а та стоит там, где игрок откалибровался.
            // Без перебазирования всё пройденное по комнате (до ~2.5 м) прибавляется к камере — «вид сбоку на себя». Ставим опору на голову: глаз = камера игры.
            static bool prevRig = false;
            if (prevRig && !rigActive && refValid && !scriptedNow()) { bodyOff = {head.p.x - ref.pos.x, head.p.y - ref.pos.y, head.p.z - ref.pos.z}; MevrGameLog("[rig-lost] опора перебазирована на голову: сдвиг=(%.2f,%.2f,%.2f) м", bodyOff.x, bodyOff.y, bodyOff.z); }
            prevRig = rigActive;
        }
        if (c0recent()) { baseZ = bob.Update(cam.pos.z); baseX = bobX.Update(cam.pos.x); baseY = bobY.Update(cam.pos.y); baseValid = true; } else { bob.Reset(); bobX.Reset(); bobY.Reset(); baseValid = false; }
        { // Один update на латч, не на draw/глаз. Оригинальные cam/c0 остаются неизменными.
            const auto now=GetTickCount64(), ms=now-cineTickMs; cineTickMs=now;
            const auto tracking=mevr::ReadViewsTracking(v);
            const auto modalStamp=g_nativeModalStamp.load();
            const bool modal=g_nativeModal.load() && now>=modalStamp && now-modalStamp<500;
            if (modal) nativeMenuSeenMs_ = now;
            const bool fovScr = fovScripted_ && !mevr::NativeMenuFovScriptedSuppressed(fovScripted_, nativeMenuSeenMs_ && now >= nativeMenuSeenMs_ ? now - nativeMenuSeenMs_ : ~0ull);
            const auto mode = mevr::ResolveCineMode(cineSettings.mode, static_cast<mevr::CineMode>(g_cineSceneMode.load()),
                                                   g_tutMap.load() && !g_cineCamDriven.load(), g_cineGrabWindow.load());
            // R2 08.12 (MEVR_MENUCINE=1, по умолч. выкл.): куллинг уровня меню — камера матине ездит до ~60°, а глаз держит курс входа,
            // движок отсекает по камере. Проба: в главном меню вид следует за камерой в режиме «Комфорт», как в катсценах.
            static const bool menuCine = [] { const char* e = std::getenv("MEVR_MENUCINE"); return e && e[0] == '1'; }();
            const bool menuCineOn = menuCine && g_menuMap.load() && !modal && c0recent() && !(v.flags&8u) && tracking.known && tracking.head && v.session_state==5;
            const bool on=menuCineOn || (mode==mevr::CineComfort && (g_cineNow.load()||fovScr) && c0recent() &&
                !g_menuMap.load() && !modal && !(v.flags&8u) && tracking.known && tracking.head && v.session_state==5);
            auto present = cineSettings;
            present.mode = (mode == mevr::CineComfort || menuCineOn) ? mevr::CineComfort : 0;
            if(!on && cineView.active()) {   // 30.11: игра явно вернула управление — без 1.2 с затухания «мигания» детектора (оно для кратких провалов внутри сцены)
                const auto gcx = mevr::GameControlFromPacked(g_gameCtl.load()); const uint64_t stx = g_gameCtlStamp.load(); const ULONGLONG nwx = GetTickCount64();
                if (mevr::GameControlIntact(gcx) && stx && nwx >= stx && nwx - stx < 300 && !g_cineNow.load()) cineView.ForceExit();
            }
            cineView.Update(on,g_cineEpoch.load(),cam,head,ref,(float)ms*.001f,present);
            if(cineView.active()!=cineWasActive) {
                cineWasActive=cineView.active();
                MevrGameLog("[cine-view] %s mode=%d epoch=%llu зона=%.2fм допуск=%.0fdeg",cineWasActive?"ВХОД":"ВЫХОД",int(mode),
                    (unsigned long long)g_cineEpoch.load(),(double)cineSettings.radius,(double)cineSettings.freeDeg);
            }
        }
        eyeValid = false; lensDirty = false;
        DiagTick(v);   // [diag-black] раз в Present: смена фокуса сессии + статистика завершённого кадра (rate 0.5 c)
    }
    // Проба C10 (MEVR_CULLPROBE=1, по умолчанию выкл.; только лог, ≤300 строк, раз в 0.5 с в катсцене): UE3 отсекает по камере игры (cam.fwd, конус по fx), а глаз в катсцене смотрит вдоль
    // замороженной entryCam + голова. Лог: угол между осью конуса и осью входа, их курс/тангаж, полуугол конуса, поворот головы от опоры. Угол глаза к оси конуса ≈ dYaw ± голова.
    void CullProbe() {
        static const bool on = [] { const char* e = std::getenv("MEVR_CULLPROBE"); return e && e[0] == '1'; }();
        static int n = 0; static DWORD t = 0;
        if (!on || !scriptedNow() || n >= 300 || !c0ok || cam.fx <= 1e-3f) return;
        const DWORD nw = GetTickCount(); if (nw - t < 500) return; t = nw; ++n;
        const float rad = 57.29578f, d = cam.fwd.x * entryCam.fwd.x + cam.fwd.y * entryCam.fwd.y + cam.fwd.z * entryCam.fwd.z;
        const float yc = std::atan2(cam.fwd.y, cam.fwd.x) * rad, ye = std::atan2(entryCam.fwd.y, entryCam.fwd.x) * rad;
        float dy = yc - ye; while (dy > 180.f) dy -= 360.f; while (dy < -180.f) dy += 360.f;
        const float pc = std::asin(std::fmax(-1.f, std::fmin(1.f, cam.fwd.z))) * rad, pe = std::asin(std::fmax(-1.f, std::fmin(1.f, entryCam.fwd.z))) * rad;
        const float headYaw = curValid && refValid ? (mevr::HeadYawXr(head.q) - ref.yaw) * rad : 0.f;
        MevrGameLog("[cullprobe] #%d конус-вход угол=%.1f° курс %.1f→%.1f (d=%.1f) тангаж %.1f→%.1f полуугол конуса(гор.)=%.1f° голова от опоры=%.1f° скрипт(fx)=%d хост=%d",
            n, std::acos(std::fmax(-1.f, std::fmin(1.f, d))) * rad, ye, yc, dy, pe, pc, std::atan(1.f / cam.fx) * rad, headYaw, (int)fovScripted_, (int)hostScr);
        mevr::EyeFrame actual;
        if(cineView.active() && cineView.Eye(cam,head,head,uu_per_m,&actual)) {
            const float ey=std::atan2(actual.fwd.y,actual.fwd.x);
            const float delta=mevr::CineWrap(ey-std::atan2(cam.fwd.y,cam.fwd.x))*rad;
            const float xrHalf=std::max(std::fabs(cur[0].fov.left),std::fabs(cur[1].fov.right))*rad;
            MevrGameLog("[cullprobe] mode=%d actualEyeYaw=%.1f конус-глаз=%.1fdeg горизонтальный запас=%.1fdeg (оценка, не факт видимости)",
                cineSettings.mode,ey*rad,delta,std::atan(1.f/cam.fx)*rad-std::fabs(delta)-xrHalf);
        }
    }
    void Recenter() { if (curValid) { ref.pos = head.p; ref.yaw = mevr::HeadYawXr(head.q); bodyOff = {}; } }

    void OnConstants(UINT start, const float* data, UINT cnt) {
        if (inDup || start != 0 || cnt < 4 || !data) return;
        mevr::SceneCam c;
        if (!mevr::DecomposeScene(data, &c)) { c0ok = false; ++c0Reject; return; }
        for (int i = 0; i < 16; ++i) c0[i] = data[i];
        { // D56-проба «штамп c0»: второй принятый c0 в том же кадре (<8 мс) с другой камерой — чужой draw (декали?) подменяет cam/eyeMat
          const ULONGLONG nowMs = GetTickCount64(); static ULONGLONG lastLog = 0; static int logs = 0;
          if (c0ok && nowMs - lastC0Ms < 8 && logs < 40 && nowMs - lastLog > 500) {
              const float dp = std::fabs(c.pos.x - cam.pos.x) + std::fabs(c.pos.y - cam.pos.y) + std::fabs(c.pos.z - cam.pos.z);
              const float df = c.fwd.x * cam.fwd.x + c.fwd.y * cam.fwd.y + c.fwd.z * cam.fwd.z;
              if (dp > 1.f || df < 0.999f) { ++logs; lastLog = nowMs; MevrGameLog("[c0-stamp] второй c0 в кадре: сдвиг камеры %.1f, cos курса %.4f, fx %.3f→%.3f (inDup=%d)", dp, df, cam.fx, c.fx, (int)inDup); }
          } }
        cam = c; c0ok = true; lastC0Ms = GetTickCount64(); eyeValid = false;
        NearProbe("game", c0, c.pos);
    }
    // Проба [nearprobe] (только лог): расстояние от камеры до плоскости клипа z=0 (D3D near) и z=w (far) для матрицы m (4 столбца подряд: clip = m0*x + m1*y + m2*z + m3*w).
    static void NearProbe(const char* tag, const float* m, mevr::Vec3 p) {
        auto dist = [&](float a, float b, float c, float d) { const float n = std::sqrt(a * a + b * b + c * c); return n > 1e-12f ? std::fabs(a * p.x + b * p.y + c * p.z + d) / n : -1.f; };
        static ULONGLONG last[3] = {0, 0, 0}; const int k = tag[0] == 'g' ? 0 : (tag[3] == '0' ? 1 : 2); const ULONGLONG now = GetTickCount64(); if (now - last[k] < 3000) return; last[k] = now;
        MevrGameLog("[nearprobe] %s: до плоскости z=0 %.3f, до z=w %.3f (камера %.1f %.1f %.1f; ед. мира игры)", tag, dist(m[2], m[6], m[10], m[14]), dist(m[2] - m[3], m[6] - m[7], m[10] - m[11], m[14] - m[15]), p.x, p.y, p.z);
    }
    bool PrepareEyes() {
        if (eyeValid) return true;
        if (!c0ok || !curValid || !refValid) return false;
        auto frameFor = [&](const mevr::Pose& pose, mevr::EyeFrame* f) -> bool {
            const ULONGLONG nowMs = GetTickCount64();
            const uint64_t modalStampF = g_nativeModalStamp.load();
            const bool modalMenuHold = g_nativeModal.load() != 0 && nowMs >= modalStampF && nowMs - modalStampF < 500;   // пауза/цели: FOV-признак паузы не рвёт холд рига
            if(cineView.active() && !g_menuMap.load() && !modalMenuHold) return cineView.Eye(cam,head,pose,uu_per_m,f);   // модалка не ждёт dropout катсцены (~1.2 с): rig/мир/плашка сразу
            mevr::SceneCam base = cam; if (baseValid && !g_menuMap.load()) { base.pos.x = baseX; base.pos.y = baseY; base.pos.z = baseZ; }   // стабильная высота; сама c0 остаётся реальной
            if (anchorValid && !scriptedNow()) { base.pos.x = anchorX; base.pos.y = anchorY; }
            const bool cine = g_cineNow.load() && !g_menuMap.load();
            if (cine) base.pos = cam.pos;   // катсцена: глаз в позиции камеры рендера (не у пешки: там сцену отсекает движок), голова добавляется поверх
            if (hostBaseValid && !scriptedNow()) {   // курс взгляда от хоста, не зависит от курса игры в этот кадр (-base = угол UE, вправо +)
                const float psi = -hostBase, cs = std::cos(psi), sn = std::sin(psi);
                base.fwd = {cs, sn, 0}; base.right = {-sn, cs, 0}; base.up = {0, 0, 1};
            }
            if (scriptedNow() && !g_menuMap.load() && !cine) { base.fwd = entryCam.fwd; base.right = entryCam.right; base.up = entryCam.up; }
            // 08.12 (пользователь: «камера кулинга и моя камера всегда синхронизированы»): в главном меню курс вида — курс камеры матине,
            // по которой движок отсекает; голова поверх (рецентр при входе — drive_service). Выкл.: MEVR_MENU_YAWFOLLOW=0.
            static const bool menuYawFollow = [] { const char* e = std::getenv("MEVR_MENU_YAWFOLLOW"); return !e || e[0] != '0'; }();
            if (menuYawFollow && g_menuMap.load() && !cine) {
                const float hl = std::sqrt(cam.fwd.x * cam.fwd.x + cam.fwd.y * cam.fwd.y);
                if (hl > 0.2f) { const float fx = cam.fwd.x / hl, fy = cam.fwd.y / hl; base.fwd = {fx, fy, 0}; base.right = {-fy, fx, 0}; base.up = {0, 0, 1}; }
            }
            mevr::Pose pz = pose;
            if (cine) {   // смещение головы от опоры ограничено 0.3 м (одинаково для обоих глаз - межзрачковое сохраняется), остальное срезается: жёсткая позиция без прилипания к лицу
                const mevr::Vec3 c = head.p - refEff().pos; const float n = std::sqrt(c.x * c.x + c.y * c.y + c.z * c.z), lim = 0.3f;
                if (n > lim) { const float k = 1.f - lim / n; pz.p = pose.p - c * k; } }
            bool ok;
            if (cine) {   // 04.11 катсцена: камера жёстко на камере сцены, поворот и сдвиг головы не применяются (как в оригинале); от головы остаётся только разнос глаз (IPD)
                const mevr::Vec3 d = mevr::Rotate(mevr::Conj(head.q), pose.p - head.p);
                f->right = cam.right; f->up = cam.up; f->fwd = cam.fwd;
                f->pos = cam.pos + (cam.right * d.x + cam.up * d.y + cam.fwd * (-d.z)) * uu_per_m;
                ok = true;
            } else if ((rigActive || menuRigHold_) && (!scriptedNow() || modalMenuHold)) {
                ok = mevr::EyeFrameFromRig(menuRigHold_ ? menuRig_ : rig, pose, f);
            } else ok = mevr::EyeFrameInGame(base, pz, refEff(), uu_per_m, f);
            if (ok && !scriptedNow()) mevr::ApplyViewRoll(f, mevr::ViewRollRad().load());   // крен вида (балка)
            return ok;
        };
        for (int e = 0; e < 2; ++e) {
            mevr::EyeFrame f;
            if (!frameFor(cur[e].pose, &f)) return false;
            if (e == 0) {
                static const bool menuPoseProbe = [] { const char* x = std::getenv("MEVR_MENUPOSE_PROBE"); return x && x[0] == '1'; }();
                static ULONGLONG next = 0; static int n = 0;
                const ULONGLONG now = GetTickCount64();
                if (menuPoseProbe && n < 500 && now >= next) {
                    next = now + 200; ++n;
                    MevrGameLog("[menu-pose] owner=%08x fresh=%d script=%d rig=%d hold=%d eye=(%.1f,%.1f,%.1f) fwd=(%.3f,%.3f,%.3f) rigOrigin=(%.3f,%.3f,%.3f) yaw=%.4f cam=(%.1f,%.1f,%.1f)",
                        (unsigned)g_nativeModal.load(), int(now - g_nativeModalStamp.load() < 500), int(scriptedNow()), int(rigActive), int(menuRigHold_),
                        f.pos.x, f.pos.y, f.pos.z, f.fwd.x, f.fwd.y, f.fwd.z,
                        rig.ox, rig.oy, rig.oz, rig.yaw, cam.pos.x, cam.pos.y, cam.pos.z);
                }
            }
            eyeF[e] = f;
            mevr::BuildEyeClip(c0, cam, f, cur[e].fov, eyeMat[e]);
            NearProbe(e ? "eye1" : "eye0", eyeMat[e], f.pos);
        }
        specValid = false;
        if (SpecFrame()) {   // вид спектатора (только на кадрах спектатора): центр между глазами, ориентация головы, FOV 110° 16:9; сбой камеры не трогает глаза
            specView = mevr::MakeSpectatorView(cur[0], cur[1], head, specHFovDeg, (float)mevr::kSpecAspectW / (float)mevr::kSpecAspectH);
            mevr::EyeFrame sf;
            if (frameFor(specView.pose, &sf)) { mevr::BuildEyeClip(c0, cam, sf, specView.fov, specMat); specValid = true; }
        }
        eyeFOk = true;
        UpdateLens();
        eyeValid = true;
        ObserveArmPhase();
        return true;
    }
    void ObserveArmPhase() {
        const auto now=GetTickCount64();if(!armPoseMail||now-armPhaseLogMs<100)return;
        armPhaseLogMs=now;mevr::ArmPoseWitness pose;if(!armPoseMail->Read(&pose))return;
        const auto d=mevr::CompareArmPhase(pose,latchedArms,now);
        if(!d.known[0]&&!d.known[1])return;
        MevrGameLog("[armphase] latest_cpu_candidate seq=%llu pose_xr=%llu camera_xr=%llu pose_tick=%llu camera_tick=%llu pawn=%08X mesh=%08X age=%llu pose_input_age=%llu camera_input_age=%llu valid=%d/%d solve_cm=%.3f/%.3f rig_delta_cm=%.3f/%.3f latest_target_cm=%.3f/%.3f",
            pose.seq,pose.render.source_frame,latchedArms.source_frame,pose.render.rig_tick,latchedArms.rig_tick,pose.render.pawn,pose.mesh,now-pose.stamp_ms,now-pose.render.stamp_ms,now-latchedArms.stamp_ms,
            int(d.known[0]),int(d.known[1]),d.solveErrorCm[0],d.solveErrorCm[1],d.rigDeltaCm[0],d.rigDeltaCm[1],d.latestTargetErrorCm[0],d.latestTargetErrorCm[1]);
    }
    // Дублировать ли этот draw: сцена (c0 принят), цель — та же, что у сцены, позы глаз есть.
    bool ShouldDup() {
        if (!enabled || inDup || !c0ok || !vsScene) return false;
        if (sceneW && rtW != sceneW) return false;
        return PrepareEyes();
    }

    // Интерфейс: blend-draw в настоящий backbuffer после финального композита (шейдер не из сцены). Игра рисует HUD, меню и
    // паузу прямо в backbuffer (измерено трассировкой кадра); каждый такой draw дублируется в панель каждого глаза.
    bool rtIsBB = false;
    // Главное меню (карта TdMainMenu): интерфейс игры — плашка, закреплённая в мире (STAGE) перед игроком на момент появления меню, а не на голове.
    unsigned uiOffTarget = 0;   // сколько раз плашка пересекала глаз, но вылезала за цель (не рисуется: ограничение viewport)
    bool uiAnchorOk = false; mevr::Vec3 uiA; float uiYaw = 0, uiW = 0; ULONGLONG menuSince_ = 0;
    // 0 — HUD на голове (геймплей), 1 — плашка в мире, 2 — меню, но плашка ещё не установлена (ждём puppet-риг: после него курс и рост правильные)
    uint32_t uiOwner=0;
    int WorldUi() {
        const uint32_t owner=g_menuMap.load()?1:(GetTickCount64()-g_nativeModalStamp.load()<500?g_nativeModal.load():0);
        if(owner!=uiOwner){MevrGameLog("[menu] владелец плашки %u -> %u (якорь был=%d, вне цели=%u)",(unsigned)uiOwner,(unsigned)owner,(int)uiAnchorOk,uiOffTarget);uiOffTarget=0;uiAnchorOk=false;menuSince_=0;uiOwner=owner;}
        if (!owner) { uiAnchorOk = false; menuSince_ = 0; return 0; }
        const ULONGLONG now = GetTickCount64();
        if (!menuSince_) menuSince_ = now;
        if (!uiAnchorOk) {
            // сразу и по тому, что видит игрок: средняя поза глаз и курс их взгляда (не head и не ожидание рига — за 2.5 с игрок успевал отвернуться)
            const mevr::Vec3 mid{(cur[0].pose.p.x + cur[1].pose.p.x) * 0.5f, (cur[0].pose.p.y + cur[1].pose.p.y) * 0.5f, (cur[0].pose.p.z + cur[1].pose.p.z) * 0.5f};
            const float yw = mevr::HeadYawXr(cur[0].pose.q);
            uiA = {mid.x - std::sin(yw) * menu_depth_m, mid.y - 0.05f, mid.z - std::cos(yw) * menu_depth_m};   // экран меню: небольшой, прямо перед лицом, чуть ниже глаз
            uiYaw = yw; uiW = menu_width_m;
            uiAnchorOk = true; MevrGameLog("[menu] плашка закреплена в мире: центр=(%.2f,%.2f,%.2f) м, курс=%.0f°, ширина=%.2f м, риг=%d", uiA.x, uiA.y, uiA.z, uiYaw * 57.2958f, uiW, (int)rigActive);
        }
        { static ULONGLONG tl = 0; if (now - tl > 2000) { tl = now; MevrGameLog("[menu-cam] владелец=%u скрипт=%d риг=%d baseValid=%d cam=(%.0f,%.0f,%.0f) fwd=(%.2f,%.2f,%.2f) entry.fwd=(%.2f,%.2f,%.2f) ref=(%.2f,%.2f,%.2f) head=(%.2f,%.2f,%.2f)", (unsigned)owner, (int)scriptedNow(), (int)rigActive, (int)baseValid, cam.pos.x, cam.pos.y, cam.pos.z, cam.fwd.x, cam.fwd.y, cam.fwd.z, entryCam.fwd.x, entryCam.fwd.y, entryCam.fwd.z, ref.pos.x, ref.pos.y, ref.pos.z, head.p.x, head.p.y, head.p.z); } }
        return 1;
    }
    // Плашка меню как плоскость мира: UI-draws этого кадра собираются в текстуру (premultiplied RGBA), в конце кадра текстура
    // выводится перспективным квадом на каждый глаз. Выключатель: MEVR_UIQUAD=0 (старый путь — прямоугольник viewport).
    bool uiQuadOn = EnvUiQuad(), uiTexFail = false, uiTexDirty = false;
    IDirect3DTexture9* uiTex = nullptr; IDirect3DSurface9* uiSurf = nullptr; D3DVIEWPORT9 uiVp{};
    unsigned uiQuadFrames = 0;
    mevr::Vec3 ptrO[2]{}, ptrD[2]{}; unsigned ptrValid = 0; float ptrTrig[2]{};   // руки хоста для указки меню (STAGE)
    static bool EnvUiQuad() { char b[8]; size_t n = 0; return !(getenv_s(&n, b, sizeof b, "MEVR_UIQUAD") == 0 && n > 0 && b[0] == '0'); }
    void ReleaseUiTex() { if (uiSurf) { uiSurf->Release(); uiSurf = nullptr; } if (uiTex) { uiTex->Release(); uiTex = nullptr; } uiTexDirty = false; }
    // Путь по квадам возможен, только если UI рисуется в полный backbuffer; иначе — прежний путь.
    bool UiQuadEligible(IDirect3DDevice9* d, const D3DVIEWPORT9& vp) {
        if (!uiQuadOn || uiTexFail || vp.X != 0 || vp.Y != 0 || vp.Width != rtW || vp.Height != rtH || !vp.Width || !vp.Height) return false;
        if (uiTex && uiVp.Width == vp.Width && uiVp.Height == vp.Height) return true;
        ReleaseUiTex();
        if (FAILED(d->CreateTexture(vp.Width, vp.Height, 1, D3DUSAGE_RENDERTARGET, D3DFMT_A8R8G8B8, D3DPOOL_DEFAULT, &uiTex, nullptr)) || FAILED(uiTex->GetSurfaceLevel(0, &uiSurf))) {
            ReleaseUiTex(); uiTexFail = true; MevrGameLog("[menu] текстура UI %ux%u не создана, остаётся прежний путь плашки", vp.Width, vp.Height); return false;
        }
        uiVp = vp; MevrGameLog("[menu] плашка-плоскость: текстура UI %ux%u", vp.Width, vp.Height);
        return true;
    }
    template <class F>
    HRESULT UiToTexture(IDirect3DDevice9* d, const D3DVIEWPORT9& was, F&& issue) {
        IDirect3DSurface9* rt = nullptr;
        if (FAILED(d->GetRenderTarget(0, &rt)) || !rt) return D3D_OK;
        inDup = true;
        d->SetRenderTarget(0, uiSurf);
        if (!uiTexDirty) {   // первый UI-draw кадра: прозрачная очистка
            DWORD sci = 0, cw = 0; d->GetRenderState(D3DRS_SCISSORTESTENABLE, &sci); d->GetRenderState(D3DRS_COLORWRITEENABLE, &cw);
            d->SetRenderState(D3DRS_SCISSORTESTENABLE, FALSE); d->SetRenderState(D3DRS_COLORWRITEENABLE, 0xF);
            d->Clear(0, nullptr, D3DCLEAR_TARGET, 0, 1.f, 0);
            d->SetRenderState(D3DRS_SCISSORTESTENABLE, sci); d->SetRenderState(D3DRS_COLORWRITEENABLE, cw);
            uiTexDirty = true;
        }
        d->SetViewport(&was);
        DWORD sep = 0, sa = 0, da = 0;
        d->GetRenderState(D3DRS_SEPARATEALPHABLENDENABLE, &sep); d->GetRenderState(D3DRS_SRCBLENDALPHA, &sa); d->GetRenderState(D3DRS_DESTBLENDALPHA, &da);
        d->SetRenderState(D3DRS_SEPARATEALPHABLENDENABLE, TRUE); d->SetRenderState(D3DRS_SRCBLENDALPHA, D3DBLEND_ONE); d->SetRenderState(D3DRS_DESTBLENDALPHA, D3DBLEND_INVSRCALPHA);   // alpha копится как у premultiplied
        const HRESULT hr = issue();
        d->SetRenderState(D3DRS_SEPARATEALPHABLENDENABLE, sep); d->SetRenderState(D3DRS_SRCBLENDALPHA, sa); d->SetRenderState(D3DRS_DESTBLENDALPHA, da);
        d->SetRenderTarget(0, rt); rt->Release();
        d->SetViewport(&was);
        inDup = false; ++uiDraws;
        return hr;
    }
    // Красно-белая указка с инверсией: на красном фоне белая, на белом красная. Канал R пишем как 1 (или 0xB0 при нажатии), G и B как 1 - фон (INVDESTCOLOR).
    // MEVR_PTRINV=0 — прежняя чисто красная указка с прозрачностью (ph 0), без двух проходов.
    template <class G>
    static void ptrTwoPass(IDirect3DDevice9* d, G&& g) {
        static const bool inv = [] { const char* e = std::getenv("MEVR_PTRINV"); return !(e && e[0] == '0'); }();
        if (!inv) { g(0); return; }
        d->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE); d->SetRenderState(D3DRS_COLORWRITEENABLE, D3DCOLORWRITEENABLE_RED); g(1);
        d->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE); d->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_INVDESTCOLOR); d->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_ZERO);
        d->SetRenderState(D3DRS_COLORWRITEENABLE, D3DCOLORWRITEENABLE_GREEN | D3DCOLORWRITEENABLE_BLUE); g(2);
        d->SetRenderState(D3DRS_COLORWRITEENABLE, 0xF); d->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA); d->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
    }
    // Указка меню: луч руки и курсор рисуются прямо в глаза поверх квада (хост двигает системный курсор по той же плоскости).
    template <class F>
    void UiPointerDraw(IDirect3DDevice9* d, int e, const mevr::MenuQuad& quad, float halfW, float halfH, F&& drawFan) {
        struct CV { float x, y, z, rhw; DWORD c; };
        int use = -1; mevr::Vec3 hit{}; float hu = 0, hv = 0;
        for (int h = 1; h >= 0 && use < 0; --h) if ((ptrValid >> h) & 1u) { if (mevr::RayHitMenuQuad(quad, ptrO[h], ptrD[h], hu, hv, hit)) use = h; }
        int h0 = use >= 0 ? use : (((ptrValid >> 1) & 1u) ? 1 : (ptrValid & 1u) ? 0 : -1);
        if (h0 < 0) return;
        d->SetTexture(0, nullptr);
        d->SetFVF(D3DFVF_XYZRHW | D3DFVF_DIFFUSE);
        d->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_SELECTARG1); d->SetTextureStageState(0, D3DTSS_COLORARG1, D3DTA_DIFFUSE);
        d->SetTextureStageState(0, D3DTSS_ALPHAOP, D3DTOP_SELECTARG1); d->SetTextureStageState(0, D3DTSS_ALPHAARG1, D3DTA_DIFFUSE);
        d->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA); d->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
        const float x0 = e * halfW, tl = std::tan(cur[e].fov.left), tr = std::tan(cur[e].fov.right), tu = std::tan(cur[e].fov.up), td = std::tan(cur[e].fov.down);
        // луч: от руки до точки на плашке (или короткий луч в пустоту), с отсечением по ближней плоскости
        mevr::Vec3 a = ptrO[h0] + ptrD[h0] * 0.06f, b = use >= 0 ? hit : ptrO[h0] + ptrD[h0] * 1.5f;
        do {
            const mevr::Quat inv = mevr::Conj(cur[e].pose.q);
            mevr::Vec3 ra = mevr::Rotate(inv, a - cur[e].pose.p), rb = mevr::Rotate(inv, b - cur[e].pose.p);
            const float nz = -0.08f;   // глубина -z <= nz
            if (ra.z > nz && rb.z > nz) break;
            if (ra.z > nz) { const float t = (nz - ra.z) / (rb.z - ra.z); ra = {ra.x + (rb.x - ra.x) * t, ra.y + (rb.y - ra.y) * t, nz}; }
            if (rb.z > nz) { const float t = (nz - rb.z) / (ra.z - rb.z); rb = {rb.x + (ra.x - rb.x) * t, rb.y + (ra.y - rb.y) * t, nz}; }
            auto scr = [&](const mevr::Vec3& r, float& sx, float& sy, float& rhw) { const float zf = -r.z; sx = x0 + (r.x / zf - tl) / (tr - tl) * halfW; sy = (tu - r.y / zf) / (tu - td) * halfH; rhw = 1.f / zf; };
            float ax, ay, ar, bx, by, br; scr(ra, ax, ay, ar); scr(rb, bx, by, br);
            float dx = bx - ax, dy = by - ay; const float len = std::sqrt(dx * dx + dy * dy);
            if (len > 1.f) {
                dx /= len; dy /= len; const float w = std::max(2.5f, halfW / 500.f) * 0.5f, px = -dy * w, py = dx * w;
                auto strip = [&](float k, DWORD c0, DWORD c1) {   // полоса вдоль луча шириной k от базовой, цвет меняется к концу
                    const float qx = px * k, qy = py * k;
                    CV q4[4] = {{ax + qx, ay + qy, 0.f, ar, c0}, {ax - qx, ay - qy, 0.f, ar, c0}, {bx - qx, by - qy, 0.f, br, c1}, {bx + qx, by + qy, 0.f, br, c1}};
                    drawFan(q4, 2u, (UINT)sizeof(CV));
                };
                ptrTwoPass(d, [&](int ph) {
                    if (ph == 0) strip(1.0f, 0x30FF0000, 0xF0FF0000);   // чисто красный, у руки прозрачнее
                    else if (ph == 1) strip(1.0f, 0xFFFF0000, 0xFFFF0000);   // красный канал = 1
                    else strip(1.0f, 0xFFFFFFFF, 0xFFFFFFFF);   // зелёный и синий = 1 - фон
                });
            }
        } while (0);
        if (use < 0) return;
        const float s = std::sin(quad.yaw), c = std::cos(quad.yaw);
        const mevr::Vec3 ex{c, 0.f, -s}, ey{0.f, 1.f, 0.f};
        const bool down = ptrTrig[use] > 0.55f;
        auto disc = [&](float rad, DWORD col) {
            CV v[18]; int n = 0;
            mevr::QuadVert q{};
            if (!mevr::ProjectPointToEye(hit, cur[e].pose.p, cur[e].pose.q, tl, tr, tu, td, x0, 0.f, halfW, halfH, q)) return;
            v[n++] = {q.x - 0.5f, q.y - 0.5f, 0.f, q.rhw, col};
            for (int i = 0; i <= 16; ++i) {
                const float an = 6.2831853f * (float)i / 16.f;
                const mevr::Vec3 pw = hit + ex * (std::cos(an) * rad) + ey * (std::sin(an) * rad);
                if (!mevr::ProjectPointToEye(pw, cur[e].pose.p, cur[e].pose.q, tl, tr, tu, td, x0, 0.f, halfW, halfH, q)) return;
                v[n++] = {q.x - 0.5f, q.y - 0.5f, 0.f, q.rhw, col};
            }
            drawFan(v, 16u, (UINT)sizeof(CV));
        };
        const float r = down ? 0.0045f : 0.006f;   // маленькая точка: ~1.2 см в поперечнике, при нажатии меньше
        ptrTwoPass(d, [&](int ph) {
            if (ph == 0) disc(r * 1.3f, down ? 0xFFB00000 : 0xFFFF0000);   // красная точка (нажата — темнее)
            else if (ph == 1) disc(r * 1.3f, down ? 0xFFB00000 : 0xFFFF0000);
            else disc(r * 1.3f, 0xFFFFFFFF);
        });
    }
    // В конце кадра (перед снимком глаз): текстура UI → квад-плоскость мира в каждом глазу. drawFan(verts, triangles) рисует мимо наших хуков.
    template <class F>
    void UiQuadComposite(IDirect3DDevice9* d, F&& drawFan) {
        if (!uiTexDirty) return;
        uiTexDirty = false;
        if (!uiTex || !curValid || !uiAnchorOk || !sceneW || !sceneH) return;
        IDirect3DStateBlock9* sb = nullptr;
        if (FAILED(d->CreateStateBlock(D3DSBT_ALL, &sb)) || !sb) return;
        IDirect3DSurface9 *bb = nullptr, *rt = nullptr;
        d->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &bb); d->GetRenderTarget(0, &rt);
        if (bb && rt != bb) d->SetRenderTarget(0, bb);
        inDup = true;
        const D3DVIEWPORT9 full{0, 0, uiVp.Width, uiVp.Height, 0.f, 1.f};
        d->SetViewport(&full);
        d->SetRenderState(D3DRS_ZENABLE, FALSE); d->SetRenderState(D3DRS_ZWRITEENABLE, FALSE); d->SetRenderState(D3DRS_STENCILENABLE, FALSE);
        d->SetRenderState(D3DRS_ALPHATESTENABLE, FALSE); d->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
        d->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_ONE); d->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
        d->SetRenderState(D3DRS_SEPARATEALPHABLENDENABLE, FALSE); d->SetRenderState(D3DRS_BLENDOP, D3DBLENDOP_ADD);
        d->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE); d->SetRenderState(D3DRS_COLORWRITEENABLE, 0xF);
        d->SetRenderState(D3DRS_FOGENABLE, FALSE); d->SetRenderState(D3DRS_LIGHTING, FALSE); d->SetRenderState(D3DRS_SRGBWRITEENABLE, FALSE);
        d->SetRenderState(D3DRS_SCISSORTESTENABLE, TRUE);
        d->SetPixelShader(nullptr); d->SetVertexShader(nullptr); d->SetFVF(D3DFVF_XYZRHW | D3DFVF_TEX1); d->SetTexture(0, uiTex);
        d->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_SELECTARG1); d->SetTextureStageState(0, D3DTSS_COLORARG1, D3DTA_TEXTURE);
        d->SetTextureStageState(0, D3DTSS_ALPHAOP, D3DTOP_SELECTARG1); d->SetTextureStageState(0, D3DTSS_ALPHAARG1, D3DTA_TEXTURE);
        d->SetTextureStageState(1, D3DTSS_COLOROP, D3DTOP_DISABLE); d->SetTextureStageState(1, D3DTSS_ALPHAOP, D3DTOP_DISABLE);
        d->SetSamplerState(0, D3DSAMP_MINFILTER, D3DTEXF_LINEAR); d->SetSamplerState(0, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR); d->SetSamplerState(0, D3DSAMP_MIPFILTER, D3DTEXF_NONE);
        d->SetSamplerState(0, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP); d->SetSamplerState(0, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP); d->SetSamplerState(0, D3DSAMP_SRGBTEXTURE, 0);
        const float halfW = uiVp.Width * 0.5f, halfH = (float)uiVp.Height;
        const mevr::MenuQuad quad{uiA, uiYaw, uiW, uiW * (float)sceneH / (float)sceneW};
        for (int e = 0; e < 2; ++e) {
            mevr::QuadVert qv[6];
            const int n = mevr::ProjectMenuQuad(quad, cur[e].pose.p, cur[e].pose.q, std::tan(cur[e].fov.left), std::tan(cur[e].fov.right), std::tan(cur[e].fov.up), std::tan(cur[e].fov.down),
                                                e * halfW, 0.f, halfW, halfH, qv);
            if (n < 3) continue;
            struct { float x, y, z, rhw, u, v; } fv[6];
            for (int i = 0; i < n; ++i) fv[i] = {qv[i].x - 0.5f, qv[i].y - 0.5f, 0.f, qv[i].rhw, qv[i].u, qv[i].v};
            const RECT sc{(LONG)(e * halfW), 0, (LONG)((e + 1) * halfW), (LONG)halfH};
            d->SetScissorRect(&sc);
            drawFan(fv, (UINT)(n - 2), 24u);
        }
        for (int e = 0; e < 2; ++e) {   // указка и курсор поверх квада (после — чтобы не ломать состояния текстурированного прохода)
            const RECT sc{(LONG)(e * halfW), 0, (LONG)((e + 1) * halfW), (LONG)halfH};
            d->SetScissorRect(&sc);
            UiPointerDraw(d, e, quad, halfW, halfH, drawFan);
        }
        inDup = false;
        sb->Apply(); sb->Release();
        if (bb && rt != bb) d->SetRenderTarget(0, rt);
        if (bb) bb->Release();
        if (rt) rt->Release();
        ++uiQuadFrames;
    }
    // Проба (красные полоски «на лице»): раз в 4 с в меню печатает классы отрисовок кадра — какой путь, шейдер, смешивание, цель. Первые 12 сводок.
    std::map<std::string, int> menuProbe; ULONGLONG menuProbeT = 0; int menuProbeN = 0;
    void MenuProbe(IDirect3DDevice9* d, const char* kind, UINT prims) {
        if (!uiOwner || inDup || menuProbeN >= 12) return;
        DWORD ab = 0, ze = 0; D3DVIEWPORT9 vp{}; d->GetRenderState(D3DRS_ALPHABLENDENABLE, &ab); d->GetRenderState(D3DRS_ZENABLE, &ze); d->GetViewport(&vp);
        char k[200]; snprintf(k, sizeof k, "%s vs=%d full=%d bl=%lu z=%lu bb=%d rt=%ux%u vp=%ux%u+%u+%u pr=%s dup=%d", kind, (int)vsScene, (int)vsFull, ab, ze, (int)rtIsBB, rtW, rtH, vp.Width, vp.Height, vp.X, vp.Y, prims <= 4 ? "<=4" : prims <= 64 ? "<=64" : ">64", (int)(enabled && c0ok && vsScene));
        ++menuProbe[k];
        const ULONGLONG now = GetTickCount64(); if (!menuProbeT) menuProbeT = now;
        if (now - menuProbeT > 4000) {
            menuProbeT = now; ++menuProbeN;
            MevrGameLog("[menu-draws] сводка %d: классов %d", menuProbeN, (int)menuProbe.size());
            std::vector<std::pair<int, std::string>> top; for (auto& kv : menuProbe) top.push_back({kv.second, kv.first}); std::sort(top.begin(), top.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
            int shown = 0; for (auto& t : top) { if (shown++ >= 40) break; MevrGameLog("[menu-draws]  %6d  %s", t.first, t.second.c_str()); }
            menuProbe.clear();
        }
    }
    bool UiCandidate(IDirect3DDevice9* d, UINT) {
        if (!enabled || inDup || vsScene || !curValid || !sceneW || !rtIsBB) return false;
        DWORD ab = 0;
        return SUCCEEDED(d->GetRenderState(D3DRS_ALPHABLENDENABLE, &ab)) && ab;
    }
    // Главное меню: единственные blend-draws сцены (vs=1, измерено [menu-draws]) — экранные накладки ME (красные полоски) с UI-матрицей.
    // Как геометрия мира они оказывались у лица; рисуем их в текстуру плашки (в порядке игры, т.е. под её содержимым), а draw в уменьшенном viewport отбрасываем.
    bool MenuOverlayCandidate(IDirect3DDevice9* d, bool smallUserQuad = false) {
        if (!enabled || inDup || !vsScene || !curValid || !sceneW || rtW != sceneW) return false;
        const uint64_t now = GetTickCount64(), stamp = g_nativeModalStamp.load();
        const bool pauseQuad = smallUserQuad && uiOwner != 0 && uiOwner == g_nativePauseOverlayOwner.load() &&
                               uiOwner == g_nativeModal.load() && now >= stamp && now - stamp < 500;
        if (uiOwner != 1 && (!pauseQuad || !rtIsBB)) return false;
        DWORD ab = 0, ze = 0;
        if (FAILED(d->GetRenderState(D3DRS_ALPHABLENDENABLE, &ab)) || !ab) return false;
        if (uiOwner == 1) return true;
        D3DVIEWPORT9 vp{};
        const bool vpOk = SUCCEEDED(d->GetViewport(&vp)) && vp.X == 0 && vp.Y == 0 && (UINT)vp.Width == rtW && (UINT)vp.Height == rtH;
        if (FAILED(d->GetRenderState(D3DRS_ZENABLE, &ze))) return false;
        return mevr::MenuSceneOverlayCapture(enabled, inDup, vsScene, uiOwner, pauseQuad, rtIsBB, ze != 0, ab != 0, rtW, sceneW, curValid, vpOk);
    }
    template <class F>
    HRESULT MenuOverlay(IDirect3DDevice9* d, F&& issue) {
        D3DVIEWPORT9 was{};
        if (FAILED(d->GetViewport(&was)) || SpecFrameActive() || WorldUi() != 1 || !UiQuadEligible(d, was)) return D3D_OK;
        const unsigned drawsBefore = uiDraws;
        DWORD ze = 0; d->GetRenderState(D3DRS_ZENABLE, &ze); d->SetRenderState(D3DRS_ZENABLE, FALSE);   // в текстуре плашки нет глубины сцены
        const HRESULT hr = UiToTexture(d, was, issue);
        d->SetRenderState(D3DRS_ZENABLE, ze);
        if (SUCCEEDED(hr) && uiOwner != 1 && uiDraws != drawsBefore) {
            static uint64_t lastPauseOverlayLog = 0;
            const uint64_t now = GetTickCount64();
            if (now - lastPauseOverlayLog >= 2000) {
                lastPauseOverlayLog = now;
                MevrGameLog("[pause-overlay] owner=%08X worldQuad=%ux%u", uiOwner, was.Width, was.Height);
            }
        }
        return hr;
    }
    template <class F>
    HRESULT UiDup(IDirect3DDevice9* d, F&& issue) {
        D3DVIEWPORT9 was{};
        if (FAILED(d->GetViewport(&was))) return issue();
        if (SpecFrameActive()) return D3D_OK;   // кадр спектатора: HUD не рисуем (глаза в этом кадре не публикуются)
        const int wm = WorldUi();
        if (wm == 2) return D3D_OK;   // меню ещё не закреплено в мире — не рисуем (иначе мелькнёт на голове)
        if (wm == 1 && UiQuadEligible(d, was)) return UiToTexture(d, was, issue);   // плоскость мира: рисуем в текстуру, квад — в конце кадра
        DWORD sciOld = 0; RECT sciRect{}; d->GetRenderState(D3DRS_SCISSORTESTENABLE, &sciOld); d->GetScissorRect(&sciRect);
        inDup = true;
        HRESULT hr = D3D_OK;
        const float ipd = std::sqrt((cur[1].pose.p.x - cur[0].pose.p.x) * (cur[1].pose.p.x - cur[0].pose.p.x) +
                                    (cur[1].pose.p.y - cur[0].pose.p.y) * (cur[1].pose.p.y - cur[0].pose.p.y) +
                                    (cur[1].pose.p.z - cur[0].pose.p.z) * (cur[1].pose.p.z - cur[0].pose.p.z));
        for (int e = 0; e < 2; ++e) {
            const float tl = std::tan(cur[e].fov.left), tr = std::tan(cur[e].fov.right), tu = std::tan(cur[e].fov.up), td = std::tan(cur[e].fov.down);
            const float halfW = (float)(was.Width / 2u), halfH = (float)was.Height, x0 = (float)was.X + e * halfW;
            const float pxPerTanX = halfW / (tr - tl), pxPerTanY = halfH / (tu - td);
            float wTan = ui_scale * (tr - tl), cTan = (e == 0 ? 1.f : -1.f) * (ipd * 0.5f) / ui_depth_m, cTanY = 0.f;   // HUD: центр панели прямо перед головой, на глубине ui_depth_m
            if (wm == 1) {   // плашка в мире: центр uiA (STAGE) в системе глаза, угловой размер — от расстояния
                const mevr::Vec3 rel = mevr::Rotate(mevr::Conj(cur[e].pose.q), uiA - cur[e].pose.p);
                const float zf = -rel.z;
                if (zf < 0.2f) continue;   // плашка за спиной
                cTan = rel.x / zf; cTanY = rel.y / zf; wTan = uiW / zf;
            }
            const float hTan = wTan * ((float)sceneH / (float)sceneW);
            D3DVIEWPORT9 vp = was;
            float w = wTan * pxPerTanX, h = hTan * pxPerTanY;
            float fx = x0 + (cTan - tl) / (tr - tl) * halfW - w * 0.5f, fy = was.Y + (tu - cTanY) / (tu - td) * halfH - h * 0.5f;
            if (wm == 1) {   // viewport обязан лежать в цели; плашка, вышедшая за панель глаза, в этом глазу не рисуется (а не прижимается к краю: прижатая плашка «ездила» за взглядом)
                const float L = x0, R = x0 + halfW, T = (float)was.Y, B = (float)(was.Y + was.Height);
                const mevr::EyeRectVerdict ev = mevr::ClassifyPanelInEye(fx, fy, w, h, L, T, R, B, (float)(was.X + was.Width), B);   // видимая часть остаётся, лишнее режет scissor глаза
                if (ev == mevr::EyeRectVerdict::OffTarget) ++uiOffTarget;
                if (ev != mevr::EyeRectVerdict::Draw) continue;
            }
            vp.X = (DWORD)fx; vp.Y = (DWORD)fy; vp.Width = (DWORD)w; vp.Height = (DWORD)h;
            if (wm == 1) { d->SetRenderState(D3DRS_SCISSORTESTENABLE, TRUE); const RECT sc{(LONG)x0, (LONG)was.Y, (LONG)(x0 + halfW), (LONG)(was.Y + was.Height)}; d->SetScissorRect(&sc); }   // не залезать в соседний глаз
            d->SetViewport(&vp);
            HRESULT r = issue();
            if (FAILED(r)) hr = r;
        }
        d->SetViewport(&was);
        if (wm == 1) { d->SetRenderState(D3DRS_SCISSORTESTENABLE, sciOld); d->SetScissorRect(&sciRect); }
        inDup = false;
        ++uiDraws;
        return hr;
    }
    // Экранные проходы игры (мягкие частицы, тени, декали) читают сцену/глубину по экранному UV и восстанавливают мир матрицей ЕЁ камеры. В SBS-кадре глаз занимает половину текстуры,
    // а поза глаза не равна игровой камере, поэтому для каждого глаза подменяем: ScreenPositionScaleBias (UV в свою половину) и ScreenToWorld/ScreenToShadow (мир по ЭТОЙ камере глаза).
    static bool Inv3(const double a[3][3], double o[3][3]) {
        const double c00 = a[1][1] * a[2][2] - a[1][2] * a[2][1], c01 = a[1][2] * a[2][0] - a[1][0] * a[2][2], c02 = a[1][0] * a[2][1] - a[1][1] * a[2][0];
        const double det = a[0][0] * c00 + a[0][1] * c01 + a[0][2] * c02; if (std::fabs(det) < 1e-18) return false;
        const double id = 1.0 / det;
        o[0][0] = c00 * id; o[0][1] = (a[0][2] * a[2][1] - a[0][1] * a[2][2]) * id; o[0][2] = (a[0][1] * a[1][2] - a[0][2] * a[1][1]) * id;
        o[1][0] = c01 * id; o[1][1] = (a[0][0] * a[2][2] - a[0][2] * a[2][0]) * id; o[1][2] = (a[0][2] * a[1][0] - a[0][0] * a[1][2]) * id;
        o[2][0] = c02 * id; o[2][1] = (a[0][1] * a[2][0] - a[0][0] * a[2][1]) * id; o[2][2] = (a[0][0] * a[1][1] - a[0][1] * a[1][0]) * id;
        return true;
    }
    // Мир из (x*d, y*d, d) для матрицы вида VP (c0..c3 = столбцы): v = A p + t, A — строки x,y,w. Возвращает столбцы g[0..2] (3-векторы) и g[3] = -A^-1 t.
    static bool ScreenToWorldOf(const float* vp, double g[4][3]) {
        double a[3][3], t[3], ia[3][3]; const int rows[3] = {0, 1, 3};
        for (int r = 0; r < 3; ++r) { for (int k = 0; k < 3; ++k) a[r][k] = vp[k * 4 + rows[r]]; t[r] = vp[12 + rows[r]]; }
        if (!Inv3(a, ia)) return false;
        for (int j = 0; j < 3; ++j) for (int i = 0; i < 3; ++i) g[j][i] = ia[i][j];
        for (int i = 0; i < 3; ++i) g[3][i] = -(ia[i][0] * t[0] + ia[i][1] * t[1] + ia[i][2] * t[2]);
        return true;
    }
    long psFixLogged = 0;
    void EyePsConstants(IDirect3DDevice9* d, int e) {
        if (psScreen) {
            float c1[4]; mevr::PanelScreenBias(psc[1], PanelUvOf(e), c1);   // u = ndc.x*c1.x + c1.w; v = ndc.y*c1.y + c1.z — внутри панели вида e
            setpsf(d, 1, c1, 1);
        }
        if (!psShadow) return;
        double ge[4][3], gg[4][3];
        if (!ScreenToWorldOf(ViewMat(e), ge)) return;
        for (int j = 0; j < 4; ++j) for (int i = 0; i < 3; ++i) gg[j][i] = psc[10 + j][i];
        if (psFixLogged < 4) {   // проверка допущений: игровая ScreenToWorld должна совпасть с обратной c0 (глубина = w, порядок осей)
            double gc[4][3]; double err = 0, mag = 0;
            if (ScreenToWorldOf(c0, gc)) { for (int j = 0; j < 4; ++j) for (int i = 0; i < 3; ++i) { err += std::fabs(gc[j][i] - gg[j][i]); mag += std::fabs(gg[j][i]); } MevrGameLog("[ps-fix] ScreenToWorld игры vs обратная c0: err=%.4f mag=%.4f", err, mag); ++psFixLogged; }
        }
        float out[8][4] = {};
        for (int j = 0; j < 4; ++j) { for (int i = 0; i < 3; ++i) out[j][i] = (float)ge[j][i]; out[j][3] = psc[10 + j][3]; }
        // H = G^-1 E (аффинно): v_game = Ginv (E v)
        double g3[3][3], ig[3][3];
        for (int i = 0; i < 3; ++i) for (int j = 0; j < 3; ++j) g3[i][j] = gg[j][i];
        if (!Inv3(g3, ig)) { setpsf(d, 10, out[0], 4); return; }
        double H[4][4];   // H[j] — столбец j (4 компоненты) преобразования v_eye(x',y',d,1) -> v_game
        for (int j = 0; j < 4; ++j) {
            double w3[3]; for (int i = 0; i < 3; ++i) w3[i] = ge[j][i] - (j == 3 ? gg[3][i] : 0.0);
            for (int i = 0; i < 3; ++i) H[j][i] = ig[i][0] * w3[0] + ig[i][1] * w3[1] + ig[i][2] * w3[2];
            H[j][3] = (j == 3) ? 1.0 : 0.0;
        }
        for (int j = 0; j < 4; ++j) for (int r = 0; r < 4; ++r) { double s = 0; for (int k = 0; k < 4; ++k) s += H[j][k] * (double)psc[14 + k][r]; out[4 + j][r] = (float)s; }
        setpsf(d, 10, out[0], 8);
    }
    // ---- Полноэкранные проходы мира по экранной точке (дымка/небо, высотный туман): игра строит луч мира из своей ОДНОЙ камеры на весь SBS-кадр,
    // поэтому оба глаза получали одно небо/дымку. Рисуем проход дважды — в половину кадра каждого глаза: константы луча/позиции камеры — по глазу, UV — в свою половину.
    float vsc[32][4] = {};          // последние значения VS-констант c0..c31 (их ставит игра)
    int vsFull = 0;                 // текущий VS: 1 — дымка (InvViewProj c5..c8, ViewOrigin c9), 2 — туман (ScreenToWorld c5..c7, CameraPosition c4, ScreenPositionScaleBias c8)
    long fullDups = 0, fullLogged = 0;
    static bool Inv4(const float* m, double col[4][4]) {   // m: 4 столбца подряд (clip = m0*x + m1*y + m2*z + m3*w); col[j][i] — столбец j обратной матрицы
        double a[4][8];
        for (int i = 0; i < 4; ++i) for (int j = 0; j < 4; ++j) { a[i][j] = m[4 * j + i]; a[i][4 + j] = (i == j) ? 1.0 : 0.0; }
        for (int c = 0; c < 4; ++c) {
            int p = c; for (int r = c + 1; r < 4; ++r) if (std::fabs(a[r][c]) > std::fabs(a[p][c])) p = r;
            if (std::fabs(a[p][c]) < 1e-18) return false;
            if (p != c) for (int k = 0; k < 8; ++k) std::swap(a[p][k], a[c][k]);
            const double iv = 1.0 / a[c][c]; for (int k = 0; k < 8; ++k) a[c][k] *= iv;
            for (int r = 0; r < 4; ++r) if (r != c) { const double f = a[r][c]; if (f != 0.0) for (int k = 0; k < 8; ++k) a[r][k] -= f * a[c][k]; }
        }
        for (int j = 0; j < 4; ++j) for (int i = 0; i < 4; ++i) col[j][i] = a[i][4 + j];
        return true;
    }
    bool FullCandidate() {
        static const bool on = [] { char b[8]; return GetEnvironmentVariableA("MEVR_FULLFIX", b, sizeof b) == 0 || b[0] != '0'; }();
        if (!on || !enabled || inDup || !vsFull || !setvsf || !c0ok || !curValid || !sceneW || rtW != sceneW) return false;
        return PrepareEyes();
    }
    // Константы глаза e для текущего прохода; true — подмена выполнена.
    bool EyeFullConstants(IDirect3DDevice9* d, int e) {
        if (vsFull == 1) {
            double n[4][4]; if (!Inv4(ViewMat(e), n)) return false;
            double g[4][3]; if (!ScreenToWorldOf(ViewMat(e), g)) return false;
            float out[4][4]; for (int j = 0; j < 4; ++j) for (int i = 0; i < 4; ++i) out[j][i] = (float)n[j][i];
            float org[4] = {(float)g[3][0], (float)g[3][1], (float)g[3][2], vsc[9][3]};
            if (fullLogged < 3) {   // проверка допущения: обратная c0 даёт тот же мир, что и InvViewProj игры (точка клипа 0,0,0.5,1)
                double n0[4][4]; if (Inv4(c0, n0)) {
                    double wg[4], w0[4]; const double cl[4] = {0.3, -0.2, 0.5, 1.0};
                    for (int i = 0; i < 4; ++i) { wg[i] = 0; w0[i] = 0; for (int j = 0; j < 4; ++j) { wg[i] += vsc[5 + j][i] * cl[j]; w0[i] += n0[j][i] * cl[j]; } }
                    double err = 0, mag = 0; for (int i = 0; i < 3; ++i) { err += std::fabs(wg[i] / wg[3] - w0[i] / w0[3]); mag += std::fabs(wg[i] / wg[3]); }
                    MevrGameLog("[full-fix] haze: InvViewProj игры vs обратная c0: err=%.3f mag=%.1f (origin игры %.1f %.1f %.1f, камера c0 %.1f %.1f %.1f)", err, mag, vsc[9][0], vsc[9][1], vsc[9][2], cam.pos.x, cam.pos.y, cam.pos.z);
                    ++fullLogged;
                }
            }
            setvsf(d, 5, &out[0][0], 4); setvsf(d, 9, org, 1);
            return true;
        }
        if (vsFull == 2) {
            double g[4][3]; if (!ScreenToWorldOf(ViewMat(e), g)) return false;
            float r[3][4], cp[4], sb[4];
            for (int j = 0; j < 3; ++j) { for (int i = 0; i < 3; ++i) r[j][i] = (float)g[j][i]; r[j][3] = vsc[5 + j][3]; }
            for (int i = 0; i < 3; ++i) cp[i] = (float)g[3][i]; cp[3] = vsc[4][3];
            mevr::PanelScreenBias(vsc[8], PanelUvOf(e), sb);
            if (fullLogged < 3) {
                double gc[4][3]; if (ScreenToWorldOf(c0, gc)) {
                    double err = 0, mag = 0; for (int j = 0; j < 3; ++j) for (int i = 0; i < 3; ++i) { err += std::fabs(gc[j][i] - vsc[5 + j][i]); mag += std::fabs(vsc[5 + j][i]); }
                    MevrGameLog("[full-fix] туман: ScreenToWorld игры vs обратная c0: err=%.4f mag=%.4f; CameraPosition игры %.1f %.1f %.1f, c0-камера %.1f %.1f %.1f", err, mag, vsc[4][0], vsc[4][1], vsc[4][2], gc[3][0], gc[3][1], gc[3][2]);
                    ++fullLogged;
                }
            }
            setvsf(d, 4, cp, 1); setvsf(d, 5, &r[0][0], 3); setvsf(d, 8, sb, 1);
            return true;
        }
        return false;
    }
    // issue(e): рисует проход для глаза e (вершины с UV под половину кадра подготавливает вызывающий).
    template <class F>
    HRESULT DupFull(IDirect3DDevice9* d, F&& issue) {
        D3DVIEWPORT9 was{};
        if (FAILED(d->GetViewport(&was))) return issue(-1);
        float saved[7][4]; for (int i = 0; i < 7; ++i) for (int k = 0; k < 4; ++k) saved[i][k] = vsc[4 + i][k];
        inDup = true;
        HRESULT hr = D3D_OK;
        mevr::DupPanel pn[3]; const int np = mevr::PlanDupPanels({(int)was.X, (int)was.Y, (int)was.Width, (int)was.Height}, SpecFrame(), specValid, pn);
        for (int i = 0; i < np; ++i) {
            const int e = pn[i].view;   // 0/1 — глаза, 2 — спектатор
            D3DVIEWPORT9 vp = was; vp.X = (DWORD)pn[i].r.x; vp.Y = (DWORD)pn[i].r.y; vp.Width = (DWORD)pn[i].r.w; vp.Height = (DWORD)pn[i].r.h;
            d->SetViewport(&vp);
            if (!EyeFullConstants(d, e)) { hr = issue(-1); break; }
            hr = issue(e);
            if (FAILED(hr)) break;
        }
        d->SetViewport(&was);
        setvsf(d, 4, &saved[0][0], 7);
        if (np == 1) ++frameSpecDraws;
        inDup = false; ++fullDups;
        if (diagActive) ++diagFullDraws;   // [diag-black] full/не-сценовые дубли в окне диагностики
        return hr;
    }
    // Решение «рисовать ли линзу в этом кадре» (раз в кадр, из PrepareEyes): метрика глаз к окуляру, гистерезис, выбор глаза, матрица камеры линзы.
    void UpdateLens() {
        lensActive = false; lensAlpha[0] = lensAlpha[1] = 0.f; lensEye = -1;
        mevr_game::SniperScopeView sv;
        if (!lensEnabled || lensFail || !mevr_game::g_sniperScope.Read(sv)) { lensGate.active = false; return; }
        const mevr::Vec3 oc{sv.oc[0], sv.oc[1], sv.oc[2]}, bar{sv.dir[0], sv.dir[1], sv.dir[2]}, cp{sv.cam[0], sv.cam[1], sv.cam[2]};
        static const mevr::ScopeBox box = mevr::SniperScopeBox();   // 30.11: бокс из ядра (шире прежнего инлайна — с ним линза в шлеме не включалась; см. core/scope_math.hpp)
        float a[2] = {0, 0}, minD = 1e9f;
        for (int e = 0; e < 2; ++e) { const mevr::ScopeEyeMetric m = mevr::ScopeMetric(eyeF[e].pos, oc, bar, uu_per_m); a[e] = mevr::ScopeEyeAlpha(m, box); if (m.valid && m.distM < minD) minD = m.distM; }
        { static ULONGLONG tl = 0; static int nl = 0; const ULONGLONG nw = GetTickCount64(); if (nw - tl > 1000 && nl < 80) { tl = nw; ++nl;
            const mevr::ScopeEyeMetric m0 = mevr::ScopeMetric(eyeF[0].pos, oc, bar, uu_per_m), m1 = mevr::ScopeMetric(eyeF[1].pos, oc, bar, uu_per_m);
            MevrGameLog("[sniper-scope] метрика: глаз L дист=%.1f бок=%.1f угол=%.0f | R дист=%.1f бок=%.1f угол=%.0f (см/град), alpha L=%.2f R=%.2f, захват=%d", m0.distM * 100.f, m0.latM * 100.f, m0.axisDeg, m1.distM * 100.f, m1.latM * 100.f, m1.axisDeg, a[0], a[1], (int)lensGate.active); } }
        const bool was = lensGate.active; lensGate.Update(minD, box);
        if (lensGate.active != was) { static int n = 0; if (n++ < 40) MevrGameLog("[sniper-scope] линза %s: глаз до окуляра %.1f см, alpha L=%.2f R=%.2f", lensGate.active ? "включена" : "выключена", minD * 100.f, a[0], a[1]); }
        if (!lensGate.active) return;
        lensEye = mevr::ScopePickEye(a, -1);
        if (lensEye < 0) return;
        lensAlpha[lensEye] = a[lensEye];
        const mevr::EyeFrame lf = mevr::ScopeEyeFrameUp(cp, bar, mevr::Vec3{sv.up[0], sv.up[1], sv.up[2]});
        lensHalfFovDeg = mevr_game::g_scopeTune.halfFov.load();
        mevr::BuildEyeClip(c0, cam, lf, mevr::ScopeFov(lensHalfFovDeg, 1.f), lensMat);
        lensCenter = oc; lensRight = lf.right; lensUp = lf.up;
        lensActive = true;
    }
    void ReleaseLens() { if (lensSurf) { lensSurf->Release(); lensSurf = nullptr; } if (lensTex) { lensTex->Release(); lensTex = nullptr; } if (lensZ) { lensZ->Release(); lensZ = nullptr; } lensDirty = false; lensFail = false; }
    bool EnsureLens(IDirect3DDevice9* d) {
        if (lensTex && lensSurf && lensZ) return true;
        ReleaseLens();
        if (FAILED(d->CreateTexture(kLensRT, kLensRT, 1, D3DUSAGE_RENDERTARGET, D3DFMT_A8R8G8B8, D3DPOOL_DEFAULT, &lensTex, nullptr)) || FAILED(lensTex->GetSurfaceLevel(0, &lensSurf)) ||
            FAILED(d->CreateDepthStencilSurface(kLensRT, kLensRT, D3DFMT_D24S8, D3DMULTISAMPLE_NONE, 0, TRUE, &lensZ, nullptr))) {
            ReleaseLens(); lensFail = true; MevrGameLog("[sniper-scope] текстура линзы %ux%u не создана, линза отключена", kLensRT, kLensRT); return false;
        }
        MevrGameLog("[sniper-scope] текстура линзы %ux%u создана", kLensRT, kLensRT);
        return true;
    }
    // Один draw сцены в текстуру линзы (вызов из Dup, inDup уже true). Состояние устройства восстанавливается полностью.
    template <class F>
    void LensPass(IDirect3DDevice9* d, F&& issue) {
        if (!lensActive || lensFail || !EnsureLens(d)) return;
        IDirect3DSurface9 *rt = nullptr, *zs = nullptr;
        if (FAILED(d->GetRenderTarget(0, &rt)) || !rt) return;
        d->GetDepthStencilSurface(&zs);
        D3DVIEWPORT9 was{}; d->GetViewport(&was);
        DWORD sci = 0, cw = 0; d->GetRenderState(D3DRS_SCISSORTESTENABLE, &sci); d->GetRenderState(D3DRS_COLORWRITEENABLE, &cw);
        d->SetRenderTarget(0, lensSurf); d->SetDepthStencilSurface(lensZ);
        D3DVIEWPORT9 vp{0, 0, kLensRT, kLensRT, 0.f, 1.f}; d->SetViewport(&vp);
        d->SetRenderState(D3DRS_SCISSORTESTENABLE, FALSE);
        if (!lensDirty) { d->SetRenderState(D3DRS_COLORWRITEENABLE, 0xF); d->Clear(0, nullptr, D3DCLEAR_TARGET | D3DCLEAR_ZBUFFER | D3DCLEAR_STENCIL, 0xFF000000, 1.f, 0); lensDirty = true; }
        d->SetRenderState(D3DRS_COLORWRITEENABLE, cw);
        setvsf(d, 0, lensMat, 4);
        issue();
        setvsf(d, 0, c0, 4);
        d->SetRenderTarget(0, rt); d->SetDepthStencilSurface(zs); d->SetViewport(&was);
        d->SetRenderState(D3DRS_SCISSORTESTENABLE, sci);
        rt->Release(); if (zs) zs->Release();
        { static int n = 0; static ULONGLONG t0 = 0; ++lensDraws; const ULONGLONG nw = GetTickCount64(); if (nw - t0 > 1000 && n < 30) { t0 = nw; ++n; MevrGameLog("[sniper-scope] кадр линзы: draw за секунду=%u глаз=%d alpha=%.2f", lensDraws, lensEye, lensEye >= 0 ? lensAlpha[lensEye] : 0.f); lensDraws = 0; } }
    }
    unsigned lensDraws = 0;
    template <class F>
    HRESULT Dup(IDirect3DDevice9* d, F&& issue) {
        D3DVIEWPORT9 was{};
        if (FAILED(d->GetViewport(&was))) return issue();
        {   // Opt-in witness: confirm UE's actual scene target and viewport, not only CreateDevice.
            static const bool renderProbe = [] { char b[48]{}; return GetEnvironmentVariableA("MEVR_RENDER_MODE",b,sizeof b)>0; }();
            static unsigned renderProbeCount=0;
            if (renderProbe && renderProbeCount<3) {
                IDirect3DSurface9* rt=nullptr; D3DSURFACE_DESC desc{};
                const bool valid=SUCCEEDED(d->GetRenderTarget(0,&rt)) && rt && SUCCEEDED(rt->GetDesc(&desc));
                MevrGameLog("[render-mode] scene viewport=%lux%lu+%lu+%lu rt=%lux%lu valid=%d scene=%ux%u",
                    (unsigned long)was.Width,(unsigned long)was.Height,(unsigned long)was.X,(unsigned long)was.Y,
                    (unsigned long)desc.Width,(unsigned long)desc.Height,(int)valid,sceneW,sceneH);
                if(rt)rt->Release(); ++renderProbeCount;
            }
        }
        inDup = true;
        HRESULT hr = D3D_OK;
        static const bool psFixOn = [] { char b[8]; return !(GetEnvironmentVariableA("MEVR_PSFIX", b, 8) && b[0] == '0'); }();   // MEVR_PSFIX=0 — отключить подмену PS-констант (для сравнения)
        const bool fixPs = psFixOn && setpsf && (psScreen || psShadow);
        // Декали (гипотеза 23.10, см. WORKLOG): scissor игры лежит в координатах всего SBS-кадра по игровой камере, а дубли рисуют глаза в своих половинах —
        // декаль видна только в том глазу, чья половина пересекает её scissor. MEVR_SCISSOR=probe — только счётчики; =fix — на время дубля scissor выключен (панель ограничивает viewport).
        static const int scMode = [] { char b[16]; if (GetEnvironmentVariableA("MEVR_SCISSOR", b, sizeof b) == 0) return 2; if (b[0] == '0') return 0; return b[0] == 'p' ? 1 : 2; }();   // 30.11: по умолчанию fix (scissor декали лежит в координатах игровой камеры и режет дубль второго глаза, 139 декальных draw в трассах 24.11 все с sc=1); MEVR_SCISSOR=0 — выкл., =probe — только счётчики
        DWORD scOn = 0;
        if (scMode) { d->GetRenderState(D3DRS_SCISSORTESTENABLE, &scOn); ++scissorDraws; if (scOn) { ++scissorOn; if (scMode == 2) d->SetRenderState(D3DRS_SCISSORTESTENABLE, FALSE); } }
        mevr::DupPanel pn[3]; const int np = mevr::PlanDupPanels({(int)was.X, (int)was.Y, (int)was.Width, (int)was.Height}, SpecFrame(), specValid, pn);
        for (int i = 0; i < np; ++i) {
            const int e = pn[i].view;   // 0/1 — глаза, 2 — спектатор
            D3DVIEWPORT9 vp = was;
            vp.X = (DWORD)pn[i].r.x; vp.Y = (DWORD)pn[i].r.y; vp.Width = (DWORD)pn[i].r.w; vp.Height = (DWORD)pn[i].r.h;
            d->SetViewport(&vp);
            setvsf(d, 0, ViewMat(e), 4);
            if (fixPs) EyePsConstants(d, e);
            HRESULT r = issue();
            if (FAILED(r)) { hr = r; static int nf = 0; if (nf++ < 20) MevrGameLog("[dup] draw глаза %d отклонён hr=%08lx vp=%lux%lu+%lu", e, (unsigned long)r, (unsigned long)vp.Width, (unsigned long)vp.Height, (unsigned long)vp.X); }
        }
        d->SetViewport(&was);
        if (scMode == 2 && scOn) d->SetRenderState(D3DRS_SCISSORTESTENABLE, TRUE);
        setvsf(d, 0, c0, 4);
        if (fixPs) { if (psScreen) setpsf(d, 1, psc[1], 1); if (psShadow) setpsf(d, 10, psc[10], 8); }
        if (lensActive) LensPass(d, issue);
        inDup = false;
        if (np == 1) ++frameSpecDraws;
        ++dupDraws; ++frameDup;
        if (diagActive) ++diagSceneDraws;   // [diag-black] дубли сцены (vsScene, z вкл) в окне диагностики
        return hr;
    }
};
}  // namespace mevr_game
