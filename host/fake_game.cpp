// fake_game (x86): стенд для mevr_host без игры. Делает то, что будет делать прокси в игре:
// читает запросы поз из Local\mevr_views_v5, рисует кадр по глазам в общие D3D9Ex RT (2 слота), публикует Local\mevr_frame_v5.
// Картинка: левый глаз — красный фон, правый — синий; по центру светлый вертикальный маркер, смещающийся с рысканием головы
// (мир «стоит на месте»). Использование: fake_game.exe [секунд] [fps]
#include <d3d9.h>
#include <windows.h>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdint>
#include "../core/shm_protocol.hpp"
using namespace mevr;
#pragma comment(lib, "d3d9.lib")
#pragma comment(lib, "user32.lib")

template <class T>
SeqBlock<T>* MapBlock(const char* name) {
    HANDLE h = CreateFileMappingA(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0, (DWORD)sizeof(SeqBlock<T>), name);
    return h ? (SeqBlock<T>*)MapViewOfFile(h, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(SeqBlock<T>)) : nullptr;
}
static LRESULT CALLBACK Wp(HWND h, UINT m, WPARAM w, LPARAM l) { return DefWindowProcA(h, m, w, l); }
static uint64_t NowMs() { return GetTickCount64(); }

int main(int argc, char** argv) {
    setvbuf(stdout, nullptr, _IONBF, 0);
    int seconds = argc > 1 ? atoi(argv[1]) : 15, fps = argc > 2 ? atoi(argv[2]) : 60;
    auto* views = MapBlock<ViewsPayload>("Local\\mevr_views_v5");
    auto* frame = MapBlock<FrameMeta>("Local\\mevr_frame_v5");
    Init(frame);
    ViewsPayload v{};
    for (int i = 0; i < 200; ++i) { if (Read(views, &v, NowMs(), 5000) == ReadStatus::Ok && v.rec_width) break; Sleep(50); }
    bool solo = argc > 3;   // без хоста: подставные позы
    if (!v.rec_width && solo) { v.rec_width = argc > 5 ? atoi(argv[4]) : 2064; v.rec_height = argc > 5 ? atoi(argv[5]) : 2272; for (int e = 0; e < 2; ++e) { v.eye[e].pose.q = {0, 0, 0, 1}; v.eye[e].pose.p = {e ? 0.032f : -0.032f, 1.6f, 0.f}; v.eye[e].fov = {-0.9f, 0.9f, 0.9f, -0.9f}; } }
    if (!v.rec_width) { printf("host не публикует размер\n"); return 2; }
    UINT W = v.rec_width, H = v.rec_height;
    printf("размер кадра на глаз: %ux%u\n", W, H);

    WNDCLASSA wc{}; wc.lpfnWndProc = Wp; wc.hInstance = GetModuleHandleA(nullptr); wc.lpszClassName = "fg"; RegisterClassA(&wc);
    HWND hw = CreateWindowA("fg", "fg", WS_OVERLAPPEDWINDOW, 0, 0, 320, 240, nullptr, nullptr, wc.hInstance, nullptr);
    IDirect3D9Ex* d3d = nullptr; Direct3DCreate9Ex(D3D_SDK_VERSION, &d3d);
    D3DPRESENT_PARAMETERS pp{}; pp.Windowed = TRUE; pp.SwapEffect = D3DSWAPEFFECT_DISCARD; pp.BackBufferFormat = D3DFMT_UNKNOWN; pp.BackBufferWidth = 64; pp.BackBufferHeight = 64; pp.hDeviceWindow = hw; pp.PresentationInterval = D3DPRESENT_INTERVAL_IMMEDIATE;
    IDirect3DDevice9Ex* dev = nullptr;
    if (FAILED(d3d->CreateDeviceEx(0, D3DDEVTYPE_HAL, hw, D3DCREATE_HARDWARE_VERTEXPROCESSING | D3DCREATE_MULTITHREADED | D3DCREATE_FPU_PRESERVE, &pp, nullptr, &dev))) { printf("CreateDeviceEx\n"); return 3; }
    IDirect3DTexture9* tex[2][2] = {}; IDirect3DSurface9* surf[2][2] = {}; HANDLE sh[2][2] = {};
    for (int s = 0; s < 2; ++s) for (int e = 0; e < 2; ++e) {
        HRESULT hr = dev->CreateTexture(W, H, 1, D3DUSAGE_RENDERTARGET, D3DFMT_A8R8G8B8, D3DPOOL_DEFAULT, &tex[s][e], &sh[s][e]);
        if (FAILED(hr)) { printf("CreateTexture hr=0x%08lX slot %d eye %d\n", (unsigned long)hr, s, e); return 4; }
        tex[s][e]->GetSurfaceLevel(0, &surf[s][e]);
    }
    FrameMeta m{}; m.width = W; m.height = H; m.format = D3DFMT_A8R8G8B8;
    for (int s = 0; s < 2; ++s) for (int e = 0; e < 2; ++e) m.shared_handle[s][e] = (uint32_t)(uintptr_t)sh[s][e];

    uint64_t t0 = NowMs(), frames = 0, last_req = 0; int slot = 0;
    while (NowMs() - t0 < (uint64_t)seconds * 1000) {
        uint64_t a = NowMs();
        ViewsPayload cur;
        if (Read(views, &cur, NowMs(), 1000) == ReadStatus::Ok) v = cur;
        last_req = v.frame_id;
        for (int e = 0; e < 2; ++e) {
            IDirect3DSurface9* rt = surf[slot][e];
            dev->SetRenderTarget(0, rt);
            dev->Clear(0, nullptr, D3DCLEAR_TARGET, D3DCOLOR_ARGB(255, 25, 30, 45), 1.f, 0);
            // мир: куб 40 см на (0, 1.0, -1.5) в STAGE-осях (x вправо, y вверх, -z вперёд) + плитка пола 2x2 м; проекция по позе/FOV глаза
            const EyeView& ev = v.eye[e];
            const Quat qi = Conj(ev.pose.q);
            auto proj = [&](Vec3 w, float* ox, float* oy) {
                Vec3 c = Rotate(qi, w - ev.pose.p);
                if (-c.z < 0.05f) return false;
                float tx = c.x / -c.z, ty = c.y / -c.z;
                float nx = (tx - std::tan(ev.fov.left)) / (std::tan(ev.fov.right) - std::tan(ev.fov.left));
                float ny = (ty - std::tan(ev.fov.down)) / (std::tan(ev.fov.up) - std::tan(ev.fov.down));
                *ox = nx * W; *oy = (1.f - ny) * H; return true;
            };
            struct V { float x, y, z, rhw; DWORD c; };
            dev->BeginScene(); dev->SetFVF(D3DFVF_XYZRHW | D3DFVF_DIFFUSE);
            dev->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE); dev->SetRenderState(D3DRS_ZENABLE, FALSE); dev->SetRenderState(D3DRS_LIGHTING, FALSE);
            auto quad = [&](Vec3 a, Vec3 b, Vec3 c, Vec3 d, DWORD col) {
                Vec3 P[4] = {a, b, c, d}; V vv[4];
                for (int k = 0; k < 4; ++k) { float x, y; if (!proj(P[k], &x, &y)) return; vv[k] = {x, y, 0.f, 1.f, col}; }
                V tri[6] = {vv[0], vv[1], vv[2], vv[0], vv[2], vv[3]};
                dev->DrawPrimitiveUP(D3DPT_TRIANGLELIST, 2, tri, sizeof(V));
            };
            for (int ix = 0; ix < 12; ++ix) for (int iz = 0; iz < 12; ++iz) {
                float x0 = -3.f + ix * 0.5f, z0 = -3.f + iz * 0.5f;
                quad({x0, 0, z0}, {x0 + .5f, 0, z0}, {x0 + .5f, 0, z0 + .5f}, {x0, 0, z0 + .5f}, ((ix + iz) & 1) ? D3DCOLOR_XRGB(70, 70, 70) : D3DCOLOR_XRGB(110, 110, 110));
            }
            quad({-.15f, 0, -.15f}, {.15f, 0, -.15f}, {.15f, 0, .15f}, {-.15f, 0, .15f}, D3DCOLOR_XRGB(255, 40, 40));   // origin мира
            const Vec3 C = {0.f, 1.0f, -1.5f}; const float h = 0.2f;
            struct Face { Vec3 n; Vec3 u, w; DWORD col; };   // нормаль, две оси грани
            const Face faces[6] = {
                {{0, 0, 1}, {1, 0, 0}, {0, 1, 0}, D3DCOLOR_XRGB(255, 220, 40)},    // +z (к игроку): жёлтая
                {{0, 0, -1}, {-1, 0, 0}, {0, 1, 0}, D3DCOLOR_XRGB(40, 220, 60)},  // -z: зелёная
                {{1, 0, 0}, {0, 0, -1}, {0, 1, 0}, D3DCOLOR_XRGB(255, 40, 40)},   // +x: красная
                {{-1, 0, 0}, {0, 0, 1}, {0, 1, 0}, D3DCOLOR_XRGB(40, 120, 255)},  // -x: синяя
                {{0, 1, 0}, {1, 0, 0}, {0, 0, -1}, D3DCOLOR_XRGB(255, 255, 255)}, // верх: белая
                {{0, -1, 0}, {1, 0, 0}, {0, 0, 1}, D3DCOLOR_XRGB(200, 60, 220)}}; // низ
            for (const Face& f : faces) {
                Vec3 fc = C + f.n * h;
                if (f.n.x * (ev.pose.p.x - fc.x) + f.n.y * (ev.pose.p.y - fc.y) + f.n.z * (ev.pose.p.z - fc.z) <= 0) continue;   // задняя грань
                quad(fc - f.u * h - f.w * h, fc + f.u * h - f.w * h, fc + f.u * h + f.w * h, fc - f.u * h + f.w * h, f.col);
            }
            dev->EndScene();
            m.used[e] = v.eye[e];
        }
        IDirect3DQuery9* q = nullptr; dev->CreateQuery(D3DQUERYTYPE_EVENT, &q); q->Issue(D3DISSUE_END);
        while (q->GetData(nullptr, 0, D3DGETDATA_FLUSH) == S_FALSE) {} q->Release();
        if (solo && frames == 5) {   // сохранить кадр левого глаза (BMP, 1/4 размера) для проверки без шлема
            IDirect3DSurface9* sys = nullptr; dev->CreateOffscreenPlainSurface(W, H, D3DFMT_A8R8G8B8, D3DPOOL_SYSTEMMEM, &sys, nullptr);
            if (sys && SUCCEEDED(dev->GetRenderTargetData(surf[slot][0], sys))) {
                D3DLOCKED_RECT lr; sys->LockRect(&lr, nullptr, D3DLOCK_READONLY);
                UINT w4 = W / 4, h4 = H / 4; FILE* f = fopen("dump_eye0.ppm", "wb"); fprintf(f, "P6\n%u %u\n255\n", w4, h4);
                for (UINT y = 0; y < h4; ++y) for (UINT x = 0; x < w4; ++x) { const unsigned char* px = (const unsigned char*)lr.pBits + (y * 4) * lr.Pitch + x * 16; fputc(px[2], f); fputc(px[1], f); fputc(px[0], f); }
                fclose(f); sys->UnlockRect(); printf("dump ok\n");
            }
        }
        m.slot = slot; m.frame_id = ++frames; m.request_frame_id = last_req;
        Write(frame, m, NowMs());
        slot ^= 1;
        while (NowMs() - a < (uint64_t)(1000 / fps)) Sleep(1);
    }
    printf("fake_game: %llu кадров отдано\n", (unsigned long long)frames);
    return 0;
}
