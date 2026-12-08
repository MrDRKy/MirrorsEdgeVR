#pragma once
// Пропуск катсцены удержанием любого курка (07.12, слова пользователя: «на зажатие любого курка, и надпись должна быть та же»).
// Штатно ME пропускает in-engine катсцену командой SkipCutscene: на геймпаде это Back (XboxTypeS_Back -> GBA_InGameMenu ->
// "OnRelease SkipCutscene | OnRelease OpenIngameMenu"), на клавиатуре Space/TAB. Сама игра решает, можно ли пропустить
// (TdPlayerController.IsCutsceneSkippable / bDisableSkipCutscenes) — ядро только выдаёт один импульс кнопки на удержание.
// Чистое ядро: без платформы; владелец (хост) подаёт признак катсцены, курки [0..1] и dt, по Pulse() держит кнопку нажатой.
#include <algorithm>
#include <cmath>
namespace mevr {
struct CineSkipConfig {
    float hold_s = 0.8f;    // сколько держать курок; <=0 — пропуск выключен
    float pulse_s = 0.15f;  // длительность нажатия Back (игре нужен фронт нажатия и отпускания: OnRelease)
    float press = 0.6f;     // курок нажат выше этого
    float release = 0.3f;   // и отпущен ниже этого (гистерезис)
};
class CineSkipHold {
public:
    explicit CineSkipHold(CineSkipConfig c = {}) : c_(c) {}
    void SetHold(float s) { c_.hold_s = std::isfinite(s) ? s : 0.f; }
    const CineSkipConfig& config() const { return c_; }
    // Возвращает true, пока надо держать кнопку пропуска нажатой. fired() — счётчик выданных импульсов.
    bool Step(bool cutscene, float trigL, float trigR, float dt) {
        if (!std::isfinite(dt) || dt < 0.f) dt = 0.f;
        dt = std::min(dt, 0.1f);   // рывок кадра не досчитывает удержание за один шаг
        const float t = std::max(Clean(trigL), Clean(trigR));
        down_ = down_ ? t > c_.release : t > c_.press;
        if (pulse_ > 0.f) pulse_ = std::max(0.f, pulse_ - dt);   // начатый импульс доводим до отпускания даже после конца сцены
        if (!cutscene || !(c_.hold_s > 0.f)) {
            held_ = 0.f; used_ = false;
            armed_ = !down_;   // курок, зажатый до начала катсцены (удар/подкат), сначала надо отпустить
            inCine_ = false;
            return pulse_ > 0.f;
        }
        if (!inCine_) { inCine_ = true; armed_ = !down_; held_ = 0.f; used_ = false; }
        if (!down_) { held_ = 0.f; used_ = false; armed_ = true; return pulse_ > 0.f; }
        if (armed_ && !used_) {
            held_ += dt;
            if (held_ >= c_.hold_s) { used_ = true; pulse_ = std::max(c_.pulse_s, 1e-3f); ++fired_; }
        }
        return pulse_ > 0.f;
    }
    float progress() const { return (c_.hold_s > 0.f && armed_ && !used_) ? std::min(1.f, held_ / c_.hold_s) : 0.f; }
    unsigned fired() const { return fired_; }
    void Reset() { held_ = pulse_ = 0.f; down_ = used_ = inCine_ = false; armed_ = true; }
private:
    static float Clean(float x) { return std::isfinite(x) ? std::clamp(x, 0.f, 1.f) : 0.f; }
    CineSkipConfig c_; float held_ = 0.f, pulse_ = 0.f; bool down_ = false, armed_ = true, used_ = false, inCine_ = false; unsigned fired_ = 0;
};
} // namespace mevr
