// mevr_host (x64): OpenXR/Link <-> игра (x86) через shared memory и legacy shared D3D9Ex текстуры.
//  - создаёт блоки Local\mevr_views_v5 (хост пишет: позы глаз/головы/рук, стики) и читает Local\mevr_frame_v5 (игра пишет: кадр по глазам)
//  - каждый кадр XR: WaitFrame -> LocateViews -> публикует запрос позы -> показывает последний готовый кадр игры с теми позами, с которыми он отрисован
// Запуск: mevr_host.exe [--seconds N] [--runtime path\oculus_openxr_64.json] [--no-layer]
#define XR_USE_GRAPHICS_API_D3D11
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "vpad.hpp"
#include <d3d11.h>
#include <dxgi1_4.h>
#include <windows.h>
#include <mmsystem.h>   // timeBeginPeriod: гранулярность Sleep(1) для --sim-fps
#include <bcrypt.h>
#include <wrl/client.h>
#include <openxr/openxr.h>
#include <openxr/openxr_platform.h>
#include <chrono>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <map>
#include <limits>
#include <string>
#include <vector>
#include "../core/armswing.hpp"
#include "../core/gesture_bridge.hpp"
#include "../core/gesture_sample_clock.hpp"
#include "../core/xr_pose_time.hpp"
#include "../core/body_turn.hpp"
#include "../core/crouch_detect.hpp"
#include "../core/cine_skip.hpp"
#include "../core/head_relative.hpp"
#include "../core/logger.hpp"
#include "../core/shm_protocol.hpp"
#include "../core/frame_resource_lifecycle.hpp"
#include "../core/xr_resolution.hpp"
#include "../core/haptic_delivery.hpp"
#include "../core/pose_tracking.hpp"
#include "hands_overlay.hpp"
#include "../src/shared/skate/board_pose.hpp"
#include "menu_host.hpp"
#include "../core/nav_arrow.hpp"
#include "../core/input_map.hpp"
#include "flat_pointer.hpp"
#include "session_recorder.hpp"
#include "replay_input.hpp"
#include "../core/raw_jump_probe.hpp"
#include "../core/autoplay_route.hpp"
#include "../core/autoplay_route_protocol.hpp"
#include "../core/autoplay_walk_to_cp106.hpp"
#include "../core/autoplay_gap126.hpp"
#include "../core/log_mark.hpp"
using Microsoft::WRL::ComPtr;
using namespace mevr;

