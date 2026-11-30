#include "harness.hpp"
#if defined(_M_IX86)
#include "../game/pe_hook.hpp"
// Краш на пистолете 29-30.10: ProcessEvent игры — thiscall с тремя аргументами на стеке (fn, parms, result), а Thunk принимал два и не передавал result.
// Здесь фальшивый ProcessEvent с тем же прологом (55 8B EC 6A FF) пишет через result и возвращает ret 12; хук обязан пропустить result и не сбить стек.
namespace {
int gPre = 0, gPost = 0;
bool Pre(void*, void*) { ++gPre; return true; }
void Post() { ++gPost; }
}
TEST(pe_hook_forwards_result_pointer_and_keeps_stack_balanced) {
    auto* code = static_cast<uint8_t*>(VirtualAlloc(nullptr, 64, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
    CHECK(code != nullptr); if (!code) return;
    const uint8_t body[] = {0x55, 0x8B, 0xEC, 0x6A, 0xFF,          // push ebp; mov ebp,esp; push -1
                            0x8B, 0x45, 0x10,                       // mov eax,[ebp+16]   (result)
                            0xC7, 0x00, 0x78, 0x56, 0x34, 0x12,     // mov dword [eax],0x12345678
                            0x83, 0xC4, 0x04, 0x5D,                 // add esp,4; pop ebp
                            0xC2, 0x0C, 0x00};                      // ret 12
    std::memcpy(code, body, sizeof body);
    CHECK(mevr_game::PeHook::Install(uint32_t(uintptr_t(code)), &Pre, &Post));
    using PE = void(__thiscall*)(void*, void*, void*, void*);
    volatile uint32_t result = 0; int self = 0, fn = 0, parms = 0;
    uint32_t spBefore, spAfter;
    __asm { mov spBefore, esp }
    reinterpret_cast<PE>(code)(&self, &fn, &parms, const_cast<uint32_t*>(&result));
    __asm { mov spAfter, esp }
    CHECK(result == 0x12345678u);
    CHECK(spBefore == spAfter);
    CHECK(gPre == 1 && gPost == 1);
}
#else
TEST(pe_hook_abi_only_on_x86) { CHECK(true); }
#endif
