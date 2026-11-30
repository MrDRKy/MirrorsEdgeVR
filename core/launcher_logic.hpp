#pragma once
// Пункт 4 спеки: логика лаунчера на абстрактном окружении (тестируется без процессов).
#include <cstdint>
#include <string>
namespace mevr {
struct LauncherEnv {
    virtual ~LauncherEnv() = default;
    virtual bool RuntimeAvailable() = 0;   // Link/OpenXR рантайм активен
    virtual bool StartHost() = 0;
    virtual bool HostReady() = 0;
    virtual bool HostRunning() = 0;
    virtual bool StartGame() = 0;
    virtual bool GameRunning() = 0;
    virtual void StopHost() = 0;
    virtual void StopGame() = 0;
    virtual uint64_t NowMs() = 0;
    virtual void SleepMs(uint32_t ms) = 0;
};
enum class LaunchResult { Ok, NoRuntime, HostStartFailed, HostNotReady, GameStartFailed, HostDied };
struct LaunchOutcome { LaunchResult result = LaunchResult::Ok; std::string message; };

inline LaunchOutcome RunLauncher(LauncherEnv& e, uint32_t runtime_timeout_ms = 5000, uint32_t host_ready_timeout_ms = 15000) {
    const uint64_t t0 = e.NowMs();
    while (!e.RuntimeAvailable()) {
        if (e.NowMs() - t0 >= runtime_timeout_ms)
            return {LaunchResult::NoRuntime, "OpenXR-рантайм не найден. Включите Meta Quest Link (Oculus) на ПК и подключите шлем, затем запустите снова."};
        e.SleepMs(100);
    }
    if (!e.StartHost()) return {LaunchResult::HostStartFailed, "Не удалось запустить mevr_host.exe."};
    const uint64_t t1 = e.NowMs();
    while (!e.HostReady()) {
        if (!e.HostRunning()) { e.StopHost(); return {LaunchResult::HostNotReady, "mevr_host.exe завершился до готовности (см. лог хоста)."}; }
        if (e.NowMs() - t1 >= host_ready_timeout_ms) { e.StopHost(); return {LaunchResult::HostNotReady, "mevr_host.exe не стал готов за отведённое время."}; }
        e.SleepMs(50);
    }
    if (!e.StartGame()) { e.StopHost(); return {LaunchResult::GameStartFailed, "Не удалось запустить игру."}; }
    while (e.GameRunning()) {
        if (!e.HostRunning()) { e.StopGame(); e.StopHost(); return {LaunchResult::HostDied, "mevr_host.exe неожиданно завершился; игра закрыта."}; }
        e.SleepMs(100);
    }
    e.StopHost();
    return {LaunchResult::Ok, "Игра завершена."};
}
}  // namespace mevr
