#pragma once
// Признак скриптовой камеры (катсцена/интро): FOV сцены заметно отличается от геймплейного (измерено: hfx/hfy 1.43/2.54 против 1.00/1.78).
// Дебаунс в кадрах, чтобы одиночный выброс не переключал режим. Гипотеза, подтверждена на интро-пролёте, не на всех катсценах.
#include <cmath>
#include <cstdint>
namespace mevr {
struct ScriptedDetector {
    float base_fx = 1.0f, tol = 0.08f; int debounce = 5;
    bool scripted = false; int streak = 0;
    // fx — горизонтальный масштаб проекции сцены (cam.fx); возвращает true, если режим сменился
    bool Update(float fx) {
        const bool want = std::isfinite(fx) && std::fabs(fx - base_fx) > tol;
        if (want == scripted) { streak = 0; return false; }
        if (++streak < debounce) return false;
        streak = 0; scripted = want; return true;
    }
    void Reset() { scripted = false; streak = 0; }
};
// Что игра на самом деле делает с управлением (читает игровой поток раз в тик).
struct GameControl {
    bool known = false;          // замер есть
    uint8_t ignoreMove = 0;      // PlayerController.bIgnoreMoveInput (счётчик)
    bool viewTargetPawn = false; // камера игрока смотрит из пешки
    int cinematic = -1;          // bCinematicMode: -1 не прочитан, 0/1
    bool nativeMove = false;     // MOVE_Cutscene / MOVE_Interact
    bool menu = false;           // главное меню
};
inline bool GameControlIntact(const GameControl& g) {
    return g.known && !g.menu && g.ignoreMove == 0 && g.viewTargetPawn && g.cinematic != 1 && !g.nativeMove;
}
// FOV-признак катсцены с поправкой на факт: если игра не отключала ввод и камера на пешке, смена FOV — эффект (подбор сумки, 15.11),
// а не катсцена. Замер старше maxAgeMs не доверяем — остаётся FOV-признак.
inline bool EffectiveFovScripted(bool fovScripted, const GameControl& g, uint64_t ageMs, uint64_t maxAgeMs = 300) {
    return fovScripted && !(ageMs <= maxAgeMs && GameControlIntact(g));
}
// Раз упаковка факта из game/menu_state.hpp (тот же порядок битов, что читает stereo.hpp на рендере).
inline GameControl GameControlFromPacked(uint32_t gc) {
    GameControl g;
    g.known = (gc & 1u) != 0;
    g.ignoreMove = uint8_t((gc >> 1) & 0xFFu);
    g.viewTargetPawn = (gc & (1u << 9)) != 0;
    const uint32_t cn = (gc >> 10) & 3u;
    g.cinematic = cn == 2 ? 1 : (cn == 1 ? 0 : -1);
    g.nativeMove = (gc & (1u << 12)) != 0;
    g.menu = (gc & (1u << 13)) != 0;
    return g;
}
// Край перехвата/отдачи управления (T-DB19AD4B): тег разделяет ФАКТ потери управления (bIgnoreMoveInput,
// камера не на пешке, кинорежим, cineanchor, nativeMove) и ПОЧТУ геймплея. mailNoGameplay = признак почты
// (m.gameplay=0): объединяет FOV-признак, отсутствие стерео и свежесть C0 — это НЕ доказанный FOV-детектор.
// Протухший замер факта — это тоже НЕ потеря управления: отдельный тег. Только классификация для журнала.
inline const char* ControlEdgeTag(bool mailNoGameplay, const GameControl& g, uint64_t ageMs, bool cineNow, bool nativeMove, uint64_t maxAgeMs = 300) {
    if (!g.known) return "нет-замера";   // PublishGameControl ещё не публиковал
    if (!(ageMs <= maxAgeMs)) return "протух-замер";   // игровой поток не публикует; это ещё не потеря управления
    const bool fact = cineNow || nativeMove || !GameControlIntact(g);
    if (fact && mailNoGameplay) return "факт+почта";
    if (fact) return "факт";
    return mailNoGameplay ? "почта-без-факта" : "нет";
}
}  // namespace mevr