namespace {
// ---------- время и лог ----------
uint64_t NowMs() {
    static LARGE_INTEGER f = [] { LARGE_INTEGER x; QueryPerformanceFrequency(&x); return x; }();
    LARGE_INTEGER c; QueryPerformanceCounter(&c);
    return (uint64_t)(c.QuadPart * 1000 / f.QuadPart);
}
struct FileSink : LogSink {
    FILE* f = nullptr; uint64_t size = 0; std::wstring path;
    void Open(const wchar_t* name) {
        wchar_t base[MAX_PATH]; DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", base, MAX_PATH);
        std::wstring dir = (n ? std::wstring(base) : std::wstring(L".")) + L"\\MeVR";
        CreateDirectoryW(dir.c_str(), nullptr);
        path = dir + L"\\" + name;
        _wfopen_s(&f, path.c_str(), L"ab");
        if (f) { fseek(f, 0, SEEK_END); size = (uint64_t)ftell(f); }
    }
    void Append(const std::string& l) override { if (f) { fwrite(l.data(), 1, l.size(), f); fflush(f); size += l.size(); } fputs(l.c_str(), stdout); }
    uint64_t Size() override { return size; }
    void RotateToBackup() override {
        if (f) fclose(f);
        std::wstring bak = path + L".1"; DeleteFileW(bak.c_str()); MoveFileW(path.c_str(), bak.c_str());
        _wfopen_s(&f, path.c_str(), L"ab"); size = 0;
    }
} g_sink;
Logger* g_log; uint64_t g_t0;
void Log(LogLevel lv, const char* fmt, ...) {
    char b[1024]; va_list ap; va_start(ap, fmt); vsnprintf(b, sizeof b, fmt, ap); va_end(ap);
    g_log->Write(lv, NowMs() - g_t0, b);
}
#define LOGI(...) Log(LogLevel::Info, __VA_ARGS__)
#define LOGW(...) Log(LogLevel::Warn, __VA_ARGS__)
#define LOGE(...) Log(LogLevel::Error, __VA_ARGS__)

// ---------- общая память ----------
template <class T>
SeqBlock<T>* MapBlock(const char* name, HANDLE* hOut) {
    HANDLE h = CreateFileMappingA(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0, (DWORD)sizeof(SeqBlock<T>), name);
    if (!h) return nullptr;
    *hOut = h;
    return (SeqBlock<T>*)MapViewOfFile(h, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(SeqBlock<T>));
}
SeqBlock<AutoplayRouteObservation>* MapRouteObservation(HANDLE* hOut) {
    SetLastError(ERROR_SUCCESS);
    HANDLE h=CreateFileMappingA(INVALID_HANDLE_VALUE,nullptr,PAGE_READWRITE,0,(DWORD)sizeof(SeqBlock<AutoplayRouteObservation>),kAutoplayRouteMapping);
    if(!h)return nullptr;
    const bool created=GetLastError()!=ERROR_ALREADY_EXISTS;
    *hOut=h;
    auto* b=(SeqBlock<AutoplayRouteObservation>*)MapViewOfFile(h,FILE_MAP_ALL_ACCESS,0,0,sizeof(SeqBlock<AutoplayRouteObservation>));
    if(b&&created)Init(b);
    return b;
}

#define XR_OK(x) do { XrResult _r = (x); if (XR_FAILED(_r)) { LOGE("%s failed: %d (line %d)", #x, (int)_r, __LINE__); return false; } } while (0)

Pose ToPose(const XrPosef& p) { return {{p.position.x, p.position.y, p.position.z}, {p.orientation.x, p.orientation.y, p.orientation.z, p.orientation.w}}; }
XrPosef ToXr(const Pose& p) { XrPosef x; x.position = {p.p.x, p.p.y, p.p.z}; x.orientation = {p.q.x, p.q.y, p.q.z, p.q.w}; return x; }

struct App {
    XrInstance inst = XR_NULL_HANDLE; XrSystemId sys = 0; XrSession ses = XR_NULL_HANDLE; XrSpace space = XR_NULL_HANDLE, viewSpace = XR_NULL_HANDLE;
    bool stage = false;
    bool extQpcTime = false;   // 08.12 (3): XR_KHR_win32_convert_performance_counter_time — «сейчас» в XrTime для PickXrPoseTime
    XrResult (XRAPI_PTR* qpcToTime)(XrInstance, const LARGE_INTEGER*, XrTime*) = nullptr;
    bool extBdController = false;   // XR_BD_controller_interaction объявлен runtime и включён -> профиль pico4_controller
    HapticReceiver hapticReceiver; HapticAck hapticAck{}; uint64_t hapticEpoch=0,lastHapticEpoch=0;
    uint32_t activeHapticMask=0; uint64_t hapticApplyFailures=0,hapticStopFailures=0;
    ComPtr<ID3D11Device> dev; ComPtr<ID3D11DeviceContext> ctx; mevr::HandsOverlay hands; bool handsOn = true;
    mevr::MenuOverlay menuOv; mevr::MenuController mc; bool menuReady = false;
    void ApplyHandCfg() {   // положение/поворот кисти из меню (вкладка «VR»): см и градусы
        static const char* po[3] = {"host.hand_px", "host.hand_py", "host.hand_pz"}; static const char* ro[3] = {"host.hand_rx", "host.hand_ry", "host.hand_rz"};
        for (int i = 0; i < 3; ++i) { hands.off[i] = (float)mc.HostValue(po[i], 0) * 0.01f; hands.rot[i] = (float)mc.HostValue(ro[i], 0) * 0.017453293f; }
    }
    XrSwapchain sc[2] = {}; std::vector<XrSwapchainImageD3D11KHR> imgs[2];
    uint32_t W = 0, H = 0; int64_t fmt = 0;
    // действия
    XrActionSet aset = XR_NULL_HANDLE;
    XrAction aHaptic = XR_NULL_HANDLE;   // вибрация (OUTPUT, обе руки)
    XrAction aMove = XR_NULL_HANDLE, aTurn = XR_NULL_HANDLE, aA = XR_NULL_HANDLE, aB = XR_NULL_HANDLE, aX = XR_NULL_HANDLE, aY = XR_NULL_HANDLE, aMenu = XR_NULL_HANDLE,
             aLClick = XR_NULL_HANDLE, aRClick = XR_NULL_HANDLE, aTrig = XR_NULL_HANDLE, aTrigTouch = XR_NULL_HANDLE, aGrip = XR_NULL_HANDLE, aPose = XR_NULL_HANDLE, aAim = XR_NULL_HANDLE;
    XrPath hand[2] = {};
    XrSpace handSpace[2] = {}, aimSpace[2] = {};
    // шм
    SeqBlock<ViewsPayload>* views = nullptr; SeqBlock<FrameMeta>* frame = nullptr; SeqBlock<AutoplayRouteObservation>* routeObs = nullptr;
    std::map<uint32_t, ComPtr<ID3D11Texture2D>> shared;   // кэш открытых legacy handles
};

XrPath P(App& a, const char* s) { XrPath p; xrStringToPath(a.inst, s, &p); return p; }

bool CreateAction(App& a, XrAction* out, const char* name, XrActionType t, bool subaction) {
    XrActionCreateInfo ai{XR_TYPE_ACTION_CREATE_INFO};
    ai.actionType = t; strcpy_s(ai.actionName, name); strcpy_s(ai.localizedActionName, name);
    if (subaction) { ai.countSubactionPaths = 2; ai.subactionPaths = a.hand; }
    XR_OK(xrCreateAction(a.aset, &ai, out));
    return true;
}

// Вибрация по команде игры (FrameMeta.haptic): новая seq -> один xrApplyHapticFeedback на выбранные руки; сила и вкл/выкл — меню «host.haptics / host.haptic_amp»
// Private v5: source epoch is negotiated through Views; no time/PID fallback.
bool NewHapticEpoch(App& a) {
    uint64_t next=a.lastHapticEpoch;
    if(!next){
        for(int attempt=0;attempt<4&&!next;++attempt)
            if(BCryptGenRandom(nullptr,reinterpret_cast<PUCHAR>(&next),sizeof(next),BCRYPT_USE_SYSTEM_PREFERRED_RNG)<0){next=0;break;}
    } else if(next!=(std::numeric_limits<uint64_t>::max)()) ++next;
    else next=0;
    a.hapticEpoch=next;if(next)a.lastHapticEpoch=next;
    a.hapticReceiver.Begin(next);a.hapticAck={next,0};
    if(!next)LOGE("haptics disabled: cannot create a new session epoch");
    return next!=0;
}

void PumpHaptics(App& a,const HapticPacket& packet,uint64_t now,bool focused) {
    const double setting=a.mc.HostValue("host.haptics",1),percent=a.mc.HostValue("host.haptic_amp",150);
    const float gain=std::isfinite(percent)?static_cast<float>(std::clamp(percent,0.0,250.0)*.01):0.f;
    const bool enabled=a.ses&&a.aHaptic&&std::isfinite(setting)&&setting>=.5&&gain>0;
    if((!focused||!enabled)&&a.activeHapticMask){
        for(int hand=0;hand<2;++hand)if(a.activeHapticMask&(1u<<hand)){
            XrHapticActionInfo info{XR_TYPE_HAPTIC_ACTION_INFO};info.action=a.aHaptic;info.subactionPath=a.hand[hand];
            const XrResult result=xrStopHapticFeedback(a.ses,&info);
            if(XR_FAILED(result)){++a.hapticStopFailures;LOGW("xrStopHapticFeedback hand=%d result=%d",hand,(int)result);}
        }
        a.activeHapticMask=0; // One attempt per transition; failures are explicit, no unbounded retries.
    }
    a.hapticReceiver.Begin(a.hapticEpoch);
    const auto event=a.hapticReceiver.Consume(packet,now,focused,enabled);a.hapticAck=event.ack;
    if(event.decision!=HapticDecision::Play)return;
    const auto& h=event.command;
    const float amplitude=std::clamp(h.amp*gain,0.f,1.f);if(amplitude<=0)return;
    for(int hand=0;hand<2;++hand)if(h.mask&(1u<<hand)){
        XrHapticVibration pulse{XR_TYPE_HAPTIC_VIBRATION};pulse.amplitude=amplitude;pulse.frequency=XR_FREQUENCY_UNSPECIFIED;
        pulse.duration=static_cast<XrDuration>(std::clamp(h.ms,10.f,500.f)*1.0e6f);
        XrHapticActionInfo info{XR_TYPE_HAPTIC_ACTION_INFO};info.action=a.aHaptic;info.subactionPath=a.hand[hand];
        const XrResult result=xrApplyHapticFeedback(a.ses,&info,reinterpret_cast<const XrHapticBaseHeader*>(&pulse));
        if(XR_SUCCEEDED(result))a.activeHapticMask|=1u<<hand;
        else {++a.hapticApplyFailures;LOGW("xrApplyHapticFeedback hand=%d result=%d",hand,(int)result);}
    }
}

bool InitActions(App& a) {
    a.hand[0] = P(a, "/user/hand/left"); a.hand[1] = P(a, "/user/hand/right");
    XrActionSetCreateInfo si{XR_TYPE_ACTION_SET_CREATE_INFO}; strcpy_s(si.actionSetName, "mevr"); strcpy_s(si.localizedActionSetName, "MeVR");
    XR_OK(xrCreateActionSet(a.inst, &si, &a.aset));
    if (!CreateAction(a, &a.aMove, "move", XR_ACTION_TYPE_VECTOR2F_INPUT, false)) return false;
    if (!CreateAction(a, &a.aTurn, "turn", XR_ACTION_TYPE_VECTOR2F_INPUT, false)) return false;
    if (!CreateAction(a, &a.aA, "btn_a", XR_ACTION_TYPE_BOOLEAN_INPUT, false)) return false;
    if (!CreateAction(a, &a.aB, "btn_b", XR_ACTION_TYPE_BOOLEAN_INPUT, false)) return false;
    if (!CreateAction(a, &a.aX, "btn_x", XR_ACTION_TYPE_BOOLEAN_INPUT, false)) return false;
    if (!CreateAction(a, &a.aY, "btn_y", XR_ACTION_TYPE_BOOLEAN_INPUT, false)) return false;
    if (!CreateAction(a, &a.aMenu, "btn_menu", XR_ACTION_TYPE_BOOLEAN_INPUT, false)) return false;   // 27.11: кнопка меню левого контроллера; зажатие открывает наше VR-меню (бит 2048)
    if (!CreateAction(a, &a.aLClick, "stick_l_click", XR_ACTION_TYPE_BOOLEAN_INPUT, false)) return false;
    if (!CreateAction(a, &a.aRClick, "stick_r_click", XR_ACTION_TYPE_BOOLEAN_INPUT, false)) return false;
    if (!CreateAction(a, &a.aTrig, "trigger", XR_ACTION_TYPE_FLOAT_INPUT, true)) return false;
    if (!CreateAction(a, &a.aTrigTouch, "trigger_touch", XR_ACTION_TYPE_BOOLEAN_INPUT, true)) return false;   // капацитивный сенсор триггера: палец на спуске
    if (!CreateAction(a, &a.aGrip, "squeeze", XR_ACTION_TYPE_FLOAT_INPUT, true)) return false;
    if (!CreateAction(a, &a.aHaptic, "haptic", XR_ACTION_TYPE_VIBRATION_OUTPUT, true)) return false;
    if (!CreateAction(a, &a.aPose, "hand_pose", XR_ACTION_TYPE_POSE_INPUT, true)) return false;
    if (!CreateAction(a, &a.aAim, "hand_aim", XR_ACTION_TYPE_POSE_INPUT, true)) return false;
    // Suggested bindings: каждый профиль — отдельный вызов; ошибка одного профиля логируется и не мешает остальным и запуску.
    // В профиль включать только пути, которые он объявляет в спецификации: один лишний путь -> XR_ERROR_PATH_UNSUPPORTED на весь профиль.
    std::vector<XrActionSuggestedBinding> b;
    auto add = [&](XrAction act, const char* path) { b.push_back({act, P(a, path)}); };
    int suggestedOk = 0;
    auto suggest = [&](const char* profile) {
        XrInteractionProfileSuggestedBinding sb{XR_TYPE_INTERACTION_PROFILE_SUGGESTED_BINDING};
        sb.interactionProfile = P(a, profile);
        sb.suggestedBindings = b.data(); sb.countSuggestedBindings = (uint32_t)b.size();
        const XrResult r = xrSuggestInteractionProfileBindings(a.inst, &sb);
        if (XR_SUCCEEDED(r)) { ++suggestedOk; LOGI("bindings %s: %u путей", profile, sb.countSuggestedBindings); }
        else LOGW("bindings %s отклонены: %d (профиль пропущен)", profile, (int)r);
        b.clear();
    };
    auto addPoses = [&]() {   // позы и вибрация есть во всех профилях ниже
        add(a.aHaptic, "/user/hand/left/output/haptic"); add(a.aHaptic, "/user/hand/right/output/haptic");
        add(a.aPose, "/user/hand/left/input/grip/pose"); add(a.aPose, "/user/hand/right/input/grip/pose");
        add(a.aAim, "/user/hand/left/input/aim/pose"); add(a.aAim, "/user/hand/right/input/aim/pose");
    };
    // Oculus Touch (Quest через Link/SteamVR) — эталонная раскладка, без изменений.
    add(a.aMove, "/user/hand/left/input/thumbstick"); add(a.aTurn, "/user/hand/right/input/thumbstick");
    add(a.aA, "/user/hand/right/input/a/click"); add(a.aB, "/user/hand/right/input/b/click");
    add(a.aX, "/user/hand/left/input/x/click"); add(a.aY, "/user/hand/left/input/y/click"); add(a.aMenu, "/user/hand/left/input/menu/click");
    add(a.aLClick, "/user/hand/left/input/thumbstick/click"); add(a.aRClick, "/user/hand/right/input/thumbstick/click");
    add(a.aTrig, "/user/hand/left/input/trigger/value"); add(a.aTrig, "/user/hand/right/input/trigger/value");
    add(a.aTrigTouch, "/user/hand/left/input/trigger/touch"); add(a.aTrigTouch, "/user/hand/right/input/trigger/touch");
    add(a.aGrip, "/user/hand/left/input/squeeze/value"); add(a.aGrip, "/user/hand/right/input/squeeze/value");
    addPoses();
    suggest("/interaction_profiles/oculus/touch_controller");
    // Valve Index: a/b на обеих руках -> правые a/b = A/B, левые a/b = X/Y. Потерь нет (squeeze/value — аналоговый хват).
    add(a.aMove, "/user/hand/left/input/thumbstick"); add(a.aTurn, "/user/hand/right/input/thumbstick");
    add(a.aA, "/user/hand/right/input/a/click"); add(a.aB, "/user/hand/right/input/b/click");
    add(a.aX, "/user/hand/left/input/a/click"); add(a.aY, "/user/hand/left/input/b/click");
    add(a.aLClick, "/user/hand/left/input/thumbstick/click"); add(a.aRClick, "/user/hand/right/input/thumbstick/click");
    add(a.aTrig, "/user/hand/left/input/trigger/value"); add(a.aTrig, "/user/hand/right/input/trigger/value");
    add(a.aTrigTouch, "/user/hand/left/input/trigger/touch"); add(a.aTrigTouch, "/user/hand/right/input/trigger/touch");
    add(a.aGrip, "/user/hand/left/input/squeeze/value"); add(a.aGrip, "/user/hand/right/input/squeeze/value");
    addPoses();
    suggest("/interaction_profiles/valve/index_controller");
    // HTC Vive (wand): стик -> trackpad, клик стика -> trackpad/click, хват -> squeeze/click (цифровой 0/1),
    // левый menu -> Y (VR-меню), правый menu -> B. ПОТЕРЯНО: A (слоумо), X, trigger/touch, аналоговый хват.
    add(a.aMove, "/user/hand/left/input/trackpad"); add(a.aTurn, "/user/hand/right/input/trackpad");
    add(a.aY, "/user/hand/left/input/menu/click"); add(a.aMenu, "/user/hand/left/input/menu/click"); add(a.aB, "/user/hand/right/input/menu/click");
    add(a.aLClick, "/user/hand/left/input/trackpad/click"); add(a.aRClick, "/user/hand/right/input/trackpad/click");
    add(a.aTrig, "/user/hand/left/input/trigger/value"); add(a.aTrig, "/user/hand/right/input/trigger/value");
    add(a.aGrip, "/user/hand/left/input/squeeze/click"); add(a.aGrip, "/user/hand/right/input/squeeze/click");
    addPoses();
    suggest("/interaction_profiles/htc/vive_controller");
    // WMR: стик -> thumbstick, левый menu -> Y, правый menu -> B, клик тачпада: правый -> A, левый -> X.
    // ПОТЕРЯНО: trigger/touch, аналоговый хват (squeeze/click — цифровой 0/1).
    add(a.aMove, "/user/hand/left/input/thumbstick"); add(a.aTurn, "/user/hand/right/input/thumbstick");
    add(a.aA, "/user/hand/right/input/trackpad/click"); add(a.aB, "/user/hand/right/input/menu/click");
    add(a.aX, "/user/hand/left/input/trackpad/click"); add(a.aY, "/user/hand/left/input/menu/click"); add(a.aMenu, "/user/hand/left/input/menu/click");
    add(a.aLClick, "/user/hand/left/input/thumbstick/click"); add(a.aRClick, "/user/hand/right/input/thumbstick/click");
    add(a.aTrig, "/user/hand/left/input/trigger/value"); add(a.aTrig, "/user/hand/right/input/trigger/value");
    add(a.aGrip, "/user/hand/left/input/squeeze/click"); add(a.aGrip, "/user/hand/right/input/squeeze/click");
    addPoses();
    suggest("/interaction_profiles/microsoft/motion_controller");
    // Pico 4 (XR_BD_controller_interaction): раскладка как у Touch, потерь нет. Только если расширение включено.
    if (a.extBdController) {
        add(a.aMove, "/user/hand/left/input/thumbstick"); add(a.aTurn, "/user/hand/right/input/thumbstick");
        add(a.aA, "/user/hand/right/input/a/click"); add(a.aB, "/user/hand/right/input/b/click");
        add(a.aX, "/user/hand/left/input/x/click"); add(a.aY, "/user/hand/left/input/y/click"); add(a.aMenu, "/user/hand/left/input/menu/click");
        add(a.aLClick, "/user/hand/left/input/thumbstick/click"); add(a.aRClick, "/user/hand/right/input/thumbstick/click");
        add(a.aTrig, "/user/hand/left/input/trigger/value"); add(a.aTrig, "/user/hand/right/input/trigger/value");
        add(a.aTrigTouch, "/user/hand/left/input/trigger/touch"); add(a.aTrigTouch, "/user/hand/right/input/trigger/touch");
        add(a.aGrip, "/user/hand/left/input/squeeze/value"); add(a.aGrip, "/user/hand/right/input/squeeze/value");
        addPoses();
        suggest("/interaction_profiles/bytedance/pico4_controller");
    } else LOGI("bindings pico4_controller: XR_BD_controller_interaction не объявлен runtime, профиль пропущен");
    // KHR simple — запасной: select -> триггер, левый menu -> Y (VR-меню), правый menu -> B.
    // ПОТЕРЯНО: стики (движение/поворот), хват, A, X, клики стиков, trigger/touch — игра практически неуправляема, только меню и позы.
    add(a.aTrig, "/user/hand/left/input/select/click"); add(a.aTrig, "/user/hand/right/input/select/click");
    add(a.aY, "/user/hand/left/input/menu/click"); add(a.aMenu, "/user/hand/left/input/menu/click"); add(a.aB, "/user/hand/right/input/menu/click");
    addPoses();
    suggest("/interaction_profiles/khr/simple_controller");
    if (!suggestedOk) LOGE("ни один interaction profile не принят runtime: контроллеры работать не будут");
    XrSessionActionSetsAttachInfo ai{XR_TYPE_SESSION_ACTION_SETS_ATTACH_INFO}; ai.countActionSets = 1; ai.actionSets = &a.aset;
    XR_OK(xrAttachSessionActionSets(a.ses, &ai));
    for (int h = 0; h < 2; ++h) {
        XrActionSpaceCreateInfo sp{XR_TYPE_ACTION_SPACE_CREATE_INFO}; sp.action = a.aPose; sp.subactionPath = a.hand[h]; sp.poseInActionSpace.orientation.w = 1;
        XR_OK(xrCreateActionSpace(a.ses, &sp, &a.handSpace[h]));
        sp.action = a.aAim; XR_OK(xrCreateActionSpace(a.ses, &sp, &a.aimSpace[h]));
    }
    return true;
}

bool InitXr(App& a, const std::string& runtime_json) {
    if (!runtime_json.empty()) SetEnvironmentVariableA("XR_RUNTIME_JSON", runtime_json.c_str());
    // 28.11 (бета): раньше при установленном Oculus runtime выбирался принудительно, в обход ActiveRuntime системы,
    // и на Steam Link / SteamVR / VDXR хост уходил в Meta runtime. Теперь — активный runtime системы (реестр Khronos);
    // переопределение только явно: --runtime или XR_RUNTIME_JSON. Фактический runtime пишется в лог ниже ("OpenXR runtime: ...").
    XrInstanceCreateInfo ci{XR_TYPE_INSTANCE_CREATE_INFO};
    strcpy_s(ci.applicationInfo.applicationName, "MeVR"); strcpy_s(ci.applicationInfo.engineName, "mevr");
    ci.applicationInfo.applicationVersion = 1; ci.applicationInfo.engineVersion = 1; ci.applicationInfo.apiVersion = XR_CURRENT_API_VERSION;
    {   // необязательные расширения: включать только объявленные runtime, иначе xrCreateInstance упадёт
        uint32_t n = 0; std::vector<XrExtensionProperties> props;
        if (XR_SUCCEEDED(xrEnumerateInstanceExtensionProperties(nullptr, 0, &n, nullptr)) && n) {
            props.resize(n, {XR_TYPE_EXTENSION_PROPERTIES});
            if (XR_FAILED(xrEnumerateInstanceExtensionProperties(nullptr, n, &n, props.data()))) props.clear();
        }
        for (const auto& p : props) if (!strcmp(p.extensionName, "XR_BD_controller_interaction")) a.extBdController = true;
        for (const auto& p : props) if (!strcmp(p.extensionName, "XR_KHR_win32_convert_performance_counter_time")) a.extQpcTime = true;
        LOGI("XR_BD_controller_interaction: %s", a.extBdController ? "есть, включаем" : "нет");
    }
    std::vector<const char*> ext = {"XR_KHR_D3D11_enable"};
    if (a.extQpcTime) ext.push_back("XR_KHR_win32_convert_performance_counter_time");
    if (a.extBdController) ext.push_back("XR_BD_controller_interaction");   // последним: повтор без него — просто count-1
    ci.enabledExtensionCount = (uint32_t)ext.size(); ci.enabledExtensionNames = ext.data();
    if (a.extBdController) {
        const XrResult r = xrCreateInstance(&ci, &a.inst);
        if (XR_FAILED(r)) { LOGW("xrCreateInstance с XR_BD_controller_interaction = %d, повтор без него", (int)r); a.extBdController = false; ci.enabledExtensionCount = (uint32_t)ext.size() - 1; a.inst = XR_NULL_HANDLE; }
    }
    if (!a.inst) {
        // 28.11: SteamVR (Steam Link) отвечает -4 XR_ERROR_API_VERSION_UNSUPPORTED на 1.1 — повтор с OpenXR 1.0 (хост 1.1-функций не использует).
        XrResult r = xrCreateInstance(&ci, &a.inst);
        if (r == XR_ERROR_API_VERSION_UNSUPPORTED) {
#ifdef XR_API_VERSION_1_0
            ci.applicationInfo.apiVersion = XR_API_VERSION_1_0;
#else
            ci.applicationInfo.apiVersion = XR_MAKE_VERSION(1, 0, 0);
#endif
            LOGW("runtime не поддерживает OpenXR 1.1 — повтор с OpenXR 1.0");
            a.inst = XR_NULL_HANDLE; r = xrCreateInstance(&ci, &a.inst);
        }
        XR_OK(r);
    }
    LOGI("OpenXR API запрошен: %u.%u", XR_VERSION_MAJOR(ci.applicationInfo.apiVersion), XR_VERSION_MINOR(ci.applicationInfo.apiVersion));
    if (a.extQpcTime) xrGetInstanceProcAddr(a.inst, "xrConvertWin32PerformanceCounterToTimeKHR", (PFN_xrVoidFunction*)&a.qpcToTime);
    LOGI("XR_KHR_win32_convert_performance_counter_time: %s", a.qpcToTime ? "есть — позы не дальше 150 мс вперёд" : "нет — позы на время runtime");
    XrInstanceProperties ip{XR_TYPE_INSTANCE_PROPERTIES}; xrGetInstanceProperties(a.inst, &ip);
    LOGI("OpenXR runtime: %s v%u.%u.%u", ip.runtimeName, XR_VERSION_MAJOR(ip.runtimeVersion), XR_VERSION_MINOR(ip.runtimeVersion), XR_VERSION_PATCH(ip.runtimeVersion));
    XrSystemGetInfo si{XR_TYPE_SYSTEM_GET_INFO}; si.formFactor = XR_FORM_FACTOR_HEAD_MOUNTED_DISPLAY;
    XrResult r = xrGetSystem(a.inst, &si, &a.sys);
    if (XR_FAILED(r)) { LOGE("xrGetSystem=%d: шлем не найден (включите Meta Quest Link)", (int)r); return false; }
    PFN_xrGetD3D11GraphicsRequirementsKHR getReq = nullptr;
    xrGetInstanceProcAddr(a.inst, "xrGetD3D11GraphicsRequirementsKHR", (PFN_xrVoidFunction*)&getReq);
    XrGraphicsRequirementsD3D11KHR req{XR_TYPE_GRAPHICS_REQUIREMENTS_D3D11_KHR};
    XR_OK(getReq(a.inst, a.sys, &req));
    ComPtr<IDXGIFactory4> fac; CreateDXGIFactory1(IID_PPV_ARGS(&fac));
    ComPtr<IDXGIAdapter1> ad; fac->EnumAdapterByLuid(req.adapterLuid, IID_PPV_ARGS(&ad));
    if (!ad) { LOGE("адаптер по LUID не найден"); return false; }
    D3D_FEATURE_LEVEL fl[] = {D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0};
    if (FAILED(D3D11CreateDevice(ad.Get(), D3D_DRIVER_TYPE_UNKNOWN, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT, fl, 2, D3D11_SDK_VERSION, &a.dev, nullptr, &a.ctx))) { LOGE("D3D11CreateDevice"); return false; }
    { char hb[8]; a.handsOn = GetEnvironmentVariableA("MEVR_NOHANDS", hb, sizeof hb) == 0;   // MEVR_NOHANDS=1 — без отрисовки рук хостом
      a.mc.Init(); a.menuReady = a.menuOv.Init(a.dev.Get()); LOGI("VR-меню (тройное Y): %s", a.menuReady ? "готово" : "НЕ удалось создать шейдеры");
      a.ApplyHandCfg();
      if (a.handsOn) LOGI("руки поверх кадра: %s", a.hands.Init(a.dev.Get()) ? "включены" : "НЕ удалось создать шейдеры"); }
    XrGraphicsBindingD3D11KHR gb{XR_TYPE_GRAPHICS_BINDING_D3D11_KHR}; gb.device = a.dev.Get();
    XrSessionCreateInfo sci{XR_TYPE_SESSION_CREATE_INFO}; sci.next = &gb; sci.systemId = a.sys;
    XR_OK(xrCreateSession(a.inst, &sci, &a.ses));
    // пространство: STAGE (пол) если есть, иначе LOCAL
    XrReferenceSpaceCreateInfo rs{XR_TYPE_REFERENCE_SPACE_CREATE_INFO}; rs.poseInReferenceSpace.orientation.w = 1;
    rs.referenceSpaceType = XR_REFERENCE_SPACE_TYPE_STAGE;
    if (XR_SUCCEEDED(xrCreateReferenceSpace(a.ses, &rs, &a.space))) a.stage = true;
    else { rs.referenceSpaceType = XR_REFERENCE_SPACE_TYPE_LOCAL; XR_OK(xrCreateReferenceSpace(a.ses, &rs, &a.space)); }
    rs.referenceSpaceType = XR_REFERENCE_SPACE_TYPE_VIEW; XR_OK(xrCreateReferenceSpace(a.ses, &rs, &a.viewSpace));
    LOGI("reference space: %s", a.stage ? "STAGE (пол)" : "LOCAL");
    uint32_t vn = 2; XrViewConfigurationView vcv[2] = {{XR_TYPE_VIEW_CONFIGURATION_VIEW}, {XR_TYPE_VIEW_CONFIGURATION_VIEW}};
    XR_OK(xrEnumerateViewConfigurationViews(a.inst, a.sys, XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO, 2, &vn, vcv));
    if (vn != 2) { LOGE("ожидались два глаза, получено %u", vn); return false; }
    const mevr::XrExtent rec{std::max(vcv[0].recommendedImageRectWidth,vcv[1].recommendedImageRectWidth),std::max(vcv[0].recommendedImageRectHeight,vcv[1].recommendedImageRectHeight)};
    const mevr::XrExtent max{std::min(vcv[0].maxImageRectWidth,vcv[1].maxImageRectWidth),std::min(vcv[0].maxImageRectHeight,vcv[1].maxImageRectHeight)};
    const auto preferred=mevr::XrRenderExtent(rec,max);
    LOGI("рекомендуемый размер на глаз: %ux%u (общий макс %ux%u), запрошено %ux%u", rec.width,rec.height,max.width,max.height,preferred.width,preferred.height);
    uint32_t fn = 0; xrEnumerateSwapchainFormats(a.ses, 0, &fn, nullptr);
    std::vector<int64_t> fmts(fn); xrEnumerateSwapchainFormats(a.ses, fn, &fn, fmts.data());
    a.fmt = fmts.empty() ? 0 : fmts[0];
    for (auto f : fmts) if (f == DXGI_FORMAT_B8G8R8A8_UNORM_SRGB) a.fmt = f;
    LOGI("swapchain format %lld", (long long)a.fmt);
    mevr::XrExtent actual{};
    auto create=[&](int e,mevr::XrExtent s) {
        XrSwapchainCreateInfo c{XR_TYPE_SWAPCHAIN_CREATE_INFO};
        c.usageFlags = XR_SWAPCHAIN_USAGE_COLOR_ATTACHMENT_BIT | XR_SWAPCHAIN_USAGE_TRANSFER_DST_BIT | XR_SWAPCHAIN_USAGE_SAMPLED_BIT;
        c.format = a.fmt; c.sampleCount = 1; c.width = s.width; c.height = s.height; c.faceCount = 1; c.arraySize = 1; c.mipCount = 1;
        const auto result=xrCreateSwapchain(a.ses,&c,&a.sc[e]);
        if (XR_FAILED(result)) { a.sc[e]=XR_NULL_HANDLE; LOGW("swapchain глаз %d %ux%u: %d",e,s.width,s.height,(int)result); return false; }
        uint32_t n=0;
        XrResult enumerate=xrEnumerateSwapchainImages(a.sc[e],0,&n,nullptr);
        if(XR_SUCCEEDED(enumerate) && n) {
            a.imgs[e].assign(n,{XR_TYPE_SWAPCHAIN_IMAGE_D3D11_KHR});
            enumerate=xrEnumerateSwapchainImages(a.sc[e],n,&n,(XrSwapchainImageBaseHeader*)a.imgs[e].data());
        }
        if(XR_FAILED(enumerate) || !n) { LOGW("swapchain глаз %d: не удалось получить изображения (%d)",e,(int)enumerate); a.imgs[e].clear(); xrDestroySwapchain(a.sc[e]); a.sc[e]=XR_NULL_HANDLE; return false; }
        return true;
    };
    auto destroy=[&](int e) { a.imgs[e].clear(); if(a.sc[e]) { xrDestroySwapchain(a.sc[e]); a.sc[e]=XR_NULL_HANDLE; } };
    if (!mevr::CreateXrEyePair(preferred,rec,create,destroy,actual)) { LOGE("не удалось создать swapchain глаз"); return false; }
    a.W=actual.width; a.H=actual.height;
    LOGI("фактический размер swapchain на глаз: %ux%u",a.W,a.H);
    return InitActions(a);
}

ID3D11Texture2D* OpenShared(App& a, uint32_t handle) {
    if (!handle) return nullptr;
    auto it = a.shared.find(handle);
    if (it != a.shared.end()) return it->second.Get();
    ComPtr<ID3D11Texture2D> t;
    HRESULT hr = a.dev->OpenSharedResource((HANDLE)(uintptr_t)handle, IID_PPV_ARGS(&t));
    if (FAILED(hr)) { LOGE("OpenSharedResource(%08x) hr=%08lx", handle, hr); return nullptr; }
    D3D11_TEXTURE2D_DESC d; t->GetDesc(&d);
    LOGI("открыт shared %08x: %ux%u fmt=%d", handle, d.Width, d.Height, (int)d.Format);
    a.shared[handle] = t;
    return t.Get();
}

void FillInput(App& a, ViewsPayload& v, XrTime t, bool handTracked[2]) {
    handTracked[0] = handTracked[1] = false;
    XrActiveActionSet as{a.aset, XR_NULL_PATH};
    XrActionsSyncInfo si{XR_TYPE_ACTIONS_SYNC_INFO}; si.countActiveActionSets = 1; si.activeActionSets = &as;
    v.aim_valid = 0;
    // Проба 26.10: стик/грип иногда читаются нулём; считаем сбои sync и isActive=false, чтобы отличить ввод от пальца
    static unsigned probeSyncFail = 0, probeStickInactive = 0, probeGripInactive[2] = {0, 0}, probeLogged = 0; static ULONGLONG probeLast = 0;
    auto probeEvent = [&](const char* what, int h) {
        if (probeLogged < 60) { ++probeLogged; LOGW("[inputprobe] %s hand=%d (sync=%u стик=%u грип=%u/%u)", what, h, probeSyncFail, probeStickInactive, probeGripInactive[0], probeGripInactive[1]); }
        else if (GetTickCount64() - probeLast > 10000) { probeLast = GetTickCount64(); LOGW("[inputprobe] итого sync=%u стик=%u грип=%u/%u", probeSyncFail, probeStickInactive, probeGripInactive[0], probeGripInactive[1]); }
    };
    if (XR_FAILED(xrSyncActions(a.ses, &si))) { ++probeSyncFail; probeEvent("xrSyncActions не удался", -1); return; }
    auto vec2 = [&](XrAction act, float* x, float* y) {
        XrActionStateGetInfo gi{XR_TYPE_ACTION_STATE_GET_INFO}; gi.action = act; XrActionStateVector2f s{XR_TYPE_ACTION_STATE_VECTOR2F};
        const XrResult r = xrGetActionStateVector2f(a.ses, &gi, &s);
        if (act == a.aMove && (XR_FAILED(r) || !s.isActive)) { ++probeStickInactive; probeEvent("левый стик неактивен", 0); }
        if (XR_SUCCEEDED(r) && s.isActive) { *x = s.currentState.x; *y = s.currentState.y; }
    };
    auto boolean = [&](XrAction act) { XrActionStateGetInfo gi{XR_TYPE_ACTION_STATE_GET_INFO}; gi.action = act; XrActionStateBoolean s{XR_TYPE_ACTION_STATE_BOOLEAN};
        return XR_SUCCEEDED(xrGetActionStateBoolean(a.ses, &gi, &s)) && s.isActive && s.currentState; };
    auto flt = [&](XrAction act, int h) { XrActionStateGetInfo gi{XR_TYPE_ACTION_STATE_GET_INFO}; gi.action = act; gi.subactionPath = a.hand[h]; XrActionStateFloat s{XR_TYPE_ACTION_STATE_FLOAT};
        const XrResult r = xrGetActionStateFloat(a.ses, &gi, &s);
        if (act == a.aGrip && (XR_FAILED(r) || !s.isActive)) { ++probeGripInactive[h]; probeEvent("грип неактивен", h); }
        return (XR_SUCCEEDED(r) && s.isActive) ? s.currentState : 0.f; };
    vec2(a.aMove, &v.stick[0], &v.stick[1]); vec2(a.aTurn, &v.stick[2], &v.stick[3]);
    uint32_t b = 0;
    if (boolean(a.aA)) b |= 1024;   /* физический A = слоумо; бит 1 (A) — только прыжок по жесту (pv.buttons |= 1u ниже) */ if (boolean(a.aB)) b |= 2u | btn::PhysB; /* PhysB: B для стрелки nav.arrowOnB; бит 2 гасится после меню (navArrowStrip) */ if (boolean(a.aX)) b |= 4; if (boolean(a.aY)) b |= 8;
    if (boolean(a.aMenu)) b |= 2048; if (boolean(a.aLClick)) b |= 16; if (boolean(a.aRClick)) b |= 32;
    {   // MEVR_MARK=1: оба стика удержать 0.3 с — метка [mark] в логе хоста с реальным временем (по умолчанию выкл., ввод не меняет)
        static const bool markOn = GetEnvironmentVariableA("MEVR_MARK", nullptr, 0) != 0; static mevr::LogMark mark; static ULONGLONG markT = GetTickCount64();
        if (markOn) { const ULONGLONG now = GetTickCount64(); const double dt = (now - markT) / 1000.0; markT = now;
            if (mark.Update((b & 48u) == 48u, dt)) { SYSTEMTIME st; GetLocalTime(&st); LOGW("[mark] %d %02d:%02d:%02d.%03d", mark.n, st.wHour, st.wMinute, st.wSecond, st.wMilliseconds); } } }
    for (int h = 0; h < 2; ++h) {
        v.trigger[h] = flt(a.aTrig, h); v.grip[h] = flt(a.aGrip, h);
        { XrActionStateGetInfo gi{XR_TYPE_ACTION_STATE_GET_INFO}; gi.action = a.aTrigTouch; gi.subactionPath = a.hand[h]; XrActionStateBoolean ts{XR_TYPE_ACTION_STATE_BOOLEAN};
          if (XR_SUCCEEDED(xrGetActionStateBoolean(a.ses, &gi, &ts)) && ts.isActive && ts.currentState) v.flags |= h ? kViewsRightTriggerTouch : kViewsLeftTriggerTouch; else v.flags &= ~(h ? kViewsRightTriggerTouch : kViewsLeftTriggerTouch); }
        if (v.trigger[h] > 0.5f) b |= h ? 512 : 256;
        if (v.grip[h] > 0.5f) b |= h ? 128 : 64;
        XrSpaceLocation loc{XR_TYPE_SPACE_LOCATION};
        const bool handLocated = XR_SUCCEEDED(xrLocateSpace(a.handSpace[h], a.space, t, &loc));
        // Рука не должна пропадать: когда контроллеры рядом, Quest теряет оптическое слежение (бит TRACKED снимается), но поза остаётся VALID (по IMU) —
        // её и используем. Если пропал и VALID, держим последнюю позу ещё 1.5 с (27.10: руки исчезали при сближении, лог [armstate] «цель от контроллера есть=0»).
        static Pose lastHand[2]; static XrTime lastHandT[2] = {0, 0};
        const bool valid = handLocated && (loc.locationFlags & XR_SPACE_LOCATION_POSITION_VALID_BIT);
        if (valid) { v.hand[h] = ToPose(loc.pose); lastHand[h] = v.hand[h]; lastHandT[h] = t; handTracked[h] = true; }
        else if (lastHandT[h] && t - lastHandT[h] < 1500000000LL) { v.hand[h] = lastHand[h]; handTracked[h] = true; }
        else handTracked[h] = false;
        XrSpaceLocation al{XR_TYPE_SPACE_LOCATION};
        if (XR_SUCCEEDED(xrLocateSpace(a.aimSpace[h], a.space, t, &al)) && (al.locationFlags & XR_SPACE_LOCATION_ORIENTATION_VALID_BIT)) { const Pose ap = ToPose(al.pose); v.aim_dir[h] = Rotate(ap.q, Vec3{0, 0, -1}); v.aim_valid |= 1u << h; }
    }
    v.buttons = b;
    if (a.mc.HostValue("input.swapSticks", 0) > 0.5) mevr::SwapPadSticks(v.stick, v.buttons);   // 07.12 VR Settings: левша — стики местами (core/input_map.hpp)
}
}  // namespace

