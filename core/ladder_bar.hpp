#pragma once
// Стержень хвата лестницы/трубы ME (TdLadderVolume) в мире Traversal (x,z горизонталь, y вверх, м).
// Направление — WallNormal объёма (смотрит от стены к игроку), глубина — от линии ступеней вдоль нормали, отдельно для лестницы и трубы.
// Замеры пробы [laddergeo] 13.11: у лестницы есть плита коллизии, её передняя грань +0.18..+0.20 м; у трубы коллизии обычно нет, луч попадает в стену за ней.
#include <algorithm>
#include <cmath>
#include <vector>
#include "../src/shared/gestures/traversal.hpp"
namespace mevr {
struct LadderHit { double lateral = 0, depth = 0; };   // вбок вдоль стены от линии ступеней, м; первая поверхность вдоль нормали, м (+ = к игроку)
struct LadderBarParams { double ladderInset = 0.03, ladderDefault = 0.15, pipeStandoff = 0.22, pipeDefault = 0.20, pipeRecessedWall = -0.10, pipeNativeDepth = 0.30, ladderLateral = 0.15, pipeLateral = 0.15, ladderPlateMin = 0.12, ladderWallGap = 0.12; };
// WallNormal объёма (UE, uu-оси) -> единичная горизонтальная нормаль в мире Traversal (x=UE.y, z=-UE.x); false — нормаль не задана
inline bool LadderNormalFromUe(float uex, float uey, double* nx, double* nz) {
    const double l = std::hypot((double)uex, (double)uey); if (!(l > 0.5) || !std::isfinite(l)) return false;
    *nx = uey / l; *nz = -uex / l; return true;
}
// Глубина стержня от линии ступеней вдоль нормали, м. Лестница (тип 0): ближайшая к игроку поверхность у оси (плита лестницы) минус ladderInset.
// Труба (иначе): самая дальняя поверхность в стороне от оси (стена за трубой) плюс pipeStandoff. Нет правдоподобного попадания — замеренное значение по умолчанию.
inline double LadderBarDepth(int type, const std::vector<LadderHit>& hits, const LadderBarParams& pr = {}) {
    if (type == 0) { bool any = false; double best = 0;
        for (const auto& h : hits) if (std::fabs(h.lateral) <= pr.ladderLateral + 1e-9 && h.depth >= -0.10 && h.depth <= 0.45 && (!any || h.depth > best)) { best = h.depth; any = true; }
        if (!any) return pr.ladderDefault;
        if (best >= pr.ladderPlateMin) return best - pr.ladderInset;   // плита коллизии самой лестницы
        return std::max(pr.ladderDefault, best + pr.ladderWallGap); }   // Escape_p 15.11: у лестницы нет коллизии, луч попал в стену за ней (-8..-1 см) - стержень уходил в стену; держим замеренное положение перекладин и не ближе ladderWallGap к стене
    bool any = false; double best = 0;
    for (const auto& h : hits) if (std::fabs(h.lateral) >= pr.pipeLateral - 1e-9 && h.depth >= -0.25 && h.depth <= 0.35 && (!any || h.depth < best)) { best = h.depth; any = true; }
    // Stormdrain_p 08.12: стена утоплена за линию ступеней (-0.23) — труба не на ней, «стена + отступ» ставил хват у стены. Родное положение трубы ~0.30
    // (тело на трубе в 0.62 м по XYOffsetPipe; в Edge_p труба на 0.30, руки игрока в Stormdrain тянулись на 0.33-0.35).
    if (any && best < pr.pipeRecessedWall) return pr.pipeNativeDepth;
    return any ? best + pr.pipeStandoff : pr.pipeDefault;
}
// Плита хвата: тонкая вдоль нормали (+-2 см), шириной +-halfW вдоль стены, по высоте от нижней ступени -0.3 м до верхней +0.8 м (как раньше)
inline trav::Box LadderBarBox(const trav::V3& step, double nx, double nz, double depth, double halfW, double yLo, double yHi) {
    const double cx = step.x + nx * depth, cz = step.z + nz * depth, px = std::fabs(nz) * halfW, pz = std::fabs(nx) * halfW;
    trav::Box b; b.bar = true; b.min = {cx - px - 0.02, yLo - 0.3, cz - pz - 0.02}; b.max = {cx + px + 0.02, yHi + 0.8, cz + pz + 0.02}; return b;
}
}  // namespace mevr
