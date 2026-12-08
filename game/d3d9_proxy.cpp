#define _CRT_SECURE_NO_WARNINGS
// mevr: Ð¿Ñ€Ð¾ÐºÑÐ¸ d3d9.dll Ð´Ð»Ñ Mirror's Edge (x86).
// Ð­Ñ‚Ð°Ð¿ M1: Ð¿Ð¾Ð´Ð¼ÐµÐ½Ð¸Ñ‚ÑŒ ÑƒÑÑ‚Ñ€Ð¾Ð¹ÑÑ‚Ð²Ð¾ Ð½Ð° D3D9Ex (Ð½ÑƒÐ¶ÐµÐ½ shared-handle Ð´Ð»Ñ GPU-Ð¿ÐµÑ€ÐµÐ´Ð°Ñ‡Ð¸ ÐºÐ°Ð´Ñ€Ð° Ð² 64-Ð±Ð¸Ñ‚Ð½Ñ‹Ð¹ Ñ…Ð¾ÑÑ‚),
// Ð¿ÐµÑ€ÐµÐ²Ð¾Ð´Ñ MANAGED-Ñ€ÐµÑÑƒÑ€ÑÑ‹ Ð² DEFAULT|DYNAMIC. Ð˜Ð³Ñ€Ð° Ð´Ð¾Ð»Ð¶Ð½Ð° Ñ€Ð°Ð±Ð¾Ñ‚Ð°Ñ‚ÑŒ Ñ‚Ð°Ðº Ð¶Ðµ, ÐºÐ°Ðº Ð±ÐµÐ· Ð¼Ð¾Ð´Ð°.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <d3d9.h>
#include <windows.h>
#include <mmsystem.h>
#include <atomic>
#include <cstdarg>
#include <cstdio>
#include <string>
#include <unordered_map>
#include "../core/shader_scan.hpp"
#include "../core/mouse_scale.hpp"
#include "../core/logger.hpp"
#include "../core/run_witness_file.hpp"
#include "../core/quiet_log.hpp"
#include "synthetic_modes.hpp"
#include "frame_out.hpp"
#include "engine.hpp"
#include "body_service.hpp"
#include "game_tick.hpp"
#include "ui_tick.hpp"
#include "trace_probe.hpp"
#include "shadow.hpp"
#include "drive_service.hpp"
#include "../core/eye_matrix.hpp"
#include "../core/fps_dist.hpp"