static bool flatPlaced = false; static XrPosef flatPose{};   // плоский экран, закреплённый в STAGE
int main(int argc, char** argv) {
    setvbuf(stdout, nullptr, _IONBF, 0);
    {   // DPI: единые физические координаты окна игры, курсора и SendInput (игра тоже включает осведомлённость). MEVR_DPI=0 отключает.
        char eb[8]; if (!(GetEnvironmentVariableA("MEVR_DPI", eb, sizeof eb) > 0 && eb[0] == '0')) {
            using SetCtx_t = BOOL(WINAPI*)(HANDLE); HMODULE u = GetModuleHandleW(L"user32.dll");
            auto f = u ? (SetCtx_t)GetProcAddress(u, "SetProcessDpiAwarenessContext") : nullptr;
            if (f) f((HANDLE)-4);
        }
    }
    for (int i = 1; i + 1 < argc; ++i) if (std::string(argv[i]) == "--hands-test") {   // проверка отрисовки рук без шлема: BMP с двумя руками перед глазом
        ComPtr<ID3D11Device> dev; ComPtr<ID3D11DeviceContext> ctx;
        if (FAILED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, nullptr, 0, D3D11_SDK_VERSION, &dev, nullptr, &ctx))) { printf("нет D3D11\n"); return 1; }
        mevr::HandsOverlay ho; if (!ho.Init(dev.Get())) { printf("шейдеры не создались\n"); return 2; }
        const UINT W = 640, H = 640;
        D3D11_TEXTURE2D_DESC td{}; td.Width = W; td.Height = H; td.MipLevels = 1; td.ArraySize = 1; td.Format = DXGI_FORMAT_B8G8R8A8_UNORM; td.SampleDesc.Count = 1; td.BindFlags = D3D11_BIND_RENDER_TARGET;
        ComPtr<ID3D11Texture2D> tex, st; dev->CreateTexture2D(&td, nullptr, &tex);
        ComPtr<ID3D11RenderTargetView> rtv; dev->CreateRenderTargetView(tex.Get(), nullptr, &rtv);
        const float bg[4] = {0.35f, 0.45f, 0.6f, 1}; ctx->ClearRenderTargetView(rtv.Get(), bg);
        mevr::EyeDraw ed; ed.pose = {{0, 1.6f, 0}, {0, 0, 0, 1}}; ed.left = -0.8f; ed.right = 0.8f; ed.up = 0.8f; ed.down = -0.8f;
        ho.off[0] = 0.02f; ho.rot[1] = 0.6f; ho.rot[0] = 0.3f;   // самотест: сдвиг и доворот заметны на картинке
        mevr::HandDraw hd[2]; hd[0].valid = hd[1].valid = true; hd[0].grip = {{-0.22f, 1.25f, -0.4f}, {0, 0, 0, 1}}; hd[1].grip = {{0.22f, 1.35f, -0.45f}, {0, 0, 0, 1}};
        hd[0].aim = {0.1f, 0.15f, -1}; hd[1].aim = {-0.1f, 0.3f, -1}; hd[0].closed = 0; hd[1].closed = 1;
        mevr::BoardDraw bdt; bdt.valid = true; bdt.p = {0.0f, 1.0f, -0.85f}; bdt.f = {0.866f, 0.0f, -0.5f}; bdt.u = {0, 1, 0};   // доска на полу-ориентире: нос вправо-вперёд
        bdt.r = {bdt.f.y * bdt.u.z - bdt.f.z * bdt.u.y, bdt.f.z * bdt.u.x - bdt.f.x * bdt.u.z, bdt.f.x * bdt.u.y - bdt.f.y * bdt.u.x};
        ho.Draw(dev.Get(), ctx.Get(), tex.Get(), DXGI_FORMAT_B8G8R8A8_UNORM, W, H, ed, hd, &bdt);
        { mevr::MenuOverlay mo; if (mo.Init(dev.Get())) {   // меню в той же сцене: вкладка «Разработчик», указка на «+» второй строки
            mevr::VrMenu m = mevr::VrMenu::Default(); m.active = 1; m.Find("wallKickCling")->value = 1.2;
            const mevr::MenuHit hv = m.HitTest(m.PlusRect(1).x + 10, m.PlusRect(1).y + 10);
            std::vector<uint32_t> px; mevr::RenderMenuBitmap(m, hv, m.PlusRect(1).x + 10, m.PlusRect(1).y + 10, &px); mo.Upload(ctx.Get(), px);
            mevr::MenuPanel pn; pn.c = {0, 1.55f, -1.2f}; pn.width = 1.1f; mo.Draw(dev.Get(), ctx.Get(), tex.Get(), DXGI_FORMAT_B8G8R8A8_UNORM, W, H, ed, pn); } }
        td.Usage = D3D11_USAGE_STAGING; td.BindFlags = 0; td.CPUAccessFlags = D3D11_CPU_ACCESS_READ; dev->CreateTexture2D(&td, nullptr, &st);
        ctx->CopyResource(st.Get(), tex.Get()); D3D11_MAPPED_SUBRESOURCE mp{};
        if (FAILED(ctx->Map(st.Get(), 0, D3D11_MAP_READ, 0, &mp))) { printf("Map\n"); return 3; }
        FILE* f = nullptr; fopen_s(&f, argv[i + 1], "wb"); if (!f) return 4;
        BITMAPFILEHEADER bf{}; BITMAPINFOHEADER bi{}; bf.bfType = 'MB'; bf.bfOffBits = sizeof bf + sizeof bi; bf.bfSize = bf.bfOffBits + W * H * 4;
        bi.biSize = sizeof bi; bi.biWidth = W; bi.biHeight = -(LONG)H; bi.biPlanes = 1; bi.biBitCount = 32; bi.biCompression = BI_RGB;
        fwrite(&bf, sizeof bf, 1, f); fwrite(&bi, sizeof bi, 1, f);
        for (UINT y = 0; y < H; ++y) fwrite((char*)mp.pData + y * mp.RowPitch, 4, W, f);
        fclose(f); ctx->Unmap(st.Get(), 0); printf("записан %s\n", argv[i + 1]); return 0;
    }
    int seconds = 0; std::string runtime; std::string replayPath, rawProbeGo, routeGo, walkGo; double replayFrom = 0; bool noLayer = false, sim = false, vpadOn = false, simFwd = false; float simYawDeg = 0, simPitchDeg = 0; bool gestOff = false, noSwingRun = false; double simFps = 0;
    std::string rawReplayPath, rawReplayGo, gapPath, gapGo;
    for (int i = 1; i < argc; ++i) {
        std::string s = argv[i];
        if (s == "--seconds" && i + 1 < argc) seconds = atoi(argv[++i]);
        else if (s == "--runtime" && i + 1 < argc) runtime = argv[++i];
        else if (s == "--no-layer") noLayer = true;
        else if (s == "--vpad") vpadOn = true;   // виртуальный Xbox-геймпад (ViGEm): стик/кнопки шлема -> игра
        else if (s == "--sim-pitch" && i + 1 < argc) simPitchDeg = (float)atof(argv[++i]);   // в --sim: голова запрокинута вверх на N градусов (файл pitch.on включает)
        else if (s == "--sim-yaw" && i + 1 < argc) simYawDeg = (float)atof(argv[++i]);   // в --sim: голова повёрнута влево на N градусов
        else if (s == "--no-swing-run") noSwingRun = true;   // стик всегда полный, бег не зависит от взмахов
        else if (s == "--no-gestures") gestOff = true;   // без жестов прыжка/приседа
        else if (s == "--sim-fwd") simFwd = true; // в --sim: стик вперёд (проверка движения без шлема)
        else if (s == "--replay" && i + 1 < argc) replayPath = argv[++i];   // в --sim: позы/ввод из записи session_*.csv (старт по файлу replay.go)
        else if (s == "--replay-from" && i + 1 < argc) replayFrom = atof(argv[++i]);
        else if (s == "--sim-gap126") {   // вместе с --sim-walk-to-cp106: после CP106 прыжок через разрыв до CP126 (клип маха, отдельный go-файл)
            if (i + 2 >= argc || !argv[i+1][0] || !argv[i+2][0] ||
                argv[i+1][0] == '-' || argv[i+2][0] == '-') {
                std::fprintf(stderr, "--sim-gap126 requires jump-clip and go-file paths\n");
                return 2;
            }
            gapPath = argv[++i];
            gapGo = argv[++i];
        }
        else if (s == "--sim-raw-replay") {
            if (i + 2 >= argc || !argv[i+1][0] || !argv[i+2][0] ||
                argv[i+1][0] == '-' || argv[i+2][0] == '-') {
                std::fprintf(stderr, "--sim-raw-replay requires clip and go-file paths\n");
                return 2;
            }
            rawReplayPath = argv[++i];
            rawReplayGo = argv[++i];
        }
        else if (s == "--sim-jump-probe") {
            if(i+1>=argc || !argv[i+1][0] || argv[i+1][0]=='-') {std::fprintf(stderr,"sim-jump-probe requires a go-file path\n");return 2;}
            rawProbeGo = argv[++i];
        }
        else if (s == "--sim-route") {
            if(i+1>=argc || !argv[i+1][0] || argv[i+1][0]=='-') {std::fprintf(stderr,"sim-route requires a go-file path\n");return 2;}
            routeGo = argv[++i];
        }
        else if (s == "--sim-walk-to-cp106") { // fixed CP106 UE UU -> Traversal metres; stickX=strafe, stickY=forward
            if(i+1>=argc || !argv[i+1][0] || argv[i+1][0]=='-') {std::fprintf(stderr,"sim-walk-to-cp106 requires a go-file path\n");return 2;}
            walkGo = argv[++i];
        }
        else if (s == "--sim") sim = true;   // без шлема: публиковать подставные позы (проверка игры/прокси без надевания)
        else if (s == "--sim-fps" && i + 1 < argc) simFps = atof(argv[++i]);   // в --sim: ровный каденс аккумулятором (как XR), вместо свободного Sleep(13)
    }
    // Проба не должна незаметно включать XR или смешиваться с обходами детектора.
    if (simFps > 0 && (!sim || simFps < 30 || simFps > 240)) {
        std::fprintf(stderr, "--sim-fps requires --sim and 30..240\n"); return 2;
    }
    if ((!rawProbeGo.empty()||!routeGo.empty()||!walkGo.empty()) && (!sim || !replayPath.empty() || simFwd || simYawDeg!=0 || simPitchDeg!=0 || seconds<=0 || seconds>600 || (!rawProbeGo.empty()&&!routeGo.empty()) || (!walkGo.empty()&&(!rawProbeGo.empty()||!routeGo.empty())))) {
        std::fprintf(stderr,"sim route/probe/walk requires --sim --seconds 1..600, no replay/fwd/yaw/pitch, and one control source\n");return 2;
    }
    mevr::ReplayInput rawReplay;
    const bool rawRoute = !rawReplayGo.empty() && rawReplayGo == walkGo;
    mevr::ReplayInput gapRun, gapJump;
    mevr::AutoplayGap126 gap126;
    if (!gapGo.empty() && (!rawRoute || gapGo == rawReplayGo ||
        !gapRun.LoadRaw(rawReplayPath) || !gapJump.LoadRaw(gapPath))) {
        std::fprintf(stderr, "--sim-gap126 requires walk+raw-replay mode, its own go-file and two valid schema3 clips\n");
        return 2;
    }
    FILETIME rawReplayStart{};
    GetSystemTimeAsFileTime(&rawReplayStart);
    if (!rawReplayPath.empty() &&
        (!sim || seconds <= 0 || seconds > 300 || !replayPath.empty() || replayFrom != 0 ||
         !rawProbeGo.empty() || !routeGo.empty() || (!walkGo.empty() && !rawRoute) || simFwd ||
         simYawDeg != 0 || simPitchDeg != 0 || gestOff || noSwingRun ||
         !rawReplay.LoadRaw(rawReplayPath))) {
        std::fprintf(stderr, "raw replay requires a valid schema3 clip, --sim --seconds 1..300, and exclusive gesture control\n");
        return 2;
    }
    g_sink.Open(L"mevr_host.log"); static Logger lg(g_sink, 8ull * 1024 * 1024); g_log = &lg; g_t0 = NowMs();
    LOGI("mevr_host старт; сборка хоста (время компиляции): %s %s", __DATE__, __TIME__);
    App a;
    mevr::ReplayInput replay;
    if (!replayPath.empty()) { if (replay.Load(replayPath, replayFrom)) LOGI("replay: загружено %zu строк из %s (с %.0f с)", replay.Size(), replayPath.c_str(), replayFrom); else LOGE("replay: не удалось прочитать %s", replayPath.c_str()); }
    HANDLE hv = nullptr, hf = nullptr;
    a.views = MapBlock<ViewsPayload>("Local\\mevr_views_v5", &hv);
    a.frame = MapBlock<FrameMeta>("Local\\mevr_frame_v5", &hf);
    HANDLE hr=nullptr; if(!routeGo.empty()||!walkGo.empty()) a.routeObs=MapRouteObservation(&hr);
    if((!routeGo.empty()||!walkGo.empty())&&!a.routeObs){std::fprintf(stderr,"sim route/walk observation mapping unavailable\n");return 2;}
    if (!a.views || !a.frame) { LOGE("не удалось создать shared memory"); return 2; }
    if (sim || !InitXr(a, runtime)) {   // --sim никогда не поднимает OpenXR-сессию: иначе при включённом Link проба забирает шлем пользователя
        if (!sim) return 3;   // --sim работает и без шлема/Link: подставные позы, кадры игры считаются, показа нет
        if (!a.W || !a.H) { a.W = 1832; a.H = 1920; }
        LOGI("sim без OpenXR: размер кадра %ux%u", a.W, a.H);
    }
    Init(a.views);
    // Опорная точка и движение от головы: стик поворачивается на (yaw головы − ref.yaw); ref уходит в игру через payload
    static RefTracker rtrack; static BodyTurn bturn(BodyTurnParams{10.f, 3.f, 2.5f, 1.f, 0.45f}); static FrameMeta lastFm{}; static float rxExtra = 0; PoseSampleClock poseClock;   // тело догоняет голову почти непрерывно (игра отсекает объекты по курсу тела)
    GestureSampleClock gestureClock;
    static GestureBridge gbridge; gbridge.swing_run = !noSwingRun; static GestureBridgeOut gwb; static uint64_t originGen = 0; static CrouchDetect crouch; static float jumpHold = 0; static uint32_t jumpSeq = 0; static bool gestures = !gestOff;
    SessionRecorder sessionRecorder; bool sessionReset = true, recordSession = false;
    { wchar_t root[MAX_PATH];const DWORD n=GetEnvironmentVariableW(L"LOCALAPPDATA",root,MAX_PATH);
      if(n&&n<MAX_PATH){SYSTEMTIME s;GetLocalTime(&s);char stem[96];std::snprintf(stem,sizeof stem,"session_%04u%02u%02u_%02u%02u%02u_%03u_%lu",s.wYear,s.wMonth,s.wDay,s.wHour,s.wMinute,s.wSecond,s.wMilliseconds,GetCurrentProcessId());
        recordSession=sessionRecorder.Init(std::filesystem::path(root)/L"MeVR",stem);}
      if(GetEnvironmentVariableW(L"MEVR_QUIET",nullptr,0)>0)recordSession=false;   // тихий режим: запись session_*.csv выключена
      else if(!recordSession)LOGW("session recorder unavailable: %s",sessionRecorder.error.c_str()); }
    // 07.12 стрелка «куда бежать» (core/nav_arrow.hpp, game/nav_arrow.hpp): при nav.arrowOnB=1 (умолчание) физическая правая B не жмёт подкат —
    // бит 2 гасится после VR-меню (там B закрывает панель) и до жеста приседа (он ставит бит 2 сам); бит PhysB уходит в игру. 0 — B снова подкат.
    auto navArrowStrip = [&](ViewsPayload& pv) {
        static bool on = true; static ULONGLONG tChk = 0, stamp = ~0ull;
        const ULONGLONG now = GetTickCount64();
        if (now - tChk >= 1000) {
            tChk = now; wchar_t root[MAX_PATH];
            if (GetEnvironmentVariableW(L"LOCALAPPDATA", root, MAX_PATH)) {
                const std::wstring f = std::wstring(root) + L"\\MeVR\\params_live.txt";
                WIN32_FILE_ATTRIBUTE_DATA fa; ULONGLONG st = 0;
                if (GetFileAttributesExW(f.c_str(), GetFileExInfoStandard, &fa)) st = ((ULONGLONG)fa.ftLastWriteTime.dwHighDateTime << 32) | fa.ftLastWriteTime.dwLowDateTime;
                if (st != stamp) {
                    std::string text; bool okRead = true;
                    if (st) { std::ifstream in(f, std::ios::binary); okRead = (bool)in; if (okRead) text.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()); }
                    if (okRead) { stamp = st; const bool nv = mevr::NavArrowOnBFromLive(text); if (nv != on) LOGI("nav.arrowOnB=%d: правая B %s", (int)nv, nv ? "показывает стрелку" : "снова подкат"); on = nv; }
                }
            }
        }
        if (on && (pv.buttons & btn::PhysB)) pv.buttons &= ~2u;
    };
    auto headRel = [&](ViewsPayload& pv, bool headTracked = true, bool handsTracked = true, PoseSampleTime sample = {}) {
        uint64_t t = NowMs(); const auto timing=poseClock.Step(t,sample);const float dt=float(timing.dt);
        if(timing.reset){gbridge.Reset();crouch.Reset();jumpHold=0;sessionReset=true;}
        const auto gestureTiming=gestureClock.Step(t,sample);
        if(gestureTiming.reset){gbridge.Reset();jumpHold=0;sessionReset=true;}
        { const bool wasValid = rtrack.valid; const float yawBefore = rtrack.yaw; rtrack.Update(pv.head, pv.buttons, dt); if (wasValid && rtrack.yaw != yawBefore) { crouch.Reset(); ++originGen; } }
        // 28.11 (видео 16:56): игра повернула контроллер (окно захвата катсцены, возрождение, «запустить главу») — взгляд игрока доворачивается туда же, как от стика: ref = текущая голова, база = курс игры
        static uint32_t seenSeq = 0; static bool seqInit = false; static uint64_t recHoldUntil = 0; static float recHoldYaw = 0;
        if (lastFm.frame_id != 0) {
            if (!seqInit) { seqInit = true; seenSeq = lastFm.recenter_seq; }
            else if (lastFm.recenter_seq != seenSeq && std::isfinite(lastFm.recenter_yaw)) {
                seenSeq = lastFm.recenter_seq; rtrack.Set(pv.head); bturn.Rebase(lastFm.recenter_yaw); crouch.Reset(); ++originGen;
                recHoldUntil = t + 1200; recHoldYaw = lastFm.recenter_yaw;
                LOGI("рецентр: игра повернула курс на %.1f град -> взгляд доворачивается (seq=%u)", lastFm.recenter_yaw * 57.2958f, seenSeq);
            }
        }
        SessionRow recorded;recorded.t_ms=t;recorded.pose_time=sample;recorded.input.time=gestureTiming.time;recorded.input.origin_gen=originGen;
        recorded.input.head_tracked=headTracked;recorded.input.hands_tracked=handsTracked;recorded.input.head=pv.head;recorded.input.hand[0]=pv.hand[0];recorded.input.hand[1]=pv.hand[1];
        recorded.input.stick[0]=pv.stick[0];recorded.input.stick[1]=pv.stick[1];
        const auto recordedTracking=ReadViewsTracking(pv);
        recorded.hand_tracking_known=recordedTracking.known;
        recorded.hand_tracked[0]=recordedTracking.hand[0];recorded.hand_tracked[1]=recordedTracking.hand[1];
        recorded.input.gameplay=lastFm.frame_id!=0&&lastFm.mode==0&&(lastFm.scripted&1u)==0;
        recorded.input.menu=(pv.flags&8u)!=0 || (lastFm.ui_world!=0 && lastFm.mode==0);
        recorded.input.cutscene=(lastFm.scripted&1u)!=0;
        recorded.stick_r[0]=pv.stick[2];recorded.stick_r[1]=pv.stick[3];recorded.buttons=pv.buttons;
        for(int h=0;h<2;++h){recorded.trigger[h]=pv.trigger[h];recorded.grip[h]=pv.grip[h];}
        recorded.gestures=gestures;recorded.swing_run=gbridge.swing_run;recorded.reset=sessionReset;sessionReset=false;
        recorded.frame_id=lastFm.frame_id;recorded.mode=lastFm.mode;recorded.scripted=lastFm.scripted;recorded.game_yaw=lastFm.game_yaw;recorded.game_yaw_valid=lastFm.game_yaw_valid!=0;
        if (gestures) {   // жесты: взмах двух рук вверх — прыжок (A), физический присед — присед/подкат (B)
            const GestureBridgeIn& gi=recorded.input;
            gbridge.SetJumpScale((lastFm.scripted & 16u) ? 0.8f : 1.1f);
            gwb = gbridge.Update(gi);
            ArmswingOut ao; ao.jump = gwb.jump;
            if (gwb.jump) LOGI("жест: прыжок (swing=%.2f)", gwb.swing_speed);
            { static uint64_t tg = 0; if (t - tg > 2000) { tg = t; LOGI("жесты: run=%.2f scale=%.2f swing=%.2f blocked=0x%x gameplay=%d", gwb.run_intensity, gwb.stick_scale, gwb.swing_speed, gwb.blocked, (int)gi.gameplay); } }
            if (ao.jump) { jumpHold = 0.15f; ++jumpSeq; }
            if (!headTracked || (gwb.blocked & vrgest::BlockHeadLost)) jumpHold = 0;
            if (jumpHold > 0) { pv.buttons |= 1u; jumpHold -= dt; }
            { const bool cr = crouch.Update(pv.head.p.y, dt); static bool wasCr = false; if (cr) pv.buttons |= 2u; if (cr != wasCr) { wasCr = cr; LOGI("жест: присед %s (голова y=%.2f)", cr ? "вкл" : "выкл", pv.head.p.y); } }
        }
        const bool puppet = (lastFm.scripted & 8u) != 0;   // прокси ведёт тело Traversal: хост отдаёт сырой ввод и выход жестов
        pv.run_intensity = gestures ? gwb.run_intensity : 0.f; pv.gest_blocked = gestures ? gwb.blocked : 0u; pv.jump_seq = jumpSeq;
        recorded.output=gestures?gwb:GestureBridgeOut{};recorded.jump_seq=jumpSeq;
        if(recordSession&&!sessionRecorder.Write(recorded)){recordSession=false;LOGW("session recorder disabled: %s",sessionRecorder.error.c_str());}
        // тело следует за головой (RX пада); ref уходит вместе с телом
        BodyTurnIn bi; bi.head_rel = rtrack.Delta(pv.head); bi.game_yaw = lastFm.game_yaw; bi.game_valid = lastFm.game_yaw_valid != 0 && lastFm.mode == 0;
        if (t < recHoldUntil && std::fabs(std::remainder(lastFm.game_yaw - recHoldYaw, 6.2831853f)) > 0.26f) bi.game_valid = false;   // после рецентра ждём, пока курс игры в кадре дойдёт до целевого (до 1.2 с)
        bi.user_turn = pv.stick[2]; bi.fov_scripted = (lastFm.scripted & 1u) != 0; bi.self_driven = (lastFm.scripted & (2u | 8u)) != 0; bi.hold_base = (lastFm.scripted & 32u) != 0; bi.dt = dt;
        BodyTurnOut bo = bturn.Update(bi);
        const bool proxyDrive = (lastFm.scripted & 2u) != 0;   // прокси сам пишет курс тела: стик-RX и поворот стика не нужны
        rxExtra = proxyDrive ? 0.f : std::fmax(-1.f, std::fmin(1.f, pv.stick[2] + bo.rx));
        { static uint64_t tl = 0; if (t - tl > 2000) { tl = t; LOGI("turn: err=%.1f град, игра=%.1f град (valid=%d mode=%u), rx=%.2f, скрипт=%d", bi.head_rel * 57.2958f, bi.game_yaw * 57.2958f, (int)bi.game_valid, lastFm.mode, rxExtra, (int)bo.scripted); } }
        pv.ref_pos = rtrack.pos; pv.ref_yaw = rtrack.yaw; pv.ref_valid = rtrack.valid ? 1u : 0u;
        pv.base_yaw = bo.base_yaw; pv.base_valid = bo.base_valid ? 1u : 0u;
        if (bo.scripted) pv.flags |= 4u;   // скриптовая камера: прокси держит курс глаза
        if (!proxyDrive && !puppet) RotateStick(pv.stick[0], pv.stick[1], bo.err, &pv.stick[0], &pv.stick[1]);
        if (!puppet && gestures && gwb.stick_scale < 1.f) { pv.stick[0] *= gwb.stick_scale; pv.stick[1] *= gwb.stick_scale; }
    };
