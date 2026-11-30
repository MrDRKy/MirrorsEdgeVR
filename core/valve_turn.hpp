#pragma once
// Кручение вентиля рукой (T-B5868DA9, docs/specs/ME_VALVE_TURN.md): игрок берёт обод грипом и крутит, как руль.
// Угол колеса = накопленное приращение угла кисти вокруг оси; направление закрепляется первыми lockDeg, дальше храповик.
// Единицы — uu игры, углы — радианы. Чистая логика без игры, мост — drive_service.hpp.
#include <algorithm>
#include <cmath>
namespace mevr {
struct ValveVec { double x = 0, y = 0, z = 0; };
struct ValveGeom { ValveVec center, axis; double radius = 0; };
struct ValveTurnParams { double rimTol = 18, axialTol = 20, slipDist = 45, lockDeg = 30, minRadiusFrac = 0.3; int revs = 3; int forcedDir = 0; };
struct ValveTurnPlan { int dir = 1; int revs = 1; };   // dir: +1 открытие, -1 закрытие; revs: сколько оборотов осталось
// План поворота по состоянию вентиля: закрытый/недокрученный открываем до revs, уже открытый закрываем от cur до 0.
inline ValveTurnPlan PlanValveTurn(int cur, int revs) {
    if (revs > 0 && cur >= revs) return {-1, cur};
    return {+1, revs > cur ? revs - cur : 1};
}
struct ValveHandIn { bool tracked = false, grip = false; ValveVec pos; };
struct ValveTurnOut { double angle = 0; int rev = 0; bool done = false, doneEdge = false, revEdge = false; bool held[2] = {}; };
class ValveTurn {
public:
    void Reset(const ValveGeom& g, const ValveTurnParams& p) {
        g_ = g; p_ = p; angle_ = 0; rev_ = 0; done_ = false;
        dir_ = p_.forcedDir > 0 ? 1 : (p_.forcedDir < 0 ? -1 : 0);   // стартово-открытый вентиль: направление закрытия задано планом
        const double n = std::sqrt(Dot(g.axis, g.axis));
        ax_ = n > 1e-9 ? ValveVec{g.axis.x / n, g.axis.y / n, g.axis.z / n} : ValveVec{0, 1, 0};
        // базис плоскости колеса: u ⟂ оси, v = ось × u
        const ValveVec ref = std::fabs(ax_.z) < 0.9 ? ValveVec{0, 0, 1} : ValveVec{1, 0, 0};
        u_ = Norm(Cross(ref, ax_)); v_ = Cross(u_, ax_);
        for (auto& h : hand_) h = {};
    }
    ValveTurnOut Update(const ValveHandIn* in) {
        ValveTurnOut o;
        double sum = 0; int n = 0;
        for (int i = 0; i < 2; ++i) {
            auto& h = hand_[i]; const auto& s = in[i];
            const bool edge = s.grip && !h.gripPrev;
            h.gripPrev = s.grip && s.tracked;
            if (!s.tracked || !s.grip) { h.held = false; continue; }
            const ValveVec d{s.pos.x - g_.center.x, s.pos.y - g_.center.y, s.pos.z - g_.center.z};
            const double ax = Dot(d, ax_), pu = Dot(d, u_), pv = Dot(d, v_), pr = std::hypot(pu, pv);
            const double rimOff = std::hypot(pr - g_.radius, ax);
            if (!h.held) {
                if (edge && !done_ && std::fabs(pr - g_.radius) <= p_.rimTol && std::fabs(ax) <= p_.axialTol) {
                    h.held = true; h.theta = std::atan2(pv, pu); h.thetaOk = pr >= p_.minRadiusFrac * g_.radius;
                }
                continue;
            }
            if (rimOff > p_.slipDist) { h.held = false; continue; }
            if (pr < p_.minRadiusFrac * g_.radius) { h.thetaOk = false; continue; }   // у оси угол не определён
            const double th = std::atan2(pv, pu);
            if (h.thetaOk) { sum += Wrap(th - h.theta); ++n; }
            h.theta = th; h.thetaOk = true;
        }
        if (n && !done_) Apply(sum / n, o);
        o.angle = angle_; o.rev = rev_; o.done = done_;
        for (int i = 0; i < 2; ++i) o.held[i] = hand_[i].held;
        return o;
    }
    int dir() const { return dir_; }
    double angle() const { return angle_; }

private:
    struct Hand { bool held = false, gripPrev = true, thetaOk = false; double theta = 0; };   // gripPrev=true: грип, зажатый до первого кадра, не хват
    void Apply(double d, ValveTurnOut& o) {
        const double lock = p_.lockDeg * 3.14159265358979323846 / 180.0, full = 2 * 3.14159265358979323846;
        if (!dir_) {
            angle_ += d;
            if (std::fabs(angle_) >= lock) dir_ = angle_ > 0 ? 1 : -1;
        } else if (d * dir_ > 0) angle_ += d;   // храповик: назад колесо не идёт
        if (!dir_) return;
        const double target = p_.revs * full;
        double prog = angle_ * dir_;
        if (prog >= target) { prog = target; angle_ = target * dir_; if (!done_) { done_ = true; o.doneEdge = true; } }
        const int r = std::min(p_.revs, int(std::floor(prog / full + 1e-9)));
        if (r > rev_) { rev_ = r; o.revEdge = true; }
        if (done_) for (auto& h : hand_) h.held = false;
    }
    static double Dot(const ValveVec& a, const ValveVec& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
    static ValveVec Cross(const ValveVec& a, const ValveVec& b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
    static ValveVec Norm(const ValveVec& a) { const double n = std::sqrt(Dot(a, a)); return n > 1e-9 ? ValveVec{a.x / n, a.y / n, a.z / n} : ValveVec{1, 0, 0}; }
    static double Wrap(double a) { const double t = 2 * 3.14159265358979323846; a = std::fmod(a + 3.14159265358979323846, t); if (a < 0) a += t; return a - 3.14159265358979323846; }
    ValveGeom g_; ValveTurnParams p_; ValveVec ax_{0, 1, 0}, u_{1, 0, 0}, v_{0, 0, 1};
    Hand hand_[2]; double angle_ = 0; int dir_ = 0, rev_ = 0; bool done_ = false;
};
}  // namespace mevr