namespace {

// ---------- Ð»Ð¾Ð³ ----------
struct FileSink : mevr::LogSink {
    FILE* f = nullptr;
    uint64_t size = 0;
    std::wstring path;
    void Open() {
        wchar_t base[MAX_PATH];
        DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", base, MAX_PATH);
        std::wstring dir = (n ? std::wstring(base) : std::wstring(L".")) + L"\\MeVR";
        CreateDirectoryW(dir.c_str(), nullptr);
        path = dir + L"\\mevr.log";
        f = _wfopen(path.c_str(), L"ab");
        if (f) { fseek(f, 0, SEEK_END); size = (uint64_t)ftell(f); }
    }
    void Append(const std::string& line) override { if (f) { fwrite(line.data(), 1, line.size(), f); fflush(f); size += line.size(); } }
    uint64_t Size() override { return size; }
    void RotateToBackup() override {
        if (f) fclose(f);
        std::wstring bak = path + L".1";
        DeleteFileW(bak.c_str());
        MoveFileW(path.c_str(), bak.c_str());
        f = _wfopen(path.c_str(), L"ab");
        size = 0;
    }
} g_sink;
mevr::Logger* g_log = nullptr;
DWORD g_t0 = 0;
void Log(mevr::LogLevel lv, const char* fmt, ...) {
    if (!g_log) return;
    char buf[1024];
    va_list ap; va_start(ap, fmt); vsnprintf(buf, sizeof buf, fmt, ap); va_end(ap);
    g_log->Write(lv, GetTickCount() - g_t0, buf);
}
#define LOGI(...) Log(mevr::LogLevel::Info, __VA_ARGS__)
#define LOGW(...) Log(mevr::LogLevel::Warn, __VA_ARGS__)
#define LOGE(...) Log(mevr::LogLevel::Error, __VA_ARGS__)

mevr_game::FrameOut g_out;
static HWND g_gameHwnd = nullptr;
static bool g_gtHook = false;
static mevr_game::TraceProbe g_traceProbe;
static mevr_game::Shadow g_shadow;
static bool g_shadowOn = false;
static mevr_game::DriveService g_drive;
static void GtHandler(uint32_t self);
static void UiHandler(uint32_t self);
mevr_game::EngineLink g_eng;
mevr_game::BodyService g_body;
// Проба [perf]: доля времени игрового потока в нашем тике и в записи лога (только чтение, раз в 5 с).
static double g_perfLogMs = 0; static long g_perfLogN = 0;
static double PerfNowMs() { LARGE_INTEGER q, f; QueryPerformanceCounter(&q); QueryPerformanceFrequency(&f); return 1000.0 * double(q.QuadPart) / double(f.QuadPart); }
static void GtHandler(uint32_t self) {
    const double t0 = PerfNowMs();
    mevr_game::UiTick::Install(g_eng,&UiHandler);mevr_game::HudBlurTick::Install(g_eng);g_traceProbe.Tick(g_eng, self); if (g_shadowOn) g_shadow.Tick(g_eng, self); if (g_drive.enabled) g_drive.Tick(g_eng, self);
    static double acc = 0, mx = 0, win = 0; static long n = 0; const double t1 = PerfNowMs(), d = t1 - t0; acc += d; if (d > mx) mx = d; ++n;
    if (win == 0) win = t1;
    if (t1 - win >= 5000) { { auto& rfp = g_eng.refl(); LOGI("[perf] карта классов: пересборок=%ld пропущено=%ld последнее_имя=%s", rfp.classRebuilds, rfp.classMissSkipped, rfp.lastMissName.c_str()); }
        LOGI("[perf] хуки: ProcessEvent вызовов=%ld в нашем коде=%.2f мс (перехват=%d) | OnPose вызовов=%ld всего=%.2f мс", mevr_game::HookPerf::peCalls, mevr_game::HookPerf::preMs, (int)mevr_game::PeHook::installed, mevr_game::HookPerf::poseN, mevr_game::HookPerf::poseMs);
        mevr_game::HookPerf::peCalls = 0; mevr_game::HookPerf::preMs = 0; mevr_game::HookPerf::poseN = 0; mevr_game::HookPerf::poseMs = 0;
        LOGI("[perf] 5с: тиков=%ld наш_тик ср=%.3f мс макс=%.2f мс | лог: строк=%ld всего=%.2f мс (%.2f мс/с)", n, acc / n, mx, g_perfLogN, g_perfLogMs, g_perfLogMs / ((t1 - win) / 1000.0)); acc = mx = 0; n = 0; g_perfLogMs = 0; g_perfLogN = 0; win = t1; }
}
static void UiHandler(uint32_t) { if(g_drive.enabled)g_drive.TickUi(g_eng); }
mevr_game::Stereo g_st;
void FrameLog(int lv, const char* t) { Log(lv == 2 ? mevr::LogLevel::Error : lv == 1 ? mevr::LogLevel::Warn : mevr::LogLevel::Info, "%s", t); }

// ---------- Ð¿Ð°Ñ‚Ñ‡ vtable ----------
template <class F>
bool PatchSlot(void* obj, int slot, F hook, F* orig) {
    void** vt = *reinterpret_cast<void***>(obj);
    DWORD old;
    if (!VirtualProtect(&vt[slot], sizeof(void*), PAGE_EXECUTE_READWRITE, &old)) return false;
    if (orig) *orig = reinterpret_cast<F>(vt[slot]);
    vt[slot] = reinterpret_cast<void*>(hook);
    VirtualProtect(&vt[slot], sizeof(void*), old, &old);
    return true;
}

// ---------- Ð¾Ñ€Ð¸Ð³Ð¸Ð½Ð°Ð»Ñ‹ ----------
using CreateDevice_t = HRESULT(WINAPI*)(IDirect3D9*, UINT, D3DDEVTYPE, HWND, DWORD, D3DPRESENT_PARAMETERS*, IDirect3DDevice9**);
using CreateTexture_t = HRESULT(WINAPI*)(IDirect3DDevice9*, UINT, UINT, UINT, DWORD, D3DFORMAT, D3DPOOL, IDirect3DTexture9**, HANDLE*);
using CreateVolumeTexture_t = HRESULT(WINAPI*)(IDirect3DDevice9*, UINT, UINT, UINT, UINT, DWORD, D3DFORMAT, D3DPOOL, IDirect3DVolumeTexture9**, HANDLE*);
using CreateCubeTexture_t = HRESULT(WINAPI*)(IDirect3DDevice9*, UINT, UINT, DWORD, D3DFORMAT, D3DPOOL, IDirect3DCubeTexture9**, HANDLE*);
using CreateVertexBuffer_t = HRESULT(WINAPI*)(IDirect3DDevice9*, UINT, DWORD, DWORD, D3DPOOL, IDirect3DVertexBuffer9**, HANDLE*);
using CreateIndexBuffer_t = HRESULT(WINAPI*)(IDirect3DDevice9*, UINT, DWORD, D3DFORMAT, D3DPOOL, IDirect3DIndexBuffer9**, HANDLE*);
using Reset_t = HRESULT(WINAPI*)(IDirect3DDevice9*, D3DPRESENT_PARAMETERS*);
using Present_t = HRESULT(WINAPI*)(IDirect3DDevice9*, const RECT*, const RECT*, HWND, const RGNDATA*);

CreateDevice_t o_CreateDevice;
CreateTexture_t o_CreateTexture;
CreateVolumeTexture_t o_CreateVolumeTexture;
CreateCubeTexture_t o_CreateCubeTexture;
CreateVertexBuffer_t o_CreateVertexBuffer;
CreateIndexBuffer_t o_CreateIndexBuffer;
Reset_t o_Reset;
Present_t o_Present;
using SetVSF_t = HRESULT(WINAPI*)(IDirect3DDevice9*, UINT, const float*, UINT);
SetVSF_t o_SetVSF;
SetVSF_t o_SetPSF;
extern bool g_trace; extern int g_traceN;
static bool TraceConsts() { static int on = -1; if (on < 0) { char b[8]; on = GetEnvironmentVariableA("MEVR_TRACEC", b, 8) ? 1 : 0; } return on == 1; }   // MEVR_TRACEC=1: в трассировке кадра писать и загрузки VS/PS-констант
using DP_t = HRESULT(WINAPI*)(IDirect3DDevice9*, D3DPRIMITIVETYPE, UINT, UINT);
using DIP_t = HRESULT(WINAPI*)(IDirect3DDevice9*, D3DPRIMITIVETYPE, INT, UINT, UINT, UINT, UINT);
using DPUP_t = HRESULT(WINAPI*)(IDirect3DDevice9*, D3DPRIMITIVETYPE, UINT, const void*, UINT);
using DIPUP_t = HRESULT(WINAPI*)(IDirect3DDevice9*, D3DPRIMITIVETYPE, UINT, UINT, UINT, const void*, D3DFORMAT, const void*, UINT);
using SetRT_t = HRESULT(WINAPI*)(IDirect3DDevice9*, DWORD, IDirect3DSurface9*);
using CreatePS_t = HRESULT(WINAPI*)(IDirect3DDevice9*, const DWORD*, IDirect3DPixelShader9**);
using SetPS_t = HRESULT(WINAPI*)(IDirect3DDevice9*, IDirect3DPixelShader9*);
CreatePS_t o_CreatePS; SetPS_t o_SetPS;
using CreateVS_t = HRESULT(WINAPI*)(IDirect3DDevice9*, const DWORD*, IDirect3DVertexShader9**);
using SetVS_t = HRESULT(WINAPI*)(IDirect3DDevice9*, IDirect3DVertexShader9*);
CreateVS_t o_CreateVS; SetVS_t o_SetVS;
DP_t o_DP; DIP_t o_DIP; DPUP_t o_DPUP; DIPUP_t o_DIPUP; SetRT_t o_SetRT;

struct Stats {
    std::atomic<long> managed_tex{0}, managed_vol{0}, managed_cube{0}, managed_vb{0}, managed_ib{0};
    std::atomic<long> fallback_ok{0}, failed{0}, frames{0};
} S;

// MANAGED -> DEFAULT|DYNAMIC; Ð¿Ñ€Ð¸ Ð¾Ñ‚ÐºÐ°Ð·Ðµ Ð´Ñ€Ð°Ð¹Ð²ÐµÑ€Ð° Ð¿Ñ€Ð¾Ð±ÑƒÐµÐ¼ Ð±ÐµÐ· DYNAMIC (Lock Ñ‚Ð¾Ð³Ð´Ð° Ð¼Ð¾Ð¶ÐµÑ‚ Ð½Ðµ Ñ€Ð°Ð±Ð¾Ñ‚Ð°Ñ‚ÑŒ â€” Ð»Ð¾Ð³Ð¸Ñ€ÑƒÐµÐ¼).
template <class Fn>
HRESULT TranslateManaged(const char* what, DWORD* usage, D3DPOOL* pool, Fn&& create) {
    if (*pool != D3DPOOL_MANAGED) return create(*usage, *pool);
    DWORD u = *usage;
    const bool autogen = (u & D3DUSAGE_AUTOGENMIPMAP) != 0;
    HRESULT hr = create(autogen ? u : (u | D3DUSAGE_DYNAMIC), D3DPOOL_DEFAULT);
    if (SUCCEEDED(hr)) return hr;
    hr = create(u & ~D3DUSAGE_DYNAMIC, D3DPOOL_DEFAULT);
    if (SUCCEEDED(hr)) { ++S.fallback_ok; if (S.fallback_ok < 20) LOGW("%s: managed->default without DYNAMIC (usage=%08lx)", what, u); return hr; }
    ++S.failed;
    if (S.failed < 20) LOGE("%s: managed translation failed hr=%08lx usage=%08lx", what, hr, u);
    return hr;
}

HRESULT WINAPI H_CreateTexture(IDirect3DDevice9* d, UINT w, UINT h, UINT lv, DWORD usage, D3DFORMAT fmt, D3DPOOL pool, IDirect3DTexture9** out, HANDLE* sh) {
    if (pool == D3DPOOL_MANAGED) ++S.managed_tex;
    return TranslateManaged("CreateTexture", &usage, &pool, [&](DWORD u, D3DPOOL p) { return o_CreateTexture(d, w, h, lv, u, fmt, p, out, sh); });
}
HRESULT WINAPI H_CreateVolumeTexture(IDirect3DDevice9* d, UINT w, UINT h, UINT dep, UINT lv, DWORD usage, D3DFORMAT fmt, D3DPOOL pool, IDirect3DVolumeTexture9** out, HANDLE* sh) {
    if (pool == D3DPOOL_MANAGED) ++S.managed_vol;
    return TranslateManaged("CreateVolumeTexture", &usage, &pool, [&](DWORD u, D3DPOOL p) { return o_CreateVolumeTexture(d, w, h, dep, lv, u, fmt, p, out, sh); });
}
HRESULT WINAPI H_CreateCubeTexture(IDirect3DDevice9* d, UINT edge, UINT lv, DWORD usage, D3DFORMAT fmt, D3DPOOL pool, IDirect3DCubeTexture9** out, HANDLE* sh) {
    if (pool == D3DPOOL_MANAGED) ++S.managed_cube;
    return TranslateManaged("CreateCubeTexture", &usage, &pool, [&](DWORD u, D3DPOOL p) { return o_CreateCubeTexture(d, edge, lv, u, fmt, p, out, sh); });
}
HRESULT WINAPI H_CreateVertexBuffer(IDirect3DDevice9* d, UINT len, DWORD usage, DWORD fvf, D3DPOOL pool, IDirect3DVertexBuffer9** out, HANDLE* sh) {
    if (pool == D3DPOOL_MANAGED) ++S.managed_vb;
    return TranslateManaged("CreateVertexBuffer", &usage, &pool, [&](DWORD u, D3DPOOL p) { return o_CreateVertexBuffer(d, len, u, fvf, p, out, sh); });
}
HRESULT WINAPI H_CreateIndexBuffer(IDirect3DDevice9* d, UINT len, DWORD usage, D3DFORMAT fmt, D3DPOOL pool, IDirect3DIndexBuffer9** out, HANDLE* sh) {
    if (pool == D3DPOOL_MANAGED) ++S.managed_ib;
    return TranslateManaged("CreateIndexBuffer", &usage, &pool, [&](DWORD u, D3DPOOL p) { return o_CreateIndexBuffer(d, len, u, fmt, p, out, sh); });
}

static void RefreshSpecEvery();
void ForceWindowed(D3DPRESENT_PARAMETERS* pp) {
    pp->Windowed = TRUE;
    pp->FullScreen_RefreshRateInHz = 0;
    pp->PresentationInterval = D3DPRESENT_INTERVAL_IMMEDIATE;   // темп задаёт лимитер (fps_cap), не монитор
}

HRESULT WINAPI H_Reset(IDirect3DDevice9* d, D3DPRESENT_PARAMETERS* pp) {
    g_out.ReleaseGpu(); g_out.failed = false; g_st.ReleaseUiTex(); g_st.uiTexFail = false; g_st.ReleaseLens();
    if (pp) ForceWindowed(pp);
    HRESULT hr = static_cast<IDirect3DDevice9Ex*>(d)->ResetEx(pp, nullptr);
    LOGI("Reset -> ResetEx hr=%08lx (%ux%u)", hr, pp ? pp->BackBufferWidth : 0, pp ? pp->BackBufferHeight : 0);
    if (SUCCEEDED(hr)) {
        IDirect3DSurface9* bb = nullptr; IDirect3DSurface9* rt = nullptr;
        D3DSURFACE_DESC bd{}, rd{};
        const bool gotBb = SUCCEEDED(d->GetBackBuffer(0,0,D3DBACKBUFFER_TYPE_MONO,&bb)) && bb && SUCCEEDED(bb->GetDesc(&bd));
        const bool gotRt = SUCCEEDED(d->GetRenderTarget(0,&rt)) && rt && SUCCEEDED(rt->GetDesc(&rd));
        const bool applied = mevr_game::ResetSceneDimensions(hr,gotBb,bd.Width,bd.Height,g_st.sceneW,g_st.sceneH);
        if (gotRt) { g_st.rtW=rd.Width; g_st.rtH=rd.Height; g_st.rtIsBB=(rt==bb); }
        g_st.eyeValid=false; g_st.frameDup=0; g_st.frameSpecDraws=0;
        LOGI("[render-reset] actual backbuffer=%ux%u valid=%d; target=%ux%u valid=%d scene=%ux%u applied=%d",
             bd.Width,bd.Height,(int)gotBb,rd.Width,rd.Height,(int)gotRt,g_st.sceneW,g_st.sceneH,(int)applied);
        if (rt) rt->Release(); if (bb) bb->Release();
    }
    return hr;
}


// ---------- probe: where does the scene matrix live (MEVR_PROBE=1) ----------
struct RegStat { long uploads = 0, ok = 0, ok_t = 0; mevr::SceneCam last; };
RegStat g_reg[256];
bool g_probe = false; bool g_camlog = false; bool g_quiet = false;   // g_quiet: MEVR_QUIET=1 — без диагностического шума (запуск со спектатором)
HRESULT WINAPI H_SetPSF(IDirect3DDevice9* d, UINT start, const float* data, UINT cnt) {
    if (data && !g_st.inDup) for (UINT k = 0; k < cnt && start + k < 32; ++k) for (int i = 0; i < 4; ++i) g_st.psc[start + k][i] = data[k * 4 + i];
    if (g_trace && TraceConsts() && data && cnt) LOGI("trace-psf before #%d c%u n=%u | %.4f %.4f %.4f %.4f", g_traceN, start, cnt, data[0], data[1], data[2], data[3]);
    return o_SetPSF(d, start, data, cnt);
}
HRESULT WINAPI H_SetVSF(IDirect3DDevice9* d, UINT start, const float* data, UINT cnt) {
    if (g_trace && TraceConsts() && data && cnt) LOGI("trace-vsf before #%d c%u n=%u | %.4f %.4f %.4f %.4f", g_traceN, start, cnt, data[0], data[1], data[2], data[3]);
    if (g_trace && TraceConsts() && data && start <= 233 && cnt > 233 - start) { const float* v = data + (233 - start) * 4; LOGI("trace-vsf-translation before #%d c233 | %.4f %.4f %.4f %.4f", g_traceN, v[0], v[1], v[2], v[3]); }
    if (g_trace && TraceConsts() && data && start <= 8 && cnt > 8 - start) { const float* v = data + (8 - start) * 4; LOGI("trace-vsf-translation8 before #%d c8 | %.4f %.4f %.4f %.4f", g_traceN, v[0], v[1], v[2], v[3]); }
    if (g_st.enabled) g_st.OnConstants(start, data, cnt);
    if (data && !g_st.inDup) for (UINT k = 0; k < cnt && start + k < 32; ++k) for (int i = 0; i < 4; ++i) g_st.vsc[start + k][i] = data[k * 4 + i];
    if (g_probe && data && cnt >= 4) {
        for (UINT k = 0; k + 4 <= cnt; k += 4) {
            UINT reg = start + k;
            if (reg >= 256) break;
            RegStat& r = g_reg[reg];
            ++r.uploads;
            mevr::SceneCam c;
            if (mevr::DecomposeScene(data + k * 4, &c)) { ++r.ok; r.last = c; }
            else {
                float t[16];
                for (int i = 0; i < 4; ++i) for (int j = 0; j < 4; ++j) t[i * 4 + j] = data[k * 4 + j * 4 + i];
                if (mevr::DecomposeScene(t, &c)) { ++r.ok_t; r.last = c; }
            }
        }
    }
    return o_SetVSF(d, start, data, cnt);
}
void DumpProbe(long frame) {
    for (int i = 0; i < 256; ++i) {
        RegStat& r = g_reg[i];
        if (r.ok || r.ok_t)
            LOGI("probe frame %ld reg c%d: uploads %ld, scene-like %ld (transposed %ld) | cam pos %.0f %.0f %.0f fwd %.2f %.2f %.2f fx %.3f fy %.3f", frame, i, r.uploads, r.ok, r.ok_t,
                 r.last.pos.x, r.last.pos.y, r.last.pos.z, r.last.fwd.x, r.last.fwd.y, r.last.fwd.z, r.last.fx, r.last.fy);
        r = RegStat{};
    }
}


std::unordered_map<void*, int> g_psKind;   // 1 — читает экран по ScreenPositionScaleBias, 2 — ещё и восстанавливает мир (тени)
std::unordered_map<void*, int> g_shId;   // vs/ps pointer -> порядковый номер (для трассировки)
void* g_curVs = nullptr; void* g_curPs = nullptr;
std::unordered_map<void*, bool> g_vsScene;   // vertex shader -> берёт позицию из c0..c3
long g_vsCreated = 0, g_vsSceneCount = 0;
// MEVR_SHDUMP=1: байткод шейдеров в %LOCALAPPDATA%\MeVR\sh\{vs|ps}<id>.bin (id совпадает с vsid/psid трассировки) для дизассемблирования
static void DumpShader(const char* kind, int id, const DWORD* fn) {
    static int on = -1; if (on < 0) { char b[8]; on = GetEnvironmentVariableA("MEVR_SHDUMP", b, 8) ? 1 : 0; }
    if (!on || !fn) return;
    size_t n = 0; while (n < 200000 && fn[n] != 0x0000FFFFu) ++n; ++n;
    wchar_t dir[MAX_PATH]; GetEnvironmentVariableW(L"LOCALAPPDATA", dir, MAX_PATH); wcscat_s(dir, L"\\MeVR\\sh"); CreateDirectoryW(dir, nullptr);
    wchar_t path[MAX_PATH]; swprintf_s(path, L"%s\\%S%d.bin", dir, kind, id);
    FILE* f = nullptr; if (!_wfopen_s(&f, path, L"wb") && f) { fwrite(fn, 4, n, f); fclose(f); }
}
std::unordered_map<void*, int> g_vsKind;   // 1 — дымка (InvViewProj+ViewOrigin), 2 — высотный туман (ScreenToWorld+CameraPosition+ScreenPositionScaleBias)
HRESULT WINAPI H_CreateVS(IDirect3DDevice9* d, const DWORD* fn, IDirect3DVertexShader9** out) {
    HRESULT hr = o_CreateVS(d, fn, out);
    if (SUCCEEDED(hr) && out && *out) {
        const bool sc = mevr::VsUsesSceneMatrix(reinterpret_cast<const uint32_t*>(fn));
        {   // классификация полноэкранных проходов по именам констант в байткоде
            size_t n = 0; while (n < 200000 && fn[n] != 0x0000FFFFu) ++n;
            auto has = [&](const char* s) { const size_t l = strlen(s); const char* b = (const char*)fn; for (size_t i = 0; i + l <= n * 4; ++i) if (!memcmp(b + i, s, l)) return true; return false; };
            if (!sc && has("InvViewProj") && has("ViewOrigin")) g_vsKind[*out] = 1;
            else if (!sc && has("ScreenToWorld") && has("CameraPosition") && has("ScreenPositionScaleBias")) g_vsKind[*out] = 2;
        }
        g_vsScene[*out] = sc; DumpShader("vs", (int)g_shId.size(), fn); g_shId[*out] = (int)g_shId.size(); ++g_vsCreated; if (sc) ++g_vsSceneCount;
    }
    return hr;
}
HRESULT WINAPI H_CreatePS(IDirect3DDevice9* d, const DWORD* fn, IDirect3DPixelShader9** out) {
    HRESULT hr = o_CreatePS(d, fn, out);
    if (SUCCEEDED(hr) && out && *out) {
        size_t n = 0; while (n < 200000 && fn[n] != 0x0000FFFFu) ++n;
        auto has = [&](const char* s) { const size_t l = strlen(s); const char* b = (const char*)fn; for (size_t i = 0; i + l <= n * 4; ++i) if (!memcmp(b + i, s, l)) return true; return false; };
        if (has("ScreenPositionScaleBias")) g_psKind[*out] = (has("ScreenToWorld") && has("ScreenToShadowMatrix")) ? 2 : 1;
        DumpShader("ps", (int)g_shId.size(), fn); g_shId[*out] = (int)g_shId.size(); }
    return hr;
}
HRESULT WINAPI H_SetPS(IDirect3DDevice9* d, IDirect3DPixelShader9* ps) {
    g_curPs = ps; auto it = ps ? g_psKind.find(ps) : g_psKind.end(); const int k = it != g_psKind.end() ? it->second : 0;
    g_st.psScreen = k >= 1; g_st.psShadow = k == 2;
    return o_SetPS(d, ps);
}
HRESULT WINAPI H_SetVS(IDirect3DDevice9* d, IDirect3DVertexShader9* vs) {
    g_curVs = vs; { auto k = vs ? g_vsKind.find(vs) : g_vsKind.end(); g_st.vsFull = k != g_vsKind.end() ? k->second : 0; }
    auto it = vs ? g_vsScene.find(vs) : g_vsScene.end();
    g_st.vsScene = (it != g_vsScene.end()) && it->second;
    return o_SetVS(d, vs);
}
// ---------- stereo draw hooks ----------

// ---------- frame trace (trace.trigger в %LOCALAPPDATA%\MeVR) ----------
bool g_trace = false; int g_traceN = 0;
FILE* g_capF = nullptr;   // capture_NNN.txt: трассировка кадра по F10 отдельным файлом (не зависит от mevr.log)
static void CapWrite(const char* fmt, ...) {
    if (!g_capF) return;
    va_list ap; va_start(ap, fmt); vfprintf(g_capF, fmt, ap); va_end(ap); fputc(10, g_capF);
}
void TraceDraw(IDirect3DDevice9* d, const char* kind, UINT prims) {
    if (!g_trace || g_traceN > 3000) return;
    IDirect3DSurface9* rt = nullptr; D3DSURFACE_DESC dd{}; d->GetRenderTarget(0, &rt);
    bool bb = false;
    if (rt) { rt->GetDesc(&dd); IDirect3DSurface9* b = nullptr; if (SUCCEEDED(d->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &b)) && b) { bb = (b == rt); b->Release(); } rt->Release(); }
    DWORD ab = 0, ze = 0; d->GetRenderState(D3DRS_ALPHABLENDENABLE, &ab); d->GetRenderState(D3DRS_ZENABLE, &ze);
    D3DVIEWPORT9 vp{}; d->GetViewport(&vp);
    int vid = -1, pid = -1; { auto i = g_shId.find(g_curVs); if (i != g_shId.end()) vid = i->second; auto j = g_shId.find(g_curPs); if (j != g_shId.end()) pid = j->second; }
    UINT tw = 0, th = 0; DWORD sb = 0, db = 0; d->GetRenderState(D3DRS_SRCBLEND, &sb); d->GetRenderState(D3DRS_DESTBLEND, &db);
    { IDirect3DBaseTexture9* bt = nullptr; if (SUCCEEDED(d->GetTexture(0, &bt)) && bt) { if (bt->GetType() == D3DRTYPE_TEXTURE) { D3DSURFACE_DESC td; if (SUCCEEDED(static_cast<IDirect3DTexture9*>(bt)->GetLevelDesc(0, &td))) { tw = td.Width; th = td.Height; } } bt->Release(); } }
    if (TraceConsts() && tw == 1 && th == 1) {
        IDirect3DBaseTexture9* bt = nullptr;
        if (SUCCEEDED(d->GetTexture(0, &bt)) && bt) {
            if (bt->GetType() == D3DRTYPE_TEXTURE) {
                auto* tex = static_cast<IDirect3DTexture9*>(bt); D3DSURFACE_DESC td{};
                if (SUCCEEDED(tex->GetLevelDesc(0, &td))) {
                    D3DLOCKED_RECT lr{}; const HRESULT hr = tex->LockRect(0, &lr, nullptr, D3DLOCK_READONLY);
                    DWORD pixel = 0; int bytes = 0;
                    if (SUCCEEDED(hr)) {
                        if (lr.pBits && (td.Format == D3DFMT_A8R8G8B8 || td.Format == D3DFMT_X8R8G8B8)) { std::memcpy(&pixel, lr.pBits, 4); bytes = 4; }
                        else if (lr.pBits && td.Format == D3DFMT_A8) { pixel = *static_cast<const unsigned char*>(lr.pBits); bytes = 1; }
                        tex->UnlockRect(0);
                    }
                    LOGI("trace-tex0-pixel #%d format=%u lock=%08lx bytes=%d value=%08lx", g_traceN, (unsigned)td.Format, (unsigned long)hr, bytes, (unsigned long)pixel);
                }
            }
            bt->Release();
        }
    }
    DWORD cm = 0, zf = 0, zw = 0, cp = 0; d->GetRenderState(D3DRS_CULLMODE, &cm); d->GetRenderState(D3DRS_ZFUNC, &zf); d->GetRenderState(D3DRS_ZWRITEENABLE, &zw); d->GetRenderState(D3DRS_CLIPPING, &cp);
    DWORD dbias = 0, sbias = 0; d->GetRenderState(D3DRS_DEPTHBIAS, &dbias); d->GetRenderState(D3DRS_SLOPESCALEDEPTHBIAS, &sbias);
    DWORD sce = 0; RECT scr{}; d->GetRenderState(D3DRS_SCISSORTESTENABLE, &sce); d->GetScissorRect(&scr);   // проба декалей 23.10: scissor игры в координатах всего SBS-кадра, дубли его не пересчитывают
    LOGI("trace-sh #%d vsid=%d psid=%d tex0=%ux%u sb=%lu db=%lu cull=%lu zf=%lu zw=%lu dbias=%g sbias=%g sc=%lu[%ld,%ld,%ld,%ld]", g_traceN, vid, pid, tw, th, sb, db, cm, zf, zw, *(float*)&dbias, *(float*)&sbias, sce, scr.left, scr.top, scr.right, scr.bottom);
    CapWrite("sh #%d vsid=%d psid=%d tex0=%ux%u sb=%lu db=%lu cull=%lu zf=%lu zw=%lu dbias=%g sbias=%g sc=%lu[%ld,%ld,%ld,%ld]", g_traceN, vid, pid, tw, th, sb, db, cm, zf, zw, *(float*)&dbias, *(float*)&sbias, sce, scr.left, scr.top, scr.right, scr.bottom);
    CapWrite("trace #%d %s rt=%ux%u%s vs=%d c0ok=%d dup=%d prims=%u blend=%lu z=%lu vp=%ux%u+%u", g_traceN, kind, dd.Width, dd.Height, bb ? "(BB)" : "", (int)g_st.vsScene, (int)g_st.c0ok, (int)g_st.ShouldDup(), prims, ab, ze, vp.Width, vp.Height, vp.X);
    LOGI("trace #%d %s rt=%ux%u%s vs=%d c0ok=%d dup=%d prims=%u blend=%lu z=%lu vp=%ux%u+%u", g_traceN++, kind, dd.Width, dd.Height, bb ? "(BB)" : "", (int)g_st.vsScene, (int)g_st.c0ok, (int)g_st.ShouldDup(), prims, ab, ze, vp.Width, vp.Height, vp.X);
}
struct RtStat { UINT w = 0, h = 0; long scene = 0, other = 0; } g_rtstat[12];
void CountRt(bool scene) {
    for (auto& r : g_rtstat) {
        if (r.w == g_st.rtW && r.h == g_st.rtH && r.w) { (scene ? r.scene : r.other)++; return; }
        if (!r.w) { r.w = g_st.rtW; r.h = g_st.rtH; (scene ? r.scene : r.other)++; return; }
    }
}
HRESULT WINAPI H_SetRT(IDirect3DDevice9* d, DWORD idx, IDirect3DSurface9* s) {
    HRESULT hr = o_SetRT(d, idx, s);
    if (idx == 0 && s && SUCCEEDED(hr)) {
        D3DSURFACE_DESC dd; if (SUCCEEDED(s->GetDesc(&dd))) { g_st.rtW = dd.Width; g_st.rtH = dd.Height; }
        IDirect3DSurface9* bb = nullptr; g_st.rtIsBB = SUCCEEDED(d->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &bb)) && bb == s; if (bb) bb->Release();
    }
    return hr;
}
HRESULT WINAPI H_DP(IDirect3DDevice9* d, D3DPRIMITIVETYPE t, UINT a, UINT b) {
    if (g_trace) TraceDraw(d, "DP", a);
    if (g_probe) CountRt(g_st.c0ok);
    g_st.DiagRawDraw(d);   // [diag-black] сырой счёт до маршрутизации
    g_st.MenuProbe(d, "DP", b);
    if (g_st.UiCandidate(d, b)) return g_st.UiDup(d, [&] { return o_DP(d, t, a, b); });
    if (g_st.MenuOverlayCandidate(d)) return g_st.MenuOverlay(d, [&] { return o_DP(d, t, a, b); });
    if (g_st.ShouldDup()) return g_st.Dup(d, [&] { return o_DP(d, t, a, b); });
    return o_DP(d, t, a, b);
}
HRESULT WINAPI H_DIP(IDirect3DDevice9* d, D3DPRIMITIVETYPE t, INT a, UINT b, UINT c, UINT e, UINT f) {
    if (g_trace) TraceDraw(d, "DIP", f);
    if (g_probe) CountRt(g_st.c0ok);
    g_st.DiagRawDraw(d);   // [diag-black] сырой счёт до маршрутизации
    g_st.MenuProbe(d, "DIP", f);
    if (g_st.UiCandidate(d, f)) return g_st.UiDup(d, [&] { return o_DIP(d, t, a, b, c, e, f); });
    if (g_st.MenuOverlayCandidate(d)) return g_st.MenuOverlay(d, [&] { return o_DIP(d, t, a, b, c, e, f); });
    if (g_st.ShouldDup()) return g_st.Dup(d, [&] { return o_DIP(d, t, a, b, c, e, f); });
    return o_DIP(d, t, a, b, c, e, f);
}
// Полноэкранный проход мира (дымка/туман): по глазам; UV вершин (TEXCOORD0) переводятся в половину кадра только для дымки (VS читает UV вершин).
static int FindUvOffset(IDirect3DDevice9* d) {
    IDirect3DVertexDeclaration9* decl = nullptr; int off = -1;
    if (SUCCEEDED(d->GetVertexDeclaration(&decl)) && decl) {
        D3DVERTEXELEMENT9 el[MAXD3DDECLLENGTH]; UINT n = 0;
        if (SUCCEEDED(decl->GetDeclaration(el, &n))) for (UINT i = 0; i < n && el[i].Stream != 0xFF; ++i) if (el[i].Usage == D3DDECLUSAGE_TEXCOORD && el[i].UsageIndex == 0 && (el[i].Type == D3DDECLTYPE_FLOAT2 || el[i].Type == D3DDECLTYPE_FLOAT4)) { off = (int)el[i].Offset; break; }
        decl->Release();
    }
    return off;
}
template <class Issue>
HRESULT DrawFullUP(IDirect3DDevice9* d, UINT nVerts, const void* verts, UINT stride, Issue&& issue) {
    const int uvOff = (g_st.vsFull == 1 && verts && stride) ? FindUvOffset(d) : -1;
    static long logged = 0; if (logged < 3) { ++logged; LOGI("[full-fix] проход kind=%d вершин=%u stride=%u uvOff=%d", g_st.vsFull, nVerts, stride, uvOff); }
    std::vector<unsigned char> buf;
    return g_st.DupFull(d, [&](int e) -> HRESULT {
        if (e < 0 || uvOff < 0 || !verts) return issue(verts);
        buf.assign((const unsigned char*)verts, (const unsigned char*)verts + (size_t)nVerts * stride);
        const mevr::PanelUv pu = g_st.PanelUvOf(e);   // 2 панели: прежние половины; спектатор — своя область кадра по обеим осям
        for (UINT v = 0; v < nVerts; ++v) { float* uv = (float*)(buf.data() + (size_t)v * stride + uvOff); uv[0] = uv[0] * pu.uw + pu.u0; uv[1] = uv[1] * pu.vh + pu.v0; }
        return issue(buf.data());
    });
}
HRESULT WINAPI H_DPUP(IDirect3DDevice9* d, D3DPRIMITIVETYPE t, UINT a, const void* b, UINT c) {
    if (g_trace) TraceDraw(d, "DPUP", a);
    if (g_probe) CountRt(g_st.c0ok);
    g_st.DiagRawDraw(d);   // [diag-black] сырой счёт до маршрутизации
    if (g_st.FullCandidate()) { const UINT nv = t == D3DPT_TRIANGLELIST ? a * 3 : (t == D3DPT_TRIANGLESTRIP || t == D3DPT_TRIANGLEFAN) ? a + 2 : a * 2; return DrawFullUP(d, nv, b, c, [&](const void* vtx) { return o_DPUP(d, t, a, vtx, c); }); }
    g_st.MenuProbe(d, "DPUP", a);
    if (g_st.UiCandidate(d, a)) return g_st.UiDup(d, [&] { return o_DPUP(d, t, a, b, c); });
    const bool smallUserQuad = (t == D3DPT_TRIANGLELIST || t == D3DPT_TRIANGLESTRIP || t == D3DPT_TRIANGLEFAN) && a > 0 && a <= 4;
    if (g_st.MenuOverlayCandidate(d, smallUserQuad)) return g_st.MenuOverlay(d, [&] { return o_DPUP(d, t, a, b, c); });
    if (g_st.ShouldDup()) return g_st.Dup(d, [&] { return o_DPUP(d, t, a, b, c); });
    return o_DPUP(d, t, a, b, c);
}
HRESULT WINAPI H_DIPUP(IDirect3DDevice9* d, D3DPRIMITIVETYPE t, UINT a, UINT b, UINT c, const void* e, D3DFORMAT f, const void* g, UINT h) {
    if (g_trace) TraceDraw(d, "DIPUP", c);
    if (g_probe) CountRt(g_st.c0ok);
    g_st.DiagRawDraw(d);   // [diag-black] сырой счёт до маршрутизации
    if (g_st.FullCandidate()) return DrawFullUP(d, a + b, g, h, [&](const void* vtx) { return o_DIPUP(d, t, a, b, c, e, f, vtx, h); });
    g_st.MenuProbe(d, "DIPUP", c);
    if (g_st.UiCandidate(d, c)) return g_st.UiDup(d, [&] { return o_DIPUP(d, t, a, b, c, e, f, g, h); });
    if (g_st.MenuOverlayCandidate(d)) return g_st.MenuOverlay(d, [&] { return o_DIPUP(d, t, a, b, c, e, f, g, h); });
    if (g_st.ShouldDup()) return g_st.Dup(d, [&] { return o_DIPUP(d, t, a, b, c, e, f, g, h); });
    return o_DIPUP(d, t, a, b, c, e, f, g, h);
}
void DumpRtStats(long frame) {
    for (auto& r : g_rtstat) {
        if (r.w) LOGI("rt-stat frame %ld: %ux%u scene-draws %ld other-draws %ld", frame, r.w, r.h, r.scene, r.other);
        r = RtStat{};
    }
    LOGI("vertex shaders: created %ld, scene-transform %ld", g_vsCreated, g_vsSceneCount);
    LOGI("stereo frame %ld: dup %ld c0reject %ld curValid %d refValid %d eyeValid %d scissor(MEVR_SCISSOR) %ld из %ld дублей", frame, g_st.dupDraws, g_st.c0Reject, (int)g_st.curValid, (int)g_st.refValid, (int)g_st.eyeValid, g_st.scissorOn, g_st.scissorDraws);
}