#ifdef MEVR_WITH_VIGEM
    static ViGEmSink vsink; static std::unique_ptr<VPadBridge> vbridge; uint64_t tVpad = NowMs();
    if (vpadOn) { if (vsink.Open()) { vbridge.reset(new VPadBridge(vsink)); LOGI("vpad: виртуальный Xbox-геймпад подключён"); } else LOGE("vpad: ViGEm Open не удался (%u)", vsink.LastError()); }
    auto vpadUpdate = [&](const ViewsPayload& pv0) { if (!vbridge) return; ViewsPayload pv = pv0; if (lastFm.mode == 1 || lastFm.ui_world) { for (int i = 0; i < 4; ++i) pv.stick[i] = 0.f; if (lastFm.mode == 1) { pv.buttons &= ~(1u | 2u); pv.trigger[0] = pv.trigger[1] = 0.f; } }   /* плоский кадр (меню/видео): стики, A/B и курки идут клавишами/мышью через FlatPointer, не падом */ uint64_t t = NowMs(); float dt = (t - tVpad) / 1000.f; tVpad = t; vbridge->rx_extra = rxExtra; {   /* 07.12 пропуск катсцены: удержание любого курка host.cine_skip_s (0 выкл) в скрипт-камере (scripted бит0) даёт один импульс Back = штатный SkipCutscene ME (GBA_InGameMenu); пропускать ли — решает игра */ static mevr::CineSkipHold cineSkip; cineSkip.SetHold((float)a.mc.HostValue("host.cine_skip_s", 0.8)); const bool cine = lastFm.frame_id != 0 && lastFm.mode == 0 && !lastFm.ui_world && (lastFm.scripted & 1u) != 0 && (lastFm.scripted & 32u) == 0 && !a.mc.open(); /* бит5 окно хвата Ropeburn: ввод игры открыт, Back (GBA_InGameMenu) открыл бы меню паузы, а не пропуск (ревью 07.12) */ const unsigned was = cineSkip.fired(); vbridge->extra_buttons = cineSkip.Step(cine, pv0.trigger[0], pv0.trigger[1], dt) ? mevr::xbox::Back : 0; if (cineSkip.fired() != was) LOGI("катсцена: удержание курка %.1f с — импульс Back (SkipCutscene), всего %u", cineSkip.config().hold_s, cineSkip.fired()); } if ((lastFm.scripted & 4u) != 0) { ViewsPayload pc = pv; pc.stick[0] = pc.stick[1] = 0.f; if ((lastFm.scripted & 8u) != 0) { pc.stick[2] = pc.stick[3] = 0.f; pc.buttons &= ~(1u | 2u | 16u | 32u | 256u | 512u); pc.trigger[0] = pc.trigger[1] = 0.f; }   /* триггеры в ME = удар/скольжение: ход Melee(17/32) на сжатый триггер отнимал тело у марионетки */ vbridge->Update(pc, ReadStatus::Ok, dt); } else vbridge->Update(pv, ReadStatus::Ok, dt); };
