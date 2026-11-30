#pragma once
// Пункт 12 спеки: лог одной строкой на запись, с ротацией по размеру.
#include <cstdint>
#include <cstdio>
#include <string>
namespace mevr {
struct LogSink {
    virtual ~LogSink() = default;
    virtual void Append(const std::string& line) = 0;
    virtual uint64_t Size() = 0;
    virtual void RotateToBackup() = 0;  // текущий -> .1 (старый .1 удаляется), текущий пустой
};
enum class LogLevel { Info, Warn, Error };

inline std::string FormatLine(LogLevel lv, uint64_t t_ms, const std::string& msg) {
    const char* name = lv == LogLevel::Error ? "ERROR" : lv == LogLevel::Warn ? "WARN" : "INFO";
    char head[48];
    std::snprintf(head, sizeof head, "[%6llu.%03llu] %-5s ", (unsigned long long)(t_ms / 1000), (unsigned long long)(t_ms % 1000), name);
    std::string s = head;
    for (char c : msg) s += (c == '\n' || c == '\r') ? ' ' : c;
    s += '\n';
    return s;
}
class Logger {
public:
    Logger(LogSink& s, uint64_t max_bytes) : sink_(s), max_(max_bytes) {}
    void Write(LogLevel lv, uint64_t t_ms, const std::string& msg) {
        std::string line = FormatLine(lv, t_ms, msg);
        if (sink_.Size() + line.size() > max_) sink_.RotateToBackup();
        sink_.Append(line);
    }
private:
    LogSink& sink_;
    uint64_t max_;
};
}  // namespace mevr
