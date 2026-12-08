#pragma once
// Стрелка «куда бежать» на правую B (07.12, docs/NAV_ARROW_2026_12_07.md). Игровая часть.
// Хост шлёт физическую B отдельным битом 4096 (mevr::btn::PhysB) в ViewsPayload.buttons; stereo.hpp кладёт его в g_navBtn.
// Игровой поток (DriveService::Tick): пока B зажата и 2.5 с после — раз в 100 мс читает WorldInfo.Game.ActiveLookAtPoints
// (тот же список, что у штатного TdGameInfo.GetLookAtPoint) и публикует ближайшую к игроку точку рендеру (seqlock, как
// лазер снайперки). Рендер (frame_out DrawSniperLaserEye) рисует плоскую красную стрелку на уровне груди в каждом глазу.
// Нет точки при нажатии — короткий слабый импульс правой руке (аналог штатного звука A_HUD.Look_At.Negative).
// Выкл.: params_live «nav.arrowOnB = 0» (тогда B — снова подкат, хост сам перестаёт гасить бит 2).
// Не показывается: катсцена (PlayerController.bCinematicMode), карта меню; рендер дополнительно гасит в меню/катсцене/затемнении.
#include <atomic>
#include <cstdint>
#include <vector>
#include "engine.hpp"
#include "menu_state.hpp"
#include "haptic_out.hpp"
#include "../core/nav_arrow.hpp"
void MevrGameLog(const char* fmt, ...);

