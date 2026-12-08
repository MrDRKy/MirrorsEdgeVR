#pragma once
// Хват вертикальной трубы ME (TdLadderVolume, LadderType=1) — чистая геометрия в мире Traversal (м, x/z горизонталь, y вверх).
// Захват: цилиндр радиуса grabR вокруг оси трубы, отрезок пути кисти между кадрами (свип), любая высота в пределах трубы.
// Точка хвата — на поверхности трубы со стороны кисти на её высоте (не дальше maxWrapDeg от нормали к игроку, чтобы не уходить к стене).
// Поза кисти: ладонь обхватывает цилиндр (ладонь к оси, пальцы по касательной вокруг дальней стороны, большой палец — по ближней),
// контакт смещён на свою сторону трубы не меньше minWrapDeg (правая рука справа, левая слева), сгиб пальцев — по радиусу трубы.
// Числа — начальные оценки, пользователь их не назначал: подбирать в шлеме.
#include <algorithm>
#include <cmath>
#include "grip_pose.hpp"
namespace mevr::pipe {
using grip::Vec;
// Линия хвата трубы, как её ставит ScanLadders (передняя поверхность, глубина core/ladder_bar.hpp), нормаль от стены к игроку, высота захвата.
struct Pipe { double lx = 0, lz = 0, nx = 1, nz = 0, yLo = 0, yHi = 0; };
struct PoseParams {
    double minWrapDeg = 45.0;   // контакт ладони не ближе этого угла к линии «ось → игрок» (своя сторона трубы)
    double maxWrapDeg = 90.0;   // и не дальше (за трубу, к стене)
    double wristBack = 0.07;    // запястье позади центра ладони по пальцам, м (как grip::Params)
    double wristLift = 0.025;   // центр ладони над поверхностью трубы, м
};
inline double Deg2Rad(double d) { return d * 3.14159265358979323846 / 180.0; }
// Ось трубы: линия хвата — передняя поверхность, ось глубже на радиус.
inline Vec Axis(const Pipe& p, double r) { return {p.lx - p.nx * r, 0, p.lz - p.nz * r}; }
// Захват отрезком a→b (кисть прошлого и текущего кадра). true — путь кисти проходит не дальше grabR от оси в пределах высоты трубы.
// anchor — точка на поверхности трубы (радиус r), out — горизонтальная нормаль поверхности в этой точке, dist — горизонтальное расстояние до оси.
inline bool Capture(const Pipe& p, const Vec& a, const Vec& b, double r, double grabR, double maxWrapDeg, Vec& anchor, Vec& out, double* dist = nullptr) {
    if (!(grabR > 0) || !(r >= 0) || !(p.yHi >= p.yLo)) return false;
    const double nl = std::hypot(p.nx, p.nz); if (!(nl > 1e-6)) return false;
    const double nx = p.nx / nl, nz = p.nz / nl;
    // обрезка отрезка по высоте трубы
    double t0 = 0, t1 = 1; const double dy = b.y - a.y;
    if (std::fabs(dy) < 1e-12) { if (a.y < p.yLo || a.y > p.yHi) return false; }
    else {
        double ta = (p.yLo - a.y) / dy, tb = (p.yHi - a.y) / dy; if (ta > tb) std::swap(ta, tb);
        t0 = std::max(t0, ta); t1 = std::min(t1, tb); if (t0 > t1) return false;
    }
    const Vec ax = Axis(Pipe{p.lx, p.lz, nx, nz, p.yLo, p.yHi}, r);
    const double sx = a.x + (b.x - a.x) * t0, sz = a.z + (b.z - a.z) * t0, ex = a.x + (b.x - a.x) * t1, ez = a.z + (b.z - a.z) * t1;
    const double ddx = ex - sx, ddz = ez - sz, dd = ddx * ddx + ddz * ddz;
    double u = dd > 1e-12 ? ((ax.x - sx) * ddx + (ax.z - sz) * ddz) / dd : 0.0; u = std::clamp(u, 0.0, 1.0);
    const double t = t0 + (t1 - t0) * u;
    const double px = a.x + (b.x - a.x) * t, py = a.y + dy * t, pz = a.z + (b.z - a.z) * t;
    const double hx = px - ax.x, hz = pz - ax.z, hd = std::hypot(hx, hz);
    if (!(hd <= grabR)) return false;
    double cx = nx, cz = nz;
    if (hd > 1e-6) {   // направление на кисть, не дальше maxWrapDeg от нормали
        const double ux = hx / hd, uz = hz / hd, c = ux * nx + uz * nz, s = nx * uz - nz * ux;   // s: знак поворота от нормали к кисти
        double th = std::atan2(s, c); const double lim = Deg2Rad(std::clamp(maxWrapDeg, 0.0, 180.0));
        th = std::clamp(th, -lim, lim);
        cx = nx * std::cos(th) - nz * std::sin(th); cz = nz * std::cos(th) + nx * std::sin(th);
    }
    anchor = {ax.x + cx * r, std::clamp(py, p.yLo, p.yHi), ax.z + cz * r};
    out = {cx, 0, cz};
    if (dist) *dist = hd;
    return true;
}
// Доля сгиба пальцев «открытая → кулак» для обхвата цилиндра радиуса r: тонкая труба — почти кулак, толстая — шире.
// 08.12: было 0.95-4r (0.75 на трубе 5 см — «почти кулак»), пальцы должны лечь на цилиндр, а не сжаться.
// 08.12 (2): «пальцы ещё сильнее разожми» — труба 5 см: 0.63 -> 0.45.
inline double CurlForRadius(double r) { return std::clamp(0.70 - 5.0 * r, 0.20, 0.65); }
// Поза кисти на трубе. anchor/contact — из Capture (contact — нормаль поверхности в точке хвата), r — радиус трубы.
// toPlayer — горизонтальное направление от трубы к игроку (нулевое — берётся contact), handSide — горизонтальное направление на сторону этой руки
// (своё плечо минус чужое; нулевое — сторона по contact). Возвращает grip::Pose (on=true), wrist — запястье, fingers/palm — оси кисти.
inline grip::Pose Compute(const Vec& anchor, const Vec& contact, double r, const Vec& toPlayer, const Vec& handSide, const PoseParams& pp = {}) {
    grip::Pose out;
    const Vec c0 = grip::Unit(Vec{contact.x, 0, contact.z});
    if (grip::Dot(c0, c0) < 0.5 || !(r >= 0)) return out;
    const Vec ax{anchor.x - c0.x * r, anchor.y, anchor.z - c0.z * r};
    Vec u = grip::Unit(Vec{toPlayer.x, 0, toPlayer.z}); if (grip::Dot(u, u) < 0.5) u = c0;
    Vec s{u.z, 0, -u.x};   // перпендикуляр к u; знак — на сторону руки
    const double hs = handSide.x * s.x + handSide.z * s.z, cs = c0.x * s.x + c0.z * s.z;
    if (hs < -1e-6 || (std::fabs(hs) <= 1e-6 && cs < 0)) s = {-s.x, 0, -s.z};
    double th = std::atan2(c0.x * s.x + c0.z * s.z, c0.x * u.x + c0.z * u.z);
    th = std::clamp(th, Deg2Rad(pp.minWrapDeg), Deg2Rad(std::max(pp.minWrapDeg, pp.maxWrapDeg)));
    const double ct = std::cos(th), st = std::sin(th);
    const Vec c{u.x * ct + s.x * st, 0, u.z * ct + s.z * st};
    const Vec f{s.x * ct - u.x * st, 0, s.z * ct - u.z * st};   // касательная вокруг трубы от игрока (через свою сторону к дальней)
    out.fingers = f; out.palm = Vec{-c.x, 0, -c.z};
    const Vec pc{ax.x + c.x * (r + pp.wristLift), ax.y, ax.z + c.z * (r + pp.wristLift)};
    out.wrist = {pc.x - f.x * pp.wristBack, pc.y, pc.z - f.z * pp.wristBack};
    const double k = CurlForRadius(r);
    out.curl[0] = out.curl[1] = out.curl[2] = out.curl[3] = k; out.curl[4] = 0.8 * k;
    out.straight = 0; out.on = true;
    return out;
}
}  // namespace mevr::pipe
