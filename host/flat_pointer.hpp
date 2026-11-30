#pragma once
// Указка на плоской плашке (главное меню, паузы-экраны ME в mode=1): луч контроллера → точка на плашке → курсор мыши и клик в окне игры.
// Меню ME на ПК управляется мышью, поэтому достаточно двигать системный курсор над окном игры и кликать триггером. Работает, только пока окно игры активно.
#define NOMINMAX
#include <windows.h>
#include <cmath>
#include <cstdlib>
#include <algorithm>
#include <cstring>
#include <cstdio>
#include <string>
#include "../core/shm_protocol.hpp"
#include "../core/mevr_math.hpp"
#include "../core/menu_pointer.hpp"

namespace mevr {
class FlatPointer {
public:
    // счётчики для лога хоста: кадры с попаданием, окно не найдено, окно не активно, сдвиги курсора, клики, захваты фокуса
    unsigned hits = 0, noWin = 0, noFg = 0, moves = 0, clicks = 0, focusGrabs = 0;
    // pos/q — поза плашки в STAGE (лицевая сторона +Z), qw/qh — размер в метрах, texW/texH — размер текстуры кадра (кадр вписан по центру по высоте).
    // Возвращает true, если указка попала в плашку.
    bool Update(const ViewsPayload& v, const Vec3& pos, const Quat& q, float qw, float qh, float texW, float texH, bool world = false) {
        HWND hw = Window();
        const ULONGLONG tnow = GetTickCount64(); const double fdt = lastT_ ? std::min(0.1, (tnow - lastT_) / 1000.0) : 0.0; lastT_ = tnow;
        RECT cr{};
        POINT tl{0, 0};
        if (!hw || !GetClientRect(hw, &cr) || cr.right < 16 || cr.bottom < 16) { ++noWin; Release(); return false; }
        ClientToScreen(hw, &tl);
        const float cw = (float)cr.right, ch = (float)cr.bottom;
        float f = world ? 1.f : (texW * ch / cw) / texH; if (f > 1.f) f = 1.f;
        if (world) qh = qw * ch / cw;   // плашка меню в мире: интерфейс игры занимает всё окно
        const Vec3 n = Rotate(q, Vec3{0, 0, 1}), ex = Rotate(q, Vec3{1, 0, 0}), ey = Rotate(q, Vec3{0, 1, 0});
        int hit = -1; float u = 0, py = 0;
        for (int h = 1; h >= 0 && hit < 0; --h) {   // правая рука в приоритете
            if (!((v.aim_valid >> h) & 1u)) { fdir_[h].Reset(); continue; }   // потеря луча: фильтр направления начнёт с нуля
            const Vec3 o = v.hand[h].p; Vec3 d = v.aim_dir[h];
            if (filt_) { const wpn::V3 s = fdir_[h].Dir(fdt, wpn::V3{d.x, d.y, d.z}); d = Vec3{(float)s.x, (float)s.y, (float)s.z}; }   // сглаживание луча 45 мс (MEVR_PTR_FILTER=1)
            const float den = n.x * d.x + n.y * d.y + n.z * d.z;
            if (std::fabs(den) < 1e-4f) continue;
            const float t = (n.x * (pos.x - o.x) + n.y * (pos.y - o.y) + n.z * (pos.z - o.z)) / den;
            if (t <= 0.f) continue;
            const Vec3 r{o.x + d.x * t - pos.x, o.y + d.y * t - pos.y, o.z + d.z * t - pos.z};
            const float x = r.x * ex.x + r.y * ex.y + r.z * ex.z, y = r.x * ey.x + r.y * ey.y + r.z * ey.z;
            const float uu = x / qw + 0.5f, vv = 0.5f - y / qh, pp = (vv - (1.f - f) * 0.5f) / f;
            if (uu < 0.f || uu > 1.f || pp < 0.f || pp > 1.f) continue;
            hit = h; u = uu; py = pp;
        }
        if (hit < 0) { Release(); return false; }
        ++hits;
        bool fg = GetForegroundWindow() == hw;
        if (!fg && (v.trigger[hit] > 0.6f) && GetTickCount64() - lastGrab_ > 1500) {   // окно игры не активно: при нажатии курка забираем фокус (иначе клик ушёл бы в чужое окно)
            lastGrab_ = GetTickCount64(); ++focusGrabs;
            keybd_event(VK_MENU, 0, 0, 0); SetForegroundWindow(hw); keybd_event(VK_MENU, 0, KEYEVENTF_KEYUP, 0);
            fg = GetForegroundWindow() == hw;
        }
        if (!fg) ++noFg;
        if (fg) {
            const int sx = tl.x + (int)(u * (cw - 1)), sy = tl.y + (int)(py * (ch - 1));
            dbgU = u; dbgV = py; dbgSx = sx - tl.x; dbgSy = sy - tl.y; dbgCw = cr.right; dbgCh = cr.bottom;
            if (sx != lastX_ || sy != lastY_) { ++moves; Move(sx, sy); lastX_ = sx; lastY_ = sy; lastMoveT_ = GetTickCount64(); }
            if (enterAt_ && GetTickCount64() >= enterAt_) { enterAt_ = 0; Key(VK_RETURN, false); lastEnter_ = GetTickCount64(); }
            const bool down = filt_ ? ftrg_[hit].Trigger(v.trigger[hit]).down : v.trigger[hit] > 0.6f;   // с фильтром — гистерезис 0.55/0.35
            const ULONGLONG tn = GetTickCount64();
            if (down && !down_) { Button(true); down_ = true; ++clicks; if (Cfg().enter) { enterAt_ = std::max<ULONGLONG>(tn, lastMoveT_ + kEnterAfterMoveMs); } }   // мышь сразу по курку; Enter не раньше чем игра обработает последний сдвиг курсора (иначе подсвеченного пункта ещё нет)
            else if (!down && down_) { Button(false); down_ = false; }   // ME-меню на мышь только подсвечивает пункт (клик не активирует, подтверждено видео 17-09-43) — активируем Enter'ом по курку; ptr.txt: enter=0 отключает
        }
        return true;
    }
    // Клавиши меню ME: только стик влево/вправо (меняет значение под указкой / листает вариант) — стрелки Left/Right с повтором. Вверх/вниз и A/B не трогаем:
    // навигация — указкой и курком, пад игре в меню не отдаётся стиками (хост обнуляет), A/B идут как обычно.
    void Keys(const ViewsPayload& v) {
        HWND hw = Window();
        const bool fg = hw && GetForegroundWindow() == hw;
        const float sx = std::fabs(v.stick[0]) > std::fabs(v.stick[2]) ? v.stick[0] : v.stick[2], sy = std::fabs(v.stick[1]) > std::fabs(v.stick[3]) ? v.stick[1] : v.stick[3];
        const int dir = (std::fabs(sx) > std::fabs(sy) && std::fabs(sx) > 0.6f) ? (sx < 0 ? 3 : 4) : 0;   // 3 влево, 4 вправо
        if (fg) {
            const ULONGLONG now = GetTickCount64();
            if (dir == 0) dirT_ = 0;
            else if (dir != lastDir_ || !dirT_ || now - dirT_ > (rep_ ? 120u : 350u)) { rep_ = dir == lastDir_ && dirT_ != 0; dirT_ = now; Key(dir == 3 ? VK_LEFT : VK_RIGHT, true); ++keyCount; }
        }
        lastDir_ = dir;
    }
    unsigned keyCount = 0;
    // «Нажми любую кнопку» и экраны без попадания указкой: фронт любой кнопки/курка/грипа контроллера возвращает окну игры фокус
    // (если потеряно) и, на плоском экране, шлёт Enter как «любую клавишу». Курок-клик по плашке уже шлёт Enter в Update — тогда второй не нужен.
    void AnyButton(const ViewsPayload& v, bool sendEnter) {
        const bool now = v.buttons != 0 || v.trigger[0] > 0.6f || v.trigger[1] > 0.6f || v.grip[0] > 0.6f || v.grip[1] > 0.6f;
        const bool edge = now && !anyDown_; anyDown_ = now;
        if (!edge) return;
        HWND hw = Window(); if (!hw) return;
        const ULONGLONG t = GetTickCount64();
        bool fg = GetForegroundWindow() == hw;
        if (!fg && t - lastGrab_ > 300) {
            lastGrab_ = t; ++focusGrabs;
            keybd_event(VK_MENU, 0, 0, 0); SetForegroundWindow(hw); keybd_event(VK_MENU, 0, KEYEVENTF_KEYUP, 0);
            fg = GetForegroundWindow() == hw;
        }
        if (fg && sendEnter && t - lastEnter_ > 150) { lastEnter_ = t; Key(VK_RETURN, false); ++anyKeys; }
    }
    unsigned anyKeys = 0;
    void Release() { enterAt_ = 0; if (filt_) { ftrg_[0].Trigger(0.f, true); ftrg_[1].Trigger(0.f, true); } if (down_) { Button(false); down_ = false; } lastX_ = lastY_ = -100000; }
private:
    bool filt_ = EnvOn(); MenuPointerFilter fdir_[2], ftrg_[2]; ULONGLONG lastT_ = 0;
    static bool EnvOn() { char b[8]; size_t n = 0; return getenv_s(&n, b, sizeof b, "MEVR_PTR_FILTER") == 0 && n > 0; }
    // Тонкая настройка указки из %LOCALAPPDATA%\MeVR\ptr.txt (перечитывается раз в 2 с): enter=0|1 (Enter после клика).
    struct PtrCfg { int enter = 1; };
    const PtrCfg& Cfg() {
        const ULONGLONG n = GetTickCount64();
        if (n - cfgT_ > 2000) {
            cfgT_ = n; wchar_t b[MAX_PATH]; const DWORD l = GetEnvironmentVariableW(L"LOCALAPPDATA", b, MAX_PATH);
            PtrCfg c;
            if (l && l < MAX_PATH - 20) {
                std::wstring p = std::wstring(b) + L"\\MeVR\\ptr.txt"; FILE* f = _wfopen(p.c_str(), L"rb");
                if (f) { char t[128] = {}; const size_t k = fread(t, 1, 127, f); fclose(f); t[k] = 0; int v = 0; const char* q = strstr(t, "enter=");
                    if (q && sscanf_s(q + 6, "%d", &v) == 1) c.enter = v ? 1 : 0; }
            }
            cfg_ = c;
        }
        return cfg_;
    }
    PtrCfg cfg_; ULONGLONG cfgT_ = 0;
public:
    double dbgU = 0, dbgV = 0; int dbgSx = 0, dbgSy = 0, dbgCw = 0, dbgCh = 0;   // последняя цель курсора для лога хоста
private:
    bool anyDown_ = false; ULONGLONG lastEnter_ = 0, lastMoveT_ = 0, enterAt_ = 0; static constexpr ULONGLONG kEnterAfterMoveMs = 90;
    bool pa_ = false, pb_ = false, rep_ = false; int lastDir_ = 0; ULONGLONG dirT_ = 0;
    static void Key(WORD vk, bool ext) {
        INPUT in[2]{}; const WORD sc = (WORD)MapVirtualKeyW(vk, MAPVK_VK_TO_VSC); const DWORD ex = ext ? KEYEVENTF_EXTENDEDKEY : 0;
        in[0].type = in[1].type = INPUT_KEYBOARD; in[0].ki.wScan = in[1].ki.wScan = sc;
        in[0].ki.dwFlags = KEYEVENTF_SCANCODE | ex; in[1].ki.dwFlags = KEYEVENTF_SCANCODE | KEYEVENTF_KEYUP | ex;
        SendInput(2, in, sizeof(INPUT));
    }
    HWND hwnd_ = nullptr; ULONGLONG t_ = 0, lastGrab_ = 0; int lastX_ = -100000, lastY_ = -100000; bool down_ = false;
    // Курсор ставим SetCursorPos в физических координатах (процесс per-monitor DPI aware): не зависит от разрешения, масштаба и раскладки мониторов.
    // Старый абсолютный SendInput с нормировкой по виртуальному рабочему столу смещал курсор при нескольких мониторах разного размера/масштаба.
    // Если ОС поставила курсор не туда (край экрана, окно частично за экраном) — считаем промах и запоминаем отклонение для лога хоста.
    void Move(int x, int y) {
        if (!SetCursorPos(x, y)) { INPUT in{}; in.type = INPUT_MOUSE;
            const int vx = GetSystemMetrics(SM_XVIRTUALSCREEN), vy = GetSystemMetrics(SM_YVIRTUALSCREEN), vw = GetSystemMetrics(SM_CXVIRTUALSCREEN), vh = GetSystemMetrics(SM_CYVIRTUALSCREEN);
            in.mi.dwFlags = MOUSEEVENTF_MOVE | MOUSEEVENTF_ABSOLUTE | MOUSEEVENTF_VIRTUALDESK;
            in.mi.dx = (LONG)((x - vx) * 65535LL / (vw > 1 ? vw - 1 : 1)); in.mi.dy = (LONG)((y - vy) * 65535LL / (vh > 1 ? vh - 1 : 1)); SendInput(1, &in, sizeof in); }
        POINT p{}; if (GetCursorPos(&p) && (std::abs(p.x - x) > 2 || std::abs(p.y - y) > 2)) { ++cursorMiss; missDx = p.x - x; missDy = p.y - y; }
    }
public:
    unsigned cursorMiss = 0; int missDx = 0, missDy = 0;   // курсор встал не туда, куда просили (за краем экрана / чужое окно поверх)
private:
    static void Button(bool down) { INPUT in{}; in.type = INPUT_MOUSE; in.mi.dwFlags = down ? MOUSEEVENTF_LEFTDOWN : MOUSEEVENTF_LEFTUP; SendInput(1, &in, sizeof in); }
    static BOOL CALLBACK Enum(HWND h, LPARAM lp) {
        DWORD pid = 0; GetWindowThreadProcessId(h, &pid);
        if (!IsWindowVisible(h) || !pid) return TRUE;
        HANDLE p = OpenProcessSafe(pid);
        if (!p) return TRUE;
        wchar_t path[MAX_PATH]; DWORD n = MAX_PATH; const bool ok = QueryFullProcessImageNameW(p, 0, path, &n) != 0; CloseHandle(p);
        if (ok) { const wchar_t* s = wcsrchr(path, L'\\'); if (s && _wcsicmp(s + 1, L"MirrorsEdge.exe") == 0) { RECT r; if (GetClientRect(h, &r) && r.right > 200) { *(HWND*)lp = h; return FALSE; } } }
        return TRUE;
    }
    static HANDLE OpenProcessSafe(DWORD pid) { return OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid); }
    HWND Window() {
        const ULONGLONG now = GetTickCount64();
        if (hwnd_ && IsWindow(hwnd_) && now - t_ < 2000) return hwnd_;
        t_ = now; hwnd_ = nullptr; EnumWindows(Enum, (LPARAM)&hwnd_); return hwnd_;
    }
};
}
