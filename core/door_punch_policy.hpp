#pragma once
// Политика «двери только руками» (тест с откатом, 21.11): файл %LOCALAPPDATA%\MeVR\doorkick.off
// включает режим punchOnly — автопинок ногой запрещён, дверь открывают удар кулаком (Punch),
// толчок двумя руками (Push) и рам (Ram). Без файла — legacy: автопинок разрешён.
// Спека: docs/specs/ME_GLASS_CONTACT_BREAK_2026_11_21.md
#include <cstdint>
namespace mevr {

enum class DoorOpenSource : uint8_t { None, AutoKick, Punch, Push, Ram };

struct DoorPolicyIn {
    bool punchOnly = false;      // doorkick.off присутствует
    bool targetIsGlass = false;  // стеклом ведёт glass_break, политика двери мимо
    DoorOpenSource source = DoorOpenSource::None;
};

struct DoorPolicyOut {
    bool kickAllowed = false;  // автопинок ногой разрешён
    bool openAllowed = false;  // событие открывает дверь (TakeDamage Barge 100)
};

inline DoorPolicyOut DoorPunchPolicy(const DoorPolicyIn& in) {
    DoorPolicyOut o;
    o.kickAllowed = !in.punchOnly;
    if (in.targetIsGlass) return o;                       // стекло — не дверь
    switch (in.source) {
        case DoorOpenSource::AutoKick: o.openAllowed = o.kickAllowed; break;
        case DoorOpenSource::Punch:
        case DoorOpenSource::Push:
        case DoorOpenSource::Ram:      o.openAllowed = true; break;
        case DoorOpenSource::None:     break;
    }
    return o;
}

} // namespace mevr
