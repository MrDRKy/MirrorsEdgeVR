// Задел стену/косяк на бегу (жалоба 15.11): курс быстро возвращается к стику, а мелкий задел угла обходится без потери скорости.
#include "harness.hpp"
#include "../core/drive_core.hpp"
#include <cstdio>
#include <cstdlib>
using namespace mevr;
namespace {
const double kGrPi = 3.14159265358979;
const bool kGrazePrint = std::getenv("MEVR_GRAZE_PRINT") != nullptr;   // замеры в вывод — только по запросу
DriveIn GrazeIdle() {
    DriveIn in; in.head.p = {0, 1.7f, 0}; in.head.q = {0, 0, 0, 1};
    in.hand[0].p = {-0.25f, 1.2f, -0.3f}; in.hand[1].p = {0.25f, 1.2f, -0.3f};
    in.hand[0].q = in.hand[1].q = {0, 0, 0, 1};
    return in;
}
struct GrazeSim {
    trav::World w; trav::BoxWorld bw{&w}; DriveCore core{&bw}; DriveObs obs; DriveOut out;
    GrazeSim() { obs.valid = true; }
    void Tick(const DriveIn& in) { out = core.step(in, obs); DriveObs b; b.valid = true; b.x = out.feet.x; b.feet = out.feet.y; b.z = out.feet.z; b.vx = out.vel.x; b.vy = out.vel.y; b.vz = out.vel.z; obs = b; }
};
struct GrazeResult {
    bool hit = false;            // скорость «вперёд» сорвана упором
    double backT = -1;           // с от упора до курса в пределах 10° от стика
    double side = 0;             // макс. уход тела от прежней линии бега, м
    double fullT = -1;           // с от упора до 93% прежней скорости
    double deg = 0;              // фактический угол бега к оси проёма, °
    double maxTurn = 0;          // макс. поворот вектора скорости за тик после упора (скорость > 1.5 м/с), рад
    double minSpeed = 1e9;       // мин. скорость за 1 с после подхода к косяку, м/с
    double rigJump = 0;          // макс. боковой сдвиг рига (камеры) за тик, м
    bool passed = false;         // тело прошло проём
    int blocks = 0;              // упоров (гашение оси на скорости >3 м/с)
    double vIntoMax = 0;         // макс. скорость в сторону косяка (+x), м/с
};
// Стик отклонён на stickDeg от «вперёд» (−Z) влево; фактический угол бега меньше из-за кривой стика, берём его из скорости.
// Правый косяк двери задевается краем капсулы на overlap м.
GrazeResult RunGrazeDir(double stickDeg, double overlap, double stickSign);
GrazeResult RunGraze(double stickDeg, double overlap) {
    return RunGrazeDir(stickDeg, overlap, -1.0);
}
GrazeResult RunGrazeDir(double stickDeg, double overlap, double stickSign) {
    GrazeSim s; DriveIn in = GrazeIdle();
    const double a = stickDeg * kGrPi / 180.0;
    in.stickL[0] = (float)(stickSign * std::sin(a)); in.stickL[1] = (float)std::cos(a); in.runIntensity = 1;
    for (int i = 0; i < 72 * 4; ++i) s.Tick(in);
    const double sp0 = std::hypot(s.out.vel.x, s.out.vel.z);
    const double dx = s.out.vel.x / sp0, dz = s.out.vel.z / sp0;    // установившееся направление бега = куда ведёт стик
    const double px = s.out.feet.x, pz = s.out.feet.z;
    const double zw = pz - 1.0;                                      // ближняя грань косяка
    const double xArr = px + dx / -dz * (1.0 - 0.30);                // x тела в момент касания
    const double xj = xArr + 0.30 - overlap;
    s.w.boxes.push_back({{xj, 0, zw - 0.2}, {xj + 3.0, 3, zw}});
    GrazeResult r; double t = 0, hitT = 0; r.deg = std::atan2(-dx, -dz) * 180.0 / kGrPi;
    for (int i = 0; i < 72 * 3; ++i) {
        const double vxPrev = s.out.vel.x, vzPrev = s.out.vel.z, rxPrev = s.out.rigOrigin.x, rzPrev = s.out.rigOrigin.z;
        s.Tick(in); t += 1.0 / 72;
        const double sp = std::hypot(s.out.vel.x, s.out.vel.z), spPrev = std::hypot(vxPrev, vzPrev);
        if (t < 1.0) r.minSpeed = std::fmin(r.minSpeed, sp);
        const double rigSide = (s.out.rigOrigin.x - rxPrev) * dz - (s.out.rigOrigin.z - rzPrev) * dx;   // боковой ход камеры за тик
        if (t < 1.0) r.rigJump = std::fmax(r.rigJump, std::fabs(rigSide));
        if (s.out.feet.z < zw - 0.6) r.passed = true;
        const bool hitNow = !r.hit && vzPrev < -3.0 && s.out.vel.z > -0.5;   // сам удар о косяк — не поворот локомоции
        if (hitNow) { r.hit = true; hitT = t; }
        if ((std::fabs(vxPrev) > 3.0 && std::fabs(s.out.vel.x) < 0.5) || hitNow) ++r.blocks;
        r.vIntoMax = std::fmax(r.vIntoMax, s.out.vel.x);
        if (!r.hit) continue;
        if (!hitNow && sp > 1.5 && spPrev > 1.5) r.maxTurn = std::fmax(r.maxTurn, std::acos(std::clamp((s.out.vel.x * vxPrev + s.out.vel.z * vzPrev) / (sp * spPrev), -1.0, 1.0)));
        const double ox = s.out.feet.x - px, oz = s.out.feet.z - pz;
        r.side = std::fmax(r.side, std::fabs(ox * dz - oz * dx));
        const double cosA = sp > 1e-6 ? (s.out.vel.x * dx + s.out.vel.z * dz) / sp : 0;
        if (r.backT < 0 && sp > 1.0 && cosA > std::cos(10.0 * kGrPi / 180.0)) r.backT = t - hitT;
        if (r.fullT < 0 && r.backT >= 0 && sp > 0.93 * sp0) r.fullT = t - hitT;
    }
    return r;
}
}
// Глубокий задел (обойти угол нельзя): упор есть, курс возвращается быстро, но не за один кадр.
TEST(wall_graze_deep_jamb_heading_returns_fast_but_not_in_one_frame) {
    for (double stickDeg : {20.0, 30.0, 40.0}) for (double overlap : {0.15, 0.20}) {
        const GrazeResult r = RunGraze(stickDeg, overlap);
        if (kGrazePrint) std::printf("  [graze-deep] бег под %.0f°, задел %.0f см: упор=%d курс за %.2f с, макс. поворот за тик %.0f°, унос %.2f м, полная скорость через %.2f с\n", r.deg, overlap * 100, (int)r.hit, r.backT, r.maxTurn * 180 / kGrPi, r.side, r.fullT);
        CHECK(r.hit);
        CHECK(r.backT >= 0 && r.backT < 0.30);          // было 0.6 с
        CHECK(r.side < 0.50);                           // было 1.7–1.9 м
        CHECK(r.maxTurn < 15.0 * kGrPi / 180.0);          // курс не перескакивает за кадр
        CHECK(r.fullT >= 0 && r.fullT < 1.0);
    }
}
// Мелкий задел угла (до 8 см): тело обходит угол, скорость не теряется, камера не прыгает вбок.
TEST(wall_graze_shallow_jamb_slips_past_corner_keeping_speed) {
    for (double stickDeg : {0.0, 20.0, 40.0}) for (double overlap : {0.03, 0.08}) {
        const GrazeResult r = RunGraze(stickDeg, overlap);
        if (kGrazePrint) std::printf("  [graze-slip] бег под %.0f°, задел %.0f см: упор=%d мин. скорость %.1f м/с, боковой ход камеры за тик %.1f см, прошёл=%d\n", r.deg, overlap * 100, (int)r.hit, r.minSpeed, r.rigJump * 100, (int)r.passed);
        CHECK(!r.hit);
        CHECK(r.passed);
        CHECK(r.minSpeed > 6.0);
        CHECK(r.rigJump < 0.03);
    }
}
// Стена шире допуска обхода остаётся стеной.
TEST(wall_graze_wide_wall_still_blocks) {
    const GrazeResult r = RunGraze(0.0, 0.25);
    CHECK(r.hit); CHECK(!r.passed);
}

