#pragma once
// Хук USkeletalMeshComponent::UpdateSkelPose (ME 1.0, VA 0x00D235C0, __thiscall(float dt, int tickFaceFX), ret 8; адрес и ret 8 — CFG-аудит
// docs/research/ME_ORIGINAL_ARMS_IK_2026_10_15.md). Выход из функции — окно «поза собрана, рендер ещё не читал»: запись в SpaceBases здесь
// видна на экране, в отличие от записи из Update1pArms (он раньше пересчёта скелета, анимация затирает).
// Установка — в игровом потоке; перед патчем проверяются байты прологa, иначе хук не ставится.
#include <windows.h>
#include <cstdint>
#include <cstring>

void MevrGameLog(const char* fmt, ...);

namespace mevr_game {
class SkelHook {
public:
    using PostFn = void (*)(uint32_t self);
    static inline PostFn post = nullptr;     // вызывается после оригинала для КАЖДОГО компонента; фильтр по self — в обработчике
    static inline bool installed = false;
    static bool Install(PostFn fn) {
        post = fn; if (installed) return true;
        static bool tried = false; if (tried) return false; tried = true;
        const uintptr_t base = reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
        uint8_t* target = reinterpret_cast<uint8_t*>(base + (0x00D235C0 - 0x00400000));
        static const uint8_t proto[6] = {0x55, 0x8B, 0xEC, 0x83, 0xE4, 0xF0};   // push ebp; mov ebp,esp; and esp,-16
        if (IsBadReadPtr(target, 6) || std::memcmp(target, proto, 6) != 0) { MevrGameLog("[skelhook] пролог UpdateSkelPose не совпал — хук не ставится"); return false; }
        uint8_t* tr = static_cast<uint8_t*>(VirtualAlloc(nullptr, 32, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
        if (!tr) return false;
        std::memcpy(tr, proto, 6); tr[6] = 0xE9; *reinterpret_cast<int32_t*>(tr + 7) = static_cast<int32_t>(target + 6 - (tr + 11));
        DWORD old = 0; if (!VirtualProtect(target, 8, PAGE_EXECUTE_READWRITE, &old)) return false;
        target[0] = 0xE9; *reinterpret_cast<int32_t*>(target + 1) = static_cast<int32_t>(reinterpret_cast<uint8_t*>(&Thunk) - (target + 5)); target[5] = 0x90;
        VirtualProtect(target, 8, old, &old); FlushInstructionCache(GetCurrentProcess(), target, 8);
        orig_ = reinterpret_cast<Orig>(tr); installed = true;
        MevrGameLog("[skelhook] UpdateSkelPose захвачен: %p, трамплин %p", target, tr);
        return true;
    }
private:
    using Orig = void(__fastcall*)(void*, void*, float, int);
    static inline Orig orig_ = nullptr;
    static void __fastcall Thunk(void* self, void* edx, float dt, int faceFx) {
        orig_(self, edx, dt, faceFx);
        if (post) post(static_cast<uint32_t>(reinterpret_cast<uintptr_t>(self)));
    }
};
}  // namespace mevr_game
