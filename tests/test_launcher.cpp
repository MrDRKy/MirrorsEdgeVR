#include <string>
#include <vector>
#include "../core/launcher_logic.hpp"
#include "harness.hpp"
using namespace mevr;

namespace {
struct Fake : LauncherEnv {
    uint64_t now = 0;
    uint64_t runtime_after = 0;     // рантайм появляется через столько мс (~0 = сразу; UINT64_MAX = никогда)
    bool host_start_ok = true;
    uint64_t host_ready_after = 300;  // от запуска хоста; UINT64_MAX = никогда
    bool game_start_ok = true;
    uint64_t game_lives_ms = 1000;
    uint64_t host_dies_at = UINT64_MAX;  // абсолютное время
    std::vector<std::string> log;
    uint64_t host_started = 0, game_started = 0;
    bool host_on = false, game_on = false;
    bool RuntimeAvailable() override { log.push_back("runtime"); return now >= runtime_after; }
    bool StartHost() override { log.push_back("start_host"); if (!host_start_ok) return false; host_on = true; host_started = now; return true; }
    bool HostReady() override { return host_on && host_ready_after != UINT64_MAX && now - host_started >= host_ready_after; }
    bool HostRunning() override { return host_on && now < host_dies_at; }
    bool StartGame() override { log.push_back("start_game"); if (!game_start_ok) return false; game_on = true; game_started = now; return true; }
    bool GameRunning() override { return game_on && now - game_started < game_lives_ms; }
    void StopHost() override { log.push_back("stop_host"); host_on = false; }
    void StopGame() override { log.push_back("stop_game"); game_on = false; }
    uint64_t NowMs() override { return now; }
    void SleepMs(uint32_t ms) override { now += ms; }
    int Count(const char* s) const { int n = 0; for (auto& l : log) if (l == s) ++n; return n; }
    int Index(const char* s) const { for (size_t i = 0; i < log.size(); ++i) if (log[i] == s) return (int)i; return -1; }
};
}  // namespace

TEST(launcher_happy_path_order_and_cleanup) {
    Fake f;
    auto r = RunLauncher(f);
    CHECK(r.result == LaunchResult::Ok);
    CHECK(f.Index("start_host") >= 0 && f.Index("start_game") > f.Index("start_host"));
    CHECK(f.game_started >= f.host_started + 300);          // игра стартует после готовности хоста
    CHECK(f.Count("stop_host") == 1);
}
TEST(launcher_no_runtime_fails_fast_with_link_hint) {
    Fake f; f.runtime_after = UINT64_MAX;
    auto r = RunLauncher(f);
    CHECK(r.result == LaunchResult::NoRuntime);
    CHECK(f.now <= 5200);
    CHECK(f.Count("start_host") == 0 && f.Count("start_game") == 0);
    CHECK(r.message.find("Link") != std::string::npos);
}
TEST(launcher_waits_for_late_runtime) {
    Fake f; f.runtime_after = 2000;
    auto r = RunLauncher(f);
    CHECK(r.result == LaunchResult::Ok);
    CHECK(f.host_started >= 2000);
}
TEST(launcher_host_start_failure_never_starts_game) {
    Fake f; f.host_start_ok = false;
    auto r = RunLauncher(f);
    CHECK(r.result == LaunchResult::HostStartFailed);
    CHECK(f.Count("start_game") == 0);
}
TEST(launcher_host_never_ready_times_out_and_cleans_up) {
    Fake f; f.host_ready_after = UINT64_MAX;
    auto r = RunLauncher(f);
    CHECK(r.result == LaunchResult::HostNotReady);
    CHECK(f.now <= 15500);
    CHECK(f.Count("start_game") == 0);
    CHECK(f.Count("stop_host") == 1);
}
TEST(launcher_game_start_failure_stops_host) {
    Fake f; f.game_start_ok = false;
    auto r = RunLauncher(f);
    CHECK(r.result == LaunchResult::GameStartFailed);
    CHECK(f.Count("stop_host") == 1);
}
TEST(launcher_host_death_stops_game_and_host) {
    Fake f; f.game_lives_ms = 60000; f.host_dies_at = 5000;
    auto r = RunLauncher(f);
    CHECK(r.result == LaunchResult::HostDied);
    CHECK(f.Count("stop_game") == 1);
    CHECK(f.Count("stop_host") == 1);
    CHECK(f.now < 7000);
}
