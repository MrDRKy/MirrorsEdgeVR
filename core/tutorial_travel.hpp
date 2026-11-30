#pragma once

namespace mevr {

// This opt-in is intentionally a single, fixed destination; callers cannot provide console text.
inline constexpr wchar_t kTutorialTravelCommand[] = L"open Tutorial_p?game=TdGame.TdSPTutorialGame";

enum class TutorialTravelRequest { Ignore, Attempt };

inline TutorialTravelRequest ConsumeTutorialTravelRequest(bool requestPresent, bool& used) {
    if (!requestPresent || used) return TutorialTravelRequest::Ignore;
    used = true;
    return TutorialTravelRequest::Attempt;
}

}  // namespace mevr
