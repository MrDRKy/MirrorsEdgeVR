#pragma once
// Широкий FOV для отсечения: UE3 отсекает объекты на CPU по FOV игровой камеры (90° по горизонтали), а глаз шлема шире и
// смотрит в сторону — по краям «не прогружаются» здания. Картинку глаза мы строим из своей матрицы (c0 -> матрица глаза), поэтому
// FOV игры можно расширить без последствий для вида: мир рисуется шире, глаз берёт нужную часть.
// Контроллер игрока ищется эвристикой (без разбора GObjects): float 90.0 по смещению +0x30C (TdPlayerController::FOVAngle,
// из апстрим-заметок ENGINE_NOTES) при Location(+0xE8)≈позиция камеры и Rotation.Yaw(+0xF8)≈курс камеры. Затем все float≈90
// в окрестности объекта (FOVAngle/DesiredFOV/DefaultFOV) переписываются целью каждый кадр (движок пишет FOVAngle=DesiredFOV).
#include <windows.h>
#include <cmath>
#include <cstdarg>
#include <cstdint>
#include <vector>

namespace mevr_game {
struct FovForce {
    float target_deg = 140.f;          // 0 — выключено
    std::vector<uintptr_t> addrs;      // адреса float FOV
    uintptr_t ctl = 0;
    volatile LONG scanning = 0;
    // вход потока поиска
    float camPos[3] = {}, camYawUnits = 0;
    uintptr_t foundCtl = 0; std::vector<uintptr_t> foundAddrs; volatile LONG done = 0;
    long frame = 0, nextScan = 0; int attempts = 0;

    static void Note(const char* fmt, ...) {
        char path[MAX_PATH], line[400]; if (!GetEnvironmentVariableA("LOCALAPPDATA", path, MAX_PATH)) return;
        lstrcatA(path, "\\MeVR\\fov.log");
        va_list ap; va_start(ap, fmt); int n = wvsprintfA(line, fmt, ap); va_end(ap);
        HANDLE h = CreateFileA(path, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_ALWAYS, 0, nullptr);
        if (h != INVALID_HANDLE_VALUE) { DWORD w; WriteFile(h, line, n, &w, nullptr); WriteFile(h, "\r\n", 2, &w, nullptr); CloseHandle(h); }
    }
    static bool Rd(uintptr_t a, void* out, size_t n) { SIZE_T got = 0; return ReadProcessMemory(GetCurrentProcess(), (LPCVOID)a, out, n, &got) && got == n; }
    static bool Near(float a, float b, float tol) { return std::isfinite(a) && std::fabs(a - b) <= tol; }

