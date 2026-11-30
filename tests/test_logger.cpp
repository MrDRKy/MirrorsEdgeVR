#include <string>
#include "../core/logger.hpp"
#include "harness.hpp"
using namespace mevr;

namespace {
struct MemSink : LogSink {
    uint64_t size = 0; int rotations = 0; uint64_t max_seen = 0; std::string all;
    void Append(const std::string& l) override { size += l.size(); all += l; if (size > max_seen) max_seen = size; }
    uint64_t Size() override { return size; }
    void RotateToBackup() override { ++rotations; size = 0; }
};
}  // namespace

TEST(logger_format_has_level_time_message_and_newline) {
    auto s = FormatLine(LogLevel::Info, 1234, "hello");
    CHECK(s.find("INFO") != std::string::npos);
    CHECK(s.find("hello") != std::string::npos);
    CHECK(s.find("1.234") != std::string::npos);
    CHECK(!s.empty() && s.back() == '\n');
    CHECK(FormatLine(LogLevel::Error, 0, "x").find("ERROR") != std::string::npos);
    CHECK(FormatLine(LogLevel::Warn, 0, "x").find("WARN") != std::string::npos);
}
TEST(logger_multiline_message_stays_one_line) {
    auto s = FormatLine(LogLevel::Info, 5, "a\nb\r\nc");
    size_t nl = 0; for (char c : s) if (c == '\n') ++nl;
    CHECK(nl == 1);
}
TEST(logger_writes_to_sink) {
    MemSink sink; Logger lg(sink, 100000);
    lg.Write(LogLevel::Warn, 10, "problem");
    CHECK(sink.all.find("problem") != std::string::npos);
}
TEST(logger_rotates_and_bounds_size) {
    MemSink sink; Logger lg(sink, 300);
    for (int i = 0; i < 200; ++i) lg.Write(LogLevel::Info, i, "line number with some padding text");
    CHECK(sink.rotations >= 1);
    CHECK(sink.max_seen <= 300 + 80);   // не больше лимита плюс одна строка
}
