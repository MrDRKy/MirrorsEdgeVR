#pragma once
#include <string>
#include <vector>
#include "../core/shm_protocol.hpp"
namespace mevr {
// The host publishes views only once tracking is active. Reject idle/stale maps.
inline bool LauncherViewsReady(ReadStatus status, const ViewsPayload& v) {
    return status == ReadStatus::Ok && v.session_state >= 3 && v.session_state <= 5 &&
        (v.flags & 1u) && v.rec_width != 0 && v.rec_height != 0 && v.frame_id != 0;
}
inline std::wstring QuoteWindowsArg(const std::wstring& s) {
    std::wstring out = L"\""; size_t slashes = 0;
    for (wchar_t c : s) {
        if (c == L'\\') { ++slashes; continue; }
        if (c == L'\"') out.append(slashes * 2 + 1, L'\\');
        else out.append(slashes, L'\\');
        slashes = 0; out += c;
    }
    out.append(slashes * 2, L'\\'); out += L'\"'; return out;
}
inline int LauncherGameExitCode(bool launched, uint32_t exit_code, bool launcher_ok) {
    return launcher_ok && launched ? static_cast<int>(exit_code) : 2;
}
inline std::wstring LauncherCommandLine(const std::wstring& exe, const std::vector<std::wstring>& args = {}) {
    std::wstring cmd = QuoteWindowsArg(exe);
    for (const auto& arg : args) cmd += L" " + QuoteWindowsArg(arg);
    return cmd;
}
inline std::vector<std::wstring> LauncherHostArgs(bool vpad_enabled = true) {
    return vpad_enabled ? std::vector<std::wstring>{L"--vpad"} : std::vector<std::wstring>{};
}
} // namespace mevr
