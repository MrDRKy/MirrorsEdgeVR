#pragma once
// Поза кисти при хвате уступа (docs/VR_GAMEPLAY_INTERVIEW_2026_10_30.md, «Поза хвата и опора ладонью»).
// Кромка (угол): рука снапится к точке хвата, кисть в угловой позе — ладонь к стене, пальцы крюком через край, не вращается от контроллера.
// Вис снизу — угол; по мере подъёма (плечо поднимается к кромке) хват постепенно выпрямляется до прямой ладони.
// Плоскость (не угол): прямая ладонь на опоре. Стержни и прочее здесь не трогаем (on=false).
// Чистая геометрия в мире Traversal (м, y вверх). Числа ниже — начальные оценки, пользователь пороги и кривую не назначал: подбирать в шлеме.
// Векторы: fingers — направление пальцев (запястье→костяшки), palm — нормаль «из ладони» (в сторону, куда ладонь давит; как VisualArmFromRig).
#include <cmath>
namespace mevr::grip {
struct Vec { double x = 0, y = 0, z = 0; };
struct Params {
    double cornerAbove = 0.20;   // anchorY − shoulderY (м): при ≥ — полный угловой хват (вис на вытянутой руке)
    double flatAt = 0.0;         // при ≤ — прямая ладонь (плечо на уровне кромки и выше)
    double hookTiltDeg = 30.0;   // наклон кисти-крюка (забор, прежняя поза): пальцы вверх и немного в стену
    double cornerTiltDeg = 10.0; // наклон кисти на углу уступа: пальцы почти вертикально, ладонь на фасаде
    double cornerCurl = 1.0;     // сгиб основания пальцев на углу
    double edgeCurl = 0.8, flatCurl = 0.1, edgeThumb = 0.55, flatThumb = 0.1;   // доля «открытая рука → кулак»
    double wristBack = 0.07;     // запястье отстоит от точки хвата назад по пальцам, м
    double fenceDrop = 0.05;     // забор: вся кисть ниже на столько, м, на любой высоте плеча
    double cornerDrop = 0.05;    // угол: то же, но только пока не подтянулись; с выпрямлением смещение плавно уходит в ноль (прежнее положение)
    double wristLift = 0.03;     // и на толщину кисти от опоры, м
    double blendSec = 0.10;      // вход/выход из залоченной позы
    double straightSec = 0.0;    // 0 — без ограничения скорости (пробовали 0.8 с, пользователь: проблема не в скорости, а в раннем начале)
    double minNormalCos = 0.5;   // нормаль хвата не должна быть поперёк направлению на игрока (см. SaneNormal)
};
struct Pose {
    bool on = false;
    Vec fingers, palm, wrist;
    double curl[5] = {};         // средний, безымянный, мизинец, указательный, большой (порядок SetFingersChains)
    double js[4] = {1, 1, 1, 1}; // множитель сгиба суставов пальцев 0 (пястная)…3 (кончик) — SetFingersChains js4; на углу сгиб только в основании
    double straight = 0;         // 0 — угол, 1 — прямая ладонь
};
inline double Dot(const Vec& a, const Vec& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline Vec Unit(const Vec& a) { const double l = std::sqrt(Dot(a, a)); return l > 1e-9 ? Vec{a.x / l, a.y / l, a.z / l} : Vec{}; }
// Смесь двух направлений с нормировкой. Противоположные направления не дают NaN: берётся b.
inline Vec BlendDir(const Vec& a, const Vec& b, double w) {
    if (!(w > 0)) return Unit(a);
    if (!(w < 1)) return Unit(b);
    const Vec m{a.x + (b.x - a.x) * w, a.y + (b.y - a.y) * w, a.z + (b.z - a.z) * w};
    const Vec u = Unit(m);
    return Dot(u, u) > 0.5 ? u : Unit(b);
}
// Вес залоченной позы: растёт при хвате, падает при отпускании за blendSec.
inline double LockStep(double lock, bool holding, double dt, double sec) {
    if (!(dt > 0)) return lock;
    if (!(sec > 1e-6)) return holding ? 1.0 : 0.0;
    const double next = lock + (holding ? dt : -dt) / sec;
    return next < 0 ? 0 : (next > 1 ? 1 : next);
}
// Выпрямление растёт не быстрее 1/sec в секунду, а падает сразу (отпустили/опустились — снова угол).
inline double RiseLimit(double prev, double target, double dt, double sec) {
    if (!(target > prev)) return target;
    if (!(sec > 1e-6)) return target;
    const double next = prev + (dt > 0 ? dt : 0.0) / sec;
    return next < target ? next : target;
}
// Нормаль хвата с боковой грани (лог 01.11 198.17: левая рука (0.97,0.26), правая на той же кромке (0,-1)) уводит кисть внутрь предмета.
// Если нормаль образует с направлением на игрока угол больше acos(minCos), берём нормаль второй руки (если годится), иначе направление на игрока.
inline Vec SaneNormal(const Vec& n, const Vec& anchor, const Vec& player, const Vec* other, double minCos) {
    const Vec u = Unit(Vec{player.x - anchor.x, 0, player.z - anchor.z});
    const Vec nh = Unit(Vec{n.x, 0, n.z});
    if (Dot(u, u) < 0.5 || Dot(nh, nh) < 0.5 || Dot(nh, u) >= minCos) return n;
    if (other) { const Vec o = Unit(Vec{other->x, 0, other->z}); if (Dot(o, o) > 0.5 && Dot(o, u) >= minCos) return o; }
    return u;
}
// kind — как Traversal::GripKind (0 None, 1 Plane, 2 Edge, 3 Bar). towardPlayer — горизонтальная нормаль от опоры к игроку.
// anchorMinusShoulder — высота точки хвата над плечом (м); NaN (плеча нет) трактуется как вис.
// forceStraight >= 0 подменяет вычисленную прямизну (для сглаживания во времени у вызывающего).
// shape (форма кромки Traversal): 0 — не определена (прежняя поза), 1 — забор (тонкий верх: пальцы остаются загнутыми, выпрямляются ладонь и большой), 2 — угол/толстая кромка
// (ладонь на фасаде, пальцы сгибаются только в основании и ложатся на верх; выпрямление приходит к прежней прямой ладони).
inline Pose Compute(int kind, const Vec& anchor, const Vec& towardPlayer, double anchorMinusShoulder, const Params& p = {}, double forceStraight = -1.0, int shape = 0, const Vec* normal3 = nullptr) {
    Pose out;
    if (kind != 1 && kind != 2) return out;
    const Vec n = Unit(Vec{towardPlayer.x, 0, towardPlayer.z});
    if (Dot(n, n) < 0.5) return out;
    double s = 1.0;
    if (kind == 2) {
        const double d = anchorMinusShoulder == anchorMinusShoulder ? anchorMinusShoulder : p.cornerAbove;
        const double span = p.cornerAbove - p.flatAt;
        double t = span > 1e-9 ? (d - p.flatAt) / span : 0.0;
        t = t < 0 ? 0 : (t > 1 ? 1 : t);
        s = 1.0 - t * t * (3.0 - 2.0 * t);
    }
    if (forceStraight >= 0.0) s = forceStraight > 1.0 ? 1.0 : forceStraight;
    const double tilt = (kind == 2 && shape == 2 ? p.cornerTiltDeg : p.hookTiltDeg) * 3.14159265358979323846 / 180.0, c = std::cos(tilt), sn = std::sin(tilt);
    Vec fEdge{-n.x * sn, c, -n.z * sn}, pEdge{-n.x * c, -sn, -n.z * c};
    // Наклонная опора (фасад отклонён от вертикали): пальцы идут вдоль уклона «вверх по плоскости», ладонь вдавливается в наклонную грань, а не в вертикаль.
    // Горизонтальная нормаль (|ny| < 0.05) даёт ровно прежнюю позу.
    if (normal3 && kind == 2) {
        const Vec n3 = Unit(*normal3);
        if (Dot(n3, n3) > 0.5 && std::fabs(n3.y) >= 0.05) {
            const Vec up{0, 1, 0}; const double k = Dot(up, n3);
            const Vec u = Unit(Vec{up.x - n3.x * k, up.y - n3.y * k, up.z - n3.z * k});
            fEdge = Unit(Vec{u.x * c - n3.x * sn, u.y * c - n3.y * sn, u.z * c - n3.z * sn});
            pEdge = Unit(Vec{-n3.x * c - u.x * sn, -n3.y * c - u.y * sn, -n3.z * c - u.z * sn});
        }
    }
    const Vec fFlat{-n.x, 0, -n.z}, pFlat{0, -1, 0};
    out.fingers = BlendDir(fEdge, fFlat, s);
    Vec pm = BlendDir(pEdge, pFlat, s);
    const double k = Dot(pm, out.fingers);
    out.palm = Unit(Vec{pm.x - out.fingers.x * k, pm.y - out.fingers.y * k, pm.z - out.fingers.z * k});
    const double drop = kind == 2 ? (shape == 1 ? p.fenceDrop : shape == 2 ? p.cornerDrop * (1.0 - s) : 0.0) : 0.0;
    out.wrist = {anchor.x - out.fingers.x * p.wristBack - out.palm.x * p.wristLift,
                 anchor.y - drop - out.fingers.y * p.wristBack - out.palm.y * p.wristLift,
                 anchor.z - out.fingers.z * p.wristBack - out.palm.z * p.wristLift};
    double u = p.edgeCurl + (p.flatCurl - p.edgeCurl) * s;
    const double th = p.edgeThumb + (p.flatThumb - p.edgeThumb) * s;
    if (kind == 2 && shape == 1) u = p.edgeCurl;                       // забор: пальцы остаются загнутыми вниз, как бы ни выпрямлялась ладонь
    if (kind == 2 && shape == 2) {                                      // угол: у основания пальцев сгиб на полную, дальше суставы прямые; к прямой ладони смешиваем
        u = p.cornerCurl + (p.flatCurl - p.cornerCurl) * s;
        out.js[0] = 0; out.js[1] = 1; out.js[2] = out.js[3] = s;
    }
    out.curl[0] = out.curl[1] = out.curl[2] = out.curl[3] = u;
    out.curl[4] = th;
    out.straight = s;
    out.on = true;
    return out;
}
}  // namespace mevr::grip
