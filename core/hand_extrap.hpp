#pragma once
// Экстраполяция поз XR (голова/кисти) от момента публикации хоста до ожидаемого момента показа.
// Причина: кисти рисуются в кадре сцены игры, поза берётся с возрастом (латч Present + конвейер),
// а голову репроецирует композитор — кисти видимы отстающими. Скорость оценивается по двум
// последним различным публикациям (frame_id), поза доводится вперёд на dt с клампами.
// Pure-хедер: без Windows/D3D/OpenXR (проверяется test_core_boundary).
#include <cmath>
#include "mevr_math.hpp"
namespace mevr {

struct HandExtrapConfig {
    double biasMs = 13.0;       // остаток конвейера поверх возраста сэмпла (рендер + подъём хостом + ожидание показа)
    double maxDtMs = 50.0;      // потолок dt экстраполяции
    double maxSpeed = 8.0;      // м/с, кламп линейной скорости
    double maxAngRadS = 30.0;   // рад/с, кламп угловой скорости
    double minSampleDtMs = 4.0; // окно dt между сэмплами для оценки скорости, мс
    double maxSampleDtMs = 100.0;
};

struct ExtrapResult {
    Pose pose;      // поза на момент показа
    Quat delta{};   // применённый довод ориентации (для лучей aim тем же поворотом)
    double dtMs = 0;
    bool shifted = false;
};

class PoseExtrapolator {
public:
    void Reset() { *this = PoseExtrapolator{}; }
    // Сэмпл = поза на predictedDisplayTime своего кадра; frame_id различает уникальные публикации.
    void Feed(const Pose& sample, uint64_t stamp_ms, uint64_t frame_id);
    // Доводит последнюю запитую позу до now+bias. Состояние не меняет.
    ExtrapResult Apply(uint64_t now_ms, bool enabled, const HandExtrapConfig& cfg = {}) const;
    bool hasVelocity() const { return known_; }
    const Pose& lastPose() const { return lastPose_; }
    uint64_t lastStamp() const { return lastStampMs_; }

private:
    Pose prevPose_{}, lastPose_{};
    uint64_t prevStampMs_ = 0, lastStampMs_ = 0, lastFrame_ = 0;
    Vec3 vel_{};
    Vec3 axis_{0, 1, 0};
    double angVel_ = 0;
    bool known_ = false, fed_ = false;
};

// ЗАГЛУШКА УДАЛЕНА — реализация ниже (спека ME_HAND_POSE_FRESHNESS_2026_11_21, критерий C1).
inline void PoseExtrapolator::Feed(const Pose& sample, uint64_t stamp_ms, uint64_t frame_id) {
    if (fed_ && frame_id <= lastFrame_) return;   // дубль той же публикации (латч mail) — не сэмпл
    bool fresh = false;
    if (fed_ && stamp_ms > lastStampMs_) {
        const double dtMs = double(stamp_ms - lastStampMs_);
        if (dtMs >= 4.0 && dtMs <= 100.0) fresh = true;
    }
    if (fresh) {
        const double dtS = double(stamp_ms - lastStampMs_) * 0.001;
        vel_ = {float((sample.p.x - lastPose_.p.x) / dtS), float((sample.p.y - lastPose_.p.y) / dtS), float((sample.p.z - lastPose_.p.z) / dtS)};
        // относительный поворот q2*conj(q1): ось*угол; короткий путь (w >= 0)
        Quat rel = Mul(Normalize(sample.q), Conj(Normalize(lastPose_.q)));
        if (rel.w < 0) rel = {-rel.x, -rel.y, -rel.z, -rel.w};
        const float sn = std::sqrt(rel.x * rel.x + rel.y * rel.y + rel.z * rel.z);
        const double ang = 2.0 * std::atan2(double(sn), double(rel.w));
        if (sn > 1e-6f && ang > 1e-4) { axis_ = {rel.x / sn, rel.y / sn, rel.z / sn}; angVel_ = ang / dtS; }
        else { axis_ = {0, 1, 0}; angVel_ = 0; }
        known_ = std::isfinite(vel_.x) && std::isfinite(vel_.y) && std::isfinite(vel_.z) && std::isfinite(angVel_);
    } else {
        known_ = false; vel_ = {}; axis_ = {0, 1, 0}; angVel_ = 0;
    }
    prevPose_ = lastPose_; prevStampMs_ = lastStampMs_;
    lastPose_ = sample; lastStampMs_ = stamp_ms; lastFrame_ = frame_id; fed_ = true;
}

inline ExtrapResult PoseExtrapolator::Apply(uint64_t now_ms, bool enabled, const HandExtrapConfig& cfg) const {
    ExtrapResult r;
    if (!fed_) { r.pose = Pose{}; return r; }
    r.pose = lastPose_;
    if (!enabled || !known_) return r;
    double dtMs = double(int64_t(now_ms - lastStampMs_)) + cfg.biasMs;
    if (dtMs < 0) dtMs = 0;
    if (dtMs > cfg.maxDtMs) dtMs = cfg.maxDtMs;
    if (dtMs <= 0) return r;
    r.dtMs = dtMs;
    const double dtS = dtMs * 0.001;
    Vec3 v = vel_;
    const double sp = std::sqrt(double(v.x) * v.x + double(v.y) * v.y + double(v.z) * v.z);
    if (sp > 1e-9) {
        if (sp > cfg.maxSpeed) { const double k = cfg.maxSpeed / sp; v = {float(v.x * k), float(v.y * k), float(v.z * k)}; }
        r.pose.p = {float(lastPose_.p.x + double(v.x) * dtS), float(lastPose_.p.y + double(v.y) * dtS), float(lastPose_.p.z + double(v.z) * dtS)};
        r.shifted = true;
    }
    if (std::fabs(angVel_) > 1e-9) {
        double w = angVel_;
        if (w > cfg.maxAngRadS) w = cfg.maxAngRadS;
        if (w < -cfg.maxAngRadS) w = -cfg.maxAngRadS;
        r.delta = FromAxisAngle(axis_, float(w * dtS));
        r.pose.q = Normalize(Mul(r.delta, lastPose_.q));
        r.shifted = true;
    }
    return r;
}

}  // namespace mevr
