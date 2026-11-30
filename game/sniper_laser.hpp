#pragma once
// Лазерный прицел снайперки (docs/specs/ME_SNIPER_LASER_SCOPE_2026_11_29.md, п.1). Игровая часть:
// когда в руке оружие класса *Sniper_* (mevr::HasSniperForend), каждый тик луч от дула вдоль ствола
// до первого попадания — Actor.Trace от пешки игрока (game/ue_trace.hpp TraceActorUe, native 277 с
// обнулением iNative; bTraceActors=true — точка может лечь на врага, как в TdKillZoneVolume.UpdateBeam,
// где точку скрывают только для TdPlayerPawn). Результат публикуется рендеру (frame_out OnPresent,
// отрисовка в стерео-проходе). Нативный лазер врагов (TdAI_Sniper.LaserActive -> нативный рендер,
// у TdWeapon флага/свойства лазера нет) для оружия игрока недоступен, эмиттер PS_FX_WeaponFX_LaserBeam_01
// из скрипта не спавнится без ProcessEvent-цепочки Spawn/SetTemplate — поэтому рисуем своим квадом.
// Логи [sniper-laser] с лимитом строк. Выключается: не снайперка / оружие убрано / меню / катсцена (g_cineNow).
#include <atomic>
#include <cstdint>
#include <string>
#include "engine.hpp"
#include "menu_state.hpp"
#include "ue_trace.hpp"
#include "scope_pub.hpp"
#include "../core/sniper_laser.hpp"
#include "../core/longgun_support.hpp"
void MevrGameLog(const char* fmt, ...);

namespace mevr_game {

// Лазер перешагивает скрытые (bHidden) препятствия повторной трассой; false — только для диагностики.
inline std::atomic<bool> g_laserSkipHidden{true};
// Точка за скрытым препятствием на оси ствола (UE, см), найденная лазером: выстрел стартует отсюда, а не с дула,
// иначе пуля упирается в невидимую коллизию и «не засчитывается» (игра стартует трассу пули из глаза, над препятствием).
struct LaserShotStart { std::atomic<unsigned long long> at{0}; std::atomic<float> p[3]{}; };
inline LaserShotStart g_laserShotStart;

// Публикация луча из игрового потока в рендер-поток (OnPresent): seqlock (seq нечётный = идёт запись).
struct SniperLaserPub {
    std::atomic<uint32_t> seq{0};
    std::atomic<bool> on{false}, hit{false};
    std::atomic<float> sx{0.f}, sy{0.f}, sz{0.f}, ex{0.f}, ey{0.f}, ez{0.f};   // UE-см, мир игры