// ---------- limiter ----------
int g_fps = 72;
mevr::FpsDist g_fpsdist;   // витнес [fpsdist]: интервалы Present + публикации views хоста между ними
static int PhaseLockOn() {
    static int v = -1;
    if (v < 0) { char b[8]; v = GetEnvironmentVariableA("MEVR_PHASELOCK", b, sizeof b) > 0 && b[0] == '1'; }
    return v;
}
void PaceFrame() {
    static LARGE_INTEGER freq = [] { LARGE_INTEGER f; QueryPerformanceFrequency(&f); timeBeginPeriod(1); return f; }();
    static LONGLONG next = 0;
    LARGE_INTEGER now; QueryPerformanceCounter(&now);
    const LONGLONG step = freq.QuadPart / g_fps;
    if (PhaseLockOn() && g_out.haveViews) {
        // MEVR_PHASELOCK=1: Present ведомый такта XR — после o_Present ждём свежую публикацию views
        // (frame_id != латча этого Present), так что следующий кадр игры начинается сразу после
        // публикации хоста; аккумулятор не нужен, фазы не расходятся. Страховка: хост замолчал на
        // шаг (умер/меню/пауза) — отпускаем кадр, темп = рендер + шаг.
        const uint64_t seen = g_out.viewsIdSeen;
        const LONGLONG deadline = now.QuadPart + step;
        for (;;) {
            if (g_out.ViewsFresh(seen)) return;
            QueryPerformanceCounter(&now);
            if (now.QuadPart >= deadline) return;
            Sleep(1);   // timeBeginPeriod(1): реакция ~за 1 мс после публикации — константный лаг, экстраполяция его закрывает
        }
    }
    if (next == 0 || now.QuadPart - next > step * 4) next = now.QuadPart;   // отстали сильно: не догонять
    next += step;
    for (;;) {
        QueryPerformanceCounter(&now);
        const LONGLONG left = next - now.QuadPart;
        if (left <= 0) break;
        if (left > freq.QuadPart / 500) Sleep(1);   // грубо до ~2 мс остатка, дальше крутим
    }
}
// Окно игры создаётся по ResX/ResY из ini (3840x2160) и не помещается на монитор: часть окна за краем экрана — зеркало обрезано, курсор мыши
// (указка меню) не может дойти до нижней части. Раз в секунду подгоняем клиентскую область под монитор с тем же соотношением сторон
// (backbuffer остаётся 3840x2160, D3D растягивает его на окно). MEVR_FITWIN=0 отключает.
static void FitWindowToMonitor(HWND hw, UINT bw, UINT bh) {
    static int enabled = -1; static DWORD last = 0; static long fixes = 0;
    if (enabled < 0) { char eb[8]; enabled = !(GetEnvironmentVariableA("MEVR_FITWIN", eb, sizeof eb) > 0 && eb[0] == '0'); }
    if (!enabled || !hw || !bw || !bh) return;
    const DWORD now = GetTickCount(); if (now - last < 1000) return; last = now;
    MONITORINFO mi{}; mi.cbSize = sizeof mi;
    if (!GetMonitorInfoW(MonitorFromWindow(hw, MONITOR_DEFAULTTOPRIMARY), &mi)) return;
    const int mw = mi.rcMonitor.right - mi.rcMonitor.left, mh = mi.rcMonitor.bottom - mi.rcMonitor.top;
    int tw = mw, th = (int)((long long)mw * bh / bw); if (th > mh) { th = mh; tw = (int)((long long)mh * bw / bh); }
    const int tx = mi.rcMonitor.left + (mw - tw) / 2, ty = mi.rcMonitor.top + (mh - th) / 2;
    RECT cr{}, wr{}; if (!GetClientRect(hw, &cr) || !GetWindowRect(hw, &wr)) return;
    POINT tl{0, 0}; ClientToScreen(hw, &tl);
    if (cr.right == tw && cr.bottom == th && tl.x == tx && tl.y == ty) return;
    const LONG_PTR st = GetWindowLongPtrW(hw, GWL_STYLE);
    SetWindowLongPtrW(hw, GWL_STYLE, (st & ~(LONG_PTR)(WS_CAPTION | WS_THICKFRAME | WS_MAXIMIZEBOX | WS_BORDER | WS_DLGFRAME)) | WS_POPUP | WS_SYSMENU | WS_VISIBLE);   // WS_SYSMENU оставляем: без него Alt+F4 окно не закрывает (SC_CLOSE идёт через системное меню)
    SetWindowPos(hw, HWND_NOTOPMOST, tx, ty, tw, th, SWP_FRAMECHANGED | SWP_NOACTIVATE | SWP_SHOWWINDOW);
    if (++fixes <= 5) LOGI("окно игры подогнано под монитор: было клиент %ldx%ld на (%ld,%ld), стало %dx%d на (%d,%d), backbuffer %ux%u", cr.right, cr.bottom, tl.x, tl.y, tw, th, tx, ty, bw, bh);
}
HRESULT WINAPI H_Present(IDirect3DDevice9* d, const RECT* a, const RECT* b, HWND w, const RGNDATA* c) {
    long n = ++S.frames;
    if (n % 600 == 0)
        LOGI("frame %ld: managed tex/vol/cube/vb/ib = %ld/%ld/%ld/%ld/%ld, fallback(no DYNAMIC) %ld, failed %ld", n,
             S.managed_tex.load(), S.managed_vol.load(), S.managed_cube.load(), S.managed_vb.load(), S.managed_ib.load(), S.fallback_ok.load(), S.failed.load());
    if (g_camlog) {   // MEVR_CAMLOG=1: траектория камеры игры (для измерения тряски)
        static FILE* cf = nullptr;
        if (!cf) { wchar_t b[MAX_PATH]; if (GetEnvironmentVariableW(L"LOCALAPPDATA", b, MAX_PATH)) { std::wstring pth = std::wstring(b) + L"\\MeVR\\camlog.csv"; cf = _wfopen(pth.c_str(), L"wb"); if (cf) fprintf(cf, "t_ms,px,py,pz,fx,fy,fz,ux,uy,uz,c0ok,hfx,hfy\n"); } }
        if (cf) { const auto& c = g_st.cam; fprintf(cf, "%lu,%.2f,%.2f,%.2f,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f,%d,%.4f,%.4f\n", (unsigned long)GetTickCount(), c.pos.x, c.pos.y, c.pos.z, c.fwd.x, c.fwd.y, c.fwd.z, c.up.x, c.up.y, c.up.z, (int)g_st.c0ok, c.fx, c.fy); if ((n & 63) == 0) fflush(cf); }
    }
    if (g_trace && g_traceN > 0) { LOGI("trace end: %d draws", g_traceN); g_trace = false; if (g_capF) { CapWrite("end: %d draws", g_traceN); fclose(g_capF); g_capF = nullptr; } }
    {   // F10 в игре: снимок обоих глаз (dump_eye0_NNN/dump_eye1_NNN.ppm) и трассировка кадра в mevr.log — чтобы запечатлеть артефакт, который видно только в шлеме
        static bool f10 = false; bool dn = (GetAsyncKeyState(VK_F10) & 0x8000) != 0;
        if ((n & 7) == 0) { wchar_t b2[MAX_PATH]; if (GetEnvironmentVariableW(L"LOCALAPPDATA", b2, MAX_PATH)) { std::wstring q = std::wstring(b2) + L"\\MeVR\\cap.now"; if (GetFileAttributesW(q.c_str()) != INVALID_FILE_ATTRIBUTES) { DeleteFileW(q.c_str()); dn = true; f10 = false; } } }   // файл cap.now — то же, что F10 (для sim без клавиатуры)
        if (dn && !f10) { wchar_t b[MAX_PATH]; if (GetEnvironmentVariableW(L"LOCALAPPDATA", b, MAX_PATH)) { const wchar_t* nm[2] = {L"\\MeVR\\dump.trigger", L"\\MeVR\\trace.trigger"}; for (const wchar_t* x : nm) { std::wstring pth = std::wstring(b) + x; HANDLE h = CreateFileW(pth.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr); if (h != INVALID_HANDLE_VALUE) CloseHandle(h); } LOGI("F10: снимок глаз и трассировка запрошены");
            static int capSeq = 0; if (g_capF) { fclose(g_capF); g_capF = nullptr; } wchar_t cp[MAX_PATH]; swprintf_s(cp, L"%s\\MeVR\\capture_%03d.txt", b, ++capSeq); g_capF = _wfopen(cp, L"wb");
            CapWrite("F10 capture #%d: cam pos %.1f %.1f %.1f fwd %.3f %.3f %.3f up %.3f %.3f %.3f fx %.3f fy %.3f dupDraws %ld", capSeq, g_st.cam.pos.x, g_st.cam.pos.y, g_st.cam.pos.z, g_st.cam.fwd.x, g_st.cam.fwd.y, g_st.cam.fwd.z, g_st.cam.up.x, g_st.cam.up.y, g_st.cam.up.z, g_st.cam.fx, g_st.cam.fy, g_st.dupDraws); } }
        f10 = dn;
    }
    if ((n & 31) == 0) { wchar_t b[MAX_PATH]; if (GetEnvironmentVariableW(L"LOCALAPPDATA", b, MAX_PATH)) { std::wstring pth = std::wstring(b) + L"\\MeVR\\trace.trigger"; if (GetFileAttributesW(pth.c_str()) != INVALID_FILE_ATTRIBUTES) { DeleteFileW(pth.c_str()); g_trace = true; g_traceN = 0; } } }
    if (n == 300 && !g_gameHwnd) { EnumWindows([](HWND h, LPARAM) -> BOOL { DWORD pid = 0; GetWindowThreadProcessId(h, &pid); if (pid == GetCurrentProcessId() && IsWindowVisible(h)) { g_gameHwnd = h; return FALSE; } return TRUE; }, 0); }
    if (n == 300) LOGI("потоки: Present=%lu поток окна игры=%lu hwnd=%p (равны -> Present в игровом потоке)", (unsigned long)GetCurrentThreadId(), (unsigned long)(g_gameHwnd ? GetWindowThreadProcessId(g_gameHwnd, nullptr) : 0), (void*)g_gameHwnd);
    if ((n % 30) == 0) {   // отладка без шлема: файл %LOCALAPPDATA%\MeVR	p.now с тремя числами «x y z» (UE-единицы) переносит pawn
        wchar_t b[MAX_PATH]; if (GetEnvironmentVariableW(L"LOCALAPPDATA", b, MAX_PATH)) { std::wstring pth = std::wstring(b) + L"\\MeVR\\tp.now"; FILE* tf = _wfopen(pth.c_str(), L"rb");
            if (tf) { float xyz[3] = {0, 0, 0}; char buf[96] = {0}; fread(buf, 1, sizeof buf - 1, tf); fclose(tf); DeleteFileW(pth.c_str());
                if (sscanf(buf, "%f %f %f", &xyz[0], &xyz[1], &xyz[2]) == 3 && g_eng.ready() && g_eng.pawn()) { const bool ok = g_eng.mem().Write(g_eng.pawn() + g_eng.locOffset(), xyz, 12); LOGI("tp.now: pawn -> (%.0f,%.0f,%.0f) ok=%d", xyz[0], xyz[1], xyz[2], (int)ok); } } } }
    mevr_game::PawnState ps;
    {   // состояние pawn игрока из движка (stage 1: только чтение, лог раз в 2 с)
        ps = g_eng.Update(GetTickCount());
        if (g_st.fov.target_deg > 1.f && g_eng.ready()) {   // не только пока пусто: после смены уровня контроллер/камера новые, старые адреса выглядят живыми (float 140), но ничего не значат   // широкий FOV отсечения: поля FOV по рефлексии (TdPlayerCamera.DefaultFOV — оттуда UpdateViewTarget берёт POV.FOV, + FOV контроллера)
            static DWORD tfr = 0;
            if (GetTickCount() - tfr > 1000) {
                tfr = GetTickCount();
                auto& rf = g_eng.refl(); std::vector<uintptr_t> ad;
                auto add = [&](const char* cname, uint32_t ob, std::initializer_list<const char*> props) {   // ob — живой объект текущего контроллера: FindInstance по имени после смены уровня отдаёт старый (ещё не собранный) объект
                    const uint32_t cc = rf.FindClass(cname); if (!ob || !cc) return;
                    for (const char* pn : props) { const int off = rf.PropOffset(cc, pn); float v = 0; if (off >= 0 && g_eng.ReadFloatAt(ob + off, &v) && v > 20.f && v < 178.f) ad.push_back((uintptr_t)(ob + off)); }
                };
                const uint32_t ctl = g_eng.ctrl(), pcc = rf.FindClass("TdPlayerController");
                if (ctl && pcc) {
                    uint32_t cam = 0; const int pco = rf.PropOffset(pcc, "PlayerCamera"); if (pco >= 0) rf.U32(ctl + pco, &cam);
                    add("TdPlayerCamera", cam, {"DefaultFOV"});
                    add("TdPlayerController", ctl, {"DefaultFOV", "DesiredFOV", "FOVAngle"});
                }
                if (!ad.empty() && ad != g_st.fov.addrs) { g_st.fov.addrs = ad; g_st.fov.nextScan = 1 << 30; MevrGameLog("[fov] поля FOV по рефлексии: %d адрес(ов), цель %.0f°", (int)ad.size(), g_st.fov.target_deg); }
            }
        }
        if (g_eng.ready() && !mevr_game::GameTick::installed && g_gtHook) {   // MEVR_GTHOOK=1: хук игрового потока (диагностика потока/частоты)
            static DWORD tgt = 0; if (GetTickCount() - tgt > 1000) { tgt = GetTickCount(); const bool ok = mevr_game::GameTick::Install(g_eng, &GtHandler); LOGI("game-thread hook Update1pArms: %s", ok ? "установлен" : "не удался"); }
        }
        { static DWORD tgl = 0; if (mevr_game::GameTick::installed && GetTickCount() - tgl > 2000) { tgl = GetTickCount(); LOGI("game-thread hook: calls=%ld tid=%lu presentTid=%lu", mevr_game::GameTick::calls.load(), (unsigned long)mevr_game::GameTick::tid.load(), (unsigned long)GetCurrentThreadId()); } }
        {static DWORD lastUi=0;const DWORD now=GetTickCount();if(g_drive.enabled&&now-lastUi>1000){lastUi=now;
            LOGI("[native-ui] tick calls=%ld wrongThread=%ld faults=%ld gt=%lu",mevr_game::UiTick::calls.load(),mevr_game::UiTick::wrongThread.load(),mevr_game::UiTick::faults.load(),mevr_game::GameTick::tid.load());}}
        { static DWORD lastBlur=0; const DWORD now=GetTickCount(); if(now-lastBlur>5000) { lastBlur=now; LOGI("[blur-guard] fn=%08x calls=%ld changes=%ld forced=%ld seen=%ld unresolved=%ld missing=%ld faults=%ld",(unsigned)mevr_game::HudBlurTick::function,mevr_game::HudBlurTick::calls.load(),mevr_game::HudBlurTick::changes.load(),mevr_game::HudBlurTick::forcedClears.load(),mevr_game::HudBlurTick::seen.load(),mevr_game::HudBlurTick::unresolved.load(),mevr_game::HudBlurTick::missing.load(),mevr_game::HudBlurTick::faults.load()); } }
        g_eng.SuppressScreenEffects(GetTickCount());
        { static DWORD tmm = 0; if (ps.valid && GetTickCount() - tmm > 500) { tmm = GetTickCount(); const std::string root = g_eng.MapRoot(g_eng.pawn()); const bool menu = _stricmp(root.c_str(), "TDMainMenu") == 0; static std::string lastRoot; if (root != lastRoot) { lastRoot = root; ++mevr_game::g_cineEpoch; mevr_game::g_cineNow=false; mevr_game::g_tutMap = _stricmp(root.c_str(), "Tutorial_p") == 0; LOGI("корень объектов pawn (карта): '%s'", root.c_str()); } if (menu != mevr_game::g_menuMap.load()) { mevr_game::g_menuMap = menu; LOGI("карта: %s — %s", root.c_str(), menu ? "главное меню: плоский кадр, стерео и тело отключены" : "игра: стерео"); } } }
        {   // проба [armcam] (только чтение): камера игры относительно решённых плеч/локтей/кистей; боковой сдвиг камеры от середины плеч и расстояния до сегментов
            static DWORD tac = 0; const DWORD nac = GetTickCount();
            if (nac - tac >= 500 && ps.valid) { tac = nac; const ULONGLONG nw = GetTickCount64(); const auto& G = mevr_game::DriveService::sArmGeoWorld; const auto& St = mevr_game::DriveService::sArmGeoStamp;
                if (nw - St[0] < 400 && nw - St[1] < 400) {
                    auto V = [&](int h, int k) { return mevr::Vec3{G[h][3 * k], G[h][3 * k + 1], G[h][3 * k + 2]}; };
                    auto sub = [](mevr::Vec3 a, mevr::Vec3 b) { return mevr::Vec3{a.x - b.x, a.y - b.y, a.z - b.z}; };
                    auto dot = [](mevr::Vec3 a, mevr::Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; };
                    auto len = [&](mevr::Vec3 a) { return std::sqrt(dot(a, a)); };
                    auto segd = [&](mevr::Vec3 a, mevr::Vec3 b, mevr::Vec3 p) { const mevr::Vec3 ab = sub(b, a); const float l2 = dot(ab, ab); float t = l2 > 1e-6f ? dot(sub(p, a), ab) / l2 : 0.f; t = t < 0.f ? 0.f : (t > 1.f ? 1.f : t); return len(sub(p, mevr::Vec3{a.x + ab.x * t, a.y + ab.y * t, a.z + ab.z * t})); };
                    const mevr::Vec3 c = g_st.cam.pos, sl = V(0, 0), sr = V(1, 0), mid{(sl.x + sr.x) * .5f, (sl.y + sr.y) * .5f, (sl.z + sr.z) * .5f};
                    mevr::Vec3 axis = sub(sr, sl); const float al = len(axis); if (al > 1e-3f) axis = {axis.x / al, axis.y / al, axis.z / al};
                    LOGI("[armcam] камера=(%.1f,%.1f,%.1f) от середины плеч: вбок(по оси плеч)=%.1f вперёд-назад(гориз.)=%.1f вверх=%.1f | ширина плеч=%.1f | L: плечо=%.1f локоть=%.1f кисть=%.1f мин.сегмент=%.1f | R: плечо=%.1f локоть=%.1f кисть=%.1f мин.сегмент=%.1f",
                        c.x, c.y, c.z, dot(sub(c, mid), axis), dot(sub(c, mid), mevr::Vec3{-axis.y, axis.x, 0.f}), c.z - mid.z, al,
                        len(sub(c, V(0, 0))), len(sub(c, V(0, 1))), len(sub(c, V(0, 2))), std::fmin(segd(V(0, 0), V(0, 1), c), segd(V(0, 1), V(0, 2), c)),
                        len(sub(c, V(1, 0))), len(sub(c, V(1, 1))), len(sub(c, V(1, 2))), std::fmin(segd(V(1, 0), V(1, 1), c), segd(V(1, 1), V(1, 2), c)));
                } } }
        {   // замер (только чтение): за чем следует камера отсечения игры — голова, правая или левая рука (повороты вокруг вертикали, градусы, 5 Гц)
            static DWORD tcr = 0; const DWORD ncr = GetTickCount();
            if (!g_quiet && ncr - tcr >= 200 && ps.valid) { tcr = ncr;
                auto yw = [](const mevr::Pose& q) { const mevr::Vec3 f = mevr::Rotate(q.q, {0.f, 0.f, -1.f}); return std::atan2(f.x, -f.z) * 57.2958f; };
                LOGI("[camrel] голова=%.1f прав.рука=%.1f лев.рука=%.1f | ctrl=%.1f pawn=%.1f cam=%.1f", yw(g_st.head), yw(g_st.hand[1]), yw(g_st.hand[0]), ps.valid ? ps.cyaw_deg : 0.f, ps.valid ? ps.rot[1] : 0.f, -std::atan2(g_st.cam.fwd.y, g_st.cam.fwd.x) * 57.2958f); } }
        static DWORD tlog = 0;
        if (GetTickCount() - tlog > 2000) {
            tlog = GetTickCount();
            LOGI("body: drive=%d applied=%ld skipped=%ld off=(%.2f,%.2f) head=(%.3f,%.3f,%.3f) fails=%ld pawnWrites=%ld", (int)g_st.drive, g_body.applied, g_body.skipped, g_st.bodyOff.x, g_st.bodyOff.z, g_st.head.p.x, g_st.head.p.y, g_st.head.p.z, g_body.fails, g_body.pawnWrites);
            if (g_body.skateEnabled) { LOGI("[skate] state=%d riding=%d writes=%ld allow=%d grip=%d%d | dist L=%.2f R=%.2f (мин за 2с L=%.2f R=%.2f) | рука-голова(мир X,Y,вверх) L=(%.2f,%.2f,%.2f) R=(%.2f,%.2f,%.2f)", (int)g_st.board.state, (int)g_body.skateRiding, g_body.skateWrites, (int)g_body.dbgAllow, (int)g_body.dbgGripL, (int)g_body.dbgGripR, g_body.dbgL, g_body.dbgR, g_body.minL, g_body.minR, g_body.dbgHl[0], g_body.dbgHl[1], g_body.dbgHl[2], g_body.dbgHr[0], g_body.dbgHr[1], g_body.dbgHr[2]); g_body.minL = g_body.minR = 1e9f; }
            if (ps.valid) { LOGI("pawn %08x: loc=(%d,%d,%d) vel=(%d,%d,%d) yaw=%d phys=%u move=%u", g_eng.pawn(), (int)ps.loc[0], (int)ps.loc[1], (int)ps.loc[2], (int)ps.vel[0], (int)ps.vel[1], (int)ps.vel[2], (int)ps.rot[1], (unsigned)ps.physics, (unsigned)ps.move);
            LOGI("yaw: target=%.1f ctrl=%.1f pawn=%.1f cam=%.1f", g_body.lastTarget * -57.2958f, ps.cyaw_deg, ps.rot[1], -std::atan2(g_st.cam.fwd.y, g_st.cam.fwd.x) * 57.2958f); }
            else LOGI("pawn: нет (engine ready=%d cls=%08x pawn=%08x objs=%u)", (int)g_eng.ready(), g_eng.cls(), g_eng.pawn(), g_eng.refl().NumObjects());
        }
    }
    if (g_gameHwnd) FitWindowToMonitor(g_gameHwnd, g_st.sceneW, g_st.sceneH);
    if (g_gameHwnd && g_st.uiOwner) {   // проба курсора: где игра считает курсор относительно окна и бэкбуфера (сверять с «указка плашки» в логе хоста)
        static DWORD tpp = 0; const DWORD nw = GetTickCount();
        if (nw - tpp > 1000) { tpp = nw; POINT pt{}; RECT cr{};
            if (GetCursorPos(&pt) && ScreenToClient(g_gameHwnd, &pt) && GetClientRect(g_gameHwnd, &cr) && cr.right > 0 && cr.bottom > 0)
                LOGI("[menu-ptr] курсор клиент=(%ld,%ld) окно=%ldx%ld backbuffer=%ux%u uv=(%.3f,%.3f) фокус=%d", pt.x, pt.y, cr.right, cr.bottom, g_st.sceneW, g_st.sceneH, pt.x / (float)cr.right, pt.y / (float)cr.bottom, (int)(GetForegroundWindow() == g_gameHwnd)); }
    }
    RefreshSpecEvery();
    g_st.UiQuadComposite(d, [&](const void* v, UINT tri, UINT stride) { o_DPUP(d, D3DPT_TRIANGLEFAN, tri, v, stride); });   // плашка меню: квад-плоскость в каждый глаз до снимка кадра
    g_out.OnPresent(d, &g_st);
    {   // [fpsdist] (спека ME_FPS_PHASELOCK): витнес пейсинга — интервалы Present и сколько публикаций
        // views хоста успело произойти между Present'ами (0 — хост покажет повтор, 1 — идеал, 2+ — волна). Снимок раз в 5 с.
        static double lastP = 0, lastEmit = 0; static uint64_t lastVid = 0;
        const double pms = PerfNowMs();
        const uint64_t vid = g_out.viewsIdSeen;
        if (lastP > 0) g_fpsdist.Add(pms - lastP, vid >= lastVid ? (uint32_t)(vid - lastVid) : 0);
        lastP = pms; lastVid = vid;
        if (lastEmit <= 0) lastEmit = pms;
        if (pms - lastEmit >= 5000) {
            lastEmit = pms;
            const mevr::FpsDist::Snap s = g_fpsdist.Take();
            if (s.n > 0)
                LOGI("[fpsdist] Present n=%d p50=%.2f p95=%.2f max=%.2f мс | публикаций views между Present: 0=%lu 1=%lu 2+=%lu макс=%lu%s%s",
                     s.n, s.p50, s.p95, s.max, (unsigned long)s.pub0, (unsigned long)s.pub1, (unsigned long)s.pub2, (unsigned long)s.pubMax,
                     PhaseLockOn() ? " [phaselock]" : "", g_out.nospin > 0 ? " [nospin]" : "");
        }
    }
    {   // Stage 2a: курс и положение тела ведёт прокси (после латча поз следующего кадра)
        static DWORD tb = 0; const DWORD nowb = GetTickCount(); const float dtb = tb ? (nowb - tb) / 1000.f : 0.014f; tb = nowb;
        g_body.Tick(g_eng, g_st, ps, dtb, g_st.turnStick);
    }
    if (g_probe && n % 300 == 0) { DumpProbe(n); DumpRtStats(n); }
    HRESULT hr = o_Present(d, a, b, w, c);
    PaceFrame();
    return hr;
}

