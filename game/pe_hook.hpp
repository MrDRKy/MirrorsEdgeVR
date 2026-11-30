#pragma once
// Перехват UObject::ProcessEvent игры (ME2008, FUN_0114ab80; тот же адрес лежит в vtable[61] любого UObject). Нужен, чтобы подменять кадр камеры
// (начало и направление луча выстрела) ровно на время вызовов оружия из движка: и нашего StartFire, и таймера повтора RefireCheckTimer при автоматическом огне.
// Патч — 5 байт пролога (55 8B EC 6A FF = push ebp; mov ebp,esp; push -1) на jmp в Thunk; трамплин исполняет украденные байты и прыгает на +5.
// pre(self, fn) вызывается перед оригиналом: true — после оригинала будет вызван post(). Исключения внутри pre/post глотаются (счётчик faults).
#include <cstdint>
#include <cstring>
#include <windows.h>
#include "engine.hpp"

namespace mevr_game {
// Диагностика стоимости хуков (читает [perf] в d3d9_proxy): время в нашем коде, не в оригинале.
struct HookPerf {
    static inline double poseMs = 0, preMs = 0; static inline long poseN = 0, peCalls = 0;
};
class PeHook {
    using Orig = void(__fastcall*)(void*, void*, void*, void*, void*);
    static inline Orig orig_ = nullptr;
public:
    using Pre = bool (*)(void* self, void* fn);
    using Post = void (*)();
    static inline bool installed = false;
    static inline unsigned faults = 0;
    static inline Pre pre = nullptr; static inline Post post = nullptr;
    static bool SafePre(void* self, void* fn) noexcept { __try { return pre && pre(self, fn); } __except (EXCEPTION_EXECUTE_HANDLER) { ++faults; return false; } }
    static void SafePost() noexcept { __try { if (post) post(); } __except (EXCEPTION_EXECUTE_HANDLER) { ++faults; } }
    // ProcessEvent — thiscall с тремя аргументами на стеке (fn, parms, result), callee чистит 12 байт. __fastcall с тремя стековыми аргументами даёт ту же раскладку (ecx = this, edx не используется).
    static void __fastcall Thunk(void* self, void* edx, void* fn, void* parms, void* result) {
        // Каждый 64-й вызов мерим QPC и домножаем: сам замер не должен стоить дороже хука.
        const bool sample = (++HookPerf::peCalls & 63) == 0; LARGE_INTEGER q0, q1;
        if (sample) QueryPerformanceCounter(&q0);
        const bool did = SafePre(self, fn);
        if (sample) { QueryPerformanceCounter(&q1); LARGE_INTEGER f; QueryPerformanceFrequency(&f); HookPerf::preMs += 64.0 * 1000.0 * double(q1.QuadPart - q0.QuadPart) / double(f.QuadPart); }
        orig_(self, edx, fn, parms, result);
        if (did) SafePost();
    }
    // pe — адрес ProcessEvent, прочитанный из vtable[61] живого объекта; прологи проверяются побайтно
    static bool Install(uint32_t pe, Pre p, Post q) {
#if defined(_M_IX86)
        if (installed) return pre == p && post == q;
        const uint8_t expected[5] = {0x55, 0x8B, 0xEC, 0x6A, 0xFF}; uint8_t actual[5]; InProcMem mem;
        if (!pe || !mem.Read(pe, actual, 5) || std::memcmp(actual, expected, 5)) return false;
        auto* target = reinterpret_cast<uint8_t*>(static_cast<uintptr_t>(pe));
        auto* tr = static_cast<uint8_t*>(VirtualAlloc(nullptr, 32, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE)); if (!tr) return false;
        std::memcpy(tr, expected, 5); tr[5] = 0xE9; *reinterpret_cast<int32_t*>(tr + 6) = int32_t((target + 5) - (tr + 10));
        FlushInstructionCache(GetCurrentProcess(), tr, 32);
        DWORD old = 0; if (!VirtualProtect(target, 5, PAGE_EXECUTE_READWRITE, &old)) { VirtualFree(tr, 0, MEM_RELEASE); return false; }
        orig_ = reinterpret_cast<Orig>(tr); pre = p; post = q;
        target[0] = 0xE9; *reinterpret_cast<int32_t*>(target + 1) = int32_t(reinterpret_cast<uint8_t*>(&Thunk) - (target + 5));
        VirtualProtect(target, 5, old, &old); FlushInstructionCache(GetCurrentProcess(), target, 5); installed = true; return true;
#else
        (void)pe; (void)p; (void)q; return false;
#endif
    }
};
}  // namespace mevr_game
