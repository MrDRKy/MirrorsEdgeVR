#pragma once
#include "../core/config.hpp"
#pragma execution_character_set("utf-8")
namespace mevr {
inline std::string ConfigWarningRussian(const std::string& w) {
    const size_t colon = w.find(':');
    const std::string key = colon == std::string::npos ? "" : w.substr(0, colon);
    if (w.find("unknown key") == 0) return "Неизвестный ключ: " + w.substr(12) + ". Строка проигнорирована.";
    if (w.find("out of range") != std::string::npos) return key + ": значение вне диапазона, ограничено: " + w.substr(w.find('['));
    if (w.find("invalid boolean") != std::string::npos) return key + ": ожидается true/false, on/off, yes/no или 1/0; сохранено предыдущее значение (по умолчанию, если ключ ещё не встречался).";
    if (w.find("invalid value") != std::string::npos) return key + ": некорректное число; сохранено предыдущее значение (по умолчанию, если ключ ещё не встречался).";
    return "Строка без знака '=' проигнорирована.";
}
} // namespace mevr
