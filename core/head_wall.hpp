#pragma once
// Отодвигание головы от стены в стиле Burst (22.11): сфера головы свейпается от прошлого положения,
// при проникновении копится выталкивающее смещение, при свободной голове оно плавно возвращается.
// Чистое ядро: мир запрашивается через интерфейс TraceIf (core/trace_world.hpp), без Windows/D3D/OpenXR.
#include <algorithm>
#include <cmath>
#include "trace_world.hpp"
namespace mevr {
struct HeadWallIn {
    trav::V3 prevHead{}, head{};    // мировая позиция ЦЕНТРА головы: прошлый и текущий тик
    bool havePrev = false;
    double dt = 1.0 / 72;
    double r = 0.15;                // радиус сферы головы, м (loco.headPushR)
    bool enable = true;             // loco.headPush и файл-выключатель headpush.off
    bool ownsVelocity = false;      // воллклаймб/хват/лазание/трос: у стены висеть — норма, не толкаем
    bool grounded = true;
    double leanDepth = 0.25;        // допуск наклона над препятствием, м (loco.headLeanDepth)
    double upClear = 0.20;          // свободный запас вверх для наклона, м (как Burst SearchHeight)
    double returnSpeed = 2.0;       // скорость возврата смещения, м/с (loco.headReturn)
};
struct HeadWallOut {
    trav::V3 off{};                 // накопленное смещение тела/рига, м (мир)
    trav::V3 n{};                   // нормаль поверхности последнего контакта
    double depth = 0;               // глубина проникновения этого тика, м
    bool hit = false;               // в этом тике голова коснулась геометрии
    bool leanAllowed = false;       // проникновение прощено как наклон над низким препятствием
    bool pushing = false;           // в этом тике было новое выталкивание (не возврат)
};
class HeadWall {
 public:
    HeadWallOut Step(const HeadWallIn& in, const TraceIf* trace);
    void Reset() { off_ = {}; lastN_ = {}; haveN_ = false; }
    trav::V3 offset() const { return off_; }
 private:
    trav::V3 off_{};                // накопленное смещение: применяется к цели pawn
    trav::V3 lastN_{};              // нормаль последнего контакта: возврат идёт вдоль неё
    bool haveN_ = false;
    static double Len(const trav::V3& v);
    bool UpFree(const trav::V3& surf, double upClear, const TraceIf* trace) const;
    void Release(const HeadWallIn& in, const TraceIf* trace);
};
inline double HeadWall::Len(const trav::V3& v) { return std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z); }
// Свободен ли верх над точкой контакта: как Burst SearchHeight — наклон над столом прощаем, только если над кромкой пусто.
inline bool HeadWall::UpFree(const trav::V3& surf, double upClear, const TraceIf* trace) const {
    if (upClear <= 1e-6) return true;
    const trav::V3 up{surf.x, surf.y + upClear, surf.z}; const double e = 0.02;   // тонкий щуп у самой поверхности
    return !trace->Trace(surf, up, {e, e, e}).hit;
}
// Возврат смещения к нулю: бисекцией ищем максимальный шаг, при котором сфера головы остаётся свободной.
// Так смещение не отдаётся быстрее, чем голова реально ушла, и не возникает осцилляции «вдавился-вытолкнулся».
inline void HeadWall::Release(const HeadWallIn& in, const TraceIf* trace) {
    const double l = Len(off_);
    if (l < 1e-9) { off_ = {}; return; }
    const double maxStep = in.returnSpeed * in.dt;
    if (!(maxStep > 1e-9)) { off_ = {}; return; }   // 0 — мгновенный возврат (откат)
    const double r = std::max(0.01, in.r);
    double lo = 0, hi = std::min(maxStep, l);
    for (int it = 0; it < 5; ++it) {
        const double mid = 0.5 * (lo + hi), k = 1.0 - mid / l;
        const trav::V3 p{in.head.x + off_.x * k, in.head.y + off_.y * k, in.head.z + off_.z * k};
        if (trace->Trace(p, p, {r, r, r}).hit) hi = mid; else lo = mid;
    }
    const double k = 1.0 - lo / l;
    off_.x *= k; off_.y *= k; off_.z *= k;
}
inline HeadWallOut HeadWall::Step(const HeadWallIn& in, const TraceIf* trace) {
    HeadWallOut out;
    if (!in.enable || in.ownsVelocity || !trace) { Reset(); return out; }   // у стены висеть — норма; выключатель мгновенный
    const double r = std::max(0.01, in.r);
    const trav::V3 end{in.head.x + off_.x, in.head.y + off_.y, in.head.z + off_.z};   // цель с уже накопленным смещением
    const trav::V3 start = in.havePrev ? trav::V3{in.prevHead.x + off_.x, in.prevHead.y + off_.y, in.prevHead.z + off_.z} : end;
    const TraceHit h = trace->Trace(start, end, {r, r, r});
    if (h.hit) {
        out.hit = true;
        trav::V3 n = h.n; double nl = Len(n);
        double pen = 0;
        if (nl < 1e-6) {   // старт внутри геометрии: нормаль неизвестна — толкаем по последней или против хода
            if (haveN_) n = lastN_;
            else { const trav::V3 d{end.x - start.x, end.y - start.y, end.z - start.z}; const double dl = Len(d); if (dl > 1e-9) { n = {-d.x / dl, -d.y / dl, -d.z / dl}; } }
            nl = Len(n); pen = nl > 0.5 ? r : 0;   // глубина неизвестна: выталкиваем на радиус
        } else {
            n.x /= nl; n.y /= nl; n.z /= nl;
            pen = (h.loc.x - end.x) * n.x + (h.loc.y - end.y) * n.y + (h.loc.z - end.z) * n.z;
        }
        if (nl > 0.5) {
            out.n = n; haveN_ = true; lastN_ = n; out.depth = std::max(0.0, pen);
            const trav::V3 surf{h.loc.x - n.x * r, h.loc.y - n.y * r, h.loc.z - n.z * r};
            const bool horizontal = std::fabs(n.y) <= 0.7;
            if (pen > 1e-9 && horizontal && pen <= in.leanDepth && UpFree(surf, in.upClear, trace)) {
                out.leanAllowed = true;   // наклон над низким препятствием: не мешаем
            } else if (pen > 1e-9) {
                off_.x += n.x * pen; off_.y += n.y * pen; off_.z += n.z * pen;   // MTD по нормали последнего хита
                out.pushing = true;
            }
        }
    }
    if (!out.pushing) Release(in, trace);
    out.off = off_;
    return out;
}
}  // namespace mevr