// Спектатор-камера: флаг-файл spectator.on (создаёт запускающий bat/меню).
static bool SpectatorFlagFile() {
    wchar_t b[MAX_PATH];
    if (!GetEnvironmentVariableW(L"LOCALAPPDATA", b, MAX_PATH)) return false;
    const std::wstring q = std::wstring(b) + L"\\MeVR\\spectator.on";
    return GetFileAttributesW(q.c_str()) != INVALID_FILE_ATTRIBUTES;
}
// Представление: спектатор и тестовые режимы катсцен из существующего menu_host.txt, раз в секунду.
static void RefreshSpecEvery() {
    static ULONGLONG last = 0; const ULONGLONG now = GetTickCount64();
    if (now - last < 1000) return;
    last = now;
    wchar_t b[MAX_PATH]; if (!GetEnvironmentVariableW(L"LOCALAPPDATA", b, MAX_PATH)) return;
    const std::wstring q = std::wstring(b) + L"\\MeVR\\menu_host.txt";
    std::string text; HANDLE h = CreateFileW(q.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
    if (h != INVALID_HANDLE_VALUE) { char buf[8192]; DWORD n = 0; if (ReadFile(h, buf, sizeof buf - 1, &n, nullptr)) text.assign(buf, n); CloseHandle(h); }
    const int v = mevr::ParseSpecEvery(text, g_st.specEvery);
    if (v != g_st.specEvery) { LOGI("[spectator] кадр спектатора каждый %d-й (меню)", v); g_st.specEvery = v; }
    const auto cs=mevr::ParseCineViewSettings(text);
    if(cs.mode!=g_st.cineSettings.mode) LOGI("[cine-view] селектор %d -> %d (0 Установленно, 1 Комфорт, 2 Свободный)",g_st.cineSettings.mode,cs.mode);
    g_st.cineSettings=cs;
}


// ---- Масштаб мыши меню (см. core/mouse_scale.hpp). Два пути игры к курсору: сообщения WM_*MOUSE* и опрос GetCursorPos+ScreenToClient. Масштабируем оба, MEVR_MOUSESCALE=0 отключает.
static WNDPROC g_origWndProc = nullptr; static HWND g_subHwnd = nullptr; static bool g_subUnicode = true;
static decltype(&ScreenToClient) g_realScreenToClient = nullptr; static long g_mouseScaled = 0;
static bool MouseScaleDims(HWND h, int* cw, int* ch, int* fw, int* fh) {
    RECT cr{}; if (!GetClientRect(h, &cr) || cr.right <= 0 || cr.bottom <= 0 || !g_st.sceneW || !g_st.sceneH) return false;
    *cw = cr.right; *ch = cr.bottom; *fw = (int)g_st.sceneW; *fh = (int)g_st.sceneH; return *cw != *fw || *ch != *fh;
}
static BOOL WINAPI H_ScreenToClient(HWND h, LPPOINT p) {
    const BOOL r = g_realScreenToClient(h, p); int cw, ch, fw, fh;
    if (r && p && h == g_gameHwnd && MouseScaleDims(h, &cw, &ch, &fw, &fh)) { p->x = mevr::ScaleMouse(p->x, cw, fw); p->y = mevr::ScaleMouse(p->y, ch, fh); ++g_mouseScaled; }
    return r;
}
static LRESULT CALLBACK H_MouseWndProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (((m >= WM_MOUSEMOVE && m <= WM_MBUTTONDBLCLK)) && h == g_gameHwnd) {
        int cw, ch, fw, fh;
        if (MouseScaleDims(h, &cw, &ch, &fw, &fh)) {
            const int x = mevr::ScaleMouse((short)LOWORD(l), cw, fw), y = mevr::ScaleMouse((short)HIWORD(l), ch, fh);
            l = MAKELPARAM((WORD)(short)x, (WORD)(short)y); ++g_mouseScaled;
        }
    }
    return g_subUnicode ? CallWindowProcW(g_origWndProc, h, m, w, l) : CallWindowProcA(g_origWndProc, h, m, w, l);
}
static void PatchIatScreenToClient() {
    HMODULE exe = GetModuleHandleW(nullptr); if (!exe) return;
    auto* dos = (IMAGE_DOS_HEADER*)exe; auto* nt = (IMAGE_NT_HEADERS*)((BYTE*)exe + dos->e_lfanew);
    const auto& dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT]; if (!dir.VirtualAddress) return;
    for (auto* d = (IMAGE_IMPORT_DESCRIPTOR*)((BYTE*)exe + dir.VirtualAddress); d->Name; ++d) {
        if (_stricmp((const char*)exe + d->Name, "user32.dll") != 0) continue;
        auto* oft = (IMAGE_THUNK_DATA*)((BYTE*)exe + (d->OriginalFirstThunk ? d->OriginalFirstThunk : d->FirstThunk)); auto* ft = (IMAGE_THUNK_DATA*)((BYTE*)exe + d->FirstThunk);
        for (; oft->u1.AddressOfData; ++oft, ++ft) {
            if (IMAGE_SNAP_BY_ORDINAL(oft->u1.Ordinal)) continue;
            auto* ibn = (IMAGE_IMPORT_BY_NAME*)((BYTE*)exe + oft->u1.AddressOfData);
            if (strcmp((const char*)ibn->Name, "ScreenToClient") != 0) continue;
            DWORD old = 0; if (!VirtualProtect(&ft->u1.Function, sizeof(void*), PAGE_READWRITE, &old)) return;
            g_realScreenToClient = (decltype(&ScreenToClient))ft->u1.Function; ft->u1.Function = (ULONG_PTR)&H_ScreenToClient;
            VirtualProtect(&ft->u1.Function, sizeof(void*), old, &old); LOGI("[mouse] ScreenToClient перехвачен в таблице импорта игры"); return;
        }
    }
    LOGI("[mouse] ScreenToClient в таблице импорта игры не найден (игра берёт курсор только из сообщений)");
}
static void InstallMouseScale(HWND hw) {
    char eb[8]; if (GetEnvironmentVariableA("MEVR_MOUSESCALE", eb, sizeof eb) > 0 && eb[0] == '0') return;
    if (!hw || g_subHwnd == hw) return;
    g_subHwnd = hw; g_subUnicode = IsWindowUnicode(hw) != 0;
    g_origWndProc = (WNDPROC)(g_subUnicode ? SetWindowLongPtrW(hw, GWLP_WNDPROC, (LONG_PTR)H_MouseWndProc) : SetWindowLongPtrA(hw, GWLP_WNDPROC, (LONG_PTR)H_MouseWndProc));
    LOGI("[mouse] перехват сообщений мыши окна игры: %s", g_origWndProc ? "установлен" : "не удался");
    if (!g_realScreenToClient) PatchIatScreenToClient();
}
HRESULT WINAPI H_CreateDevice(IDirect3D9* self, UINT adapter, D3DDEVTYPE type, HWND hwnd, DWORD flags, D3DPRESENT_PARAMETERS* pp, IDirect3DDevice9** out) {
    if (pp) {
        LOGI("CreateDevice: %ux%u fmt=%d windowed=%d swap=%d interval=%08lx flags=%08lx behavior=%08lx", pp->BackBufferWidth, pp->BackBufferHeight,
             (int)pp->BackBufferFormat, (int)pp->Windowed, (int)pp->SwapEffect, pp->PresentationInterval, pp->Flags, flags);
        ForceWindowed(pp);
        g_gameHwnd = hwnd ? hwnd : pp->hDeviceWindow;
        g_st.sceneW = pp->BackBufferWidth; g_st.sceneH = pp->BackBufferHeight;
        InstallMouseScale(g_gameHwnd);
        {   // спектатор-камера «раз в N кадров» (docs/specs/ME_SPECTATOR_FRAME_2026_10_25.md): флаг spectator.on, N из MEVR_SPEC_EVERY (по умолчанию 4)
            g_st.specMode = SpectatorFlagFile();
            char eb[16]; const DWORD en = GetEnvironmentVariableA("MEVR_SPEC_EVERY", eb, sizeof eb);
            g_st.specEvery = en && en < sizeof eb ? atoi(eb) : 4; if (g_st.specEvery < 2) g_st.specEvery = 2;
            LOGI("[spectator] режим=%d, кадр спектатора каждый %d-й, кадр %ux%u", (int)g_st.specMode, g_st.specEvery, pp->BackBufferWidth, pp->BackBufferHeight);
        }
    }
    IDirect3DDevice9Ex* dex = nullptr;
    HRESULT hr = static_cast<IDirect3D9Ex*>(self)->CreateDeviceEx(adapter, type, hwnd, flags, pp, nullptr, &dex);
    LOGI("CreateDeviceEx hr=%08lx dev=%p", hr, dex);
    if (FAILED(hr)) return hr;
    *out = dex;
    static std::atomic<bool> opened{false};
    if (!opened.exchange(true)) g_out.Open(&FrameLog);
    { char pb[8]; g_probe = GetEnvironmentVariableA("MEVR_PROBE", pb, sizeof pb) > 0; }
    { char cb[8]; g_quiet = GetEnvironmentVariableA("MEVR_QUIET", cb, sizeof cb) > 0; g_camlog = !g_quiet && GetEnvironmentVariableA("MEVR_CAMLOG", cb, sizeof cb) > 0; }
    { char pb[8]; g_st.enabled = !(GetEnvironmentVariableA("MEVR_STEREO", pb, sizeof pb) > 0 && pb[0] == '0'); }
    { char pb[8]; if (GetEnvironmentVariableA("MEVR_BODY", pb, sizeof pb) > 0 && pb[0] == '0') g_body.enabled = false; }
    { char pb[8]; if (GetEnvironmentVariableA("MEVR_SKATE", pb, sizeof pb) > 0 && pb[0] == '1') g_body.skateEnabled = true; }
    { char pb[8]; if (GetEnvironmentVariableA("MEVR_PAWNDRIVE", pb, sizeof pb) > 0 && pb[0] == '0') g_body.pawnEnabled = false; }
    { char pb[8]; if (GetEnvironmentVariableA("MEVR_GTHOOK", pb, sizeof pb) > 0 && pb[0] == '1') g_gtHook = true; }
    { char pb[8]; if (GetEnvironmentVariableA("MEVR_SHADOW", pb, sizeof pb) > 0 && pb[0] == '1') { g_shadowOn = true; g_gtHook = true; } }
    { char pb[8]; if (GetEnvironmentVariableA("MEVR_PUPPET", pb, sizeof pb) > 0 && pb[0] == '1') { g_drive.enabled = true; g_gtHook = true; g_st.inMail = &g_drive.inMail; g_st.rigMail = &g_drive.rigMail; g_st.armRenderMail=&g_drive.armRenderMail; g_st.armPoseMail=&g_drive.armPoseMail; g_drive.sViews_ = g_out.views; g_body.enabled = false; } }   // sViews_: свежие позы кистей в OnPose (спека ME_HAND_POSE_FRESHNESS_2026_11_21)
    { char pb[8]; if (GetEnvironmentVariableA("MEVR_ANCHOR", pb, sizeof pb) > 0 && pb[0] == '0') g_body.anchorEnabled = false; }
    { char pb[16]; if (GetEnvironmentVariableA("MEVR_SPEED", pb, sizeof pb) > 0) g_body.pawnDrive.max_speed = (float)atof(pb); }
    { char pb[16]; if (GetEnvironmentVariableA("MEVR_BODYTEST", pb, sizeof pb) > 0) g_body.test_yaw_amp = (float)atof(pb); }
    { char pb[16]; if (GetEnvironmentVariableA("MEVR_BODYMOVE", pb, sizeof pb) > 0) g_body.test_move_amp = (float)atof(pb); }
    g_st.fov.target_deg = 0;   // расширение FOV отсечения выключено: найденные поля не влияют на проекцию (см. FINDINGS), включается MEVR_FOV=<градусы>
    { char pb[16]; if (GetEnvironmentVariableA("MEVR_FOV", pb, sizeof pb) > 0) g_st.fov.target_deg = (float)atof(pb); }   // 0 — не расширять FOV отсечения
    { char fb[16]; if (GetEnvironmentVariableA("MEVR_FPS", fb, sizeof fb)) g_fps = atoi(fb); if (g_fps < 20 || g_fps > 240) g_fps = 72; }
    static std::atomic<bool> patched{false};
    if (!patched.exchange(true)) {
        bool ok = PatchSlot(dex, 23, &H_CreateTexture, &o_CreateTexture) && PatchSlot(dex, 24, &H_CreateVolumeTexture, &o_CreateVolumeTexture) &&
                  PatchSlot(dex, 25, &H_CreateCubeTexture, &o_CreateCubeTexture) && PatchSlot(dex, 26, &H_CreateVertexBuffer, &o_CreateVertexBuffer) &&
                  PatchSlot(dex, 27, &H_CreateIndexBuffer, &o_CreateIndexBuffer) && PatchSlot(dex, 16, &H_Reset, &o_Reset) && PatchSlot(dex, 17, &H_Present, &o_Present) && PatchSlot(dex, 94, &H_SetVSF, &o_SetVSF) && PatchSlot(dex, 109, &H_SetPSF, &o_SetPSF) && PatchSlot(dex, 37, &H_SetRT, &o_SetRT) && PatchSlot(dex, 91, &H_CreateVS, &o_CreateVS) && PatchSlot(dex, 106, &H_CreatePS, &o_CreatePS) && PatchSlot(dex, 107, &H_SetPS, &o_SetPS) && PatchSlot(dex, 92, &H_SetVS, &o_SetVS) && PatchSlot(dex, 81, &H_DP, &o_DP) && PatchSlot(dex, 82, &H_DIP, &o_DIP) && PatchSlot(dex, 83, &H_DPUP, &o_DPUP) && PatchSlot(dex, 84, &H_DIPUP, &o_DIPUP);
        g_st.setvsf = o_SetVSF; g_st.setpsf = o_SetPSF;
        g_out.cineSetRT=o_SetRT;g_out.cineSetVS=o_SetVS;g_out.cineSetPS=o_SetPS;g_out.cineDraw=o_DPUP;
        LOGI("device vtable patched ok=%d", (int)ok);
    }
    return hr;
}

