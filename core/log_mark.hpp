#pragma once
// Метка времени в лог от контроллера (MEVR_MARK=1): оба стика нажаты и удержаны, один раз на нажатие.
// Нужна, чтобы привязать жалобу («тут рывок») к строкам лога: иначе эпизод в логе не найти.
namespace mevr {

struct LogMark {
    double held = 0.0;
    bool fired = false;
    int n = 0;
    // true в тот тик, когда удержание дошло до holdSec. Отпускание сбрасывает накопление.
    bool Update(bool bothPressed, double dt, double holdSec = 0.3) {
        if (!bothPressed) { held = 0.0; fired = false; return false; }
        if (!(dt > 0.0)) return false;
        held += dt;
        if (fired || held < holdSec) return false;
        fired = true; ++n;
        return true;
    }
};

}  // namespace mevr
