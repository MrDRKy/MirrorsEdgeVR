#pragma once
// Отложенная добавка скорости броска оружия (game/weapon_probe.hpp): выпавший пикап появляется не в тот же такт, что DropWeapon,
// поэтому после броска ждём новый TdPickup до timeoutMs, опрашивая не чаще pollMs. Чистая логика, без движка.
#include <cstdint>
#include <set>
namespace mevr {
struct ThrowPending {
    enum Result { None, Found, Expired };
    bool active = false; float v[3] = {}, w[3] = {}; uint64_t start = 0, last = 0; std::set<uint32_t> before;
    uint64_t timeoutMs = 800, pollMs = 30;
    void Arm(const std::set<uint32_t>& b, const float vel[3], uint64_t now, const float ang[3] = nullptr) { active = true; before = b; for (int i = 0; i < 3; ++i) { v[i] = vel[i]; w[i] = ang ? ang[i] : 0.f; } start = last = now; }
    bool Due(uint64_t now) const { return active && now - last >= pollMs; }   // нужен ли опрос (чтобы не сканировать объекты впустую)
    // cur — текущие пикапы; опрос выполняется только когда прошло pollMs с прошлого. Found: *out — новый пикап (первый из не бывших раньше).
    Result Poll(uint64_t now, const std::set<uint32_t>& cur, uint32_t* out) {
        if (!active) return None;
        if (now - last < pollMs) return None;
        last = now;
        for (uint32_t p : cur) if (!before.count(p)) { if (out) *out = p; active = false; return Found; }
        if (now - start > timeoutMs) { active = false; return Expired; }
        return None;
    }
};
}  // namespace mevr