#else
    auto vpadUpdate = [&](const ViewsPayload&) {};
    if (vpadOn) LOGE("vpad: хост собран без ViGEm");
#endif

    HANDLE hStop = CreateEventW(nullptr, TRUE, FALSE, L"Local\\mevr_host_stop_v5");   // штатная остановка: лаунчер делает SetEvent
    bool running = false, exiting = false; XrSessionState state = XR_SESSION_STATE_UNKNOWN;
    uint64_t req_id = 0, last_frame_id = 0, tStart = NowMs(), tStat = tStart;
    mevr::RawJumpProbe rawProbe; auto rawProbeState=mevr::RawJumpProbe::State::Idle; uint64_t rawFrameAt=0;
    mevr::AutoplayRoute route; mevr::AutoplayWalkToCp106 walkToCp106; bool walkStarted=false; mevr::AutoplayWalkToCp106Out::State walkLogged=mevr::AutoplayWalkToCp106Out::State::WaitBaseline; FILETIME walkStart{}; GetSystemTimeAsFileTime(&walkStart); uint64_t walkWaitLog=0; mevr::RawJumpProbe routeJump; bool routeJumpGo=false,routeStarted=false; mevr::RawJumpProbe::State routeJumpLogged=mevr::RawJumpProbe::State::Idle; FILETIME routeStart{}; GetSystemTimeAsFileTime(&routeStart); uint64_t routeWaitLog=0;
    uint64_t nFrames = 0, nNew = 0, nRepeat = 0, nEmpty = 0, nBad = 0;
    FrameMeta cur{}; bool haveFrame = false; FrameResourceLifecycle frameResources; uint64_t lagSum = 0, lagN = 0;
    while (!exiting) {
        XrEventDataBuffer ev{XR_TYPE_EVENT_DATA_BUFFER};
        while (a.inst && xrPollEvent(a.inst, &ev) == XR_SUCCESS) {
            if (ev.type == XR_TYPE_EVENT_DATA_SESSION_STATE_CHANGED) {
                state = ((XrEventDataSessionStateChanged*)&ev)->state; LOGI("session state -> %d", (int)state);
                if (state == XR_SESSION_STATE_READY) {
                    XrSessionBeginInfo bi{XR_TYPE_SESSION_BEGIN_INFO}; bi.primaryViewConfigurationType = XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO;
                    if (XR_FAILED(xrBeginSession(a.ses, &bi))) { LOGE("xrBeginSession"); return 4; }
                    (void)NewHapticEpoch(a);
                    running = true;
                } else if (state == XR_SESSION_STATE_STOPPING) { PumpHaptics(a,{},GetTickCount64(),false); a.hapticEpoch=0; a.hapticReceiver.Begin(0); a.hapticAck={}; xrEndSession(a.ses); running = false; }
                else if (state == XR_SESSION_STATE_EXITING || state == XR_SESSION_STATE_LOSS_PENDING) exiting = true;
            } else if (ev.type == XR_TYPE_EVENT_DATA_INTERACTION_PROFILE_CHANGED && a.ses) {
                for (int h = 0; h < 2; ++h) {   // какой профиль runtime реально выбрал для каждой руки
                    XrInteractionProfileState ps{XR_TYPE_INTERACTION_PROFILE_STATE};
                    const XrResult r = xrGetCurrentInteractionProfile(a.ses, a.hand[h], &ps);
                    char name[XR_MAX_PATH_LENGTH] = "(нет)"; uint32_t len = 0;
                    if (XR_SUCCEEDED(r) && ps.interactionProfile != XR_NULL_PATH) xrPathToString(a.inst, ps.interactionProfile, sizeof name, &len, name);
                    if (XR_SUCCEEDED(r)) LOGI("interaction profile %s: %s", h ? "right" : "left", name);
                    else LOGW("xrGetCurrentInteractionProfile hand=%d = %d", h, (int)r);
                }
            }
            ev = {XR_TYPE_EVENT_DATA_BUFFER};
        }
        if (seconds && NowMs() - tStart > (uint64_t)seconds * 1000) break;
        if (hStop && WaitForSingleObject(hStop, 0) == WAIT_OBJECT_0) { LOGI("получен сигнал остановки (Local\\mevr_host_stop_v5)"); break; }
        PumpHaptics(a,{},GetTickCount64(),running&&state==XR_SESSION_STATE_FOCUSED);
        if (!running && sim) {   // подставные позы стоящего игрока, кадр игры только считаем (без показа)
            ViewsPayload sv{};
            float simYawRad = 0;   // файл %LOCALAPPDATA%\MeVR\yaw.on включает поворот головы на --sim-yaw градусов
            if (simYawDeg != 0) { static uint64_t tY = 0; static bool onY = false; if (NowMs() - tY > 250) { tY = NowMs(); wchar_t pth[MAX_PATH]; GetEnvironmentVariableW(L"LOCALAPPDATA", pth, MAX_PATH); wcscat_s(pth, L"\\MeVR\\yaw.on"); onY = GetFileAttributesW(pth) != INVALID_FILE_ATTRIBUTES; } if (onY) simYawRad = simYawDeg * 3.14159265f / 180.f; }
            float simPitchRad = 0; if (simPitchDeg != 0) { static uint64_t tP = 0; static bool onP = false; if (NowMs() - tP > 250) { tP = NowMs(); wchar_t pth[MAX_PATH]; GetEnvironmentVariableW(L"LOCALAPPDATA", pth, MAX_PATH); wcscat_s(pth, L"\\MeVR\\pitch.on"); onP = GetFileAttributesW(pth) != INVALID_FILE_ATTRIBUTES; } if (onP) simPitchRad = simPitchDeg * 3.14159265f / 180.f; }
            { static uint64_t tL = 0; if (NowMs() - tL > 3000) { tL = NowMs(); LOGI("сим: поворот головы yaw=%.1f° pitch=%.1f°", simYawRad * 57.2958f, simPitchRad * 57.2958f); } }
            const Quat simQ = Mul(FromAxisAngle({0, 1, 0}, simYawRad), FromAxisAngle({1, 0, 0}, simPitchRad));
            sv.frame_id = ++req_id; sv.host_time_ms = GetTickCount64(); sv.session_state = 5; sv.flags = 3u; sv.rec_width = a.W; sv.rec_height = a.H;
            SetViewsTracking(sv, true, true, true); // synthetic poses, not an XR observation
            for (int e = 0; e < 2; ++e) { sv.eye[e].pose.p = {e ? 0.032f : -0.032f, 1.6f, 0.f}; sv.eye[e].pose.q = simQ; sv.eye[e].fov = {-0.9f, 0.9f, 0.9f, -0.9f}; }
            sv.head.p = {0, 1.6f, 0}; sv.head.q = simQ;
            for (int h = 0; h < 2; ++h) { sv.hand[h].p = {h ? 0.25f : -0.25f, 1.2f, -0.3f}; sv.hand[h].q = FromAxisAngle({0, 1, 0}, simYawRad); }
            if (simFwd) {   // файл %LOCALAPPDATA%\MeVR\fwd.on включает стик вперёд
                static uint64_t tChk = 0; static bool on = false;
                if (NowMs() - tChk > 250) { tChk = NowMs(); wchar_t pth[MAX_PATH]; GetEnvironmentVariableW(L"LOCALAPPDATA", pth, MAX_PATH); wcscat_s(pth, L"\\MeVR\\fwd.on"); on = GetFileAttributesW(pth) != INVALID_FILE_ATTRIBUTES; }
                if (on) sv.stick[1] = 1.f;
            }
            const mevr::SessionRow* rp = nullptr;   // воспроизведение записи: позы головы/рук вместо подставных
            if (replay.Active()) {
                wchar_t gp[MAX_PATH]; GetEnvironmentVariableW(L"LOCALAPPDATA", gp, MAX_PATH); wcscat_s(gp, L"\\MeVR\\replay.go");
                rp = replay.At(GetFileAttributesW(gp) != INVALID_FILE_ATTRIBUTES, NowMs());
                { static uint64_t tRl = 0; if (NowMs() - tRl > 5000) { tRl = NowMs(); LOGI("replay: %s, %.0f%%", rp ? "идёт" : "ждёт/окончен", replay.Progress() * 100.0); } }
                if (rp) { sv.head.p = {rp->input.head.p.x, rp->input.head.p.y, rp->input.head.p.z}; sv.head.q = rp->input.head.q;
                    for (int h = 0; h < 2; ++h) { sv.hand[h].p = rp->input.hand[h].p; sv.hand[h].q = rp->input.hand[h].q; }
                    for (int e = 0; e < 2; ++e) { sv.eye[e].pose.p = sv.head.p; sv.eye[e].pose.q = sv.head.q; } }
            }
            if (!rawProbeGo.empty()) {
                const uint64_t now=NowMs();
                const bool fresh=rawFrameAt && now>=rawFrameAt && now-rawFrameAt<=250;
                const bool ready=fresh && lastFm.mode==0 && !lastFm.ui_world && !(lastFm.scripted&1u) && (lastFm.scripted&8u);
                const DWORD attr=GetFileAttributesA(rawProbeGo.c_str());
                const bool go=attr!=INVALID_FILE_ATTRIBUTES && !(attr&FILE_ATTRIBUTE_DIRECTORY);
                const auto sample=rawProbe.Step(go,ready,now);
                for(int h=0;h<2;++h) sv.hand[h].p.y+=sample.handRise;
                if(sample.state!=rawProbeState) {
                    LOGI("[raw-probe] state=%d ready=%d frame=%llu gestures=%d",int(sample.state),int(ready),(unsigned long long)lastFm.frame_id,int(gestures));
                    if(sample.state==mevr::RawJumpProbe::State::Cancelled){gbridge.Reset();crouch.Reset();jumpHold=0;}
                    rawProbeState=sample.state;
                }
            }
            if(!walkGo.empty()) {
                WIN32_FILE_ATTRIBUTE_DATA fa{}; const bool exists=GetFileAttributesExA(walkGo.c_str(),GetFileExInfoStandard,&fa)!=0;
                const bool goHeld=exists&&!(fa.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY)&&CompareFileTime(&fa.ftLastWriteTime,&walkStart)>0;
                const uint64_t now=GetTickCount64(); AutoplayRouteObservation ro{};
                const ReadStatus obsStatus=a.routeObs?Read(a.routeObs,&ro,now,100):ReadStatus::NotReady;
                const uint64_t frameNow=NowMs();const bool frameFresh=rawFrameAt&&frameNow>=rawFrameAt&&frameNow-rawFrameAt<=250;
                const bool ready=frameFresh&&lastFm.mode==0&&!lastFm.ui_world&&!(lastFm.scripted&1u)&&(lastFm.scripted&8u);
                if(!walkStarted&&goHeld&&ready&&obsStatus==ReadStatus::Ok&&ro.valid&&ro.gameplay&&ro.puppet&&ro.headingValid){walkStarted=true;LOGI("[sim-walk-cp106] start pawn=%u obs=%llu target_ue=(-2834,-7969,5910)uu target_traversal=(-79.69,28.34)m stick=(x=strafe,y=forward)",ro.pawn,(unsigned long long)ro.obs_seq);}
                else if(!walkStarted&&NowMs()-walkWaitLog>=5000){walkWaitLog=NowMs();LOGI("[sim-walk-cp106] pre-go ready=%u go=%u obs_status=%d seq=%llu pawn=%u valid=%u gameplay=%u puppet=%u actual=(x=%.3f,z=%.3f,feet=%.3f,centerZ=%.3f,halfH=%.3f) velocity=(%.3f,%.3f,%.3f) heading=(%.3f,%.3f) phys=%u move=%u",unsigned(ready),unsigned(goHeld),int(obsStatus),(unsigned long long)ro.obs_seq,ro.pawn,unsigned(ro.valid),unsigned(ro.gameplay),unsigned(ro.puppet),ro.x,ro.z,ro.feet,ro.centerZ,ro.halfH,ro.vx,ro.vy,ro.vz,ro.headingX,ro.headingZ,unsigned(ro.phys),unsigned(ro.move));}
                if(walkStarted){
                    AutoplayRouteObs oi;oi.seq=ro.obs_seq;oi.stampMs=now;oi.pawn=ro.pawn;oi.x=ro.x;oi.feet=ro.feet;oi.z=ro.z;oi.vx=ro.vx;oi.vy=ro.vy;oi.vz=ro.vz;oi.centerZ=ro.centerZ;oi.halfH=ro.halfH;oi.headingX=ro.headingX;oi.headingZ=ro.headingZ;oi.phys=ro.phys;oi.move=ro.move;oi.valid=obsStatus==ReadStatus::Ok&&ro.valid&&goHeld&&ready;oi.gameplay=ro.gameplay!=0&&ready;oi.puppet=ro.puppet!=0;oi.headingValid=ro.headingValid!=0;
                    if(obsStatus==ReadStatus::Stale)oi.stampMs=now>100?now-101:0;
                    auto out=walkToCp106.Step(oi,now,goHeld,ready,ro.headingX,ro.headingZ);sv.stick[0]=static_cast<float>(out.stickX);sv.stick[1]=static_cast<float>(out.stickY);
                    if(out.state!=walkLogged){LOGI("[sim-walk-cp106] state=%d obs=%llu input=(%.3f,%.3f) actual=(%.3f,%.3f,%.3f) speed=(%.3f,%.3f,%.3f)",int(out.state),(unsigned long long)ro.obs_seq,out.stickX,out.stickY,ro.x,ro.feet,ro.z,ro.vx,ro.vy,ro.vz);if(out.state==AutoplayWalkToCp106Out::State::Failed){const auto b=walkToCp106.GetBaseline();LOGW("[sim-walk-cp106] failed reason=%s goHeld=%u ready=%u obs_status=%d seq=%llu pawn=%u current=(x=%.3f,z=%.3f,feet=%.3f,centerZ=%.3f,halfH=%.3f,phys=%u,move=%u) baseline_valid=%u baseline=(x=%.3f,z=%.3f,feet=%.3f,centerZ=%.3f,halfH=%.3f,phys=%u,move=%u)",AutoplayWalkToCp106FailureName(out.failure),unsigned(goHeld),unsigned(ready),int(obsStatus),(unsigned long long)ro.obs_seq,ro.pawn,ro.x,ro.z,ro.feet,ro.centerZ,ro.halfH,unsigned(ro.phys),unsigned(ro.move),unsigned(b.valid),b.x,b.z,b.feet,b.centerZ,b.halfH,unsigned(b.phys),unsigned(b.move));}walkLogged=out.state;}
                }
            } else if(!routeGo.empty()) {
                WIN32_FILE_ATTRIBUTE_DATA fa{}; const bool exists=GetFileAttributesExA(routeGo.c_str(),GetFileExInfoStandard,&fa)!=0;
                const bool goFresh=exists&&!(fa.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY)&&CompareFileTime(&fa.ftLastWriteTime,&routeStart)>0;
                const uint64_t now=GetTickCount64(); AutoplayRouteObservation ro{};
                const ReadStatus obsStatus=a.routeObs?Read(a.routeObs,&ro,now,100):ReadStatus::NotReady;
                const uint64_t frameNow=NowMs();const bool frameFresh=rawFrameAt&&frameNow>=rawFrameAt&&frameNow-rawFrameAt<=250;
                const bool ready=frameFresh&&lastFm.mode==0&&!lastFm.ui_world&&!(lastFm.scripted&1u)&&(lastFm.scripted&8u);
                if(!routeStarted&&goFresh&&ready&&obsStatus==ReadStatus::Ok&&ro.valid&&ro.gameplay&&ro.puppet&&ro.headingValid){routeStarted=true;LOGI("[sim-route] start pawn=%u obs=%llu",ro.pawn,(unsigned long long)ro.obs_seq);}
                else if(!routeStarted&&NowMs()-routeWaitLog>=5000){routeWaitLog=NowMs();LOGI("[sim-route] waiting for fresh go and valid gameplay observation (status=%d)",int(obsStatus));}
                if(routeStarted){
                    AutoplayRouteObs oi;oi.seq=ro.obs_seq;oi.stampMs=now;oi.pawn=ro.pawn;oi.x=ro.x;oi.feet=ro.feet;oi.z=ro.z;oi.vx=ro.vx;oi.vy=ro.vy;oi.vz=ro.vz;oi.centerZ=ro.centerZ;oi.halfH=ro.halfH;oi.headingX=ro.headingX;oi.headingZ=ro.headingZ;oi.phys=ro.phys;oi.move=ro.move;oi.valid=obsStatus==ReadStatus::Ok&&ro.valid&&goFresh&&ready;oi.gameplay=ro.gameplay!=0&&ready;oi.puppet=ro.puppet!=0;oi.headingValid=ro.headingValid!=0;
                    if(obsStatus==ReadStatus::Stale)oi.stampMs=now>100?now-101:0;
                    auto out=route.Step(oi,now,ro.headingX,ro.headingZ);
                    if(out.rawJump){routeJumpGo=true;LOGI("[sim-route] rawJump trigger obs=%llu game_tick=%llu host_ms=%llu centerZ=%.3f halfH=%.3f feet=%.3f phys=%u move=%u",(unsigned long long)ro.obs_seq,(unsigned long long)ro.game_tick,(unsigned long long)now,ro.centerZ,ro.halfH,ro.feet,unsigned(ro.phys),unsigned(ro.move));}
                    const auto jumpSample=routeJump.Step(routeJumpGo&&out.state!=AutoplayRouteOut::State::Failed,ready,frameNow);
                    for(int h=0;h<2;++h)sv.hand[h].p.y+=jumpSample.handRise;
                    if((jumpSample.state==RawJumpProbe::State::Done||jumpSample.state==RawJumpProbe::State::Cancelled)&&jumpSample.state!=routeJumpLogged){routeJumpLogged=jumpSample.state;LOGI("[sim-route] rawJump %s obs=%llu game_tick=%llu host_ms=%llu ready=%u handRise=%.4f actual=(%.4f,%.4f,%.4f) velocity=(%.4f,%.4f,%.4f) centerZ=%.3f halfH=%.3f phys=%u move=%u",jumpSample.state==RawJumpProbe::State::Done?"done":"cancelled",(unsigned long long)ro.obs_seq,(unsigned long long)ro.game_tick,(unsigned long long)frameNow,unsigned(ready),jumpSample.handRise,ro.x,ro.feet,ro.z,ro.vx,ro.vy,ro.vz,ro.centerZ,ro.halfH,unsigned(ro.phys),unsigned(ro.move));}
                    if(jumpSample.state==RawJumpProbe::State::Done||jumpSample.state==RawJumpProbe::State::Cancelled)routeJumpGo=false;
                    if(jumpSample.state==RawJumpProbe::State::Cancelled&&out.state!=AutoplayRouteOut::State::Failed){oi.valid=false;out=route.Step(oi,now,ro.headingX,ro.headingZ);}
                    sv.stick[0]=0;sv.stick[1]=out.forward;
                    static AutoplayRouteOut::State logged=AutoplayRouteOut::State::WaitBaseline;
                    if(out.state==AutoplayRouteOut::State::Failed&&out.state!=logged){gbridge.Reset();crouch.Reset();jumpHold=0;routeJumpGo=false;routeJump.Step(false,false,frameNow);}
                    if(out.state!=logged){LOGI("[sim-route] state=%d obs=%llu",int(out.state),(unsigned long long)ro.obs_seq);if(out.state==AutoplayRouteOut::State::Failed){const auto b=route.Baseline();LOGW("[sim-route] failed reason=%s snapshot host_ms=%llu obs=%llu game_tick=%llu pawn=%u valid=%u gameplay=%u puppet=%u actual=(%.4f,%.4f,%.4f) velocity=(%.4f,%.4f,%.4f) centerZ=%.3f halfH=%.3f phys=%u move=%u baseline_valid=%u baseline=(x=%.4f,z=%.4f,centerZ=%.3f,halfH=%.3f,feet=%.4f,phys=%u,move=%u)",AutoplayRouteFailureName(out.failure),(unsigned long long)oi.stampMs,(unsigned long long)ro.obs_seq,(unsigned long long)ro.game_tick,ro.pawn,unsigned(oi.valid),unsigned(oi.gameplay),unsigned(oi.puppet),ro.x,ro.feet,ro.z,ro.vx,ro.vy,ro.vz,ro.centerZ,ro.halfH,unsigned(ro.phys),unsigned(ro.move),unsigned(b.valid),b.x,b.z,b.centerZ,b.halfH,b.feet,unsigned(b.phys),unsigned(b.move));}logged=out.state;}
                }
            }
            headRel(sv);
            if(rawProbeGo.empty() && routeGo.empty() &&
               ((walkGo.empty() && rawReplayGo.empty()) || (rawRoute && !walkStarted))) {
                static uint64_t tR = 0; static bool runOn = false;
                wchar_t pth[MAX_PATH];
                if (NowMs() - tR > 100) { tR = NowMs(); GetEnvironmentVariableW(L"LOCALAPPDATA", pth, MAX_PATH); wcscat_s(pth, L"\\MeVR\\run.on"); runOn = GetFileAttributesW(pth) != INVALID_FILE_ATTRIBUTES;
                    GetEnvironmentVariableW(L"LOCALAPPDATA", pth, MAX_PATH); wcscat_s(pth, L"\\MeVR\\jump.now"); if (GetFileAttributesW(pth) != INVALID_FILE_ATTRIBUTES) { DeleteFileW(pth); ++jumpSeq; } }
                if (runOn) sv.run_intensity = 1.f;
                { static uint64_t tS = 0; static bool stickOn = false; if (NowMs() - tS > 100) { tS = NowMs(); GetEnvironmentVariableW(L"LOCALAPPDATA", pth, MAX_PATH); wcscat_s(pth, L"\\MeVR\\stick.on"); stickOn = GetFileAttributesW(pth) != INVALID_FILE_ATTRIBUTES; }
                  if (stickOn) sv.stick[1] = 1.f; }   // сим: stick.on — левый стик вперёд
                { static uint64_t tC = 0; static bool crOn = false; if (NowMs() - tC > 100) { tC = NowMs(); GetEnvironmentVariableW(L"LOCALAPPDATA", pth, MAX_PATH); wcscat_s(pth, L"\\MeVR\\crouch.on"); crOn = GetFileAttributesW(pth) != INVALID_FILE_ATTRIBUTES; }
                  if (crOn) sv.buttons |= 2u; }   // присед (сим: crouch.on)
                { static uint64_t tN = 0; static bool navOn = false; if (NowMs() - tN > 100) { tN = NowMs(); GetEnvironmentVariableW(L"LOCALAPPDATA", pth, MAX_PATH); wcscat_s(pth, L"\\MeVR\\navb.on"); navOn = GetFileAttributesW(pth) != INVALID_FILE_ATTRIBUTES; }
                  if (navOn) sv.buttons |= btn::PhysB; }   // сим: navb.on — удержание физической B (стрелка «куда бежать», 08.12)
                { static uint64_t tT = 0; static int turnPulse = 0; if (turnPulse == 0 && NowMs() - tT > 100) { tT = NowMs(); GetEnvironmentVariableW(L"LOCALAPPDATA", pth, MAX_PATH); wcscat_s(pth, L"\\MeVR\\turn.now"); if (GetFileAttributesW(pth) != INVALID_FILE_ATTRIBUTES) { DeleteFileW(pth); turnPulse = 6; } }
                  if (turnPulse > 0) { sv.stick[2] = 1.f; --turnPulse; } }
                { static uint64_t tG = 0, tG0 = 0; static bool grabOn = false, grabHi = false; if (NowMs() - tG > 100) { tG = NowMs(); GetEnvironmentVariableW(L"LOCALAPPDATA", pth, MAX_PATH); wcscat_s(pth, L"\\MeVR\\grab.on"); grabOn = GetFileAttributesW(pth) != INVALID_FILE_ATTRIBUTES; if (!grabOn) tG0 = 0; GetEnvironmentVariableW(L"LOCALAPPDATA", pth, MAX_PATH); wcscat_s(pth, L"\\MeVR\\grab.hi"); grabHi = GetFileAttributesW(pth) != INVALID_FILE_ATTRIBUTES; }
                  if (grabOn) for (int h = 0; h < 2; ++h) { const float yc = std::cos(simYawRad), ys = std::sin(simYawRad); if (!tG0) tG0 = NowMs(); const float ph = std::fmin(1.f, (NowMs() - tG0) / 3000.f); const float gy = grabHi ? 2.05f : 1.9f - 1.3f * ph; const float lx = h ? 0.2f : -0.2f, lz = -0.40f;   // руки вперёд и вверх, хват; позы повёрнуты по курсу головы
                      sv.hand[h].p = {lx * yc + lz * ys, gy, -lx * ys + lz * yc}; sv.grip[h] = 1.f; } }
                { static uint64_t tC = 0, tC0 = 0; static bool climbOn = false;   // сим: climb.on — руки по очереди: хват и протяжка вниз на 1 м, затем отпуск и подъём вверх (рука за рукой)
                  if (NowMs() - tC > 100) { tC = NowMs(); GetEnvironmentVariableW(L"LOCALAPPDATA", pth, MAX_PATH); wcscat_s(pth, L"\\MeVR\\climb.on"); climbOn = GetFileAttributesW(pth) != INVALID_FILE_ATTRIBUTES; if (!climbOn) tC0 = 0; }
                  if (climbOn) { if (!tC0) tC0 = NowMs(); const float yc = std::cos(simYawRad), ys = std::sin(simYawRad);
                      for (int h = 0; h < 2; ++h) { float ph = std::fmod((NowMs() - tC0) / 1600.f + h * 0.5f, 1.f); const bool pull = ph < 0.5f;
                          const float gy = pull ? 1.9f - 1.0f * (ph * 2.f) : 0.9f + 1.0f * ((ph - 0.5f) * 2.f); const float lx = h ? 0.2f : -0.2f, lz = -0.40f;
                          sv.hand[h].p = {lx * yc + lz * ys, gy, -lx * ys + lz * yc}; sv.grip[h] = pull ? 1.f : 0.f; } } }
                { static uint64_t tH = 0; static bool hookOn = false;   // сим: hook.on — правый триггер + прицел вперёд-вверх (хук в поверхность)
                  if (NowMs() - tH > 100) { tH = NowMs(); GetEnvironmentVariableW(L"LOCALAPPDATA", pth, MAX_PATH); wcscat_s(pth, L"\\MeVR\\hook.on"); hookOn = GetFileAttributesW(pth) != INVALID_FILE_ATTRIBUTES; }
                  if (hookOn) { sv.trigger[1] = 1.f; sv.buttons |= 512u; sv.aim_valid |= 2u; sv.aim_dir[1] = {-std::sin(simYawRad) * 0.99f, 0.12f, -std::cos(simYawRad) * 0.99f}; } }
                sv.jump_seq = jumpSeq;
            }
            if (rp) { sv.stick[0] = rp->input.stick[0]; sv.stick[1] = rp->input.stick[1]; sv.stick[2] = rp->stick_r[0]; sv.stick[3] = rp->stick_r[1];
                for (int h = 0; h < 2; ++h) { sv.trigger[h] = rp->trigger[h]; sv.grip[h] = rp->grip[h]; }
                sv.buttons = rp->buttons; sv.run_intensity = rp->output.run_intensity; sv.jump_seq = rp->jump_seq; sv.gest_blocked = rp->output.blocked; }
            if (rawRoute && walkStarted) {
                const bool steering = sv.stick[0] != 0 || sv.stick[1] != 0;
                const auto output = rawReplay.StepRaw(steering, steering, NowMs(), lastFm.scripted);
                output.ApplyHands(sv.head, sv.hand);
                sv.stick[2] = sv.stick[3] = 0;
                sv.buttons = 0;
                sv.run_intensity = output.run;
                sv.jump_seq = jumpSeq;
                static bool loggedRun = false;
                if (!loggedRun && output.run > .5f) {
                    LOGI("[raw-route] run_intensity=%.4f stick=(%.3f,%.3f) jump_seq=%u",
                         output.run, sv.stick[0], sv.stick[1], sv.jump_seq);
                    loggedRun = true;
                }
            } else if (!rawReplayGo.empty() && !rawRoute) {
                WIN32_FILE_ATTRIBUTE_DATA goFile{};
                const bool go = GetFileAttributesExA(rawReplayGo.c_str(), GetFileExInfoStandard, &goFile)
                    && !(goFile.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
                    && CompareFileTime(&goFile.ftLastWriteTime, &rawReplayStart) > 0;
                const uint64_t now = NowMs();
                const bool ready = rawFrameAt && now - rawFrameAt <= 250 && lastFm.mode == 0
                    && !lastFm.ui_world && !(lastFm.scripted & 1u) && (lastFm.scripted & 8u);
                const auto output = rawReplay.StepRaw(go, ready, now, lastFm.scripted);
                output.ApplyHands(sv.head, sv.hand);
                sv.stick[0] = output.stick[0]; sv.stick[1] = output.stick[1];
                sv.stick[2] = sv.stick[3] = 0;
                sv.buttons = 0;
                sv.run_intensity = output.run;
                sv.jump_seq = output.jumps;
                sv.gest_blocked = 0;
            }
            if (!gapGo.empty()) {   // gap126: после старта walk-режима ведёт прыжок через разрыв к CP126 (go-файл отдельный от walk)
                WIN32_FILE_ATTRIBUTE_DATA gapFile{};
                const bool go = GetFileAttributesExA(gapGo.c_str(), GetFileExInfoStandard, &gapFile)
                    && !(gapFile.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
                    && CompareFileTime(&gapFile.ftLastWriteTime, &rawReplayStart) > 0;
                static bool started = false;
                started = started || (walkStarted && go);
                if (started) {
                    using Phase = mevr::AutoplayGap126::Phase;
                    const uint64_t now = GetTickCount64();
                    mevr::AutoplayRouteObservation ro{};
                    const auto read = Read(a.routeObs, &ro, now, 100);
                    mevr::AutoplayRouteObs o;
                    o.seq=ro.obs_seq; o.stampMs=now; o.pawn=ro.pawn;
                    o.x=ro.x; o.feet=ro.feet; o.z=ro.z; o.vx=ro.vx; o.vy=ro.vy; o.vz=ro.vz;
                    o.centerZ=ro.centerZ; o.halfH=ro.halfH;
                    o.headingX=ro.headingX; o.headingZ=ro.headingZ;
                    o.headingValid=ro.headingValid; o.gameplay=ro.gameplay; o.puppet=ro.puppet;
                    o.valid=read == ReadStatus::Ok && ro.valid && (ro.reserved[0] & 2);   // бит 2 reserved[0]: живой grounded-источник (текущая DLL), не старая сборка
                    const uint64_t frameNow = NowMs();
                    const bool ready = rawFrameAt && frameNow - rawFrameAt <= 250 && lastFm.mode == 0 &&
                        !lastFm.ui_world && !(lastFm.scripted & 1u) && (lastFm.scripted & 8u);
                    const auto command = gap126.Step(o, now, go, ready, (ro.reserved[0] & 1) != 0);
                    const bool active = command.phase != Phase::Stopped && command.phase != Phase::Failed;
                    const auto running = gapRun.StepRaw(active, ready, frameNow, lastFm.scripted);
                    const auto jumping = gapJump.StepRaw(active && (command.cue || command.phase == Phase::Flight),
                                                         ready, frameNow, lastFm.scripted);
                    static bool sent = false;
                    if (command.cue && jumping.jumps && !sent) {
                        sent = true;
                        ++jumpSeq;
                        gap126.ObserveJump(o.centerZ);
                        LOGI("[gap126] impulse x=%.3f z=%.3f feet=%.3f vz=%.3f run=%.3f", o.x,o.z,o.feet,o.vz,running.run);
                    }
                    static auto logged = Phase::Stopped;
                    if (command.phase != logged) {
                        logged = command.phase;
                        LOGI("[gap126] phase=%d reason=%s x=%.3f z=%.3f feet=%.3f vy=%.3f vz=%.3f",
                             int(logged),command.reason,o.x,o.z,o.feet,o.vy,o.vz);
                    }
                    sv.stick[0]=command.x; sv.stick[1]=command.y;
                    sv.run_intensity = active && command.phase != Phase::Roof ? running.run : 0;
                    sv.jump_seq=jumpSeq;
                    if (jumping.active) jumping.ApplyHands(sv.head, sv.hand);
                    else running.ApplyHands(sv.head, sv.hand);
                }
            }
            sv.haptic_epoch=a.hapticEpoch; sv.haptic_ack=a.hapticAck; Write(a.views, sv, sv.host_time_ms); vpadUpdate(sv);
            FrameMeta sm{};
            if (Read(a.frame, &sm, GetTickCount64(), 2000) == ReadStatus::Ok && sm.frame_id && sm.frame_id != last_frame_id) { last_frame_id = sm.frame_id; lastFm = sm; rawFrameAt=NowMs(); ++nNew; if (req_id >= sm.request_frame_id) { lagSum += req_id - sm.request_frame_id; ++lagN; } }
            else ++nEmpty;
            ++nFrames;
            uint64_t t2 = NowMs();
            if (t2 - tStat >= 2000) {
                LOGI("SIM %.1f к/с | новых кадров игры %llu, пусто %llu | лаг пары %.1f запросов", nFrames * 1000.0 / (t2 - tStat), (unsigned long long)nNew, (unsigned long long)nEmpty, lagN ? (double)lagSum / lagN : 0.0);
                nFrames = nNew = nRepeat = nEmpty = nBad = 0; lagSum = lagN = 0; tStat = t2;
            }
            PumpHaptics(a,lastFm.haptic_packet,GetTickCount64(),false);
            if (simFps > 0) {   // ровный каденс как у XR: аккумулятор QPC (Sleep(1) до ~2 мс остатка, дальше спин), иначе свободный Sleep(13)
                static LARGE_INTEGER sfq = [] { LARGE_INTEGER f; QueryPerformanceFrequency(&f); timeBeginPeriod(1); return f; }();
                static LONGLONG nextTick = 0;
                LARGE_INTEGER nowT; QueryPerformanceCounter(&nowT);
                const LONGLONG step = sfq.QuadPart / (LONGLONG)(simFps + 0.5);
                if (nextTick == 0 || nowT.QuadPart - nextTick > step * 4) nextTick = nowT.QuadPart;
                nextTick += step;
                for (;;) {
                    QueryPerformanceCounter(&nowT);
                    const LONGLONG left = nextTick - nowT.QuadPart;
                    if (left <= 0) break;
                    if (left > sfq.QuadPart / 500) Sleep(1);
                }
            } else Sleep(13);
            continue;
        }
        if (!running) { Sleep(10); continue; }
        XrFrameState fs{XR_TYPE_FRAME_STATE}; XrFrameWaitInfo wi{XR_TYPE_FRAME_WAIT_INFO};
        if (XR_FAILED(xrWaitFrame(a.ses, &wi, &fs))) { LOGE("xrWaitFrame"); break; }
        XrFrameBeginInfo bi{XR_TYPE_FRAME_BEGIN_INFO}; xrBeginFrame(a.ses, &bi);
        ++nFrames;

        // 1) запрос позы для игры
        ViewsPayload v{};
        // 08.12 (3): позы — на ограниченное время (core/xr_pose_time.hpp), сдача кадра (xrEndFrame) — на fs.predictedDisplayTime.
        XrTime poseTime = fs.predictedDisplayTime;
        {   XrTime nowXr = 0; LARGE_INTEGER qpc; QueryPerformanceCounter(&qpc);
            if (a.qpcToTime && XR_FAILED(a.qpcToTime(a.inst, &qpc, &nowXr))) nowXr = 0;
            const auto pick = mevr::PickXrPoseTime(fs.predictedDisplayTime, nowXr); poseTime = pick.time;
            static bool wasClamped = false; static uint64_t tLead = 0; const uint64_t tn = NowMs();
            if (pick.clamped != wasClamped) { wasClamped = pick.clamped; LOGW("[xr-time] runtime предсказывает показ на %lld мс вперёд — позы %s", (long long)(pick.leadNs / 1000000), pick.clamped ? "берём на сейчас+50 мс" : "снова на время runtime"); }
            if (tn - tLead > 10000) { tLead = tn; LOGI("[xr-time] опережение предсказания %lld мс, период %lld мс%s", (long long)(pick.leadNs / 1000000), (long long)(fs.predictedDisplayPeriod / 1000000), pick.clamped ? " (ограничено)" : ""); } }
        XrViewLocateInfo li{XR_TYPE_VIEW_LOCATE_INFO}; li.viewConfigurationType = XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO; li.displayTime = poseTime; li.space = a.space;
        XrViewState vs{XR_TYPE_VIEW_STATE}; XrView xv[2] = {{XR_TYPE_VIEW}, {XR_TYPE_VIEW}}; uint32_t vc = 0;
        bool located = XR_SUCCEEDED(xrLocateViews(a.ses, &li, &vs, 2, &vc, xv)) && (vs.viewStateFlags & XR_VIEW_STATE_POSITION_VALID_BIT) && vc == 2;
        if (located) {
            v.frame_id = ++req_id; v.host_time_ms = GetTickCount64(); v.session_state = (uint32_t)state; v.flags = 1u | (a.stage ? 2u : 0u);
            v.rec_width = a.W; v.rec_height = a.H;
            for (int e = 0; e < 2; ++e) { v.eye[e].pose = ToPose(xv[e].pose); v.eye[e].fov = {xv[e].fov.angleLeft, xv[e].fov.angleRight, xv[e].fov.angleUp, xv[e].fov.angleDown}; }
            XrSpaceLocation hl{XR_TYPE_SPACE_LOCATION};
            const bool headLocated = XR_SUCCEEDED(xrLocateSpace(a.viewSpace, a.space, poseTime, &hl));
            if (headLocated) v.head = ToPose(hl.pose);
            const XrSpaceLocationFlags headFlags = XR_SPACE_LOCATION_POSITION_VALID_BIT | XR_SPACE_LOCATION_ORIENTATION_VALID_BIT | XR_SPACE_LOCATION_POSITION_TRACKED_BIT | XR_SPACE_LOCATION_ORIENTATION_TRACKED_BIT;
            const XrViewStateFlags viewFlags = XR_VIEW_STATE_POSITION_VALID_BIT | XR_VIEW_STATE_ORIENTATION_VALID_BIT | XR_VIEW_STATE_POSITION_TRACKED_BIT | XR_VIEW_STATE_ORIENTATION_TRACKED_BIT;
            const bool headTracked = headLocated && (hl.locationFlags & headFlags) == headFlags && (vs.viewStateFlags & viewFlags) == viewFlags;
            bool handTracked[2] = {false,false}; FillInput(a, v, poseTime, handTracked);
            SetViewsTracking(v, headTracked, handTracked[0], handTracked[1]);
            a.mc.Update(v,lastFm.ui_world!=0 && lastFm.mode==0); navArrowStrip(v); headRel(v,headTracked,handTracked[0] && handTracked[1],{poseTime,true}); a.mc.Mask(v); v.haptic_epoch=a.hapticEpoch; v.haptic_ack=a.hapticAck; Write(a.views, v, v.host_time_ms); vpadUpdate(v);
            if (a.mc.hostChanged) { a.mc.hostChanged = false; a.ApplyHandCfg(); }
            if (a.mc.open() && a.menuReady) { a.mc.Redraw(); if (a.mc.NeedUpload()) { a.menuOv.Upload(a.ctx.Get(), a.mc.px); a.mc.MarkUploaded(); } }
        }

        if (!located) { poseClock.Reset();gestureClock.Reset();gbridge.Reset(); sessionReset=true; gwb = {}; jumpHold = 0; crouch.Reset(); }

        // 2) последний готовый кадр игры
        FrameMeta m{};
        const bool frameReadable=Read(a.frame, &m, GetTickCount64(), 2000) == ReadStatus::Ok;
        const auto resourceAction=frameResources.Accept(frameReadable,m.frame_id,&m.shared_handle[0][0]);
        if(resourceAction==FrameResourceAction::Invalidate) { a.shared.clear(); haveFrame=false; cur={}; last_frame_id=0; }
        else if(resourceAction==FrameResourceAction::Replace) a.shared.clear();
        if (frameReadable && m.frame_id && m.frame_id != last_frame_id) {
            last_frame_id = m.frame_id; lastFm = m;  cur = m; haveFrame = true; ++nNew;
            if (req_id >= m.request_frame_id) { lagSum += req_id - m.request_frame_id; ++lagN; }
        } else if (haveFrame) ++nRepeat;
        else ++nEmpty;

        PumpHaptics(a,lastFm.haptic_packet,GetTickCount64(),running&&state==XR_SESSION_STATE_FOCUSED);

        // 3) показ
        XrCompositionLayerProjectionView pv[2] = {{XR_TYPE_COMPOSITION_LAYER_PROJECTION_VIEW}, {XR_TYPE_COMPOSITION_LAYER_PROJECTION_VIEW}};
        XrCompositionLayerQuad quad{XR_TYPE_COMPOSITION_LAYER_QUAD}; XrCompositionLayerProjection proj{XR_TYPE_COMPOSITION_LAYER_PROJECTION}; const XrCompositionLayerBaseHeader* layers[1]; uint32_t nl = 0;
        if (fs.shouldRender && haveFrame && !noLayer && cur.slot < 2) {
            ID3D11Texture2D* src[2] = {OpenShared(a, cur.shared_handle[cur.slot][0]), OpenShared(a, cur.shared_handle[cur.slot][1])};
            if (src[0] && src[1]) {
                bool ok = true;
                for (int e = 0; e < 2 && ok; ++e) {
                    uint32_t idx = 0; XrSwapchainImageAcquireInfo ai{XR_TYPE_SWAPCHAIN_IMAGE_ACQUIRE_INFO};
                    ok = XR_SUCCEEDED(xrAcquireSwapchainImage(a.sc[e], &ai, &idx));
                    if (!ok) break;
                    XrSwapchainImageWaitInfo swi{XR_TYPE_SWAPCHAIN_IMAGE_WAIT_INFO}; swi.timeout = XR_INFINITE_DURATION; xrWaitSwapchainImage(a.sc[e], &swi);
                    a.ctx->CopyResource(a.imgs[e][idx].texture, src[e]);
                    if (a.handsOn && a.mc.HostValue("host.hands", 0) > 0.5 && a.hands.ready() && cur.mode == 0 && located) {
                        mevr::HandDraw hd[2]; for (int h = 0; h < 2; ++h) { hd[h].valid = (v.aim_valid >> h) & 1u; hd[h].grip = v.hand[h]; hd[h].aim = v.aim_dir[h]; hd[h].closed = v.grip[h]; }
                        mevr::EyeDraw ed; ed.pose = cur.used[e].pose; ed.left = cur.used[e].fov.left; ed.right = cur.used[e].fov.right; ed.up = cur.used[e].fov.up; ed.down = cur.used[e].fov.down;
                        mevr::BoardDraw bdw;
                        { mevr::BoardPoseIn bi; bi.state = cur.board.state; bi.hand = cur.board.hand; bi.from_air = cur.board.from_air; bi.place_t = cur.board.place_t; bi.dir_x = cur.board.dir_x; bi.dir_z = cur.board.dir_z;
                          bi.head[0] = v.head.p.x; bi.head[1] = v.head.p.y; bi.head[2] = v.head.p.z;
                          const mevr::Vec3 hf = mevr::Rotate(v.head.q, mevr::Vec3{0, 0, -1}); bi.head_fwd_x = hf.x; bi.head_fwd_z = hf.z;
                          for (int h = 0; h < 2; ++h) { bi.hand_pos[h][0] = v.hand[h].p.x; bi.hand_pos[h][1] = v.hand[h].p.y; bi.hand_pos[h][2] = v.hand[h].p.z; bi.hand_aim[h][0] = v.aim_dir[h].x; bi.hand_aim[h][1] = v.aim_dir[h].y; bi.hand_aim[h][2] = v.aim_dir[h].z; }
                          bi.floor_y = (v.flags & 2u) ? 0.f : -1.6f;   // STAGE: пол в 0, LOCAL: пол на 1.6 м ниже начала
                          const mevr::BoardPoseOut bo = mevr::BoardPose(bi);
                          if (bo.visible) { bdw.valid = true; bdw.p = {bo.p[0], bo.p[1], bo.p[2]}; bdw.f = {bo.f[0], bo.f[1], bo.f[2]}; bdw.u = {bo.u[0], bo.u[1], bo.u[2]}; bdw.r = {bo.r[0], bo.r[1], bo.r[2]}; } }
                        a.hands.Draw(a.dev.Get(), a.ctx.Get(), a.imgs[e][idx].texture, (DXGI_FORMAT)a.fmt, a.W, a.H, ed, hd, &bdw);
                    }
                    if (a.mc.open() && a.menuReady && cur.mode == 0 && located) {   // меню: панель в мире поверх кадра
                        mevr::EyeDraw me; me.pose = cur.used[e].pose; me.left = cur.used[e].fov.left; me.right = cur.used[e].fov.right; me.up = cur.used[e].fov.up; me.down = cur.used[e].fov.down;
                        a.menuOv.Draw(a.dev.Get(), a.ctx.Get(), a.imgs[e][idx].texture, (DXGI_FORMAT)a.fmt, a.W, a.H, me, a.mc.panel);
                    }
                    XrSwapchainImageReleaseInfo ri{XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO}; xrReleaseSwapchainImage(a.sc[e], &ri);
                    pv[e].pose = ToXr(cur.used[e].pose); pv[e].fov = {cur.used[e].fov.left, cur.used[e].fov.right, cur.used[e].fov.up, cur.used[e].fov.down};
                    pv[e].subImage.swapchain = a.sc[e]; pv[e].subImage.imageRect = {{0, 0}, {(int32_t)a.W, (int32_t)a.H}};
                }
                static mevr::FlatPointer flatPtr; static int lastMode = -1;
                if (cur.mode != lastMode) { lastMode = cur.mode; LOGI("режим кадра: %s (flatPlaced=%d меню=%d)", cur.mode == 1 ? "плоский экран (меню/видео/загрузка)" : "стерео", (int)flatPlaced, (int)a.mc.open()); }
                { static ULONGLONG tp = 0, nowp = NowMs(); nowp = NowMs(); if (nowp - tp > 2000 && (flatPtr.hits || flatPtr.noWin || flatPtr.keyCount)) { tp = nowp; LOGI("указка плашки: попаданий %u, окно не найдено %u, окно не активно %u, сдвигов %u, кликов %u, клавиш %u, захватов фокуса %u, цель клиент=(%d,%d) окно=%dx%d u=%.3f v=%.3f, промахов курсора %u (откл. %d,%d)", flatPtr.hits, flatPtr.noWin, flatPtr.noFg, flatPtr.moves, flatPtr.clicks, flatPtr.keyCount, flatPtr.focusGrabs, flatPtr.dbgSx, flatPtr.dbgSy, flatPtr.dbgCw, flatPtr.dbgCh, flatPtr.dbgU, flatPtr.dbgV, flatPtr.cursorMiss, flatPtr.missDx, flatPtr.missDy); } }
                if (cur.mode == 0) flatPlaced = false;
                if (a.mc.open() || (cur.mode == 0 && !cur.ui_world)) flatPtr.Release();
                if (cur.mode == 0 && cur.ui_world && located && !a.mc.open()) {   // главное меню в стерео: плашка интерфейса закреплена в мире — указка и стик влево/вправо
                    const float hy = cur.ui_yaw * 0.5f;
                    flatPtr.Update(v, mevr::Vec3{cur.ui_pos[0], cur.ui_pos[1], cur.ui_pos[2]}, mevr::Quat{0, std::sin(hy), 0, std::cos(hy)}, cur.ui_w, 0.f, 1.f, 1.f, true);
                    flatPtr.Keys(v);
                }
                if (ok && cur.mode == 1) {   // плоский кадр (видео/загрузка): head-locked экран перед глазами
                    a.ctx->Flush();
                    quad = {XR_TYPE_COMPOSITION_LAYER_QUAD}; quad.eyeVisibility = XR_EYE_VISIBILITY_BOTH;
                    // экран закреплён в мире (STAGE) там, куда смотрела голова при входе в плоский режим
                    if (!flatPlaced && located) {
                        const float yw = HeadYawXr(v.head.q); const float c = std::cos(yw * 0.5f), sn = std::sin(yw * 0.5f);
                        flatPose.orientation = {0, sn, 0, c};
                        flatPose.position = {v.head.p.x - std::sin(yw) * 2.0f, v.head.p.y, v.head.p.z - std::cos(yw) * 2.0f};
                        flatPlaced = true;
                    }
                    quad.space = flatPlaced ? a.space : a.viewSpace;
                    quad.subImage.swapchain = a.sc[0]; quad.subImage.imageRect = {{0, 0}, {(int32_t)a.W, (int32_t)a.H}};
                    if (flatPlaced) quad.pose = flatPose; else { quad.pose.orientation = {0, 0, 0, 1}; quad.pose.position = {0, 0, -2.0f}; }
                    quad.size = {3.2f, 3.2f * (float)a.H / (float)a.W};
                    if (flatPlaced && located && !a.mc.open()) flatPtr.Keys(v);
                    if (flatPlaced && located && !a.mc.open()) flatPtr.Update(v, mevr::Vec3{flatPose.position.x, flatPose.position.y, flatPose.position.z}, mevr::Quat{flatPose.orientation.x, flatPose.orientation.y, flatPose.orientation.z, flatPose.orientation.w}, quad.size.width, quad.size.height, (float)a.W, (float)a.H);   // указка на плоской плашке (главное меню ME)
                    if (flatPlaced && located) flatPtr.AnyButton(v, !a.mc.open());   // «нажми любую кнопку»: фокус и Enter
                    layers[0] = (const XrCompositionLayerBaseHeader*)&quad; nl = 1;
                }
                else if (ok) { a.ctx->Flush(); proj.space = a.space; proj.viewCount = 2; proj.views = pv; layers[0] = (const XrCompositionLayerBaseHeader*)&proj; nl = 1; }
                else ++nBad;
            } else ++nBad;
        }
        XrFrameEndInfo ei{XR_TYPE_FRAME_END_INFO}; ei.displayTime = fs.predictedDisplayTime; ei.environmentBlendMode = XR_ENVIRONMENT_BLEND_MODE_OPAQUE; ei.layerCount = nl; ei.layers = nl ? layers : nullptr;
        xrEndFrame(a.ses, &ei);

        uint64_t now = NowMs();
        if (now - tStat >= 2000) {
            LOGI("XR %.1f к/с | новых кадров игры %llu, повторов %llu, пусто %llu, ошибок %llu | лаг пары %.1f запросов | state %d", nFrames * 1000.0 / (now - tStat),
                 (unsigned long long)nNew, (unsigned long long)nRepeat, (unsigned long long)nEmpty, (unsigned long long)nBad, lagN ? (double)lagSum / lagN : 0.0, (int)state);
            nFrames = nNew = nRepeat = nEmpty = nBad = 0; lagSum = lagN = 0; tStat = now;
        }
    }
    if(!sessionRecorder.Close())LOGW("session recorder final save failed: %s",sessionRecorder.error.c_str());
    LOGI("mevr_host завершён");
    PumpHaptics(a,{},GetTickCount64(),false);
    if (a.ses) xrDestroySession(a.ses);
    if (a.inst) xrDestroyInstance(a.inst);
    return 0;
}
