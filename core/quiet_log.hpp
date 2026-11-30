#pragma once
// Тихий режим (MEVR_QUIET=1, запуск со спектатором): диагностические записи игровых модулей (MevrGameLog) не пишутся, кроме разрешённых.
#include <cstring>
namespace mevr {
inline bool QuietLogAllowed(const char* fmt) { return fmt && std::strncmp(fmt, "[spectator]", 11) == 0; }
}  // namespace mevr
