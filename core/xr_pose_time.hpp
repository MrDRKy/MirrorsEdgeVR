#pragma once
// 08.12 (3): время, на которое хост запрашивает позы головы/рук у OpenXR (только значения, без Windows/XR — tests/test_core_boundary.cpp).
// Сессия 13:10 (CSV): после выхода из паузы runtime стал предсказывать время показа на ~0.8 с вперёд вместо ~0.05 с и держал так
// до конца — позы, запрошенные на это время, экстраполированы почти на секунду («всё начало жёстко лагать» при 72 к/с).
// Если предсказание дальше maxLead от текущего времени XR — позы берём на now+fallbackLead; кадр сдаётся на время runtime как раньше.
// Неизвестное «сейчас» (now<=0, нет расширения XR_KHR_win32_convert_performance_counter_time) — время runtime без изменений.
#include <cstdint>

namespace mevr {
struct XrPoseTimePick { int64_t time = 0; int64_t leadNs = 0; bool clamped = false; };
inline XrPoseTimePick PickXrPoseTime(int64_t predicted, int64_t now, int64_t maxLeadNs = 150000000, int64_t fallbackLeadNs = 50000000) {
    XrPoseTimePick r; r.time = predicted;
    if (now <= 0 || predicted <= 0) return r;
    r.leadNs = predicted - now;
    if (r.leadNs > maxLeadNs) { r.time = now + fallbackLeadNs; r.clamped = true; }
    return r;
}
}  // namespace mevr
