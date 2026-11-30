#pragma once
// Пункт 1 спеки: mevr.ini (ключ=значение, ; и # — комментарии).
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <string>
#include <string_view>
#include <vector>
namespace mevr {
struct Config {
    bool snap_turn = false;
    float snap_angle_deg = 30.f;
    float smooth_turn_deg_s = 120.f;
    float stick_deadzone = 0.15f;
    int fps_cap = 72;
    bool body_follow = true;
    bool cutscene_translate_follow = true;
    float render_scale = 1.0f;
    float uu_per_meter = 100.f;
    int log_max_kb = 1024;
    bool move_relative_to_head = true;
};
struct ConfigResult {
    Config cfg;
    std::vector<std::string> warnings;
};

namespace cfg_detail {
inline std::string_view Trim(std::string_view s) {
    while (!s.empty() && (s.front() == ' ' || s.front() == '\t' || s.front() == '\r' || s.front() == '\0')) s.remove_prefix(1);
    while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r' || s.back() == '\0')) s.remove_suffix(1);
    return s;
}
inline std::string Lower(std::string_view s) {
    std::string r(s);
    for (auto& c : r) c = (char)std::tolower((unsigned char)c);
    return r;
}
inline bool ParseBool(std::string_view v, bool* out) {
    std::string l = Lower(v);
    if (l == "1" || l == "true" || l == "on" || l == "yes") { *out = true; return true; }
    if (l == "0" || l == "false" || l == "off" || l == "no") { *out = false; return true; }
    return false;
}
inline bool ParseFloat(std::string_view v, float* out) {
    std::string s(v);
    if (s.empty()) return false;
    char* end = nullptr;
    double d = std::strtod(s.c_str(), &end);
    if (end != s.c_str() + s.size() || !std::isfinite(d)) return false;
    *out = (float)d;
    return true;
}
inline bool ParseInt(std::string_view v, int* out) {
    std::string s(v);
    if (s.empty()) return false;
    char* end = nullptr;
    long d = std::strtol(s.c_str(), &end, 10);
    if (end != s.c_str() + s.size()) return false;
    *out = (int)std::clamp<long>(d, -2000000000L, 2000000000L);
    return true;
}
}  // namespace cfg_detail

inline ConfigResult ParseConfig(std::string_view text) {
    using namespace cfg_detail;
    ConfigResult r;
    constexpr size_t kMaxWarnings = 50;
    auto warn = [&](std::string m) { if (r.warnings.size() < kMaxWarnings) r.warnings.push_back(std::move(m)); };
    auto fl = [&](const std::string& key, std::string_view v, float* dst, float lo, float hi) {
        float x;
        if (!ParseFloat(v, &x)) { warn(key + ": invalid value '" + std::string(v.substr(0, 40)) + "', default kept"); return; }
        if (x < lo || x > hi) { warn(key + ": out of range, clamped to [" + std::to_string(lo) + ", " + std::to_string(hi) + "]"); x = std::clamp(x, lo, hi); }
        *dst = x;
    };
    auto in = [&](const std::string& key, std::string_view v, int* dst, int lo, int hi) {
        int x;
        if (!ParseInt(v, &x)) { warn(key + ": invalid value '" + std::string(v.substr(0, 40)) + "', default kept"); return; }
        if (x < lo || x > hi) { warn(key + ": out of range, clamped to [" + std::to_string(lo) + ", " + std::to_string(hi) + "]"); x = std::clamp(x, lo, hi); }
        *dst = x;
    };
    auto bo = [&](const std::string& key, std::string_view v, bool* dst) {
        bool x;
        if (!ParseBool(v, &x)) { warn(key + ": invalid boolean '" + std::string(v.substr(0, 40)) + "', default kept"); return; }
        *dst = x;
    };
    size_t pos = 0;
    while (pos <= text.size()) {
        size_t nl = text.find('\n', pos);
        std::string_view line = Trim(text.substr(pos, nl == std::string_view::npos ? std::string_view::npos : nl - pos));
        pos = (nl == std::string_view::npos) ? text.size() + 1 : nl + 1;
        if (line.empty() || line[0] == ';' || line[0] == '#') continue;
        size_t eq = line.find('=');
        if (eq == std::string_view::npos) { warn("line without '=': ignored"); continue; }
        std::string key = Lower(Trim(line.substr(0, eq)));
        std::string_view val = Trim(line.substr(eq + 1));
        Config& c = r.cfg;
        if (key == "snap_turn") bo(key, val, &c.snap_turn);
        else if (key == "snap_angle_deg") fl(key, val, &c.snap_angle_deg, 5.f, 90.f);
        else if (key == "smooth_turn_deg_s") fl(key, val, &c.smooth_turn_deg_s, 10.f, 360.f);
        else if (key == "stick_deadzone") fl(key, val, &c.stick_deadzone, 0.f, 0.9f);
        else if (key == "fps_cap") in(key, val, &c.fps_cap, 30, 144);
        else if (key == "body_follow") bo(key, val, &c.body_follow);
        else if (key == "cutscene_translate_follow") bo(key, val, &c.cutscene_translate_follow);
        else if (key == "render_scale") fl(key, val, &c.render_scale, 0.5f, 2.f);
        else if (key == "uu_per_meter") fl(key, val, &c.uu_per_meter, 10.f, 500.f);
        else if (key == "log_max_kb") in(key, val, &c.log_max_kb, 64, 65536);
        else if (key == "move_relative_to_head") bo(key, val, &c.move_relative_to_head);
        else warn("unknown key '" + key.substr(0, 40) + "'");
    }
    return r;
}
}  // namespace mevr