// ---- «Пинг-понг» (T-4EF43132, фидбек 16.11): после правки 15.11 игрока тинало от стены к стене.
struct CorridorResult {
    int blocks = 0;         // упоров о стены (гашение оси на скорости >3 м/с)
    double maxSide = 0;     // макс. боковая скорость, м/с
    double sway = 0;       // размах поперечных колебаний позиции, м
    int flips = 0;          // перемен направления бокового хода (осцилляции «тудой-сюдой»)
    double alongMin = 1e9;  // мин. скорость вдоль коридора, м/с
    bool passed = false;    // прошёл коридор насквозь
};
// Коридор шириной width вдоль −Z; бег на максимальной скорости, стик давит в правую стену на stickDeg.
const bool kCorTrace = std::getenv("MEVR_CORRIDOR_TRACE") != nullptr;
CorridorResult RunCorridor(double stickDeg, double width, double len) {
    GrazeSim s; DriveIn in = GrazeIdle();
    in.runIntensity = 1; in.stickL[0] = 0; in.stickL[1] = 1;
    for (int i = 0; i < 72 * 4; ++i) s.Tick(in);          // разгон без стен
    const double hw = width / 2, z0 = s.out.feet.z;
    s.w.boxes.push_back({{hw, 0, z0 - len}, {hw + 2.0, 3, z0 + 1.0}});
    s.w.boxes.push_back({{-hw - 2.0, 0, z0 - len}, {-hw, 3, z0 + 1.0}});
    const double a = stickDeg * kGrPi / 180.0;
    in.stickL[0] = (float)std::sin(a); in.stickL[1] = (float)std::cos(a);
    CorridorResult r; double t = 0, xMin = 1e9, xMax = -1e9; int sideSign = 0; bool touched = false;
    for (int i = 0; i < 72 * 8; ++i) {
        const double px = s.out.feet.x, vxPrev = s.out.vel.x, vzPrev = s.out.vel.z;
        s.Tick(in); t += 1.0 / 72;
        if (s.out.feet.z < z0 - len + 0.5) { r.passed = true; break; }   // меряем только внутри коридора
        const bool blockedNow = (std::fabs(vxPrev) > 3.0 && std::fabs(s.out.vel.x) < 0.5) || (std::fabs(vzPrev) > 3.0 && std::fabs(s.out.vel.z) < 0.5);
        if (blockedNow) { ++r.blocks; touched = true; }        // первый упор — дальше меряем прижим
        if (s.out.feet.x >= hw - 0.299) touched = true;        // капсула упёрлась в грань (ровно контакт)
        if (touched) r.maxSide = std::fmax(r.maxSide, std::fabs(s.out.vel.x));   // после касания прижим в стену ограничен
        if (kCorTrace && touched) std::printf("    t=%.3f x=%.3f vx=%.2f vz=%.2f blocked=%d\n", t, s.out.feet.x, s.out.vel.x, s.out.vel.z, (int)s.core.trv().groundBlocked());
        if (std::fabs(s.out.vel.x) > 0.5) { const int sg = s.out.vel.x > 0 ? 1 : -1; if (sideSign != 0 && sg != sideSign) ++r.flips; sideSign = sg; }
        xMin = std::fmin(xMin, s.out.feet.x); xMax = std::fmax(xMax, s.out.feet.x);
        r.alongMin = std::fmin(r.alongMin, -s.out.vel.z);
    }
    r.sway = xMax - xMin;
    if (kGrazePrint) std::printf("  [corridor] стик %.0f° в стену, ширина %.2f: упоров %d, макс. боковая %.1f м/с, размах %.2f м, смен курса вбок %d, вдоль мин. %.1f м/с, прошёл=%d\n", stickDeg, width, r.blocks, r.maxSide, r.sway, r.flips, r.alongMin, (int)r.passed);
    return r;
}
// В коридоре игрок не тинается от стены к стене: упоров мало, размах мал, ход вдоль коридора не проваливается.
TEST(wall_corridor_no_pingpong) {
    for (double stickDeg : {20.0, 35.0}) for (double width : {1.4, 2.0}) {
        const CorridorResult r = RunCorridor(stickDeg, width, 25.0);
        CHECK(r.passed);
        CHECK(r.blocks <= 3);
        CHECK(r.flips <= 3);          // не тинается туда-сюда
        CHECK(r.maxSide < 2.5);       // после касания стены прижим в неё ограничен (blockPress)
        CHECK(r.alongMin > 0.6 * 7.2);
    }
}
// Стик постоянно давит в плоскую стену (запрос 19.11/16.11): игрок скользит вдоль, курс не разворачивается в стену.
struct AlongWallResult { int blocks = 0; double vIntoMax = 0; double alongMin = 1e9; double maxTurn = 0; bool passed = false; };
AlongWallResult RunAlongWall(double stickDeg, double faceX) {
    GrazeSim s; DriveIn in = GrazeIdle();
    in.runIntensity = 1; in.stickL[0] = 0; in.stickL[1] = 1;
    for (int i = 0; i < 72 * 4; ++i) s.Tick(in);          // разгон без стены
    const double z0 = s.out.feet.z;
    s.w.boxes.push_back({{faceX, 0, z0 - 20.0}, {faceX + 2.0, 3, z0 + 1.0}});
    const double a = stickDeg * kGrPi / 180.0;
    in.stickL[0] = (float)std::sin(a); in.stickL[1] = (float)std::cos(a);
    AlongWallResult r;
    for (int i = 0; i < 72 * 5; ++i) {
        const double vxPrev = s.out.vel.x, vzPrev = s.out.vel.z;
        s.Tick(in);
        if (s.out.feet.z < z0 - 19.0) { r.passed = true; break; }
        const bool blockedNow = std::fabs(vxPrev) > 3.0 && std::fabs(s.out.vel.x) < 0.5;
        if (blockedNow) ++r.blocks;
        r.vIntoMax = std::fmax(r.vIntoMax, s.out.vel.x);
        r.alongMin = std::fmin(r.alongMin, -s.out.vel.z);
        const double sp = std::hypot(s.out.vel.x, s.out.vel.z), spP = std::hypot(vxPrev, vzPrev);
        if (!blockedNow && sp > 1.5 && spP > 1.5) r.maxTurn = std::fmax(r.maxTurn, std::acos(std::clamp((s.out.vel.x * vxPrev + s.out.vel.z * vzPrev) / (sp * spP), -1.0, 1.0)));
    }
    if (kGrazePrint) std::printf("  [along-wall] стик %.0f° в стену: упоров %d, скорость в стену макс %.1f, вдоль мин. %.1f м/с, поворот за тик %.0f°, прошёл=%d\n", stickDeg, r.blocks, r.vIntoMax, r.alongMin, r.maxTurn * 180 / kGrPi, (int)r.passed);
    return r;
}
TEST(wall_stick_into_flat_wall_slides_along) {
    for (double stickDeg : {20.0, 35.0, 45.0}) {
        const AlongWallResult r = RunAlongWall(stickDeg, 0.35);   // стена в 5 см от капсулы
        CHECK(r.passed);                          // вдоль стены проходит дальше
        CHECK(r.blocks <= 3);                      // не долбится в стену
        CHECK(r.vIntoMax < 1.5);                  // курс не разворачивается в стену
        CHECK(r.alongMin > 0.6 * 7.2);             // ход вдоль стены не проваливается
        CHECK(r.maxTurn < 15.0 * kGrPi / 180.0);   // курс не перескакивает за кадр
    }
}
// Диагональная стена (лестница боксов под ~15-25°, как настоящая геометрия ME, а не вдоль осей):
// задевая углы ступеней на бегу, тело не должно тинаться за уголами slip'ами — обходов мало, камера не дёргается.
struct DiagResult { int slips = 0; double rigJump = 0; double minSpeed = 1e9; double sway = 0; bool passed = false; };
DiagResult RunDiagonal(double faceX0, double faceEnd, int steps) {
    GrazeSim s; DriveIn in = GrazeIdle();
    in.runIntensity = 1; in.stickL[0] = 0; in.stickL[1] = 1;
    for (int i = 0; i < 72 * 4; ++i) s.Tick(in);
    const double z0 = s.out.feet.z, tanv = (faceX0 - faceEnd) / (2.0 * (steps - 1));   // стена сходится к капсуле, но путь открыт
    for (int k = 0; k < steps; ++k)
        s.w.boxes.push_back({{faceX0 - k * 2.0 * tanv, 0, z0 - 2.0 * (k + 1)}, {faceX0 - k * 2.0 * tanv + 2.0, 3, z0 - 2.0 * k}});   // стена наезжает на курс
    DiagResult r; double rigBodyPrev = 0, xMin = 1e9, xMax = -1e9;
    for (int i = 0; i < 72 * 6; ++i) {
        s.Tick(in);
        if (s.out.feet.z < z0 - 2.0 * steps + 0.5) { r.passed = true; break; }
        const double sp = std::hypot(s.out.vel.x, s.out.vel.z);
        r.minSpeed = std::fmin(r.minSpeed, sp);
        const double rigBody = s.out.feet.x - s.out.rigOrigin.x;    // расхождение тело/камера растёт на каждом slip'е
        if (i > 0 && std::fabs(rigBody - rigBodyPrev) > 0.015) ++r.slips;
        rigBodyPrev = rigBody;
        xMin = std::fmin(xMin, s.out.feet.x); xMax = std::fmax(xMax, s.out.feet.x);
    }
    r.sway = xMax - xMin;
    if (kGrazePrint) std::printf("  [diagonal] стена от %.2f к %.2f: slip'ов %d, мин. скорость %.1f, размах %.2f, прошёл=%d\n", faceX0, faceEnd, r.slips, r.minSpeed, r.sway, (int)r.passed);
    return r;
}
TEST(wall_diagonal_staircase_no_slip_chain) {
    for (double faceEnd : {0.25, 0.30}) {
        const DiagResult r = RunDiagonal(1.2, faceEnd, 6);
        CHECK(r.passed);
        CHECK(r.minSpeed > 4.0);      // скорость не проваливается на углах
        CHECK(r.slips <= 6);           // не тинается за каждым углом slip'ом
    }
}
