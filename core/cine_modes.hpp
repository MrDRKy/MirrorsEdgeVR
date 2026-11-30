#pragma once

#include <map>
#include <sstream>
#include <string>
#include <string_view>

namespace mevr {
enum CineMode : int { CineInstalled = 0, CineComfort = 1, CineFree = 2 };

inline std::string CineModeKey(std::string_view input) {
    if (input.empty() || input.size() > 160) return {};
    std::string key;
    for (char c : input) {
        if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
        if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '.' || c == '-'))
            return {};
        key += c;
    }
    return key;
}

using CineModes = std::map<std::string, CineMode>;

inline void ReadCineModes(const std::string& text, CineModes& modes) {
    std::istringstream input(text);
    for (std::string line; std::getline(input, line);) {
        const auto comment = line.find_first_of("#;");
        if (comment != std::string::npos) line.resize(comment);
        const auto divider = line.find('=');
        if (divider == std::string::npos) continue;
        auto trim = [](std::string_view s) {
            const auto first = s.find_first_not_of(" \r\t");
            return first == s.npos ? std::string_view{} : s.substr(first, s.find_last_not_of(" \r\t") - first + 1);
        };
        const auto name = trim(std::string_view(line).substr(0, divider));
        const auto value = trim(std::string_view(line).substr(divider + 1));
        if (name.substr(0, 6) != "scene." || (value != "1" && value != "2")) continue;
        const auto key = CineModeKey(name.substr(6));
        if (!key.empty()) modes[key] = value == "1" ? CineComfort : CineFree;
    }
}

inline bool RopeburnFreeLook(bool inState, int ignoreMove) {
    return inState && ignoreMove == 0;
}

inline CineMode ResolveCineMode(int configured, CineMode scene, bool tutorial, bool freeWindow) {
    if (freeWindow || configured == CineFree || configured == 3) return CineFree;
    if (configured == CineComfort) return CineComfort;
    if (scene != CineInstalled) return scene;
    return tutorial ? CineFree : CineComfort;
}
}