using Create9_t = IDirect3D9*(WINAPI*)(UINT);
using Create9Ex_t = HRESULT(WINAPI*)(UINT, IDirect3D9Ex**);
using ModeCount_t = UINT(WINAPI*)(IDirect3D9*, UINT, D3DFORMAT);
using ModeEnum_t = HRESULT(WINAPI*)(IDirect3D9*, UINT, D3DFORMAT, UINT, D3DDISPLAYMODE*);
static ModeCount_t o_ModeCount = nullptr;
static ModeEnum_t o_ModeEnum = nullptr;
static mevr_game::SyntheticMode g_syntheticMode{};
static UINT WINAPI H_ModeCount(IDirect3D9* self, UINT adapter, D3DFORMAT format) {
    auto count = [&](UINT a,D3DFORMAT f) { return o_ModeCount(self,a,f); };
    auto enumerate = [&](UINT a,D3DFORMAT f,UINT i,D3DDISPLAYMODE* m) { return o_ModeEnum(self,a,f,i,m); };
    auto current = [&](UINT a,D3DDISPLAYMODE* m) { return self->GetAdapterDisplayMode(a,m); };
    const UINT native=count(adapter,format);
    D3DDISPLAYMODE extras[4]{};
    const UINT presets=mevr_game::SyntheticPresetList(adapter,format,native,enumerate,current,extras,g_syntheticMode);
    const UINT result=presets ? presets : native;
    if(presets) LOGI("[render-mode] presets=%u adapter=%u format=%d native=%u",presets,adapter,(int)format,native);
    return result;
}
static HRESULT WINAPI H_ModeEnum(IDirect3D9* self, UINT adapter, D3DFORMAT format, UINT index, D3DDISPLAYMODE* out) {
    if (!o_ModeCount) return o_ModeEnum(self,adapter,format,index,out);
    auto count = [&](UINT a,D3DFORMAT f) { return o_ModeCount(self,a,f); };
    auto enumerate = [&](UINT a,D3DFORMAT f,UINT i,D3DDISPLAYMODE* m) { return o_ModeEnum(self,a,f,i,m); };
    auto current = [&](UINT a,D3DDISPLAYMODE* m) { return self->GetAdapterDisplayMode(a,m); };
    return mevr_game::SyntheticPresetEnum(adapter,format,index,out,count,enumerate,current,g_syntheticMode);
}
HMODULE g_real = nullptr;

