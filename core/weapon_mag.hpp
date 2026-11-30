#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace mevr {

enum class WeaponMagEventKind {
    GrabMag, EmptyPouch, EjectMag, InsertMag, DropMag, RackStart, RackProgress,
    RackRelease, RoundEjected, RoundInserted, Fire
};

struct WeaponMagEvent {
    WeaponMagEventKind kind = WeaponMagEventKind::GrabMag;
    int count = 0;
    double progress = 0.0;
    double durationSeconds = 0.0;
    bool interrupted = false;
};

struct WeaponMagProfile {
    int capacity = 8;
    int pouchMagazines = 2;
    int initialLooseRounds = 16;
    bool hasAction = true;
    bool lockBackWhenEmpty = true;
    bool individualReload = false;
    bool emptyPouch = false;
    double extractionSeconds = 0.20;
    double insertionSeconds = 0.25;
    double rackTravelSeconds = 0.18;
};

struct WeaponMagState {
    bool magazineIn = false;
    bool chambered = false;
    bool holdingMagazine = false;
    bool holdingAction = false;
    bool actionLockedBack = false;
    bool canFire = false;
    double actionProgress = 0.0;
    int magazineRounds = 0;
    int heldMagazineRounds = 0;
    int pouchMagazines = 0;
    int loose = 0;
    std::uint32_t ejections = 0;
    std::uint32_t pickups = 0;
    std::uint32_t insertions = 0;
    std::uint32_t racks = 0;
    std::uint32_t shots = 0;
    std::uint32_t magazineEjections = 0;
};

class WeaponMag {
public:
    explicit WeaponMag(WeaponMagProfile profile = {}) : p_(Sanitize(profile)) {
        s_.pouchMagazines = p_.emptyPouch ? 0 : p_.pouchMagazines;
        s_.loose = p_.initialLooseRounds;
        Sync();
    }

    const WeaponMagProfile& profile() const { return p_; }
    const WeaponMagState& state() const { return s_; }
    const std::vector<WeaponMagEvent>& events() const { return events_; }
    std::vector<WeaponMagEvent> TakeEvents() {
        std::vector<WeaponMagEvent> out;
        out.swap(events_);
        return out;
    }

    bool GrabMagazine(int offeredRounds = -1) {
        if (s_.holdingMagazine || s_.pouchMagazines <= 0) {
            if (s_.pouchMagazines <= 0) Emit(WeaponMagEventKind::EmptyPouch);
            return false;
        }
        --s_.pouchMagazines;
        s_.holdingMagazine = true;
        s_.heldMagazineRounds = offeredRounds < 0 ? p_.capacity : Clamp(offeredRounds, 0, p_.capacity);
        ++s_.pickups;
        Emit(WeaponMagEventKind::GrabMag, s_.heldMagazineRounds);
        return true;
    }

    bool EjectMagazine() {
        if (!s_.magazineIn || s_.holdingMagazine) return false;
        s_.holdingMagazine = true;
        s_.heldMagazineRounds = s_.magazineRounds;
        s_.magazineIn = false;
        s_.magazineRounds = 0;
        ++s_.magazineEjections;
        Emit(WeaponMagEventKind::EjectMag, s_.heldMagazineRounds);
        Sync();
        return true;
    }

    bool DropMagazine() {
        if (!s_.holdingMagazine) return false;
        s_.loose += s_.heldMagazineRounds;
        s_.holdingMagazine = false;
        s_.heldMagazineRounds = 0;
        Emit(WeaponMagEventKind::DropMag, s_.loose);
        return true;
    }

    bool InsertMagazine() {
        if (!s_.holdingMagazine || s_.magazineIn) return false;
        s_.magazineIn = true;
        s_.magazineRounds = Clamp(s_.heldMagazineRounds, 0, p_.capacity);
        s_.holdingMagazine = false;
        s_.heldMagazineRounds = 0;
        ++s_.insertions;
        Emit(WeaponMagEventKind::InsertMag, s_.magazineRounds);
        Sync();
        return true;
    }

    bool AddRound() {
        if (!p_.individualReload || !s_.magazineIn || s_.magazineRounds >= p_.capacity || s_.loose <= 0) return false;
        ++s_.magazineRounds;
        --s_.loose;
        Emit(WeaponMagEventKind::RoundInserted, s_.magazineRounds);
        Sync();
        return true;
    }

