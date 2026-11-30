#pragma once
// Мост жестов vrtest (parallel/claude-gestures GestureTracker, стиль TRS) -> ввод ME: прыжок, масштаб стика от взмахов рук.
// Сам трекер не копируется: подключается заголовок из parallel. Гейт gameplayActive закрыт вне геймплея (меню, катсцены).
#include <cmath>
#include <cstdint>
#include "mevr_math.hpp"
#include "../src/shared/gestures/gestures.hpp"
namespace mevr {
struct GestureBridgeIn {
    double time = 0; uint64_t origin_gen = 0;
    bool head_tracked = false, hands_tracked = false, gameplay = false, cutscene = false, menu = false;
    Pose head; Pose hand[2]; float stick[2] = {0, 0};
};
struct GestureBridgeOut {
    bool jump = false;               // один кадр на импульс
    float run_intensity = 0;         // 0..1 от взмахов
    float stick_scale = 1;           // множитель длины стика движения (ходьба ... бег)
    std::uint32_t blocked = 0;       // vrgest::Block*
    float swing_speed = 0;
    bool jump_armed = false;         // диагностика replay, не shared-memory ABI
};
class GestureBridge {
public:
    static constexpr double kBaseJump = 2.88;   // Config::trs().jump.minSpeed
    float walk_floor = 0.8f;        // минимальный масштаб стика, когда стик отклонён, а руки не машут
    bool swing_run = true;           // false: стик всегда полный
    GestureBridge() { auto c = vrgest::Config::trs(); c.jump.requireStick = false; c.jump.rearmBeforeCooldown = true; tracker_.setConfig(c); }
    void SetJumpScale(float k) { tracker_.setJumpMinSpeed(kBaseJump * k); }   // 1.1 — прыжок строже на 10%, 0.8 — на воллклаймбе мягче на 20%
    void Reset() { tracker_.reset(); have_sample_ = false; }
    GestureBridgeOut Update(const GestureBridgeIn& in) {
        GestureBridgeOut o;
        auto fin3 = [](const Vec3& v) { return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z); };
        vrgest::Input gi; gi.time = in.time; gi.originGeneration = in.origin_gen;
        // Tracker проверяет всю позу и должен увидеть каждый tracking-loss sample:
        // ранний возврат здесь оставлял старую историю и создавал жест при recovery.
        gi.headTracked = in.head_tracked;
        gi.headPos = {in.head.p.x, in.head.p.y, in.head.p.z};
        gi.headRot = {in.head.q.x, in.head.q.y, in.head.q.z, in.head.q.w};
        for (int h = 0; h < 2; ++h) {
            gi.hand[h].tracked = in.hands_tracked && fin3(in.hand[h].p);
            gi.hand[h].pos = {in.hand[h].p.x, in.hand[h].p.y, in.hand[h].p.z};
        }
        gi.stick = {in.stick[0], in.stick[1]};
        gi.gameplayActive = in.gameplay && !in.cutscene && !in.menu; gi.cutscene = in.cutscene; gi.menuOpen = in.menu;
        // Отмена важнее кэша duplicate-time: иначе tracker возвращает старый run
        // до своей проверки головы. Норма/finite проверяются общей функцией.
        const unsigned handMask = unsigned(gi.hand[0].tracked) | (unsigned(gi.hand[1].tracked) << 1);
        // Известная потеря одной руки не отменяет бег другой на каждом duplicate.
        // Кэш недействителен при изменении валидности/gate/origin, даже без хода времени.
        const bool duplicateCancel = have_sample_ && gi.time == last_time_ &&
            (handMask != last_hand_mask_ || gi.gameplayActive != last_gameplay_ || gi.originGeneration != last_origin_);
        if (!gi.headTracked || vrgest::HeadPoseNorm(gi.headPos,gi.headRot)==0 || duplicateCancel) tracker_.reset();
        const vrgest::Output r = tracker_.update(gi);
        have_sample_ = std::isfinite(gi.time); last_time_ = gi.time; last_origin_ = gi.originGeneration;
        last_hand_mask_ = handMask; last_gameplay_ = gi.gameplayActive;
        o.blocked = r.blocked;
        if (r.blocked & vrgest::BlockHeadLost) return o; // нейтральный ввод, stick_scale=1
        o.jump = r.jumpCandidate; o.blocked = r.blocked; o.swing_speed = (float)r.swingSpeed;
        o.jump_armed = r.jumpArmed;
        o.run_intensity = std::isfinite(r.runIntensity) ? (float)r.runIntensity : 0.f;
        o.stick_scale = swing_run ? walk_floor + (1.f - walk_floor) * o.run_intensity : 1.f;
        // сильный мах: превышение над полным 0..1 едет в том же поле выше 1 (структура shm не меняется); игра без галочки зажимает до 1 (drive_core)
        if (o.run_intensity >= 1.f && std::isfinite(r.runOver)) o.run_intensity += (float)std::clamp(r.runOver, 0.0, 1.0);
        return o;
    }
private:
    vrgest::GestureTracker tracker_;
    bool have_sample_ = false;
    double last_time_ = 0;
    uint64_t last_origin_ = 0;
    unsigned last_hand_mask_ = 0;
    bool last_gameplay_ = false;
};
}  // namespace mevr
