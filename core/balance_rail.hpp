#pragma once
// Балка ME (D58), свой Traversal: тело ведём по рельсе вдоль балки, равновесие — своя модель BF∈[-1,1], откалиброванная по нативному TdMove_Balance
// (лог 23.10: dBF/dt ≈ 2.9·x + 0.7·v/vref + 0.68·BF, опасный режим при |BF|=1, падение через 0.8 с). Мир Traversal: x,z горизонталь, y вверх, метры.
// +n — сторона «вправо по ходу» при движении к −X уровня (знак BF в нативе).
#include <algorithm>
#include <cmath>
namespace mevr {
struct BalanceRail {
    bool set = false;
    double px = 0, pz = 0, dx = 0, dz = 1, nx = 1, nz = 0, s0 = 0, s1 = 0, topY = 0, yTol = 0.2, latMax = 0.9;
    void Set(double x, double z, double dirX, double dirZ, double sMin, double sMax, double top) {
        const double l = std::hypot(dirX, dirZ); if (!(l > 1e-6)) return;
        px = x; pz = z; dx = dirX / l; dz = dirZ / l; nx = -dz; nz = dx; s0 = sMin; s1 = sMax; topY = top; set = true;
    }
    double Along(double x, double z) const { return (x - px) * dx + (z - pz) * dz; }
    double Lat(double x, double z) const { return (x - px) * nx + (z - pz) * nz; }
    bool Inside(double x, double z, double feetY) const {
        if (!set) return false; const double s = Along(x, z), l = Lat(x, z);
        return s >= s0 && s <= s1 && std::fabs(l) <= latMax && std::fabs(feetY - topY) <= yTol;
    }
};
// Нативные коэффициенты по логу 23.10 были drift 0.7 / grow 0.68; пользователь 24.10: накопление медленнее → ×0.62 (управление 2.9 прежнее — выправлять проще)
struct BalanceModelParams { double control = 2.9, drift = 0.43, grow = 0.42, dangerTime = 0.8; };
class BalanceModel {
public:
    explicit BalanceModel(BalanceModelParams p = {}) : p_(p) {}
    void Reset() { bf_ = 0; dangerT_ = 0; fell_ = false; }
    // control — жест [-1,1]; speedNorm — скорость вдоль балки / эталон (0..1)
    void Step(double dt, double control, double speedNorm) {
        if (!(dt > 0) || !std::isfinite(dt) || fell_) return;
        const double v = p_.control * std::clamp(control, -1.0, 1.0) + p_.drift * std::clamp(speedNorm, 0.0, 1.5) + p_.grow * bf_;
        bf_ = std::clamp(bf_ + v * std::min(dt, 0.1), -1.0, 1.0);
        if (std::fabs(bf_) >= 0.999) { dangerT_ += dt; if (dangerT_ >= p_.dangerTime) fell_ = true; } else dangerT_ = 0;
    }
    double bf() const { return bf_; }
    bool danger() const { return std::fabs(bf_) >= 0.999; }
    bool fell() const { return fell_; }
private:
    BalanceModelParams p_; double bf_ = 0, dangerT_ = 0; bool fell_ = false;
};
}  // namespace mevr