HMODULE LoadReal() {
    if (g_real) return g_real;
    wchar_t sys[MAX_PATH];
    GetSystemWow64DirectoryW(sys, MAX_PATH);   // 32-Ð±Ð¸Ñ‚Ð½Ñ‹Ð¹ Ð¿Ñ€Ð¾Ñ†ÐµÑÑ Ð¿Ð¾Ð´ WOW64
    if (!sys[0]) GetSystemDirectoryW(sys, MAX_PATH);
    std::wstring p = std::wstring(sys) + L"\\d3d9.dll";
    g_real = LoadLibraryW(p.c_str());
    return g_real;
}
}  // namespace

extern "C" IDirect3D9* WINAPI MevrCreate9(UINT sdk) {
    HMODULE m = LoadReal();
    if (!m) return nullptr;
    auto ex = reinterpret_cast<Create9Ex_t>(GetProcAddress(m, "Direct3DCreate9Ex"));
    IDirect3D9Ex* d3dex = nullptr;
    if (ex && SUCCEEDED(ex(sdk, &d3dex)) && d3dex) {
        static std::atomic<bool> patched{false};
        if (!patched.exchange(true)) {
            PatchSlot(d3dex, 16, &H_CreateDevice, &o_CreateDevice);
            char modeText[48]{};
            const DWORD modeLen=GetEnvironmentVariableA("MEVR_RENDER_MODE",modeText,sizeof modeText);
            if (modeLen && modeLen<sizeof modeText) {
                g_syntheticMode=mevr_game::ParseSyntheticMode(modeText);
                if (g_syntheticMode.enabled) LOGI("[render-mode] requested %ux%u",g_syntheticMode.width,g_syntheticMode.height);
                else LOGE("[render-mode] invalid requested mode");
            }
            // Enumeration first: if count patching fails, extra modes remain unadvertised.
            const bool enumOk=PatchSlot(d3dex,7,&H_ModeEnum,&o_ModeEnum);
            const bool countOk=enumOk && PatchSlot(d3dex,6,&H_ModeCount,&o_ModeCount);
            if (!countOk) { g_syntheticMode={}; LOGE("[render-mode] hooks unavailable; using native modes"); }
            else LOGI("[render-mode] game-menu presets enabled");
        }
        LOGI("Direct3DCreate9 -> Ex object %p (sdk %u)", d3dex, sdk);
        return d3dex;
    }
    LOGE("Direct3DCreate9Ex unavailable, falling back to plain D3D9");
    auto plain = reinterpret_cast<Create9_t>(GetProcAddress(m, "Direct3DCreate9"));
    return plain ? plain(sdk) : nullptr;
}