namespace mevr_game {

inline std::atomic<bool> g_navBtn{false};                 // физическая правая B (из views, рендер-поток пишет, игровой читает)
inline std::atomic<unsigned long long> g_navBtnMs{0};     // когда обновлён g_navBtn (свежесть: хост может молчать)
inline std::atomic<bool> g_navArrowOnB{true};             // params_live nav.arrowOnB (DriveService::PollLiveParams)

struct NavArrowView { bool on = false; float alpha = 0.f; float target[3] = {}; unsigned long long stampMs = 0; };

// Публикация из игрового потока в рендер: seqlock (seq нечётный = идёт запись), как SniperLaserPub.
struct NavArrowPub {
    std::atomic<uint32_t> seq{0};
    std::atomic<bool> on{false};
    std::atomic<float> alpha{0.f}, tx{0.f}, ty{0.f}, tz{0.f};
    std::atomic<unsigned long long> stamp{0};
    void Publish(bool on, float alpha, const float t[3], unsigned long long nowMs) {
        const uint32_t v = seq.load(std::memory_order_relaxed);
        seq.store(v + 1, std::memory_order_relaxed);
        this->on.store(on, std::memory_order_relaxed);
        this->alpha.store(alpha, std::memory_order_relaxed);
        tx.store(t[0], std::memory_order_relaxed); ty.store(t[1], std::memory_order_relaxed); tz.store(t[2], std::memory_order_relaxed);
        stamp.store(nowMs, std::memory_order_relaxed);
        seq.store(v + 2, std::memory_order_release);
    }
    // Рендер-поток: false — выключена/не успел прочитать/публикация старше 300 мс (игровой поток перестал тикать).
    bool Read(NavArrowView& out, unsigned long long nowMs) const {
        for (int t = 0; t < 4; ++t) {
            const uint32_t v1 = seq.load(std::memory_order_acquire);
            if (v1 & 1u) continue;
            out.on = on.load(std::memory_order_relaxed);
            out.alpha = alpha.load(std::memory_order_relaxed);
            out.target[0] = tx.load(std::memory_order_relaxed); out.target[1] = ty.load(std::memory_order_relaxed); out.target[2] = tz.load(std::memory_order_relaxed);
            out.stampMs = stamp.load(std::memory_order_relaxed);
            std::atomic_thread_fence(std::memory_order_acquire);
            if (v1 == seq.load(std::memory_order_relaxed)) return out.on && out.alpha > 0.004f && nowMs - out.stampMs < 300;
        }
        return false;
    }
};
inline NavArrowPub g_navArrow;

class NavArrowTick {
public:
    // Игровой поток, каждый тик. blocked — карта меню/иное, где стрелка не нужна. Позиция пешки читается только пока стрелка нужна.
    void Tick(EngineLink& eng, uint32_t pawn, bool blocked) {
        const unsigned long long now = GetTickCount64();
        float plBuf[3]; const float* playerLoc = nullptr;
        if (pawn && (g_navBtn.load() || timer_.wanted()) && eng.locOffset() >= 0 && eng.mem().Read(pawn + eng.locOffset(), plBuf, 12)) playerLoc = plBuf;
        const float dt = last_ ? float(now - last_) / 1000.f : 0.f; last_ = now;
        const bool fresh = now - g_navBtnMs.load() < 250;
        bool held = g_navArrowOnB.load() && fresh && g_navBtn.load() && pawn && playerLoc && !blocked;
        if (held || timer_.wanted()) {   // катсцену проверяем только когда стрелка нужна: BoolLoc ищет свойство по имени
            if (now - cineMs_ >= 100) { cineMs_ = now; cine_ = Cinematic(eng); }
            if (cine_) held = false;
        }
        if (held && !timer_.wanted()) { scanMs_ = 0; have_ = false; }   // новое нажатие после окна — свежая цель
        if (pawn && playerLoc && !cine_ && (held || timer_.wanted()) && now - scanMs_ >= 100) {
            scanMs_ = now;
            int n = 0;
            have_ = Scan(eng, pawn, playerLoc, target_, &n);
            if (held && !wasHeld_ && logs_ < 20) {
                ++logs_;
                if (have_) { const float dx = target_[0] - playerLoc[0], dy = target_[1] - playerLoc[1], dz = target_[2] - playerLoc[2];
                    MevrGameLog("[nav-arrow] B: точек=%d цель=(%.0f,%.0f,%.0f) до неё %.1f м", n, target_[0], target_[1], target_[2], std::sqrt(dx * dx + dy * dy + dz * dz) / 100.f); }
                else MevrGameLog("[nav-arrow] B: точек=%d — цели нет (%s)", n, scanWhy_);
            }
        }
        if (cine_ || blocked || !pawn) { have_ = false; }
        timer_.Step(held, have_, dt);
        if (timer_.pressed && !have_) HapticOut::Fire(2u, 0.25f, 40.f);   // как Look_At.Negative: цели нет
        wasHeld_ = held;
        const bool on = have_ && timer_.alpha > 0.004f;
        if (on || lastOn_) g_navArrow.Publish(on, timer_.alpha, target_, now);
        lastOn_ = on;
    }

private:
    bool Cinematic(EngineLink& eng) {
        auto& rf = eng.refl(); const uint32_t ctl = eng.ctrl(); uint32_t ca = 0, cm = 0; uint8_t cb = 0;
        return ctl && rf.BoolLoc(ctl, rf.ClassOf(ctl), "bCinematicMode", &ca, &cm) && ca && eng.mem().Read(ca, &cb, 1) && (cb & cm);
    }
    // pawn.WorldInfo -> Game -> ActiveLookAtPoints (TArray {Data, Num, Max}) -> Location каждой точки; ближайшая к игроку.
    bool Scan(EngineLink& eng, uint32_t pawn, const float pl[3], float out[3], int* nOut) {
        auto& rf = eng.refl();
        const uint32_t pc = rf.ClassOf(pawn);
        if (pc != pawnCls_) { pawnCls_ = pc; oWorld_ = pc ? rf.PropOffset(pc, "WorldInfo") : -1; }
        uint32_t wi = 0, game = 0;
        if (oWorld_ < 0 || !rf.U32(pawn + oWorld_, &wi) || !wi) { scanWhy_ = "нет WorldInfo"; return false; }
        const uint32_t wc = rf.ClassOf(wi);
        if (wc != worldCls_) { worldCls_ = wc; oGame_ = wc ? rf.PropOffset(wc, "Game") : -1; }
        if (oGame_ < 0 || !rf.U32(wi + oGame_, &game) || !game) { scanWhy_ = "нет WorldInfo.Game"; return false; }
        const uint32_t gc = rf.ClassOf(game);
        if (gc != gameCls_) { gameCls_ = gc; oPts_ = gc ? rf.PropOffset(gc, "ActiveLookAtPoints") : -1;
            MevrGameLog("[nav-arrow] класс игры %s: ActiveLookAtPoints@%d", rf.ObjName(gc).c_str(), oPts_); }
        uint32_t data = 0, num = 0;
        if (oPts_ < 0 || !rf.U32(game + oPts_, &data) || !rf.U32(game + oPts_ + 4, &num)) { scanWhy_ = "нет ActiveLookAtPoints"; return false; }
        if (num > 512) num = 512;
        *nOut = int(num);
        if (!num || !data) { scanWhy_ = "список пуст"; return false; }
        const int lo = eng.locOffset();
        pts_.clear();
        for (uint32_t i = 0; i < num; ++i) {
            uint32_t p = 0; float q[3];
            if (!rf.U32(data + 4 * i, &p) || !p || lo < 0 || !eng.mem().Read(p + lo, q, 12)) continue;
            pts_.insert(pts_.end(), q, q + 3);
        }
        const int k = mevr::NavPickNearest(pl, pts_.data(), int(pts_.size() / 3));
        if (k < 0) { scanWhy_ = "все точки дальше 1 км или не читаются"; return false; }
        for (int j = 0; j < 3; ++j) out[j] = pts_[3 * k + j];
        return true;
    }
    mevr::NavArrowTimer timer_;
    std::vector<float> pts_;
    float target_[3] = {};
    bool have_ = false, wasHeld_ = false, lastOn_ = false, cine_ = false;
    unsigned long long last_ = 0, scanMs_ = 0, cineMs_ = 0;
    uint32_t pawnCls_ = 0, worldCls_ = 0, gameCls_ = 0;
    int oWorld_ = -1, oGame_ = -1, oPts_ = -1, logs_ = 0;
    const char* scanWhy_ = "";
};

}  // namespace mevr_game