    void Publish(bool on, bool hit, const float s[3], const float e[3]) {
        const uint32_t v = seq.load(std::memory_order_relaxed);
        seq.store(v + 1, std::memory_order_relaxed);   // нечётный: запись началась
        this->on.store(on, std::memory_order_relaxed);
        this->hit.store(hit, std::memory_order_relaxed);
        sx.store(s[0], std::memory_order_relaxed); sy.store(s[1], std::memory_order_relaxed); sz.store(s[2], std::memory_order_relaxed);
        ex.store(e[0], std::memory_order_relaxed); ey.store(e[1], std::memory_order_relaxed); ez.store(e[2], std::memory_order_relaxed);
        seq.store(v + 2, std::memory_order_release);
    }
    // Рендер-поток: последний целый кадр; false — выключен/не успел прочитать (рисовать нечего).
    bool Read(mevr::SniperLaserView& out) const {
        for (int t = 0; t < 4; ++t) {
            const uint32_t v1 = seq.load(std::memory_order_acquire);
            if (v1 & 1u) continue;
            out.on = on.load(std::memory_order_relaxed);
            out.hit = hit.load(std::memory_order_relaxed);
            out.startUe[0] = sx.load(std::memory_order_relaxed); out.startUe[1] = sy.load(std::memory_order_relaxed); out.startUe[2] = sz.load(std::memory_order_relaxed);
            out.endUe[0] = ex.load(std::memory_order_relaxed); out.endUe[1] = ey.load(std::memory_order_relaxed); out.endUe[2] = ez.load(std::memory_order_relaxed);
            std::atomic_thread_fence(std::memory_order_acquire);
            if (v1 == seq.load(std::memory_order_relaxed)) return out.on;
        }
        return false;
    }
};
inline SniperLaserPub g_sniperLaser;

class SniperLaserTick {
public:
    // Игровой поток (WeaponProbe::Frame). want=false — выключить луч (не снайперка/меню/катсцена/нет данных дула).
    void Tick(EngineLink& eng, bool want, uint32_t pawn, const float muzzleUe[3], const float dirUe[3], const float upUe[3] = nullptr) {
        if (!want) { Off("нет условий"); return; }
        EnsureTrace(eng, pawn);
        if (!trOk_ || !tr_.ready()) { Off("нет трассировки"); return; }
        // Старт чуть за дуло, чтобы луч не натыкался на сам меш; дистанция как у TdKillZoneVolume (100000 uu).
        const float st[3] = {muzzleUe[0] + dirUe[0] * kStartPushUe, muzzleUe[1] + dirUe[1] * kStartPushUe, muzzleUe[2] + dirUe[2] * kStartPushUe};
        const float en[3] = {muzzleUe[0] + dirUe[0] * kMaxDistUe, muzzleUe[1] + dirUe[1] * kMaxDistUe, muzzleUe[2] + dirUe[2] * kMaxDistUe};
        float loc[3] = {}, nrm[3] = {};
        uint32_t actor = tr_.TraceActorUe(st, en, loc, nrm);
        if (g_laserSkipHidden.load()) {   // 30.11: невидимая коллизия (bHidden) у гнезда — перешагиваем повторной трассой за ней, до 4 раз
            float s2[3] = {st[0], st[1], st[2]};
            // 30.11 (HMD): «лазер не проходит часть невидимых волюмов» — шаг 8 см × 4 раза закрывал лишь ~30 см толщины. Теперь до 14 шагов по 20 см и пропуск не только bHidden, но и любых Volume (блокирующие/триггер-объёмы).
            const uint32_t volCls = eng.refl().FindClass("Volume");
            for (int it = 0; it < 14 && actor != 0; ++it) {
                auto& rf = eng.refl(); uint32_t a = 0, m = 0; uint8_t v = 0;
                const bool hid = (rf.BoolLoc(actor, rf.ClassOf(actor), "bHidden", &a, &m) && a && eng.mem().Read(a, &v, 1) && (v & m)) ||
                                 (volCls && rf.IsA(rf.ClassOf(actor), volCls));
                if (!hid) break;
                if (skipLogs_ < 12) { ++skipLogs_; MevrGameLog("[sniper-laser] пропуск скрытого препятствия: %s в (%.0f,%.0f,%.0f)", rf.ObjName(actor).c_str(), loc[0], loc[1], loc[2]); }
                mevr::LaserSkipStart(loc, dirUe, 20.f, s2);
                loc[0] = loc[1] = loc[2] = 0.f;
                actor = tr_.TraceActorUe(s2, en, loc, nrm);
                for (int k = 0; k < 3; ++k) g_laserShotStart.p[k].store(s2[k]);
                g_laserShotStart.at.store(GetTickCount64());
            }
        }
        const bool hit = actor != 0 && (loc[0] != 0.f || loc[1] != 0.f || loc[2] != 0.f);
        const mevr::LaserRay ray = mevr::LaserRayEnd(st, dirUe, hit, loc, kMaxDistUe - kStartPushUe);
        if (logs_ < 4) {   // разовые проверки цепочки: актёр, точки, длина
            ++logs_;
            auto& rf = eng.refl();
            const std::string what = hit ? "попал: " + (actor ? rf.ObjName(actor) : std::string("?")) : "мимо";
            MevrGameLog("[sniper-laser] дуло=(%.0f,%.0f,%.0f) ствол=(%.2f,%.2f,%.2f) %s конец=(%.0f,%.0f,%.0f) длина=%.0f см",
                muzzleUe[0], muzzleUe[1], muzzleUe[2], dirUe[0], dirUe[1], dirUe[2], what.c_str(), ray.end[0], ray.end[1], ray.end[2], ray.len);
        }
        g_sniperLaser.Publish(true, hit, st, ray.end);
        {   // линза: окуляр (куда подносят глаз) и камера линзы (впереди дула на оси прицела, ничто не закрывает вид); 29.11 HMD: при back=35 глаз не доходил до окуляра (лог: линза ни разу не включилась) — Barrett буллпап, окуляр у ЗАДНЕГО конца (кисть->дуло ≈ 85-90 см): back 78 = ≈10 см впереди кисти; калибровка MEVR_SCOPE_BACK/UP (см)
            const float back = g_scopeTune.back.load(), up = g_scopeTune.up.load();
            SniperScopeView sv;
            for (int i = 0; i < 3; ++i) { sv.dir[i] = dirUe[i]; sv.oc[i] = muzzleUe[i] - dirUe[i] * back; sv.cam[i] = muzzleUe[i] + dirUe[i] * 5.f; }
            // «вверх» — ось оружия (вращение оружия вокруг ствола крутит линзу), без неё — мировой верх
            const float uz[3] = {0.f, 0.f, 1.f}; const float* uw = upUe ? upUe : uz;
            for (int i = 0; i < 3; ++i) { sv.up[i] = uw[i]; sv.oc[i] += uw[i] * up; sv.cam[i] += uw[i] * up; }
            g_sniperScope.Publish(true, &sv);
        }
        lastOn_ = true;
    }
    void Off(const char* why) {
        if (!lastOn_) return;   // спам-лимит: лог только на смену состояния
        lastOn_ = false;
        g_sniperLaser.Publish(false, false, nullptr_safe(), nullptr_safe());
        g_sniperScope.Publish(false, nullptr);
        MevrGameLog("[sniper-laser] выключен (%s)", why);
    }

private:
    static float EnvF(const char* n, float d) { char b[32]; return GetEnvironmentVariableA(n, b, sizeof b) ? float(atof(b)) : d; }
    static const float* nullptr_safe() { static const float z[3] = {}; return z; }
    void EnsureTrace(EngineLink& eng, uint32_t pawn) {
        if (pawn_ == pawn && trOk_ && tr_.ready()) return;
        if (pawn_ != pawn) { pawn_ = pawn; trOk_ = false; retryMs_ = 0; }
        const unsigned long long nw = GetTickCount64();
        if (nw < retryMs_) return;   // Init дорог (полный обход объектов) — не чаще раза в секунду
        retryMs_ = nw + 1000;
        trOk_ = tr_.Init(eng, pawn);
        if (initLogs_ < 3) { ++initLogs_; MevrGameLog("[sniper-laser] UeTrace init: %s", trOk_ ? "ok" : "не удался (луч временно не рисуется)"); }
    }
    static constexpr float kMaxDistUe = 100000.f;   // как TdKillZoneVolume.UpdateBeam
    static constexpr float kStartPushUe = 8.f;      // ~8 см за дуло
    UeTrace tr_;
    uint32_t pawn_ = 0;
    bool trOk_ = false, lastOn_ = false;
    unsigned long long retryMs_ = 0;
    int logs_ = 0, initLogs_ = 0, skipLogs_ = 0;
};

}  // namespace mevr_game
