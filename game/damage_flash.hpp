#pragma once
// Эффект урона: красная рамка по краям каждого глаза, затухает за ~0.45 с. Запуск — из игрового потока (DriveService), отрисовка — из OnPresent (FrameOut).
// Рамка рисуется ColorFill в поверхностях глаз (без альфа-смешения), ширина = доля ширины глаза, убывает со временем.
#include <windows.h>
#include <atomic>
#include <algorithm>
#include <cstdint>

namespace mevr_game {
struct DamageFlash {
    static inline std::atomic<ULONGLONG> start{0};
    static inline std::atomic<unsigned> strengthPct{0};   // 0..100
    static inline std::atomic<bool> enabled{false};   // своя красная рамка выключена по просьбе 25.10 (оставить только родную красную виньетку игры; dmgFx=1 вернёт); dmgFx в params_live: бит1 — рамка, бит2 — штатная виньетка игры
    static constexpr ULONGLONG kMs = 450;
    static void Trigger(float strength) {
        if (!enabled.load()) return;
        strengthPct.store((unsigned)(std::min)(100.f, (std::max)(10.f, strength * 100.f)));
        start.store(GetTickCount64());
    }
    // Доля ширины глаза под рамку в момент now (0 — не рисуем)
    static float Frac(ULONGLONG now) {
        if (!enabled.load()) return 0.f;
        const ULONGLONG s = start.load(); if (!s || now < s) return 0.f;
        const ULONGLONG dt = now - s; if (dt >= kMs) return 0.f;
        const float k = 1.f - (float)dt / (float)kMs;
        return 0.14f * (strengthPct.load() * 0.01f) * k;
    }
};
// Падение с большой высоты (пропасть): тёмная виньетка по краям глаз, ширина растёт с силой падения (0..100%). Рисует FrameOut.
struct FallVignette {
    static inline std::atomic<unsigned> level{0};
    static float Frac() { return 0.20f * (level.load() * 0.01f); }
};
}  // namespace mevr_game