    static DWORD WINAPI ScanThread(LPVOID p) {
        FovForce* f = (FovForce*)p;
        const uint32_t kBits90 = 0x42B40000u;
        std::vector<char> buf(1 << 20); long hits90 = 0, passLoc = 0, regions = 0;
        MEMORY_BASIC_INFORMATION mbi{}; uintptr_t addr = 0x10000;
        while (addr < 0x7FFE0000 && VirtualQuery((LPCVOID)addr, &mbi, sizeof(mbi))) {
            const uintptr_t base = (uintptr_t)mbi.BaseAddress, end = base + mbi.RegionSize;
            if (mbi.State == MEM_COMMIT && mbi.Protect == PAGE_READWRITE && mbi.Type == MEM_PRIVATE) {
                for (uintptr_t c = base; c < end; c += buf.size() - 0x400) {
                    size_t n = (size_t)((end - c) < buf.size() ? (end - c) : buf.size());
                    if (!Rd(c, buf.data(), n)) break;
                    for (size_t i = 0; i + 4 <= n; i += 4) {
                        if (*(uint32_t*)(buf.data() + i) != kBits90) continue;
                        ++hits90; const uintptr_t a = c + i, o = a - 0x30C;
                        float loc[3]; int32_t rot[3];
                        if (!Rd(o + 0xE8, loc, 12) || !Rd(o + 0xF4, rot, 12)) continue;
                        if (!Near(loc[0], f->camPos[0], 3000) || !Near(loc[1], f->camPos[1], 3000) || !Near(loc[2], f->camPos[2], 600)) continue;
                        ++passLoc;
                        float dy = (float)(((int64_t)rot[1] - (int64_t)f->camYawUnits) & 0xFFFF); if (dy > 32768.f) dy -= 65536.f;
                        if (std::fabs(dy) > 16384.f) continue;   // курс контроллера в пределах 90° от камеры
                        // найден: собрать все float≈90 рядом
                        float win[0x140 / 4]; { for (int q = 0x2E0; q < 0x3A0; q += 16) { uint32_t w4[4]; if (Rd(o + q, w4, 16)) Note("  @%03x: %08x %08x %08x %08x", q, w4[0], w4[1], w4[2], w4[3]); } static float big[0x400 / 4]; for (int base = 0x1040; base < 0x4000; base += 0x400) if (Rd(o + base, big, sizeof(big))) { for (size_t k = 0; k < sizeof(big) / 4; ++k) if (std::isfinite(big[k]) && big[k] >= 20.f && big[k] <= 179.f) Note("  +%03x = %d.%02d", (unsigned)(base + k * 4), (int)big[k], (int)((big[k] - std::floor(big[k])) * 100)); } }
                        if (!Rd(o + 0x2C0, win, sizeof(win))) continue;
                        f->foundAddrs.clear();
                        for (size_t k = 0; k < sizeof(win) / 4; ++k) if (Near(win[k], 90.f, 0.01f)) f->foundAddrs.push_back(o + 0x2C0 + k * 4);
                        {   // объекты, на которые ссылается контроллер (камера игрока и т.п.): их float 90.0 тоже кандидаты FOV
                            static uint32_t ptrs[0x600 / 4]; static float obj[0x1000 / 4];
                            if (Rd(o + 0x40, ptrs, sizeof(ptrs))) for (size_t k = 0; k < sizeof(ptrs) / 4; ++k) {
                                const uint32_t pv = ptrs[k]; if (pv < 0x01000000u || pv > 0x7fff0000u || (pv & 3)) continue;
                                if (!Rd(pv, obj, sizeof(obj))) continue;
                                int cnt = 0; for (size_t m = 0; m < sizeof(obj) / 4 && cnt < 6; ++m) if (*(uint32_t*)&obj[m] == kBits90) { ++cnt; Note("  ptr@+%03x -> %08x +%03x = 90", (unsigned)(0x40 + k * 4), pv, (unsigned)(m * 4)); f->foundAddrs.push_back(pv + m * 4); }
                            }
                        }
                        if (f->foundAddrs.size() < 1) continue;
                        Note("найден контроллер %08x, FOV-адресов %d", (unsigned)o, (int)f->foundAddrs.size());
                        f->foundCtl = o; InterlockedExchange(&f->done, 1); InterlockedExchange(&f->scanning, 0); return 0;
                    }
                }
            }
            addr = end;
        }
        Note("не найден: 90.0f=%ld, по Location=%ld (cam %.0f %.0f %.0f yaw %.0f)", hits90, passLoc, f->camPos[0], f->camPos[1], f->camPos[2], f->camYawUnits);
        InterlockedExchange(&f->done, 2); InterlockedExchange(&f->scanning, 0); return 0;
    }

    // раз в кадр (Present). gameplay: сцена из геймплея (не скрипт/меню); cam — позиция/курс камеры в UU
    // Возвращает true, если цель записана в этом кадре.
    bool Tick(bool gameplay, const float* pos, const float* fwd) {
        if (target_deg <= 1.f) return false;
        ++frame;
        if (done == 1) { ctl = foundCtl; addrs = foundAddrs; InterlockedExchange(&done, 0); attempts = 0; }
        else if (done == 2) { InterlockedExchange(&done, 0); nextScan = frame + 600; if (++attempts > 20) nextScan = 1 << 30; }
        if (!addrs.empty()) {   // проверка: адрес всё ещё похож на FOV (контроллер мог быть пересоздан)
            float v = 0; if (!Rd(addrs[0], &v, 4) || !(v > 20.f && v < 178.f)) { addrs.clear(); ctl = 0; nextScan = frame + 30; }
        }
        if (addrs.empty()) {
            if (gameplay && !scanning && frame >= nextScan) {
                camPos[0] = pos[0]; camPos[1] = pos[1]; camPos[2] = pos[2];
                camYawUnits = std::atan2(fwd[1], fwd[0]) / 6.2831853f * 65536.f;
                InterlockedExchange(&scanning, 1);
                HANDLE h = CreateThread(nullptr, 0, ScanThread, this, 0, nullptr); if (h) CloseHandle(h); else InterlockedExchange(&scanning, 0);
                nextScan = frame + 600;
            }
            return false;
        }
        if (frame % 300 == 0) { for (size_t q = 0; q < addrs.size(); ++q) { float v0 = 0; Rd(addrs[q], &v0, 4); Note("readback[%d] fov=%d target=%d", (int)q, (int)v0, (int)target_deg); } }
        for (uintptr_t a : addrs) { float v = 0; if (Rd(a, &v, 4) && v > 20.f && v < 178.f && std::fabs(v - target_deg) > 0.01f) WriteProcessMemory(GetCurrentProcess(), (LPVOID)a, &target_deg, 4, nullptr); }
        return true;
    }
    float TargetFx() const { return 1.f / std::tan(target_deg * 0.5f * 3.14159265f / 180.f); }
};
}  // namespace mevr_game
