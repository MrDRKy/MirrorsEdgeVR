#pragma once
// P2 «режим тени»: Traversal считает по запросам ME-трассы в игровом потоке, ничего не пишет в игру.
// Включается MEVR_SHADOW=1. Каждые ~1 с в лог: сравнение родной позиции ног и пола, найденного Traversal через TraceWorld,
// стоимость тика (мкс) и число трасс на шаг. Критерий: |пол − ноги| < 2 см на земле, тик < 1 мс.
#include <windows.h>
#include <cmath>
#include <memory>
#include "engine.hpp"
#include "ue_trace.hpp"
#include "../src/shared/gestures/traversal.hpp"
void MevrGameLog(const char* fmt, ...);
namespace mevr_game {
class Shadow {
public:
    void Tick(EngineLink& eng, uint32_t pawn) {
        if (!pawn) return;
        if (!inited_) {
            static DWORD last = 0; const DWORD n = GetTickCount(); if (n - last < 1000) return; last = n;
            inited_ = tr_.Init(eng);
            MevrGameLog("[shadow] UeTrace init: %s", inited_ ? "ok" : "НЕТ");
            if (!inited_) return;
            world_ = std::make_unique<mevr::TraceWorld>(&tr_);
            trv_.useQuery(world_.get());
        }
        float loc[3], vel[3];
        if (!eng.refl().ReadBytes(pawn + eng.locOffset(), loc, 12) || !eng.ReadVelocity(pawn, vel)) return;
        LARGE_INTEGER a, b, f; QueryPerformanceFrequency(&f); QueryPerformanceCounter(&a);
        // UE (см, Z вверх) -> Traversal (м): (Y, Z, -X)/100; ноги = центр капсулы - 90 uu
        const double x = loc[1] / 100.0, z = -loc[0] / 100.0, feet = (loc[2] - 90.0) / 100.0;
        const double vx = vel[1] / 100.0, vy = vel[2] / 100.0, vz = -vel[0] / 100.0;
        const long q0 = world_->queries;
        // Теневое тело ведёт себя как кукла: скорость берём у игры, позицию считает Traversal по трассам ME; рассинхрон > 0.5 м
        // или посадка игры при несвободном режиме — телепорт к игре (состояние Traversal не обязано совпадать с состоянием игры).
        const bool nativeGround = std::fabs(vy) < 0.05;
        const double dxy = std::hypot(trv_.body.x - x, trv_.body.z - z), dy = trv_.baseY() - feet;
        if (!synced_ || dxy > 0.5 || std::fabs(dy) > 0.5 || (nativeGround && (trv_.mode() != trav::Traversal::Mode::Free || trv_.body.tucked))) {
            trv_.teleport(x, feet, z); trv_.syncFromGame(x, feet, z, vx, vy, vz, nativeGround); synced_ = true; ++resyncs_;
        }
        if (!trv_.ownsVelocity()) { trv_.body.vx = vx; trv_.body.vz = vz; }
        trav::Input in; in.dt = 1.0 / 72; in.head = {trv_.body.x, trv_.baseY() + 1.7, trv_.body.z}; in.fx = 0; in.fz = -1;
        in.hand[0].pos = {in.head.x - 0.25, trv_.baseY() + 1.2, in.head.z - 0.3}; in.hand[1].pos = {in.head.x + 0.25, trv_.baseY() + 1.2, in.head.z - 0.3};
        trv_.step(in);
        { const double ex = std::hypot(trv_.body.x - x, trv_.body.z - z); maxXz_ = ex > maxXz_ ? ex : maxXz_; const double ey = std::fabs(trv_.baseY() - feet); maxY_ = ey > maxY_ ? ey : maxY_; }
        const double floorY = world_->groundTop(x, z, 0.3, feet + 0.5);
        QueryPerformanceCounter(&b);
        const double us = (double)(b.QuadPart - a.QuadPart) * 1e6 / (double)f.QuadPart;
        sumUs_ += us; maxUs_ = us > maxUs_ ? us : maxUs_; ++n_; queries_ += world_->queries - q0;
        if (!diag_ && tr_.calls > 600) {   // однократная диагностика контакта с полом: свипы корпуса вниз при разных зазорах
            diag_ = true;
            for (double lift : {-0.01, -0.004, 0.0, 0.004, 0.01, 0.03}) {
                trav::Aabb bx{{x - 0.3, feet + lift, z - 0.3}, {x + 0.3, feet + lift + 1.8, z + 0.3}};
                const bool fit = world_->fits(bx);
                const double mv = world_->sweepAxis(bx, 1, -0.002);
                const double mv2 = world_->sweepAxis(bx, 1, -0.05);
                MevrGameLog("[shadow] диаг зазор=%+.3f: fits=%d свип(-0.002)=%+.4f свип(-0.05)=%+.4f", lift, (int)fit, mv, mv2);
            }
        }
        if (n_ >= 72) {
            MevrGameLog("[shadow] ноги=%.3f пол(трасса)=%.3f разн=%+.1f см | v=(%.1f,%.1f,%.1f) | рассинхрон XZ=%.1f см Y=%.1f см ресинхр=%d | тик ср=%.0f макс=%.0f мкс | трасс/тик=%.1f | вызовов=%llu сбоев=%llu | база Traversal=%.3f земля=%d hh=%.2f c=%.3f tuck=%d mode=%d",
                        feet, floorY, (floorY - feet) * 100.0, vx, vy, vz, maxXz_ * 100.0, maxY_ * 100.0, resyncs_, sumUs_ / n_, maxUs_, (double)queries_ / n_, tr_.calls, tr_.fails, trv_.baseY(), (int)trv_.body.grounded, trv_.body.hh, trv_.body.c, (int)trv_.body.tucked, (int)trv_.mode());
            sumUs_ = maxUs_ = 0; n_ = 0; queries_ = 0; maxXz_ = maxY_ = 0;
        }
    }
private:
    bool inited_ = false, diag_ = true, synced_ = false; int resyncs_ = 0; double maxXz_ = 0, maxY_ = 0;
    UeTrace tr_; std::unique_ptr<mevr::TraceWorld> world_; trav::World emptyWorld_; trav::Traversal trv_{trav::Params{}, &emptyWorld_};
    double sumUs_ = 0, maxUs_ = 0; int n_ = 0; long queries_ = 0;
};
}  // namespace mevr_game
