#pragma once
// Публикация позы снайперского прицела из игрового потока в рендер-поток (линза, game/stereo.hpp).
// Только атомики, без движка. seqlock: seq нечётный = идёт запись.
#include <atomic>
#include <cstdint>
namespace mevr_game {
struct SniperScopeView { float oc[3] = {}, cam[3] = {}, dir[3] = {}, up[3] = {0.f, 0.f, 1.f}; };   // UE-см, мир игры: окуляр, точка камеры линзы, ось ствола (единичная)
struct SniperScopePub {
    std::atomic<uint32_t> seq{0};
    std::atomic<bool> on{false};
    std::atomic<float> v[12]{};
    void Publish(bool on_, const SniperScopeView* s) {
        const uint32_t q = seq.load(std::memory_order_relaxed);
        seq.store(q + 1, std::memory_order_relaxed);
        on.store(on_, std::memory_order_relaxed);
        if (s) { for (int i = 0; i < 3; ++i) { v[i].store(s->oc[i], std::memory_order_relaxed); v[3 + i].store(s->cam[i], std::memory_order_relaxed); v[6 + i].store(s->dir[i], std::memory_order_relaxed); v[9 + i].store(s->up[i], std::memory_order_relaxed); } }
        seq.store(q + 2, std::memory_order_release);
    }
    bool Read(SniperScopeView& o) const {
        for (int t = 0; t < 4; ++t) {
            const uint32_t a = seq.load(std::memory_order_acquire);
            if (a & 1u) continue;
            const bool en = on.load(std::memory_order_relaxed);
            for (int i = 0; i < 3; ++i) { o.oc[i] = v[i].load(std::memory_order_relaxed); o.cam[i] = v[3 + i].load(std::memory_order_relaxed); o.dir[i] = v[6 + i].load(std::memory_order_relaxed); o.up[i] = v[9 + i].load(std::memory_order_relaxed); }
            std::atomic_thread_fence(std::memory_order_acquire);
            if (a == seq.load(std::memory_order_relaxed)) return en;
        }
        return false;
    }
};
inline SniperScopePub g_sniperScope;
// Живая настройка линзы (меню → weapon.scope.*): окуляр назад/вверх от дула (uu), полуугол кадра (°, меньше — сильнее увеличение).
// up: 30.11 (лог Convoy) — при 12 глаз вставал на оси ствола, а окуляр висел на 12 см выше: бок > допуска и
// линза не проявлялась ни разу; 4 см ≈ высота оптики Barrett над каналом ствола, глаз рядом с осью сразу в боксе.
struct ScopeTune { std::atomic<float> back{86.f}, up{4.f}, halfFov{4.f}; };
inline ScopeTune g_scopeTune;
}  // namespace mevr_game
