#pragma once
// Хук игрового потока: подмена Func нативной TdPlayerPawn.Update1pArms (вызывается из тика pawn). Поток Present — не игровой
// (измерено 2026-10-14: 64000 vs окно 55020), поэтому запись в pawn и трассы выполняются отсюда (приём из апстрима ENGINE_NOTES:1515).
#include <windows.h>
#include <atomic>
#include <cstdint>
#include "engine.hpp"
namespace mevr_game {
struct GameTick {
    using Handler = void (*)(uint32_t self);   // вызывается в игровом потоке после оригинального exec
    static inline std::atomic<long> calls{0};
    static inline std::atomic<DWORD> tid{0};
    static inline std::atomic<long> faults{0};
    static inline uint32_t orig = 0;
    static inline Handler handler = nullptr;
    static inline bool installed = false;
    static void __fastcall Thunk(void* self, void* edx, void* stack, void* result) {
        using Fn = void(__fastcall*)(void*, void*, void*, void*);
        reinterpret_cast<Fn>(static_cast<uintptr_t>(orig))(self, edx, stack, result);
        tid.store(GetCurrentThreadId());
        calls.fetch_add(1);
        if (handler) {   // сбой в нашем обработчике не должен валить игру: ловим, после 3 сбоев отключаем
            __try { handler(static_cast<uint32_t>(reinterpret_cast<uintptr_t>(self))); }
            __except (EXCEPTION_EXECUTE_HANDLER) { if (faults.fetch_add(1) + 1 >= 3) handler = nullptr; }
        }
    }
    static bool Install(EngineLink& eng, Handler h) {
        if (installed) return true;
        handler = h;
        const uint32_t old = eng.PatchPawnNative("Update1pArms", static_cast<uint32_t>(reinterpret_cast<uintptr_t>(&Thunk)));
        if (!old) return false;
        orig = old; installed = true;
        return true;
    }
};
}  // namespace mevr_game
