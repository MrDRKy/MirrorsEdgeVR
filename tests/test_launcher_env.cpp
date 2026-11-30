#include "harness.hpp"
#include "../launcher/launcher_env.hpp"
#include "../core/launcher_logic.hpp"
#include <vector>
namespace {
struct NightEnv : mevr::LauncherEnv {
    uint64_t time = 0; bool runtime = true, old_host = false, host = false, game = false;
    bool start_game_ok = true; uint64_t host_dies = 99999, game_dies = 700;
    std::vector<int> events;
    bool RuntimeAvailable() override { return runtime; }
    bool StartHost() override { events.push_back(1); if (old_host) return false; return host = true; }
    bool HostReady() override { return HostRunning() && time >= 200; }
    bool HostRunning() override { return host && time < host_dies; }
    bool StartGame() override { events.push_back(2); return game = start_game_ok; }
    bool GameRunning() override { return game && time < game_dies; }
    void StopHost() override { events.push_back(3); host = false; }
    void StopGame() override { events.push_back(4); game = false; }
    uint64_t NowMs() override { return time; }
    void SleepMs(uint32_t ms) override { time += ms; }
};
}
TEST(launcher_env_readiness_rejects_idle_stale_missing_size) {
    mevr::ViewsPayload v{}; v.session_state = 5; v.frame_id = 1; v.flags = 1; v.rec_width = 2000; v.rec_height = 2000;
    CHECK(mevr::LauncherViewsReady(mevr::ReadStatus::Ok, v));
    CHECK(!mevr::LauncherViewsReady(mevr::ReadStatus::Stale, v));
    v.session_state = 1; CHECK(!mevr::LauncherViewsReady(mevr::ReadStatus::Ok, v));
    v.session_state = 5; v.rec_width = 0; CHECK(!mevr::LauncherViewsReady(mevr::ReadStatus::Ok, v));
}
TEST(launcher_env_start_order_and_game_crash_cleanup) {
    NightEnv e; auto o = mevr::RunLauncher(e);
    CHECK(o.result == mevr::LaunchResult::Ok); CHECK(e.events == std::vector<int>({1,2,3}));
    CHECK(mevr::LauncherGameExitCode(true, 0xc0000005, true) != 0);
}
TEST(launcher_env_old_host_not_killed) {
    NightEnv e; e.old_host = true; auto o = mevr::RunLauncher(e);
    CHECK(o.result == mevr::LaunchResult::HostStartFailed); CHECK(e.old_host); CHECK(e.events == std::vector<int>({1}));
}
TEST(launcher_env_no_link_and_early_host_crash) {
    NightEnv e; e.runtime = false; CHECK(mevr::RunLauncher(e).result == mevr::LaunchResult::NoRuntime); CHECK(e.events.empty());
    NightEnv d; d.host_dies = 100; CHECK(mevr::RunLauncher(d).result == mevr::LaunchResult::HostNotReady); CHECK(d.events == std::vector<int>({1,3}));
}
TEST(launcher_env_host_crash_stops_only_owned_children) {
    NightEnv e; e.host_dies = 400;
    CHECK(mevr::RunLauncher(e).result == mevr::LaunchResult::HostDied); CHECK(e.events == std::vector<int>({1,2,4,3}));
}
TEST(launcher_env_command_line_quoting) {
    CHECK(mevr::QuoteWindowsArg(L"C:\\a b\\") == L"\"C:\\a b\\\\\"");
    CHECK(mevr::QuoteWindowsArg(L"a\"b") == L"\"a\\\"b\"");
}
TEST(launcher_env_enables_host_input_without_game_arguments) {
    auto args = mevr::LauncherHostArgs();
    CHECK(args == std::vector<std::wstring>({L"--vpad"}));
    CHECK(mevr::LauncherHostArgs(false).empty());
    CHECK(mevr::LauncherCommandLine(L"C:\\a b\\host.exe", args) == L"\"C:\\a b\\host.exe\" \"--vpad\"");
    CHECK(mevr::LauncherCommandLine(L"C:\\a b\\game.exe") == L"\"C:\\a b\\game.exe\"");
}