BOOL WINAPI DllMain(HINSTANCE, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        g_t0 = GetTickCount();
        g_sink.Open();
        static mevr::Logger lg(g_sink, 16ull * 1024 * 1024);
        g_log = &lg;
        LOGI("mevr d3d9 proxy loaded; DLL build (compile time): %s %s", __DATE__, __TIME__);
        {   // DPI: игра DPI-unaware на мониторе 3840x2160 при 150% видит окно 2560x1440 и координаты мыши 0..2560, а интерфейс считает в 3840x2160:
            // курсор меню не доходит до правой/нижней трети и попадает в чужие кнопки. Осведомлённость до создания окна (d3d9.dll грузится по импорту). MEVR_DPI=0 отключает.
            char eb[8]; if (!(GetEnvironmentVariableA("MEVR_DPI", eb, sizeof eb) > 0 && eb[0] == '0')) {
                using SetCtx_t = BOOL(WINAPI*)(HANDLE); HMODULE u = GetModuleHandleW(L"user32.dll");
                auto f = u ? (SetCtx_t)GetProcAddress(u, "SetProcessDpiAwarenessContext") : nullptr;
                const BOOL ok = f ? f((HANDLE)-4) : FALSE;   // PER_MONITOR_AWARE_V2
                LOGI("DPI awareness (per-monitor v2): %s (err=%lu)", ok ? "включена" : "не включена", ok ? 0ul : GetLastError());
            }
        }
    }
    return TRUE;
}
void MevrGameLog(const char* fmt, ...) {
    const bool runWitness = fmt && std::strncmp(fmt, "[run-witness", 12) == 0;
    if (g_quiet && !runWitness && !mevr::QuietLogAllowed(fmt)) return;
    const double p0 = PerfNowMs(); char b[1024] = {}; va_list ap; va_start(ap, fmt); const int formatted = vsnprintf(b, sizeof b, fmt, ap); va_end(ap);
    if (runWitness && formatted < 0) std::snprintf(b, sizeof b, "[run-witness] format error");
    else if (runWitness && formatted >= (int)sizeof b) { const char suffix[] = " [TRUNCATED]"; std::memcpy(b + sizeof b - sizeof suffix, suffix, sizeof suffix); }
    if (runWitness) {
        // Отдельный файл не зависит от ротации общего журнала. Только один игровой поток пишет эти строки.
        static mevr::RunWitnessFile witnessFile; static bool attempted = false, usable = false, failed = false;
        if (!attempted) {
            attempted = true; wchar_t base[MAX_PATH] = {}; const DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", base, MAX_PATH);
            SYSTEMTIME st; GetLocalTime(&st); wchar_t path[MAX_PATH] = {};
            if (n && n < MAX_PATH) {
                const int len = _snwprintf_s(path, MAX_PATH, _TRUNCATE, L"%ls\\MeVR\\run-witness_%04u%02u%02u_%02u%02u%02u_%03u_%lu.log", base, st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond, st.wMilliseconds, GetCurrentProcessId());
                usable = len > 0 && witnessFile.Open(path);
            }
            if (usable) { char header[256]; std::snprintf(header, sizeof header, "[run-witness-start] build=%s %s pid=%lu ms=%llu quiet=%d", __DATE__, __TIME__, GetCurrentProcessId(), (unsigned long long)GetTickCount64(), (int)g_quiet); usable = witnessFile.Write(header); }
            if (usable) LOGI("[run-witness] dedicated log opened; quiet=%d (host CSV disabled in quiet mode)", (int)g_quiet);
            else LOGE("[run-witness] dedicated log unavailable; witness evidence is incomplete");
        }
        if (usable && (!witnessFile.Write(b) || ((std::strncmp(fmt, "[run-witness-write]", 19) == 0 || std::strncmp(fmt, "[run-witness-drop]", 18) == 0 || std::strncmp(fmt, "[run-witness] limit", 19) == 0) && !witnessFile.Flush()))) { usable = false; if (!failed) { failed = true; LOGE("[run-witness] write failed; witness evidence is incomplete"); } }
    } else LOGI("%s", b);
    g_perfLogMs += PerfNowMs() - p0; ++g_perfLogN;
}