    bool RackStart() {
        if (!p_.hasAction || s_.holdingAction) return false;
        s_.holdingAction = true;
        wasLockedBack_ = s_.actionLockedBack;
        s_.actionLockedBack = false;
        s_.actionProgress = 0.0;
        Emit(WeaponMagEventKind::RackStart);
        Sync();
        return true;
    }

    void RackProgress(double progress) {
        if (!s_.holdingAction) return;
        const double value = std::isfinite(progress) ? std::max(0.0, std::min(1.0, progress)) : s_.actionProgress;
        if (std::fabs(value - s_.actionProgress) <= 1e-12) return;
        s_.actionProgress = value;
        Emit(WeaponMagEventKind::RackProgress, 0, value);
    }

    void Step(double dt) {
        if (!s_.holdingAction || !std::isfinite(dt) || dt <= 0.0) return;
        const double duration = p_.rackTravelSeconds > 1e-6 ? p_.rackTravelSeconds : 1e-6;
        RackProgress(s_.actionProgress + dt / duration);
    }

    bool RackRelease() {
        if (!s_.holdingAction) return false;
        s_.holdingAction = false;
        s_.actionProgress = 0.0;
        ++s_.racks;
        if (s_.chambered) {
            s_.chambered = false;
            ++s_.ejections;
            ++s_.loose;
            Emit(WeaponMagEventKind::RoundEjected, s_.loose);
        }
        if (s_.magazineIn && s_.magazineRounds > 0) {
            --s_.magazineRounds;
            s_.chambered = true;
            s_.actionLockedBack = false;
        } else {
            s_.actionLockedBack = p_.lockBackWhenEmpty;
        }
        Emit(WeaponMagEventKind::RackRelease);
        Sync();
        return true;
    }

    bool RackCancel() {
        if (!s_.holdingAction) return false;
        s_.holdingAction = false;
        s_.actionProgress = 0.0;
        s_.actionLockedBack = wasLockedBack_;
        Emit(WeaponMagEventKind::RackRelease, 0, 0.0, true);
        Sync();
        return true;
    }

    bool Fire() {
        Sync();
        if (!s_.canFire) return false;
        s_.chambered = false;
        ++s_.shots;
        if (s_.magazineIn && s_.magazineRounds > 0) {
            --s_.magazineRounds;
            s_.chambered = true;
        } else if (p_.lockBackWhenEmpty) {
            s_.actionLockedBack = true;
        }
        Emit(WeaponMagEventKind::Fire, static_cast<int>(s_.shots));
        Sync();
        return true;
    }

private:
    static int Clamp(int v, int lo, int hi) { return std::max(lo, std::min(hi, v)); }
    static WeaponMagProfile Sanitize(WeaponMagProfile p) {
        p.capacity = Clamp(p.capacity, 0, 10000);
        p.pouchMagazines = Clamp(p.pouchMagazines, 0, 10000);
        p.initialLooseRounds = Clamp(p.initialLooseRounds, 0, 1000000);
        auto duration = [](double v) { return std::isfinite(v) && v > 0.0 ? v : 0.0; };
        p.extractionSeconds = duration(p.extractionSeconds);
        p.insertionSeconds = duration(p.insertionSeconds);
        p.rackTravelSeconds = duration(p.rackTravelSeconds);
        return p;
    }
    void Emit(WeaponMagEventKind kind, int count = 0, double progress = 0.0, bool interrupted = false) {
        double duration = 0.0;
        switch (kind) {
            case WeaponMagEventKind::GrabMag:
            case WeaponMagEventKind::EjectMag:
            case WeaponMagEventKind::DropMag: duration = p_.extractionSeconds; break;
            case WeaponMagEventKind::InsertMag: duration = p_.insertionSeconds; break;
            case WeaponMagEventKind::RackStart:
            case WeaponMagEventKind::RackProgress:
            case WeaponMagEventKind::RackRelease:
            case WeaponMagEventKind::RoundEjected: duration = p_.rackTravelSeconds; break;
            default: break;
        }
        events_.push_back({kind, count, progress, duration, interrupted});
    }
    void Sync() { s_.canFire = s_.chambered && !s_.holdingAction; }

    WeaponMagProfile p_;
    WeaponMagState s_;
    std::vector<WeaponMagEvent> events_;
    bool wasLockedBack_ = false;
};

} // namespace mevr
