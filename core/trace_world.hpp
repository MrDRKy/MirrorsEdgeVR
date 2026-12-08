#pragma once
// WorldQuery для Traversal поверх трассировки ME (TdMove.MovementTrace, проверено в игре 2026-10-15):
//  * Extent — половинные размеры, обязательно ненулевые (нулевой Extent функция отвергает, ничего не записав);
//  * HitLocation — центр свипаемого бокса в момент удара; HitNormal — нормаль поверхности наружу;
//  * касание (бокс упирается без вдавливания) попаданием не считается; выход из геометрии — тоже;
//  * нулевая длина = проверка пересечения: внутри геометрии hit с нулевой нормалью, снаружи — нет;
//  * движение глубже внутрь геометрии из стартового пересечения даёт hit в точке старта.
// Координаты здесь — мир Traversal (метры, Y вверх); перевод в единицы UE делает адаптер, реализующий TraceIf.
#include <algorithm>
#include <cmath>
#include <vector>
#include "../src/shared/gestures/traversal.hpp"
#include "pipe_grip.hpp"
namespace mevr {
struct TraceHit {
    bool hit = false;
    trav::V3 loc{}, n{};   // loc — центр бокса при ударе; n == (0,0,0) — старт внутри геометрии (нулевая длина)
};
class TraceIf {
 public:
    virtual ~TraceIf() = default;
    virtual TraceHit Trace(const trav::V3& start, const trav::V3& end, const trav::V3& half) const = 0;
    virtual bool AllowsSlopeSlide(const trav::V3&, const trav::V3&, const TraceHit&) const { return false; }
};
class TraceWorld : public trav::WorldQuery {
 public:
    explicit TraceWorld(const TraceIf* t, const std::vector<trav::HookPoint>* hooks = nullptr) : t_(t), hooks_(hooks) {}
    mutable long queries = 0;   // счётчик обращений к трассе (бюджет)
    double depth = 100.0;       // максимальная глубина поиска пола, м
    bool fits(const trav::Aabb& a) const override {
        const trav::V3 c = Center(a), h = Half(a);
        return !Tr(c, c, h).hit;
    }
    double sweepAxis(const trav::Aabb& a, int axis, double delta) const override {
        const trav::V3 c = Center(a), h = Half(a);
        trav::V3 e = c; Set(e, axis, Get(c, axis) + delta);
        const TraceHit r = Tr(c, e, h);
        if (!r.hit) return delta;
        const double moved = Get(r.loc, axis) - Get(c, axis);
        const double allowed = delta > 0 ? std::clamp(moved, 0.0, delta) : std::clamp(moved, delta, 0.0);
        return allowed;
    }
    double groundTop(double x, double z, double r, double yFrom) const override {
        const double ey = kThin;
        const TraceHit h = Tr({x, yFrom + ey, z}, {x, yFrom - depth, z}, {r, ey, r});
        if (!h.hit) return 0.0;   // как у BoxWorld: пол по умолчанию на нуле; для ME «нет земли» — глубоко ниже, но Traversal ждёт число
        return h.loc.y - ey;
    }
    double surfaceBelow(const trav::Aabb& a) const override {
        const double ey = kThin;
        const double cx = 0.5 * (a.lo[0] + a.hi[0]), cz = 0.5 * (a.lo[2] + a.hi[2]);
        const TraceHit h = Tr({cx, a.lo[1] + ey, cz}, {cx, a.lo[1] - depth, cz}, {0.5 * (a.hi[0] - a.lo[0]), ey, 0.5 * (a.hi[2] - a.lo[2])});
        if (!h.hit) return a.lo[1] - depth;
        return h.loc.y - ey;
    }
    bool sphereSweep(const trav::V3& a, const trav::V3& b, double r, trav::Hit& out) const override {
        const double rr = std::max(r, kMin);
        const TraceHit h = Tr(a, b, {rr, rr, rr});
        if (!h.hit) return false;
        trav::V3 n = h.n;
        if (Len(n) < 1e-6) { n = Norm({a.x - b.x, a.y - b.y, a.z - b.z}); if (Len(n) < 1e-6) n = {0, 1, 0}; }
        out = {};
        out.box = 0; out.n = n; out.p = {h.loc.x - n.x * rr, h.loc.y - n.y * rr, h.loc.z - n.z * rr};
        out.noClimb = false;
        return true;
    }
    bool findFlatAbove(const trav::V3& stop, double searchHeight, double flatSpace, trav::V3& fp) const override {
        const double ey = 0.005, hx = 0.01;
        double from = stop.y + searchHeight + ey, lowest = 1e18;
        for (int it = 0; it < 4; ++it) {
            const TraceHit h = Tr({stop.x, from, stop.z}, {stop.x, stop.y - 0.01 - ey, stop.z}, {hx, ey, hx});
            if (!h.hit || Len(h.n) < 1e-6) break;
            const double top = h.loc.y - ey;
            if (top < stop.y - 0.01 - 1e-9) break;
            const TraceHit up = Tr({stop.x, top + 0.01 + ey, stop.z}, {stop.x, top + flatSpace, stop.z}, {hx, ey, hx});
            if (!up.hit) lowest = std::min(lowest, top);
            const trav::V3 below{stop.x, top - 0.02, stop.z};
            if (Tr(below, below, {hx, ey, hx}).hit) break;   // под поверхностью — сплошное тело: ниже площадок нет
            from = top - 0.02;                               // под поверхностью пустота: следующая, более низкая площадка
        }
        if (lowest > 1e17) return false;
        fp = {stop.x, lowest, stop.z};
        return true;
    }
    bool rayFirst(const trav::V3& A, const trav::V3& B, trav::V3& wp, trav::V3& wn) const override {
        const double e = kMin;
        const TraceHit h = Tr(A, B, {e, e, e});
        if (!h.hit) return false;
        if (Len(h.n) < 1e-6) return false;                    // начало внутри геометрии — не считается
        const double dx = h.loc.x - A.x, dy = h.loc.y - A.y, dz = h.loc.z - A.z;
        if (dx * dx + dy * dy + dz * dz < 1e-12 && Len({B.x - A.x, B.y - A.y, B.z - A.z}) > 1e-9) return false;
        wp = {h.loc.x - h.n.x * e, h.loc.y - h.n.y * e, h.loc.z - h.n.z * e}; wn = h.n;
        return true;
    }
    bool allowsSlopeSlide(const trav::V3& start, const trav::V3& end,
                          const trav::V3& point, const trav::V3& normal) const override {
        if (!t_ || normal.y < 0.60 || normal.y >= 0.90) return false;
        const trav::V3 center{point.x + normal.x * kMin, point.y + normal.y * kMin, point.z + normal.z * kMin};
        return t_->AllowsSlopeSlide(start, end, {true, center, normal});
    }
    bool plateFree(const trav::V3& c, double hx, double hy, double hz) const override {
        return !Tr(c, c, {std::max(hx, kMin), std::max(hy, kMin), std::max(hz, kMin)}).hit;
    }
    // Лестницы/трубы — стержни из размеченных объёмов уровня (TdLadderVolume): ближайшая к лучу руки точка, как у BoxWorld
    void setBars(const std::vector<trav::Box>* bars) { bars_ = bars; }
    bool ladderAt(const trav::Aabb& a) const override {
        if (bars_) for (const auto& b : *bars_) if (trav::overlapsBar(a,b)) return true;
        return false;
    }
    void setHooks(const std::vector<trav::HookPoint>* h) { hooks_ = h; }
    // Трубы (TdLadderVolume тип 1): цилиндр захвата вокруг оси (core/pipe_grip.hpp), ближайшая труба к пути кисти
    void setPipes(const std::vector<pipe::Pipe>* p) { pipes_ = p; }
    bool pipePoint(const trav::V3& a, const trav::V3& b, double grabR, double r, trav::V3& anchor, trav::V3& n) const override {
        if (!pipes_) return false;
        double best = 1e9; bool found = false;
        for (const auto& pp : *pipes_) {
            grip::Vec an, nn; double d = 0;
            if (!pipe::Capture(pp, {a.x, a.y, a.z}, {b.x, b.y, b.z}, r, grabR, pipeMaxWrapDeg, an, nn, &d) || d >= best) continue;
            best = d; anchor = {an.x, an.y, an.z}; n = {nn.x, nn.y, nn.z}; found = true;
        }
        return found;
    }
    double pipeMaxWrapDeg = 80.0;   // точка хвата не дальше этого угла от нормали трубы к игроку (за трубу — стена)
    bool barPoint(const trav::V3& P, const trav::V3& D, double maxDist, trav::V3& anchor) const override {
        if (!bars_) return false;
        double best = maxDist; bool found = false;
        for (const trav::Box& b : *bars_) {
            if (!b.bar) continue;
            for (int i = 0; i <= 30; ++i) {
                const trav::V3 s{P.x + D.x * 0.01 * i, P.y + D.y * 0.01 * i, P.z + D.z * 0.01 * i};
                const trav::V3 q{std::clamp(s.x, b.min.x, b.max.x), std::clamp(s.y, b.min.y, b.max.y), std::clamp(s.z, b.min.z, b.max.z)};
                if (Len({s.x - q.x, s.y - q.y, s.z - q.z}) > 0.03) continue;
                const double d = Len({q.x - P.x, q.y - P.y, q.z - P.z});
                if (d < best) { best = d; anchor = q; found = true; }
                break;
            }
        }
        return found;
    }
    trav::WallHit scanWall(const trav::Aabb& a, double contactDist) const override {
        trav::WallHit r;
        const trav::V3 c = Center(a), h = Half(a);
        double best = contactDist + 1e-9;
        for (int k = 0; k < 3; k += 2) {
            for (int sg = -1; sg <= 1; sg += 2) {   // sg = -1: стена в сторону −k (запоминается как sign=+1 по BoxWorld), sg = +1: в сторону +k
                trav::V3 e = c; Set(e, k, Get(c, k) + sg * (contactDist + 1e-9));
                const TraceHit t = Tr(c, e, h);
                if (!t.hit || Len(t.n) < 1e-6) continue;
                if (std::fabs(Get(t.n, k)) < 0.7) continue;                       // стена, а не пол/скат
                const double g = std::fabs(Get(t.loc, k) - Get(c, k));   // ход капсулы до касания = зазор между гранью капсулы и стеной (как gap у BoxWorld)
                if (g >= best) continue;
                best = g;
                const double face = Get(t.loc, k) + sg * Get(h, k);
                r.found = true; r.axis = k; r.sign = -sg; r.coord = face; r.gap = g;
                // верх стены: луч вниз внутри стены у найденной грани
                trav::V3 p = t.loc; Set(p, k, face + sg * 0.03);
                const double ey = 0.005;
                const TraceHit up = Tr({p.x, a.hi[1] + 3.0, p.z}, {p.x, a.lo[1], p.z}, {0.01, ey, 0.01});
                r.top = (up.hit && Len(up.n) > 1e-6) ? up.loc.y - ey : a.hi[1] + 3.0;
            }
        }
        return r;
    }
    const std::vector<trav::HookPoint>* hooks() const override { return hooks_; }
 private:
    static constexpr double kMin = 0.005;    // минимальный Extent (метры): ME отвергает нулевой
    static constexpr double kThin = 0.005;   // полутолщина «плоских» зондов
    static constexpr double kExt = 4.0;      // минимальная длина реальной трассы, м
    const TraceIf* t_;
    const std::vector<trav::HookPoint>* hooks_;
    const std::vector<trav::Box>* bars_ = nullptr;
    const std::vector<pipe::Pipe>* pipes_ = nullptr;
    // Измерено в игре (2026-10-15): HitLocation точен только у длинных трасс (конец далеко за поверхностью); короткая трасса,
    // конец которой чуть заходит в геометрию, возвращает позицию со смещением в несколько uu. Поэтому каждый свип удлиняется
    // до kExt метров вдоль направления, а попадание дальше исходной длины отбрасывается. Нулевая длина — проверка пересечения.
    TraceHit Tr(const trav::V3& s, const trav::V3& e, trav::V3 h) const {
        ++queries;
        h.x = std::max(h.x, kMin); h.y = std::max(h.y, kMin); h.z = std::max(h.z, kMin);
        const trav::V3 d{e.x - s.x, e.y - s.y, e.z - s.z};
        const double len = Len(d);
        if (len < 1e-9) return t_->Trace(s, e, h);
        const double L = std::max(len, kExt);
        const trav::V3 e2{s.x + d.x / len * L, s.y + d.y / len * L, s.z + d.z / len * L};
        TraceHit r = t_->Trace(s, e2, h);
        if (r.hit) {
            const double tr = (r.loc.x - s.x) * d.x / len + (r.loc.y - s.y) * d.y / len + (r.loc.z - s.z) * d.z / len;
            if (tr > len + 1e-9) r = TraceHit{};
        }
        return r;
    }
    static double Get(const trav::V3& v, int i) { return i == 0 ? v.x : i == 1 ? v.y : v.z; }
    static void Set(trav::V3& v, int i, double x) { if (i == 0) v.x = x; else if (i == 1) v.y = x; else v.z = x; }
    static double Len(const trav::V3& v) { return std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z); }
    static trav::V3 Norm(const trav::V3& v) { const double l = Len(v); return l > 1e-12 ? trav::V3{v.x / l, v.y / l, v.z / l} : trav::V3{}; }
    static trav::V3 Center(const trav::Aabb& a) { return {0.5 * (a.lo[0] + a.hi[0]), 0.5 * (a.lo[1] + a.hi[1]), 0.5 * (a.lo[2] + a.hi[2])}; }
    static trav::V3 Half(const trav::Aabb& a) { return {0.5 * (a.hi[0] - a.lo[0]), 0.5 * (a.hi[1] - a.lo[1]), 0.5 * (a.hi[2] - a.lo[2])}; }
};
}  // namespace mevr
