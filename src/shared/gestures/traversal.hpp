// traversal.hpp — поджатие капсулы в прыжке, хват любых объектов, лазание (прототип, без зависимостей). См. TRAVERSAL_SPEC.md.
// Единицы — метры, y вверх. Капсула считается AABB (±r по x/z, c±hh по y); движение — по осям со sweep-проверкой,
// поэтому большой dt не пробивает тонкие блоки. Вызывающий (локомоция) задаёт body.vx/vz до step(); модуль обнуляет
// составляющую, в которую упёрлись.
//
// Происхождение решений (изучено 2026-10-12; пути и строки — в TRAVERSAL_SPEC.md «Референсы»):
//  * Burst, лазание (PlayerMovementComponent.cpp: Climb / TickClimbing / FPlayerMovementClimbConstraint::GetDelta):
//    каждый хват — ограничение «рука должна быть в точке хвата». Каждый кадр тело сдвигается на
//    (якорь − рука + PositionOffset), по умолчанию ведёт ПОСЛЕДНЕЕ ограничение (bPrioritizeLastClimbingConstraint).
//    PositionOffset = −(начальный разрыв), поэтому в момент хвата тело не рвётся к якорю, а разрыв гасится
//    (2 м/с + 30% от скорости движения выше 0.5 м/с) — руки не «летят», потом тело не дёргается. Сдвиг ограничен
//    MaxClimbSpeed (20 м/с). Скорость = сглаженный (rate 10) сдвиг/dt — сохраняется при отпускании (бросок).
//    На время лазания капсула сжимается вокруг головы (HeightUnderHead/OverHead 20 см) — ноги не цепляются за уступы,
//    через край перебираешься физически: рука на верхней грани, подтянулся, отпустил — упал сжатым на верх и встал.
//  * Burst, поджатие (SetShrunk / TickFalling): сжатая капсула стоит, пока vz > MinFallStandupVelocity (−1 м/с); потом
//    каждый кадр свип вниз до уровня «стоячих ног» — нашли поверхность → посадка стоячей капсулой ДО касания
//    поджатой. CrouchSmoothOffset гасит скачок опорной точки.
//  * Chakram (MOVEMENT.md «Air-tuck», CAMERA.md): камера на «логической стоячей базе», скачок гасится офсетом
//    (ClimbCameraReturnSpeed = 10); CoyoteTime 0.2 с, JumpBufferTime 0.15 с; сход с уступа без прыжка разжимает сразу.
//  * TRS (PhysClimbing): тело идёт к ладони со скоростью руки (2–6 м/с) — не использовано: Burst ближе к желаемому
//    (руки не видно летящими); ступенька TRS при лазании (MaxClimbUpHeight 30 см) — замена физическому перебору.
//  * Капсула следует за головой (комнатный масштаб): тело = ориг рига + голова; шаг в комнате сдвигает капсулу со
//    sweep'ом, если упёрлись — сдвигается риг.
#pragma once
#include <algorithm>
#include <cmath>
#include <vector>

#include "traversal_params.hpp"

namespace trav {

struct V3 { double x = 0, y = 0, z = 0; };
struct Box { V3 min, max; bool noClimb = false, bar = false; };  // noClimb — не хватать (тег NoClimb); bar — стержень/лестница (хват где угодно)
struct HookPoint { V3 pos; double priority = 1.0; double range = 0.0; };   // приоритет <= 0 — точка выключена; range 0 — общая дальность
struct World { std::vector<Box> boxes; std::vector<HookPoint> hooks; };            // пол — плоскость y=0 (неявно), за пол не хватаются

struct Aabb { double lo[3], hi[3]; };
// 07.12 (пользователь: «авто-перекат или отключение переката»), ключ меню roll.mode -> Params::rollMode.
// 0 — штатно: кувырок по приседу/жесту на высокой посадке; 1 — авто: всегда, когда штатно был бы нужен кувырок (высота
// падения в [rollMinFall, rollMaxFall], капсула помещается); 2 — выкл.: кувырка нет никогда, урон — по прежним правилам приседа.
inline int rollModeOf(double v) { const int m = (int)std::lround(v); return m == 1 || m == 2 ? m : 0; }
inline bool rollModeWants(double mode, bool gesture) { const int m = rollModeOf(mode); return m == 1 ? true : m == 2 ? false : gesture; }
// Авто-кувырок начинается на тике ПОСЛЕ посадки, а урон игра считает на тике посадки: в авто-режиме посадка с высоты
// кувырка уже мягкая (как присед перед касанием), пока не кончилось окно кувырка.
inline bool rollModeAutoSoft(double mode, double sinceLand, double fallM, double rollMinFall, double rollWindow) {
  return rollModeOf(mode) == 1 && sinceLand >= 0 && sinceLand <= rollWindow && fallM >= rollMinFall;
}
inline bool overlapsBar(const Aabb& a, const Box& b) {
  return b.bar && a.hi[0] > b.min.x && a.lo[0] < b.max.x &&
    a.hi[1] > b.min.y && a.lo[1] < b.max.y && a.hi[2] > b.min.z && a.lo[2] < b.max.z;
}
struct Hit { int box = -1; V3 p, n; bool noClimb = false; };
struct WallHit { bool found = false; int axis = -1, sign = 0; double coord = 0, top = 0, gap = 0; };
// Источник мира для Traversal: все запросы к геометрии идут сюда (BoxWorld — список AABB + пол y=0; в игре — трассы движка).
class WorldQuery {
 public:
  virtual ~WorldQuery() = default;
  virtual bool fits(const Aabb& a) const = 0;                                         // капсула без пересечений
  virtual double sweepAxis(const Aabb& a, int axis, double delta) const = 0;          // допустимый сдвиг по оси (того же знака, |.| <= |delta|)
  virtual double groundTop(double x, double z, double r, double yFrom) const = 0;     // верх поверхности под точкой, не выше yFrom
  virtual double surfaceBelow(const Aabb& a) const = 0;                               // верх ближайшей поверхности под капсулой (ниже её низа)
  virtual bool sphereSweep(const V3& a, const V3& b, double r, Hit& h) const = 0;
  virtual bool findFlatAbove(const V3& stop, double searchHeight, double flatSpace, V3& fp) const = 0;
  virtual bool rayFirst(const V3& A, const V3& B, V3& wp, V3& wn) const = 0;
  // Called immediately after the ground ray. Geometry-only worlds have no material restriction.
  virtual bool allowsSlopeSlide(const V3&, const V3&, const V3&, const V3&) const { return true; }
  virtual bool plateFree(const V3& c, double hx, double hy, double hz) const = 0;
  virtual bool barPoint(const V3& P, const V3& D, double maxDist, V3& anchor) const = 0;
  // вертикальные трубы (ME TdLadderVolume тип 1): путь кисти a→b в цилиндре grabR вокруг оси; anchor — точка на поверхности радиуса r, n — нормаль поверхности в ней
  virtual bool pipePoint(const V3&, const V3&, double /*grabR*/, double /*r*/, V3& /*anchor*/, V3& /*n*/) const { return false; }
  virtual WallHit scanWall(const Aabb& a, double contactDist) const = 0;
  virtual bool ladderAt(const Aabb&) const { return false; } // только подтверждённая разметка лестниц
  virtual const std::vector<HookPoint>* hooks() const { return nullptr; }
};
class BoxWorld : public WorldQuery {
 public:
  bool ladderAt(const Aabb& a) const override {
    if (w_) for (const auto& b : w_->boxes) if (overlapsBar(a,b)) return true;
    return false;
  }
  explicit BoxWorld(const World* w = nullptr) : w_(w) {}
  static double len(const V3& v) { return std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z); }
  static V3 lerp3(const V3& a, const V3& b, double t) { return {a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t}; }
  template <class F> void eachBox(F f) const {
    const double big = 1e9;
    f(Box{{-big, -big, -big}, {big, 0.0, big}, true});  // пол
    if (w_) for (const Box& b : w_->boxes) f(b);
  }
  bool fits(const Aabb& a) const override {
    bool ok = true;
    eachBox([&](const Box& b) {
      if (a.hi[0] > b.min.x + 1e-9 && a.lo[0] < b.max.x - 1e-9 && a.hi[1] > b.min.y + 1e-9 && a.lo[1] < b.max.y - 1e-9 &&
          a.hi[2] > b.min.z + 1e-9 && a.lo[2] < b.max.z - 1e-9) ok = false;
    });
    return ok;
  }
  double sweepAxis(const Aabb& a, int axis, double delta) const override {
    double allowed = delta;
    const int o1 = (axis + 1) % 3, o2 = (axis + 2) % 3;
    eachBox([&](const Box& b) {
      const double bl[3] = {b.min.x, b.min.y, b.min.z}, bh[3] = {b.max.x, b.max.y, b.max.z};
      if (!(a.hi[o1] > bl[o1] + 1e-9 && a.lo[o1] < bh[o1] - 1e-9 && a.hi[o2] > bl[o2] + 1e-9 && a.lo[o2] < bh[o2] - 1e-9)) return;
      if (delta > 0 && bl[axis] >= a.hi[axis] - 1e-9) allowed = std::min(allowed, bl[axis] - a.hi[axis]);
      else if (delta < 0 && bh[axis] <= a.lo[axis] + 1e-9) allowed = std::max(allowed, bh[axis] - a.lo[axis]);
    });
    return allowed;
  }
  double groundTop(double x, double z, double r, double yFrom) const override {
    double top = 0.0;
    if (w_) for (const Box& b : w_->boxes)
      if (x + r > b.min.x && x - r < b.max.x && z + r > b.min.z && z - r < b.max.z && b.max.y <= yFrom) top = std::max(top, b.max.y);
    return top;
  }
  double surfaceBelow(const Aabb& a) const override {
    double top = 0.0;
    if (w_) for (const Box& b : w_->boxes)
      if (a.hi[0] > b.min.x + 1e-9 && a.lo[0] < b.max.x - 1e-9 && a.hi[2] > b.min.z + 1e-9 && a.lo[2] < b.max.z - 1e-9 && b.max.y <= a.lo[1] + 1e-6) top = std::max(top, b.max.y);
    return top;
  }
  static double comp(const V3& v, int i) { return i == 0 ? v.x : i == 1 ? v.y : v.z; }
  WallHit scanWall(const Aabb& a, double contactDist) const override {
    WallHit r;
    double best = contactDist + 1e-9;
    eachBox([&](const Box& b) {
      if (b.noClimb) return;   // пол и помеченные noClimb (как NoWallJump у Chakram)
      if (!(a.hi[1] > b.min.y + 1e-9 && a.lo[1] < b.max.y - 1e-9)) return;
      for (int k = 0; k < 3; k += 2) {
        const int o = 2 - k;
        if (!(a.hi[o] > comp(b.min, o) + 1e-9 && a.lo[o] < comp(b.max, o) - 1e-9)) continue;
        const double gp = comp(b.min, k) - a.hi[k], gm = a.lo[k] - comp(b.max, k);
        if (gp >= -1e-6 && gp < best) { best = gp; r.axis = k; r.sign = -1; r.coord = comp(b.min, k); r.top = b.max.y; r.gap = gp; r.found = true; }
        if (gm >= -1e-6 && gm < best) { best = gm; r.axis = k; r.sign = 1; r.coord = comp(b.max, k); r.top = b.max.y; r.gap = gm; r.found = true; }
      }
    });
    return r;
  }
  bool barPoint(const V3& P, const V3& D, double maxDist, V3& anchor) const override {
    double best = maxDist;
    bool found = false;
      for (const Box& b : w_->boxes) {
        if (!b.bar) continue;
        for (int i = 0; i <= 30; ++i) {
          const V3 s{P.x + D.x * 0.01 * i, P.y + D.y * 0.01 * i, P.z + D.z * 0.01 * i};
          if (boxDist(b, s) > 0.03) continue;
          V3 q;
          closestOnBox(b, s, q);
          const double d = len({q.x - P.x, q.y - P.y, q.z - P.z});
          if (d < best) { best = d; anchor = q; found = true; }
          break;
        }
      }
    return found;
  }
  const std::vector<HookPoint>* hooks() const override { return w_ ? &w_->hooks : nullptr; }
  static double boxDist(const Box& b, const V3& p) {
    const double cx = std::clamp(p.x, b.min.x, b.max.x), cy = std::clamp(p.y, b.min.y, b.max.y), cz = std::clamp(p.z, b.min.z, b.max.z);
    return len({p.x - cx, p.y - cy, p.z - cz});
  }
  static void closestOnBox(const Box& b, const V3& p, V3& out) {
    const double cx = std::clamp(p.x, b.min.x, b.max.x), cy = std::clamp(p.y, b.min.y, b.max.y), cz = std::clamp(p.z, b.min.z, b.max.z);
    out = {cx, cy, cz};
    if (p.x == cx && p.y == cy && p.z == cz) {  // внутри блока: ближайшая грань
      const double d[6] = {p.x - b.min.x, b.max.x - p.x, p.y - b.min.y, b.max.y - p.y, p.z - b.min.z, b.max.z - p.z};
      int k = 0;
      for (int j = 1; j < 6; ++j) if (d[j] < d[k]) k = j;
      if (k == 0) out.x = b.min.x; else if (k == 1) out.x = b.max.x; else if (k == 2) out.y = b.min.y;
      else if (k == 3) out.y = b.max.y; else if (k == 4) out.z = b.min.z; else out.z = b.max.z;
    }
  }
  static V3 boxNormal(const Box& b, const V3& p, const V3& q) {
    const V3 v{p.x - q.x, p.y - q.y, p.z - q.z};
    const double ax = std::fabs(v.x), ay = std::fabs(v.y), az = std::fabs(v.z);
    if (ax + ay + az > 1e-12) {
      if (ax >= ay && ax >= az) return {v.x > 0 ? 1.0 : -1.0, 0, 0};
      if (ay >= az) return {0, v.y > 0 ? 1.0 : -1.0, 0};
      return {0, 0, v.z > 0 ? 1.0 : -1.0};
    }
    const double d[6] = {p.x - b.min.x, b.max.x - p.x, p.y - b.min.y, b.max.y - p.y, p.z - b.min.z, b.max.z - p.z};
    int k = 0;
    for (int j = 1; j < 6; ++j) if (d[j] < d[k]) k = j;
    const V3 nn[6] = {{-1, 0, 0}, {1, 0, 0}, {0, -1, 0}, {0, 1, 0}, {0, 0, -1}, {0, 0, 1}};
    return nn[k];
  }
  bool sphereSweep(const V3& a, const V3& b, double r, Hit& h) const override {
    const int n = std::max(1, (int)std::ceil(len({b.x - a.x, b.y - a.y, b.z - a.z}) / 0.005));
    for (int i = 0; i <= n; ++i) {
      const V3 s = lerp3(a, b, double(i) / n);
      int bi = -1;
      double best = r + 1e-12;
      for (size_t k = 0; k < w_->boxes.size(); ++k) {
        const double d = boxDist(w_->boxes[k], s);
        if (d <= best) { best = d; bi = (int)k; }
      }
      if (bi >= 0) {
        V3 q;
        closestOnBox(w_->boxes[bi], s, q);
        h = {bi, q, boxNormal(w_->boxes[bi], s, q)};
        h.noClimb = w_->boxes[bi].noClimb;
        return true;
      }
    }
    return false;
  }
  static bool inside(const Box& b, const V3& p, double e = 1e-9) {
    return p.x > b.min.x + e && p.x < b.max.x - e && p.y > b.min.y + e && p.y < b.max.y - e && p.z > b.min.z + e && p.z < b.max.z - e;
  }
  // площадка (верх блока) над точкой stop: от stop.y-1 см до +searchHeight, самая нижняя со свободным местом над ней
  bool findFlatAbove(const V3& stop, double searchHeight, double flatSpace, V3& fp) const override {
    double bestY = 1e18;
    for (const Box& b : w_->boxes) {
      if (!(stop.x > b.min.x && stop.x < b.max.x && stop.z > b.min.z && stop.z < b.max.z)) continue;
      const double top = b.max.y;
      if (top < stop.y - 0.01 - 1e-9 || top > stop.y + searchHeight + 1e-9 || top >= bestY) continue;
      bool free = true;
      for (const Box& c : w_->boxes)
        if (stop.x > c.min.x && stop.x < c.max.x && stop.z > c.min.z && stop.z < c.max.z && c.min.y < top + flatSpace - 1e-9 && c.max.y > top + 0.01 + 1e-9) free = false;
      if (free) bestY = top;
    }
    if (bestY > 1e17) return false;
    fp = {stop.x, bestY, stop.z};
    return true;
  }
  // горизонтальный луч A->B: первая грань блока; начало внутри блока — не считается (bStartPenetrating)
  bool rayFirst(const V3& A, const V3& B, V3& wp, V3& wn) const override {
    double bestT = 2.0;
    for (const Box& b : w_->boxes) if (inside(b, A, 0.0)) return false;
    for (const Box& b : w_->boxes) {
      const double a0[3] = {A.x, A.y, A.z}, d0[3] = {B.x - A.x, B.y - A.y, B.z - A.z};
      const double lo[3] = {b.min.x, b.min.y, b.min.z}, hi[3] = {b.max.x, b.max.y, b.max.z};
      double t0 = 0, t1 = 1;
      int axis = -1;
      double sgn = 0;
      bool miss = false;
      for (int i = 0; i < 3 && !miss; ++i) {
        if (std::fabs(d0[i]) < 1e-12) { if (a0[i] < lo[i] || a0[i] > hi[i]) miss = true; continue; }
        double ta = (lo[i] - a0[i]) / d0[i], tb = (hi[i] - a0[i]) / d0[i], s = -1;
        if (ta > tb) { std::swap(ta, tb); s = 1; }
        if (ta > t0) { t0 = ta; axis = i; sgn = s; }
        t1 = std::min(t1, tb);
        if (t0 > t1) miss = true;
      }
      if (miss || axis < 0 || t0 >= bestT) continue;
      bestT = t0;
      wp = {A.x + d0[0] * t0, A.y + d0[1] * t0, A.z + d0[2] * t0};
      wn = {axis == 0 ? sgn : 0, axis == 1 ? sgn : 0, axis == 2 ? sgn : 0};
    }
    return bestT <= 1.0;
  }
  bool plateFree(const V3& c, double hx, double hy, double hz) const override {
    for (const Box& b : w_->boxes)
      if (c.x + hx > b.min.x + 1e-9 && c.x - hx < b.max.x - 1e-9 && c.y + hy > b.min.y + 1e-9 && c.y - hy < b.max.y - 1e-9 &&
          c.z + hz > b.min.z + 1e-9 && c.z - hz < b.max.z - 1e-9) return false;
    return true;
  }
 private:
  const World* w_;
};

struct Hand { V3 pos; bool grip = false, trigger = false; V3 dir{0, 0, 0}; };  // dir — куда смотрит ладонь (мир); нулевой — «голова→рука»  // pos — трекинг-пространство: x,z от начала рига, y над полом (базой)

struct Body {
  double x = 0, c = 0.9, z = 0;      // центр капсулы
  double vx = 0, vy = 0, vz = 0;     // вызывающий задаёт vx,vz (локомоция) до step()
  double hh = 0.9, r = 0.3;
  bool grounded = false, tucked = false, climbing = false;
};

struct Input {
  double dt = 0;
  double timeScale = 1.0;      // слоумо: физика/режимы движения идут во внутриигровом времени dt*timeScale; жесты и история рук — в реальном dt
  bool jump = false;
  double jumpSwing = -1;       // интенсивность взмаха 0..1 в момент прыжка; <0 — сила прыжка не масштабируется (jumpForceMin/Max)
  V3 head{0, 1.7, 0};          // трекинг (x,z; y — рост головы)
  Hand hand[2];
  double fx = 0, fz = -1;      // горизонтальный курс головы в мире (единичный)
  double stickX = 0, stickY = 0;   // стик движения: X вправо, Y вперёд
  bool stickClick = false;     // нажатие стика (дэш)
  bool crouch = false;         // присед/подкат кнопкой (альтернатива движению головы вниз)
  double moveIntent = 0;       // 0..1 намерение бежать (взмахи/стик) — для wallrun
};

struct Events {  // события последнего step() — для хаптики/звука/камеры
  bool rolled = false;
  bool crouchBegan = false;   // присед на земле начат (физический присед/кнопка)
  bool jumped = false, landed = false, tuckBegan = false, tuckEnded = false, released = false;
  bool grabbed[2] = {false, false};
  bool gripMagnet[2] = {false, false};   // хват взят магнитом (gripMagnetR), а не обычным поиском
  bool gripMissed[2] = {false, false};   // хват сжат, но опоры не нашли (причина — gripMissWhy/N/P; не чаще раза в 0.4 с на руку)
  bool dashed = false, dashEnded = false, slideBegan = false, slideEnded = false, wallJumped = false, wallKicked = false, hangJumped = false, diveBegan = false, heroLanded = false, glideBegan = false, glideEnded = false, hookCaptured = false, hookRopeBegan = false, hookEnded = false, hookPulled = false, wallRunBegan = false, wallRunEnded = false, bounced = false;
  double landSpeed = 0;  // м/с вниз при посадке
};

class Traversal {
 public:
  Traversal(const Params& p, const World* w) : p_(p), w_(w), own_(w) {}
  void useQuery(const WorldQuery* wq) { ext_ = wq; }   // внешний источник мира (трассы игры); nullptr — вернуться к World
  Body body;
  Events events;
  enum class Mode { Free, Dash, Slide, Dive, Glide, Pull, WallRun };
  int slideEndWhy = 0;   // диагностика: 1 стена, 2 сошли с края, 3 скорость, 4 присед/голова, 5 кувырок, 6 слишком долго в воздухе
  double slideDbgNy = 1, slideDbgMinNy = 1, slideDbgAirT = 0, slideDbgLen = 0; int slideDbgEdges = 0;   // диагностика конца подката: нормаль пола, самый крутой уклон, время в полёте с краёв, длина, число краёв
  // диагностика глайда: поза «Т» распознана (даже если вход заблокирован), доля удержания 0..1, мешает ли высота/земля
  bool glidePoseOk() const { return glidePoseOk_; }
  double glideHoldFrac() const { return glideNeed_ > 0 ? std::min(1.0, glideHold_ / glideNeed_) : 1.0; }
  bool glideHeightBlocked() const { return !body.grounded && heightBelow() < p_.glideMinHeight; }
  // Кувырок с вращением (rollSpin): тангаж вперёд, рад, 0..2π по сглаженной кривой за rollSpinTime; 0 вне кувырка. Применять к виду вокруг головы.
  double rollSpinPitch() const { if (rollSpinT_ < 0 || p_.rollSpinTime <= 0) return 0; const double u = std::min(1.0, rollSpinT_ / p_.rollSpinTime); return 2 * 3.14159265358979 * u * u * (3 - 2 * u); }
  double roll() const { return roll_; }   // крен камеры, рад: > 0 — по часовой (правое плечо вниз). Применять к виду вокруг головы.
  bool glideViaTrigger() const { return glideViaTrig_; }   // диагностика: глайд включён триггерами (иначе позой рук)
  bool wallRunWallRight() const { return mode_ == Mode::WallRun && (runAxis_ == 0 ? runSign_ * runDir_ : -runSign_ * runDir_) > 0; }   // стена справа от бегущего
  V3 wallRunNormal() const { return mode_ != Mode::WallRun ? V3{} : (runAxis_ == 0 ? V3{(double)runSign_, 0, 0} : V3{0, 0, (double)runSign_}); }   // нормаль стены (от стены) — для крена камеры/визуала
  enum class HookState { Idle, Captured, Rope, Pull };
  HookState hookState() const { return hookState_; }
  int hookHand() const { return hookState_ == HookState::Idle ? -1 : hookHand_; }
  V3 hookAnchor() const { return hookAnchor_; }
  int hookAim(int hand) const { return hand == 0 || hand == 1 ? aim_[hand] : -1; }   // индекс точки World::hooks под прицелом руки или −1
  double hookStrain() const { return hookStrain_; }   // 0..1 натяжение верёвки (хаптика)
  double hookRopeLength() const { return ropeLen_; }
  double landKeepDecel() const { return landKeepDecel_; }   // м/с², которыми ХОСТ гасит скорость в окне landKeep (хук 3; после глайда 0 — тормозит сам модуль)
  double surfaceBelowM() const { return heightBelow(); }   // расстояние от ног до поверхности под телом, м (для анимаций: волт над препятствием)
  double lastFallHeight() const { return lastFallH_; }   // высота последнего падения, м (для лога/кувырка)
  bool slidingNow() const { return mode_ == Mode::Slide && !rolling_; }
  bool slopeSlidingNow() const { return slidingNow() && slopeSliding_; }
  double landKeep() const { return landKeepT_; }   // >0 — после посадки с хука: локомотив не разворачивает скорость стиком (инерция качания)
  bool softLanding() const { return time_ - softT_ <= p_.softWindow || mode_ == Mode::Slide || prevCrouch_ || rollModeAutoSoft(p_.rollMode, time_ - lastLandT_, lastFallH_, rollMinFallNow(), p_.rollWindow); }   // присед/подкат на посадке: урон от падения гасится (в ME — перекат)
  const char* springProf() const { return springProf_; }
  void springEdges(double* e1, double* e2) const { *e1 = springE_[0]; *e2 = springE_[1]; }
  void bounceDbg(double* since, double* seenAge, bool* used) const { *since = sinceGround_; *seenAge = time_ - bounceSeenT_; *used = bounceUsed_; }
  double wallKickTop() const { return kickTop_; }   // высота верха стены последнего отпрыга над ногами, м (диагностика)
  void wallKickDbg(double* d1, double* d2, double* into, double* face) const { *d1 = kickD_[0]; *d2 = kickD_[1]; *into = kickInto_; *face = kickFace_; }
  int wallKickWhy() const { return kickWhy_; }   // отказ отпрыга вверх (0 ок; 1 выкл; 2 замок; 3-4 нет стены на поясе/выше; 6 пол/скат; 7 не одна стена; 8 медленно; 9 взгляд; 11 лестница; 12 кромка в пределах рук (хват); 13 рядом доступный хват; 14 выключен у двери; 15 уже держимся; 16 нет курса головы; 17 авто в полёте: стена далеко)
  bool kickFlat() const { return kickFlat_; }
  double kickClingLeft() const { return kickClingT_; }
  bool springNear() const { return springNear_; }   // диагностика: при прыжке с земли первый уступ найден, а второй/условия — нет
  int wallRunEndWhy() const { return runEndWhy_; }   // почему сошли с воллрана: 1 препятствие по ходу, 2 пол/потолок, 3 взгляд, 4 макс. время, 5 потеря стены, 6 потеря намерения, 7 прыжок, 8 прервано извне
  struct VentInfo { double hh, gapUp; bool compressed, standFits; double r = 0, gx0 = 0, gx1 = 0, gz0 = 0, gz1 = 0; bool standRoomSweep = false, standPlayOk = false, grounded = false, crouchHeld = false, jumped = false; double stuckLowT = 0; int prof = 0, mode = 0; int freeExit = 0; double tuckGroundT = 0; int guardFixes = 0; bool climbing = false; };   // проба вентиляции: сжатая капсула на земле, сколько места над ней (м, до 1) и поместился бы полный рост; диагностика T-92B1766B: какой именно затвор мешает встать (sweep roomToStand / люфт standPlay / застрял-сжат таймер / флаги тела)
  VentInfo ventInfo() const { VentInfo v{body.hh, 0, body.hh < p_.standHH - 1e-6, false}; v.gapUp = std::fabs(q()->sweepAxis(aabb(), 1, 1.0)); v.r = body.r; v.gx0 = std::fabs(q()->sweepAxis(aabb(), 0, -1.0)); v.gx1 = std::fabs(q()->sweepAxis(aabb(), 0, 1.0)); v.gz0 = std::fabs(q()->sweepAxis(aabb(), 2, -1.0)); v.gz1 = std::fabs(q()->sweepAxis(aabb(), 2, 1.0)); v.standFits = standFitsNow(); v.standRoomSweep = roomToStand(); v.standPlayOk = standPlay(body.x, (body.c - body.hh) + p_.standHH, body.z, p_.standHH, p_.standR); v.grounded = body.grounded; v.crouchHeld = crouchHeld_; v.jumped = jumped_; v.stuckLowT = stuckLowT_; v.prof = (int)prof_; v.mode = (int)mode_; v.freeExit = freeExit_; v.tuckGroundT = tuckGroundT_; v.guardFixes = tuckGuardFixes_; v.climbing = body.climbing; return v; }
  // 26.11 [stuck-tuck]: где freeStep вышел в последнем тике (0 — freeStep не вызывался: лазание/другой режим; 1 склон-подкат на посадке, 2 удержан присед,
  // 3 стоим (Stand), 4 standAt встал, 5 застрял-сжат встал, 6 unfold (встать нельзя), 7 присед в воздухе, 8 воздух без прыжка, 9 воздух после прыжка)
  static const char* freeExitName(int c) { static const char* n[10] = {"нет", "склон", "присед", "стоя", "standAt", "stuckLow", "unfold", "присед-воздух", "воздух", "воздух-прыжок"}; return n[(c >= 0 && c <= 9) ? c : 0]; }
  enum VentLowCause { VentLowOk = 0, VentLowCrouch = 1, VentLowCeiling = 2, VentLowTight = 3, VentLowGrounded = 4, VentLowStandAt = 5 };   // T-92B1766B: причина низкой капсулы сразу после посадки, одно имя на каждый затвор
  // Классификация по подготовленным полям VentInfo; первое совпадение выигрывает. svcGrounded — флаг земли сервиса (o.grounded); lowT — сколько секунд уже сжаты на земле после посадки.
  static int ventLowCause(const VentInfo& v, bool svcGrounded, double lowT) {
    if (!v.grounded || !svcGrounded) return VentLowGrounded;   // событие посадки есть, а флаг земли тела/сервиса не подтверждён
    if (v.crouchHeld) return VentLowCrouch;                    // настоящий ручной присед — норма, не аномалия
    if (!v.standFits) return v.standRoomSweep ? VentLowTight : VentLowCeiling;   // fits — авторитет по потолку (лог 01.11, T-92B1766B): не помещается стоя; согласный sweep = потолок, несогласный = теснота/стены (r и зазоры x/z в логе уточняют)
    if (!v.standPlayOk || v.stuckLowT > 0 || lowT > 0.6) return VentLowStandAt;   // fits открыт, но не встали (прямо сейчас — люфт/застрял-сжат, или за 0.6 с так и не встали — отказ standAt)
    return VentLowOk;                                          // все врата открыты: вставание ещё в процессе (норма первых тиков)
  }
  static const char* ventLowCauseName(int c) { static const char* n[6] = {"ok", "crouch", "ceiling", "tight", "grounded", "standAt"}; return n[(c >= 0 && c <= 5) ? c : 0]; }
  // проба «в проёме ли мы» (только чтение, MEVR_VENTRAY=1): 3x3 вертикальных тонких коробок высотой в капсулу, сдвинутых на {-d,0,+d} по x и z, пускаются вверх и вниз; расстояния в м (до 1.0), 0 = упёрлись/внутри
  struct VentRays { double up[9], dn[9]; bool inside, fitsStandR; double d; };
  VentRays ventRays() const {
    VentRays v{}; v.d = std::max(0.05, body.r * 0.9);
    int k = 0; for (int ix = -1; ix <= 1; ++ix) for (int iz = -1; iz <= 1; ++iz, ++k) {
      const Aabb a = aabb(body.x + ix * v.d, body.c, body.z + iz * v.d, body.hh, 0.01);
      v.up[k] = std::fabs(q()->sweepAxis(a, 1, 1.0)); v.dn[k] = std::fabs(q()->sweepAxis(a, 1, -1.0)); }
    v.inside = !fits(body.x, body.c, body.z, body.hh, body.r);
    v.fitsStandR = fits(body.x, (body.c - body.hh) + p_.standHH, body.z, p_.standHH, p_.standR);
    return v; }
  bool crouchHeld() const { return crouchHeld_; }
  int ventDucks() const { return ventDucks_; }   // 08.12 (3): сколько раз капсула пригнулась под низкий край (moveH)
  bool airFromVent() const { return airFromVent_; }
  // 08.12 (3): порог высоты для кувырка — после схода с края из-под низкого потолка (выпадение из вентиляции) ниже, ventRollMinFall
  double rollMinFallNow() const { return airFromVent_ ? std::min(p_.rollMinFall, p_.ventRollMinFall) : p_.rollMinFall; }   // вход приседа этого тика (для лога «присед на земле»)
  double headGap() const { return std::fabs(q()->sweepAxis(aabb(), 1, 2.0)); }   // свободно над капсулой, м (до 2); sweep и fits в вентиляции расходились (лог 01.11: «места 0.62 м», а «стоя помещается»), поэтому место считаем по нему
  bool roomToStand() const { return 2.0 * body.hh + headGap() >= 2.0 * p_.standHH - 0.03; }   // полный рост помещается под потолком над этой капсулой (по sweep вверх)
  bool standFitsNow() const { return fits(body.x, (body.c - body.hh) + p_.standHH, body.z, p_.standHH, p_.standR); }   // стоячая капсула помещается на этом месте (по fits) — авторитет по потолку, когда sweep/fits расходятся (лог 01.11, T-92B1766B)
  double ceilingY() const { const double g = headGap(); return g >= 1.99 ? std::nan("") : body.c + body.hh + g; }   // потолок над капсулой (м) или NaN, если над ней свободно
  int wallRunBypassCount() const { return runBypass_; }   // сколько раз за этот воллран обошли мелкое препятствие
  int wallRunWhy() const { return runWhy_; }       // почему не вошли на стену в последней попытке (0 — нет попытки/вошли; 1 цель/кулдаун, 2 намерение, 3 та же стена, 4 скорость, 5 угол, 6 взгляд, 7 высота/верх стены)
  void setParams(const Params& pp) { p_ = pp; }
  const Params& params() const { return p_; }
  // адаптер игры: пока телом владеет игра, подтягиваем тело модуля к её состоянию (base — высота ног, мир)
  void syncFromGame(double x, double base, double z, double vx, double vy, double vz, bool grounded) {
    body.x = x; body.z = z; body.c = base + cOff_; body.vx = vx; body.vy = vy; body.vz = vz; body.grounded = grounded;
  }
  bool glidePoseNow(const Input& in) const { return glideTPose(in, true).ok; }   // поза «Т» распознана сейчас (без удержания), независимо от glideEnabled
  Mode mode() const { return mode_; }
  bool ownsVelocity() const { return body.climbing || mode_ != Mode::Free || hookState_ == HookState::Rope; }   // true — локомотив не должен писать body.vx/vz
  double speedScale() const {
    const double dive = heroLock_ > 0 ? p_.diveLandSpeedScale : 1.0;
    return (body.grounded && body.tucked && crouchHeld_ && mode_ != Mode::Slide) ? dive * p_.crouchWalkScale : dive;   // присед на земле идёт медленнее
  }   // множитель скорости движения (окно после посадки с пикирования)
  bool groundBlocked() const { return hBlock_; }                 // в последнем шаге тело на земле упёрлось в стену по горизонтали
  double sinceGroundBlock() const { return time_ - hBlockT_; }   // секунд с последнего такого упора
  int shuttleBlocks() const { return shuttleCnt_; }               // сколько раз упоры чередовались стена↔противоположная стена за короткое окно («пинг-понг», T-4EF43132)
  double groundBlockNx() const { return hBlockAxis_ == 0 ? -(double)hBlockSign_ : 0.0; }   // нормаль последнего наземного упора (от стены), действует в окне упора
  double groundBlockNz() const { return hBlockAxis_ == 2 ? -(double)hBlockSign_ : 0.0; }
  double airLock() const { return airLock_; }   // >0 — воздушное управление заблокировано (после дэша/wall-jump)
  bool holding(int i) const { return grab_[i]; }
  V3 handWorldOf(const Hand& h) const { return handWorld(h); }
  enum GripKind { GripNone = 0, GripPlane, GripEdge, GripBar, GripPipe };   // GripPipe — вертикальная труба (нормаль хвата = нормаль поверхности трубы в точке)
  // Форма кромки (только для GripEdge): тонкий верх (забор, перила) против толстой кромки/угла уступа. Определяется один раз при поиске хвата (classifyEdge).
  enum EdgeShape { ShapeUnknown = 0, ShapeFence, ShapeCorner };
  struct EdgeInfo { int shape = ShapeUnknown; double thick = -1; int sides = 0; };   // thick — толщина верха вдоль нормали, м (−1 — не измерена/старт луча внутри); sides: бит0/бит1 — кромка продолжается вбок на +t/−t (для лога)
  EdgeInfo gripEdgeInfoOf(int i) const { return grab_[i] && kind_[i] == GripEdge ? info_[i] : EdgeInfo{}; }
  GripKind gripKindOf(int i) const { return grab_[i] ? kind_[i] : GripNone; }   // что схвачено: кромка (угол), плоскость сверху, стержень — для позы кисти
  int gripMissWhy(int i) const { return gripMissWhy_[i]; }   // причина последнего «хват сжат, опоры нет» (см. noteWhy)
  V3 gripMissNormal(int i) const { return gripMissN_[i]; }
  V3 gripMissPoint(int i) const { return gripMissP_[i]; }
  V3 gripMissHand(int i) const { return gripMissHand_[i]; }
  V3 gripNormal3Of(int i) const { return grab_[i] ? nrm3_[i] : V3{}; }            // полная (с наклоном) нормаль опоры; на горизонтальной стене совпадает с gripNormalOf
  V3 gripNormalOf(int i) const { return grab_[i] ? nrm_[i] : V3{}; }            // горизонтальный единичный вектор от опоры к игроку (кромка — нормаль стены, плоскость — против взгляда ладони); у стержня нулевой
  V3 anchorOf(int i) const { return anchor_[i]; }   // точка хвата (мир): здесь рисовать руку, пока держимся
  bool airCrouchActive() const { return !body.grounded && crouchThisAir_ && time_ - crouchAirT_ < 0.15; }   // игрок приседает в воздухе (кнопка или голова вниз)
  void setBounceBlock(bool b) { bounceBlock_ = b; }
  double baseY() const { return body.c - cOff_; }  // «стоячая база» (ноги стоя / пол трекинга)
  // что рисовать: ориг рига в мире (x,z — от головы) и высота базы, со сглаженным офсетом камеры
  V3 renderRig() const { return {body.x - head_.x + cam_.x, baseY() + cam_.y, body.z - head_.z + cam_.z}; }
  void teleport(double x, double base, double z) {
    body = Body{}; body.x = x; body.z = z; body.c = base + p_.standHH; body.hh = p_.standHH; body.r = p_.standR;
    cOff_ = p_.standHH; prof_ = Stand;
    for (int i = 0; i < 2; ++i) { grab_[i] = false; offset_[i] = V3{}; anchor_[i] = V3{}; }
    order_.clear(); hasPrev_[0] = hasPrev_[1] = false;
    sinceGround_ = 0;
    slopeSliding_ = false;
    time_ = 0; roll_ = 0; airCrouchT_ = -1e9; glideEndT_ = -1e9; hookEndT_ = -1e9; landRedirectT_ = 0; runAssist_ = glideLandPending_ = glideNeedRelease_ = airCrouchKey_ = false; landKeepT_ = tapUntil_ = 0; slideMinT_ = p_.slideMinTime; relT_[0] = relT_[1] = capPress_[0] = capPress_[1] = aimMemT_[0] = aimMemT_[1] = -1e9; aimMem_[0] = aimMem_[1] = -1; glideRight_ = 1; runWhy_ = 0; headInit_ = false; head_ = V3{0, 1.7, 0}; cam_ = V3{}; mode_ = Mode::Free; slideT_ = slideCd_ = 0; headN_ = 0; prevCrouch_ = false; wallRunCd_ = runT_ = runLost_ = runIntentLost_ = 0; runEndT_ = -1e9; hookState_ = HookState::Idle; hookCd_ = hookT_ = ropeLen_ = hookStrain_ = hookBlocked_ = pullT_ = 0; aim_[0] = aim_[1] = -1; prevTrig_[0] = prevTrig_[1] = false; regrabLock_ = lowGravT_ = heroLock_ = diveCd_ = diveV_ = glideHold_ = glideGrace_ = glideT_ = glideBank_ = 0; wallAxis_ = -1; wallLockOn_ = false; handH_[0].n = handH_[1].n = bodyH_.n = 0; dashT_ = dashCd_ = airLock_ = 0; dashCharges_ = p_.dashAirCharges; prevClick_ = false; kickAirLock_ = false; kickWhy_ = 0; kickClingT_ = 0; memT_[0] = memT_[1] = -1e9; softT_ = -1e9; crouchAirT_ = -1e9; rollSpinT_ = -1; jumpBuf_ = 0;  jumpedSinceGround_ = false; jumped_ = false; bounceSeenT_ = -1e9; bounceUsed_ = false; kickTurnUsed_ = true; kickT_ = -1e9;
    events = Events{};
  }
  // для тестов/внешнего кода: перевести в поджатый профиль на месте (центр сохраняется)
  void enterTuck() { if (prof_ == Stand) { prof_ = Tuck; body.tucked = true; body.hh = p_.tuckHH; body.r = p_.tuckR; } }
  // 28.11: страж «маленький» — принудительно отпустить присед (сброс залипшего удержания/липкости) и встать, если можно
  void releaseCrouch() { crouchDownT_ = -1e9; crouchHeld_ = false; if (prof_ != Stand && body.grounded && !body.climbing) standAt(body.c - body.hh); }
  struct CrouchDiag { bool held, sticky; double time, downT; int prof, freeExit; };
  CrouchDiag crouchDiag() const { return {crouchHeld_, time_ - crouchDownT_ < 0.25, time_, crouchDownT_, (int)prof_, freeExit_}; }

  void step(const Input& in) {
    if (!(in.dt > 0) || !std::isfinite(in.dt)) return;
    const double dt = std::min(in.dt, 0.25);
    const double gdt = dt * (std::isfinite(in.timeScale) ? std::clamp(in.timeScale, 0.05, 1.0) : 1.0);   // внутриигровой dt (слоумо)
    time_ += dt;
    events = Events{};
    const double k = std::exp(-p_.camReturnSpeed * dt);
    cam_.x *= k; cam_.y *= k; cam_.z *= k;
    if (in.jump) {
      jumpBuf_ = p_.jumpBufferTime;
      if (!jumpPrev_) jumpPressH_ = body.grounded ? 0.0 : std::max(0.0, (body.c - p_.standHH) - groundAt(body.x, body.z, body.c - p_.standHH + 0.05));   // фронт нажатия: высота стоячих ног над землёй
    }
    jumpPrev_ = in.jump;
    jumpSwing_ = in.jumpSwing;
    inFx_ = in.fx; inFz_ = in.fz;
    followHead(in);
    updateHands(in);
    pushHead(in);
    regrabLock_ = std::max(0.0, regrabLock_ - dt);
    lowGravT_ = std::max(0.0, lowGravT_ - dt);
    for (int i = 0; i < 2; ++i) { if (finite3(in.hand[i].pos)) handH_[i].push(time_, in.hand[i].pos); else handH_[i].n = 0; }
    if (body.climbing && in.jump && p_.hangJumpEnabled) hangJump();
    slideCd_ = std::max(0.0, slideCd_ - dt);
    diveCd_ = std::max(0.0, diveCd_ - dt);
    wallRunCd_ = std::max(0.0, wallRunCd_ - dt);
    heroLock_ = std::max(0.0, heroLock_ - dt);
    if (body.climbing && mode_ != Mode::Free) { if (mode_ == Mode::Glide) endGlide(); mode_ = Mode::Free; }
    glideTrack(in, dt);
    crouchHeld_ = in.crouch;
    hookTick(in, dt);   // хват прерывает дэш/подкат/пикирование
    dashCd_ = std::max(0.0, dashCd_ - dt);
    airLock_ = std::max(0.0, airLock_ - dt);
    hBlock_ = false;
    freeExit_ = 0;
    if (body.climbing) { climbStep(dt, in); dashCharges_ = p_.dashAirCharges; }
    else {
      if (mode_ != Mode::Dash) tryDash(in);
      if (mode_ == Mode::Free) trySlide(in);
      if (mode_ == Mode::Free || mode_ == Mode::WallRun || mode_ == Mode::Glide) tryDive(in);
      if (mode_ == Mode::Free || mode_ == Mode::WallRun) tryGlide();
      if (mode_ == Mode::Free) tryWallRun(in, dt);
      if (mode_ == Mode::Dash) dashStep(gdt);
      else if (mode_ == Mode::Slide) slideStep(gdt, in);
      else if (mode_ == Mode::Dive) diveStep(gdt, in);
      else if (mode_ == Mode::Glide) glideStep(gdt, in);
      else if (mode_ == Mode::Pull) pullStep(gdt);
      else if (mode_ == Mode::WallRun) wallRunStep(gdt, in);
      else freeStep(gdt);
    }
    stuckTuckGuard(dt);
    {   // падение: высота от пика в воздухе до посадки; присед во время падения запоминается (можно нажать заранее)
      const double feetNow = body.c - body.hh;
      if (events.landed) { lastLandT_ = time_; lastLandSpeed_ = events.landSpeed; lastFallH_ = std::max(0.0, airPeak_ - feetNow); rollWanted_ = time_ - crouchAirT_ <= p_.rollAirBuffer || (in.crouch && !prevCrouch_) || headVelY() < p_.slideDuckVel; }
      if (body.grounded || body.climbing) { airPeak_ = feetNow; crouchThisAir_ = false; }
      else { airPeak_ = std::max(airPeak_, baseY());   /* стоячие ноги, а не поджатые: поджатие поднимает низ капсулы на 0.55 м, высота падения завышалась */ if (in.crouch || headVelY() < p_.slideDuckVel) { crouchThisAir_ = true; crouchAirT_ = time_; } }
    }
    landKeepT_ = std::max(0.0, landKeepT_ - dt);
    if (events.landed && (hookState_ == HookState::Rope || time_ - hookEndT_ <= p_.hookLandKeepAfter)) { landKeepT_ = p_.hookLandKeep; landKeepDecel_ = 3.0; }   // посадка с хука: инерция качания, не разворачивать стиком
    if (mode_ == Mode::Glide && body.grounded) { endGlide(); glideNeedRelease_ = true; }   // страховка: на земле глайда быть не может
    landRedirect(in, dt);
    // Посадка может произойти в конце freeStep/landingLookAhead. Сбросить старый
    // прижим здесь: следующий тик уже может начать новый прыжок, снова убрав grounded.
    if (body.grounded || body.climbing) { wallLockOn_ = false; wallAxis_ = -1; kickClingT_ = 0; }
    if (body.grounded) { dashCharges_ = p_.dashAirCharges; lowGravT_ = 0; }
    bodyH_.push(time_, V3{body.x, body.c, body.z});
    if (!body.grounded && !body.climbing && ((in.crouch && !prevCrouch_) || headVelY() < p_.slideDuckVel)) {
      airCrouchKey_ = (in.crouch && !prevCrouch_) || (airCrouchKey_ && time_ - airCrouchT_ < 0.3);   // чем нажат присед: кнопкой или головой
      airCrouchT_ = time_; softT_ = time_;
      if (p_.tuckEnabled && prof_ == Stand) { enterTuck(); jumped_ = true; events.tuckBegan = true; }   // присед в воздухе поджимает ноги (как кнопка присеста в игре), в т.ч. при падении без прыжка
    }
    if (rollSpinT_ >= 0) { rollSpinT_ += dt; if (rollSpinT_ >= p_.rollSpinTime) rollSpinT_ = -1; }
    {  // крен камеры на беге по стене: от стены (TRS UpdateWallrunHeadTilt, Burst bTiltWhenWallrunning)
      double target = 0;
      if (mode_ == Mode::WallRun) {
        const double side = runAxis_ == 0 ? runSign_ * runDir_ : -runSign_ * runDir_;   // >0 — стена справа
        target = (side > 0 ? -1.0 : 1.0) * p_.wallRunTiltDeg * 3.14159265358979 / 180.0;
      }
      roll_ += (target - roll_) * (1.0 - std::exp(-p_.wallRunTiltRate * dt));
    }
    prevClick_ = in.stickClick;
    prevCrouch_ = in.crouch;
    jumpBuf_ = std::max(0.0, jumpBuf_ - dt);
    for (int i = 0; i < 2; ++i) { if (finite3(in.hand[i].pos)) { prevW_[i] = handWorld(in.hand[i]); hasPrev_[i] = true; } else hasPrev_[i] = false; }
  }

 private:
  enum Profile { Stand, Tuck, Head };
  Params p_;
  const World* w_;
  BoxWorld own_;
  const WorldQuery* ext_ = nullptr;
  const WorldQuery* q() const { return ext_ ? ext_ : &own_; }
  bool hasWorld() const { return ext_ != nullptr || w_ != nullptr; }
  const std::vector<HookPoint>* hooksP() const { return ext_ ? ext_->hooks() : (w_ ? &w_->hooks : nullptr); }
  Mode mode_ = Mode::Free;
  double dashT_ = 0, dashCd_ = 0, airLock_ = 0, dashDirX_ = 0, dashDirZ_ = 0, dashEntry_ = 0, dashCharges_ = 1;
  bool prevClick_ = false, prevCrouch_ = false, slideByHead_ = false;
  double airCrouchT_ = -1e9, roll_ = 0, glideEndT_ = -1e9, hookEndT_ = -1e9, landRedirectT_ = 0, landKeepDecel_ = 3, ropeTarget_ = 0, ropeMinD_ = 1e9, landKeepT_ = 0, tapUntil_ = 0, slideMinT_ = 0.25;
  double relT_[2] = {-1e9, -1e9}, capPress_[2] = {-1e9, -1e9}, aimMemT_[2] = {-1e9, -1e9};
  int aimMem_[2] = {-1, -1}, glideRight_ = 1, runWhy_ = 0, runEndWhy_ = 0, runBypass_ = 0;
  bool airCrouchKey_ = false, pressBlk_[2] = {false, false};
  bool runAssist_ = false, glideLandPending_ = false, glideNeedRelease_ = false;
  double pressT_[2] = {-1e9, -1e9}, glideNeed_ = 0.15;
  bool glidePoseOk_ = false, glideViaTrig_ = false;
  double stuckLowT_ = 0;
  int freeExit_ = 0, tuckGuardFixes_ = 0; double tuckGroundT_ = 0;   // 26.11 [stuck-tuck]: ветка выхода freeStep, сколько сжаты на земле без приседа, сколько раз встал страж
  double gripMissT_[2] = {-1e9, -1e9}; int gripMissWhy_[2] = {0, 0}; V3 gripMissN_[2] = {}, gripMissP_[2] = {}, gripMissHand_[2] = {};
  bool crouchHeld_ = false;
  double crouchDownT_ = -1e9;   // время последнего приседа на земле: 0.25 с держим присед при дребезге входа (лог 02.11: присед/стойка каждый тик в углу вентиляции)
  double underCeilT_ = -1e9; bool airFromVent_ = false; int ventDucks_ = 0;
  double crouchAirT_ = -1e9, rollSpinT_ = -1; bool rolling_ = false, rollWanted_ = false, crouchThisAir_ = false; double lastLandT_ = -1e9, lastLandSpeed_ = 0, lastFallH_ = 0, airPeak_ = 0;
  double slideAirT_ = 0; bool slideAir_ = false, slopeSliding_ = false;
  double slideT_ = 0, slideCd_ = 0, slideSpeed_ = 0, slideDirX_ = 0, slideDirZ_ = 0, slideHeadY0_ = 0;
  double headT_[64] = {}, headYs_[64] = {};
  int headN_ = 0;
  struct PosHist {   // история положения: средняя скорость за окно
    double t[64] = {}; V3 p[64]; int n = 0;
    void push(double tt, const V3& v) {
      if (n == 64) { for (int i = 1; i < 64; ++i) { t[i - 1] = t[i]; p[i - 1] = p[i]; } --n; }
      t[n] = tt; p[n] = v; ++n;
    }
    V3 vel(double win) const {
      if (n < 2) return V3{};
      int i = n - 1;
      while (i > 0 && t[n - 1] - t[i - 1] <= win + 1e-9) --i;
      const double dt = t[n - 1] - t[i];
      return dt > 0 ? V3{(p[n - 1].x - p[i].x) / dt, (p[n - 1].y - p[i].y) / dt, (p[n - 1].z - p[i].z) / dt} : V3{};
    }
  };
  PosHist handH_[2], bodyH_;
  int runAxis_ = 0, runSign_ = 0;
  double runVz0_ = 0, runRiseT_ = 0;   // подъём воллрана по ME: начальная вертикаль и время до апекса
  double runCoord_ = 0, runDir_ = 0, runAlong_ = 0, runT_ = 0, runLost_ = 0, runIntentLost_ = 0, wallRunCd_ = 0, runEndT_ = -1e9, wallTop_ = 0, wallGap_ = 0;
  HookState hookState_ = HookState::Idle;
  int hookHand_ = -1, aim_[2] = {-1, -1};
  V3 hookAnchor_;
  double hookCd_ = 0, hookT_ = 0, ropeLen_ = 0, hookStrain_ = 0, hookBlocked_ = 0, pullT_ = 0;
  bool prevTrig_[2] = {false, false};
  double glideHold_ = 0, glideGrace_ = 0, glideT_ = 0, glideBank_ = 0;
  double heroLock_ = 0, diveCd_ = 0, diveV_ = 0, regrabLock_ = 0, lowGravT_ = 0, wallSeenT_ = -1e9, wallCoord_ = 0, wallLockCoord_ = 0;
  int wallAxis_ = -1, wallSign_ = 0, wallLockAxis_ = -1, wallLockSign_ = 0;
  bool kickFlat_ = false;
  int kickWhy_ = 0; bool kickAirLock_ = false; double kickD_[3] = {-1, -1, -1}, kickInto_ = 0, kickFace_ = 0, kickTop_ = -1, kickClingT_ = 0, kickNx_ = 0, kickNz_ = 0; double softT_ = -1e9;
  double inFx_ = 0, inFz_ = -1;   // курс головы последнего шага (для отпрыга вверх)
  bool wallLockOn_ = false;
  Profile prof_ = Stand;
  bool grab_[2] = {false, false}; V3 memA_[2] = {}; double memT_[2] = {-1e9, -1e9};
  GripKind kind_[2] = {GripNone, GripNone}, memK_[2] = {GripNone, GripNone}; V3 nrm_[2] = {}, memN_[2] = {}, nrm3_[2] = {}, memN3_[2] = {};
  EdgeInfo info_[2], memI_[2]; mutable EdgeInfo gi_;   // gi_ — форма последнего успешного tryGrip
  mutable GripKind gk_ = GripNone; mutable V3 gn_{}, gn3_{};   // результат последнего успешного tryGrip
  V3 anchor_[2], offset_[2];
  std::vector<int> order_;  // порядок хватов; ведёт последняя схваченная рука
  V3 head_{0, 1.7, 0}, cam_, prevW_[2];
  bool hasPrev_[2] = {false, false};
  double groundFeet_ = 0; bool headInit_ = false, jumped_ = false, jumpedSinceGround_ = false, bounceUsed_ = false, kickTurnUsed_ = true; double bounceSeenT_ = -1e9, kickT_ = -1e9;
  bool jumpPrev_ = false; double jumpPressH_ = 0;   // фронт нажатия прыжка и высота ног над землёй в этот момент
  double jumpSwing_ = -1;   // интенсивность взмаха на тике нажатия (для jumpForceMin/Max)
  bool hBlock_ = false; double hBlockT_ = -1e9;
  int hBlockAxis_ = -1, hBlockSign_ = 0, shuttleCnt_ = 0; double hBlockPrevT_ = -1e9;   // «челнок» (T-4EF43132): чередующиеся упоры в противоположные стены
  double time_ = 0, jumpBuf_ = 0, sinceGround_ = 0, cOff_ = 0.9;
  double climbT0_ = -1e9, carryVx_ = 0, carryVz_ = 0;   // вход в хват: время и горизонтальная скорость бега (возвращается после короткого хвата)

  static bool finite3(const V3& v) { return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z); }
  static double len(const V3& v) { return std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z); }

  // ---- коллизии (sweep по оси)
  using Aabb = trav::Aabb;
  Aabb aabb(double x, double c, double z, double hh, double r) const { return {{x - r, c - hh, z - r}, {x + r, c + hh, z + r}}; }
  Aabb aabb() const { return aabb(body.x, body.c, body.z, body.hh, body.r); }
  bool fits(double x, double c, double z, double hh, double r) const { return q()->fits(aabb(x, c, z, hh, r)); }
  // сдвиг по оси axis на delta; возвращает фактический сдвиг, blocked — упёрлись
  double sweep(int axis, double delta, bool& blocked) const {
    blocked = false;
    if (delta == 0) return 0;
    const double allowed = q()->sweepAxis(aabb(), axis, delta);
    if (std::fabs(allowed) < std::fabs(delta) - 1e-12) blocked = true;
    return allowed;
  }
  bool move(int axis, double delta) {
    bool blocked;
    const double d = sweep(axis, delta, blocked);
    if (axis == 0) body.x += d; else if (axis == 1) body.c += d; else body.z += d;
    return blocked;
  }

  // горизонтальный ход на ходу: низкий уступ (<= stepHeight) берём ступенькой, скорость не теряется (Chakram StepHeight)
  bool moveH(int axis, double delta) {
    if (!body.grounded || p_.stepHeight <= 0) return move(axis, delta);
    const double runSp = std::sqrt(body.vx * body.vx + body.vz * body.vz);
    const double stepMax = (p_.runStepHeight > p_.stepHeight && runSp >= p_.runStepMinSpeed) ? p_.runStepHeight : p_.stepHeight;   // ME TdMove_StepUp: на бегу берётся уступ выше обычной ступеньки без потери скорости
    bool blocked;
    const double d = sweep(axis, delta, blocked);
    if (!blocked) { if (axis == 0) body.x += d; else body.z += d; return false; }
    for (double h = 0.02; h <= stepMax + 1e-9; h += 0.02) {
      const double c = body.c + h;
      if (!fits(body.x, c, body.z, body.hh, body.r)) break;                 // нет места над головой
      const Body keep = body;
      body.c = c;
      bool b2;
      const double d2 = sweep(axis, delta, b2);
      if (!b2) {
        if (axis == 0) body.x += d2; else body.z += d2;
        bool bl;
        const double dd = sweep(1, -h, bl);                                    // сразу сесть на уступ
        body.c += dd;
        // Классифицировать опору выбранного шага, а не весь объём до stepMax:
        // посторонняя перекладина выше головы не должна запрещать обычный бордюр.
        Aabb support=aabb(); const double feet=body.c-body.hh;
        support.lo[1]=feet-.02; support.hi[1]=feet+.02;
        if(!p_.ladderAutoClimb && q()->ladderAt(support)) { body=keep; continue; }
        cam_.y += -(h + dd);                                                   // база поднялась на h+dd: камеру не дёргаем
        return false;
      }
      body = keep;
    }
    if (cornerSlip(axis, delta)) return false;
    // 08.12 (3), лог 13:10 163-176 с: у входа в вентиляцию сжатая капсула выросла (unfold) до потолка входа и в лаз ниже уже не
    // проходила — стик 1.0, скорость 0. Пригибаемся при неподвижных ногах до высоты приседа и пробуем ход снова; дальше unfold
    // сам растит капсулу под потолком лаза. Только сжатая (Tuck) капсула на земле: стоячий игрок без приседа в лаз не «ныряет».
    if (prof_ == Tuck && body.hh > p_.crouchHH + 1e-6) {
      const double feet = body.c - body.hh, oldBase = baseY();
      for (double h = body.hh - 0.05; h > p_.crouchHH - 0.05 + 1e-9; h -= 0.05) {
        const double hh = std::max(h, p_.crouchHH);
        const Body keep = body; const double keepOff = cOff_;
        body.hh = hh; body.c = feet + hh; cOff_ = hh;
        bool b2; const double d2 = sweep(axis, delta, b2);
        if (!b2 && std::fabs(d2) > 1e-6) { if (axis == 0) body.x += d2; else body.z += d2; cam_.y += oldBase - baseY(); ++ventDucks_; return false; }
        body = keep; cOff_ = keepOff;
      }
    }
    if (axis == 0) body.x += d; else body.z += d;
    return true;
  }
  // Обход угла на бегу (15.11): край капсулы задел угол (косяк двери) не больше чем на cornerSlip — сдвигаемся вбок на минимальный
  // достаточный шаг и идём дальше, скорость не теряется; сдвиг базы гасится офсетом камеры. Только на земле (вызов из moveH) и на ходу.
  bool cornerSlip(int axis, double delta) {
    if (p_.cornerSlip <= 0 || std::fabs(axis == 0 ? body.vx : body.vz) < p_.cornerSlipMinSpeed) return false;
    const int o = axis == 0 ? 2 : 0;
    const double vo = o == 0 ? body.vx : body.vz;
    const int only = vo > 0.3 ? 1 : vo < -0.3 ? -1 : 0;   // есть боковой ход — обходим только в его сторону
    const Body keep = body;
    bool dead[2] = {only == -1, only == 1};               // [0] сторона +, [1] сторона −
    for (double sft = 0.02; sft <= p_.cornerSlip + 1e-9; sft += 0.02)
      for (int k = 0; k < 2; ++k) {
        if (dead[k]) continue;
        const double sg = k == 0 ? 1.0 : -1.0;
        bool b1; const double d1 = sweep(o, sg * sft, b1);
        if (b1) { dead[k] = true; continue; }
        if (o == 0) body.x += d1; else body.z += d1;
        bool b2; const double d2 = sweep(axis, delta, b2);
        if (!b2) {
          if (axis == 0) body.x += d2; else body.z += d2;
          if (o == 0) cam_.x -= d1; else cam_.z -= d1;
          return true;
        }
        body = keep;
      }
    return false;
  }
  // ---- профили капсулы. Камера привязана к базе (c − cOff_); любое изменение профиля/положения, сдвигающее базу,
  // гасится офсетом (Burst CrouchSmoothOffset / Chakram camera offset).
  void applyStand(double nx, double feet, double nz, double r = -1) {
    const double nc = feet + p_.standHH;
    cam_.x += body.x - nx; cam_.z += body.z - nz;
    cam_.y += baseY() - feet;
    body.x = nx; body.z = nz; body.c = nc;
    body.hh = p_.standHH; body.r = r > 0 ? r : p_.standR; cOff_ = p_.standHH;
    if (prof_ != Stand) events.tuckEnded = true;
    prof_ = Stand; body.tucked = false;
  }
  // встать стоя ногами на высоте feet; если рядом стена — сдвинуться от неё (до depenetrate)
  // люфт стоячей капсулы: сумма свободного хода в обе стороны по x и по z >= 2 см. Впритык (проём ровно с капсулу) — стоять нельзя: ход заблокирован по всем осям (лог 02.11 17:49)
  bool standPlay(double x, double c, double z, double hh, double r) const {
    const Aabb a = aabb(x, c, z, hh, r);
    const double gx = std::fabs(q()->sweepAxis(a, 0, -0.05)) + std::fabs(q()->sweepAxis(a, 0, 0.05));
    const double gz = std::fabs(q()->sweepAxis(a, 2, -0.05)) + std::fabs(q()->sweepAxis(a, 2, 0.05));
    return gx >= 0.02 - 1e-9 && gz >= 0.02 - 1e-9;
  }
  bool standAt(double feet) {
    if (body.hh < p_.standHH - 1e-6 && !roomToStand()) return false;   // под низким потолком (вентиляция) остаёмся в сжатом виде, как ни поднимай голову
    const double c = feet + p_.standHH;
    double nx = body.x, nz = body.z;
    bool ok = fits(nx, c, nz, p_.standHH, p_.standR) && standPlay(nx, c, nz, p_.standHH, p_.standR);
    for (double d = 0.02; !ok && d <= p_.depenetrate + 1e-9; d += 0.02) {   // отодвинуться от стены (в углу — по диагонали)
      for (int sx = -1; sx <= 1 && !ok; ++sx)
        for (int sz = -1; sz <= 1 && !ok; ++sz)
          if ((sx || sz) && fits(body.x + sx * d, c, body.z + sz * d, p_.standHH, p_.standR) && standPlay(body.x + sx * d, c, body.z + sz * d, p_.standHH, p_.standR)) { nx = body.x + sx * d; nz = body.z + sz * d; ok = true; }
    }
    if (ok) { applyStand(nx, feet, nz); return true; }
    // узкое место: встаём с меньшим радиусом (до радиуса поджатой капсулы) — иначе в проходе уже стоячей капсулы не встать и не выйти из приседа
    for (double r = p_.standR - 0.02; r >= p_.squeezeR - 1e-9; r -= 0.02)
      if (fits(body.x, c, body.z, p_.standHH, r) && standPlay(body.x, c, body.z, p_.standHH, r)) { applyStand(body.x, feet, body.z, r); return true; }
    return false;
  }
  // присед на земле: капсула садится вокруг неизменных ног; камеру компенсируем (голова и так опустилась физически)
  void crouchDown() {
    const double feet = body.c - body.hh, oldBase = baseY();
    body.hh = p_.crouchHH; body.r = std::min(body.r, p_.crouchR); body.c = feet + body.hh;
    cOff_ = body.hh;   // база риг-камеры = ноги: опустилась голова игрока, а не пол
    prof_ = Tuck; body.tucked = true; cam_.y += oldBase - baseY(); events.crouchBegan = true; crouchDownT_ = time_;
  }
  // сжатая капсула на земле, полный рост не помещается: (1) вырастаем до максимума, который помещается (feet на месте),
  // (двигаться в сжатом состоянии можно — вентиляции, лазы; принудительного сдвига нет: решение пользователя 17.10)
  // 04.11: зажаты в щели со всех сторон (зазоры 0/0/0/0), над головой места нет: unfold растит только высоту, радиус не сужался -> стоим насмерть.
  // Сужаем радиус (до squeezeR) на минимум, при котором появляется люфт; обратно растёт через standAt/Stand. Выключатель: wedgeRelief=false.
public:
  bool wedgeRelief = true;
private:
  // 26.11 (видео 06:01-06:19, лог 354.4-369.7 с): после короткого хвата в воздухе, отпускания и посадки 15 с оставались сжатыми (hh=35, prof=Tuck)
  // на ровном месте — над головой 1 м, стоя помещается и с люфтом, присед не нажат, при этом stuckLowT_=0: ветка standAt в freeStep не достигалась
  // (корень по логу не установлен). Страж вне веток freeStep: на земле, свободный режим, без приседа, стоя помещается с люфтом -> встаём не позже 0.3 с.
  // Под низким потолком (вентиляция) roomToStand/fits ложны — остаёмся сжатыми; удержанный присед и 0.25 с после него не трогаем. Выключатель: stuckTuckGuardOn=false.
public:
  bool stuckTuckGuardOn = true;
private:
  void stuckTuckGuard(double dt) {
    const bool candidate = stuckTuckGuardOn && prof_ == Tuck && body.grounded && !body.climbing && mode_ == Mode::Free && hookState_ != HookState::Rope &&
                           !crouchHeld_ && time_ - crouchDownT_ >= 0.25;
    if (!candidate) { tuckGroundT_ = 0; return; }
    tuckGroundT_ += dt;
    if (tuckGroundT_ < 0.3 - 1e-9) return;
    const double feet = body.c - body.hh, c = feet + p_.standHH;
    (void)c;
    // 27.11 (видео 22:42, лог 433-472 с): над=1.00 room=1, но fits(standR)=0 — у стены/в узком месте страж молчал и игрок оставался «маленьким» 25 с.
    // standAt сам отодвигается от стены (до depenetrate) и сужает радиус до squeezeR; roomToStand проверяется внутри.
    if (!standAt(feet)) return;
    tuckGroundT_ = 0; ++tuckGuardFixes_;
  }
  void relieveWedge() {
    if (!wedgeRelief || !body.grounded || prof_ == Stand) return;
    if (standPlay(body.x, body.c, body.z, body.hh, body.r)) return;
    for (double r = body.r - 0.02; r >= p_.squeezeR - 1e-9; r -= 0.02)
      if (fits(body.x, body.c, body.z, body.hh, r) && standPlay(body.x, body.c, body.z, body.hh, r)) { body.r = r; return; }
  }
  void unfold(double dt) {
    const double feet = body.c - body.hh, oldBase = baseY();
    // выше важнее шире: для каждой высоты пробуем радиус от поджатого до самого узкого (щель между перилами/стенами уже капсулы)
    for (double h = std::min(p_.standHH - 0.05, body.hh + (headGap() - p_.ventHeadroom) * 0.5); h > body.hh + 1e-9; h -= 0.05)   // не вплотную к потолку: запас ventHeadroom для ступенек пола
      for (double r = std::min(body.r, p_.tuckR); r >= p_.squeezeR - 1e-9; r -= 0.02)
        if (fits(body.x, feet + h, body.z, h, r)) {
          body.hh = h; body.c = feet + h; body.r = r; cOff_ = h; cam_.y += oldBase - baseY(); return;   // база = ноги (голова опускается физически)
        }
  }
  // капсула вдавлена в геометрию (перенос, смена профиля, расхождение с ME): ближайшее свободное место — по кольцам вбок, затем вверх
  bool unstick() {
    if (fits(body.x, body.c, body.z, body.hh, body.r)) return false;
    for (double d = 0.03; d <= 0.5 + 1e-9; d += 0.03)
      for (int k = 0; k < 8; ++k) {
        const double a = k * 0.7853981633974483, nx = body.x + d * std::cos(a), nz = body.z + d * std::sin(a);
        if (fits(nx, body.c, nz, body.hh, body.r)) { cam_.x += body.x - nx; cam_.z += body.z - nz; body.x = nx; body.z = nz; return true; }
      }
    for (double d = 0.03; d <= 0.5 + 1e-9; d += 0.03)
      if (fits(body.x, body.c + d, body.z, body.hh, body.r)) { cam_.y -= d; body.c += d; return true; }
    return false;
  }

  // ---- капсула следует за головой
  void followHead(const Input& in) {
    if (!std::isfinite(in.head.x) || !std::isfinite(in.head.z) || !std::isfinite(in.head.y)) return;
    if (!headInit_) { head_ = in.head; headInit_ = true; if (prof_ == Head) cOff_ = head_.y; return; }
    const double dx = in.head.x - head_.x, dz = in.head.z - head_.z, dy = in.head.y - head_.y;
    head_ = in.head;
    move(0, dx);
    move(2, dz);
    if (prof_ == Head) { move(1, dy); cOff_ = head_.y; }   // капсула лазания привязана к высоте головы
  }

  // ---- свободное движение: гравитация, прыжок (буфер + койот), поджатие
  void freeStep(double dt) {
    if (prof_ == Head) headToTuck();
    if (!body.climbing && unstick()) body.vx = body.vz = 0;
    if (body.grounded) { sinceGround_ = 0; jumpedSinceGround_ = false; jumped_ = false; bounceUsed_ = false; springArmed_ = false; groundFeet_ = body.c - body.hh; }
    else sinceGround_ += dt;
    // прыжок, нажатый высоко в воздухе, при посадке не срабатывает («дабл-джамп, земли не касаясь»); у земли буфер работает
    if (body.grounded && jumpBuf_ > 0 && p_.jumpBufferMaxHeight > 0 && jumpPressH_ > p_.jumpBufferMaxHeight) jumpBuf_ = 0;
    const bool canJump = body.grounded || (sinceGround_ <= p_.coyoteTime && !jumpedSinceGround_);
    if (jumpBuf_ > 0 && tryKickTurn()) {   // после отпрыга вверх можно развернуться и прыгнуть, куда смотришь (ME: WallClimb180TurnJump)
    } else if (jumpBuf_ > 0 && canJump && tryWallKickUp()) {   // лицом к высокой стене: отпрыг вверх вместо обычного прыжка
    } else if (jumpBuf_ > 0 && canJump) {
      bool spring = false; springNear_ = false;   // ME TdMove_SpringBoard.CanDoMove вычисляется при нажатии прыжка на бегу: две ступени впереди — усиленный прыжок сразу, без второго нажатия в воздухе
      if (p_.springGroundJump && body.grounded && std::sqrt(body.vx * body.vx + body.vz * body.vz) >= p_.springGroundMinSpeed && springGeom() && springE_[0] <= p_.springGroundMaxDist) spring = true;
      if (p_.springGroundJump && !spring && body.grounded && std::sqrt(body.vx * body.vx + body.vz * body.vz) >= p_.springGroundMinSpeed && springE_[0] >= 0 && springE_[0] <= p_.springGroundMaxDist) springNear_ = true;
      const double base = (p_.jumpForceMin >= 0 && jumpSwing_ >= 0) ? p_.jumpForceMin + (p_.jumpForceMax - p_.jumpForceMin) * std::clamp(jumpSwing_, 0.0, 1.0) : p_.jumpSpeed;   // абсолютная скорость прыжка от взмаха (22.11), по умолчанию выкл
      body.vy = base * (spring ? p_.springSpeedMul : 1.0);
      springArmed_ = spring;   // после усиленного прыжка со спрингборда в воздухе доступен второй такой же (ME-вариант: «прыгни над ним и ещё раз»)
      if (spring) { events.bounced = true; const double hl = std::sqrt(body.vx * body.vx + body.vz * body.vz); if (hl > 1e-6 && hl < p_.bounceXYMin) { body.vx *= p_.bounceXYMin / hl; body.vz *= p_.bounceXYMin / hl; } }
      body.grounded = false;
      jumpBuf_ = 0; jumpedSinceGround_ = true; jumped_ = true;
      events.jumped = true;
      if (p_.tuckEnabled && prof_ == Stand) { enterTuck(); events.tuckBegan = true; }
    } else if (jumpBuf_ > 0 && !tryWallJump() && !tryRunJump() && !tryWallKickUp()) tryBounce();
    else if (p_.wallKickAirAuto && mode_ == Mode::Free && jumped_ && !body.grounded && !body.climbing && !kickAirLock_ && sinceGround_ <= p_.wallKickAirWindow && body.vy > -2.0) { kickAuto_ = true; tryWallKickUp(); kickAuto_ = false; }   // ME: проверка WallClimb идёт всё время прыжка, а не только в момент нажатия
    if (kickClingT_ > 0) {
      kickClingT_ -= dt;
      if (body.grounded || body.climbing) kickClingT_ = 0;
      else {
        const double pk = 1.0;   // прижим держим весь подъём, на ровной стене тоже (19.11 вечер: прижим гас и уносило от стены — «хватать неудобно»; в конце подъёма скорость в стену всё равно обнуляется ниже)
        const double vn = body.vx * kickNx_ + body.vz * kickNz_;                        // нормальная компонента (+ — от стены)
        const double tx = body.vx - vn * kickNx_, tz = body.vz - vn * kickNz_;          // вдоль стены не трогаем: мувмент не обрывается (было ×0.9 за тик — скорость съедалась)
        const double want = -p_.wallKickPress * pk;                                     // держим прижим к стене
        body.vx = tx + kickNx_ * want; body.vz = tz + kickNz_ * want;
        if (kickFlat_ && kickClingT_ <= 0) { const double into = -(body.vx * kickNx_ + body.vz * kickNz_); if (into > 0) { body.vx += kickNx_ * into; body.vz += kickNz_ * into; } }   // конец подъёма: скорость в стену убираем, вперёд не тянет
      }
    }
    const bool wasGroundedTick = body.grounded;
    if (wasGroundedTick && prof_ == Tuck && !body.climbing && !roomToStand()) underCeilT_ = time_;   // 08.12 (3): сжаты под низким потолком (вентиляция)
    bool snapped = false;
    body.vy -= p_.gravity * (kickClingT_ > 0 ? p_.wallKickClingGrav : 1.0) * (lowGravT_ > 0 ? p_.hangJumpLowGravMul : 1.0) * dt;
    if (hookState_ == HookState::Rope) ropeStep(dt);
    const double vyPre = body.vy;
    const double pvx = body.vx, pvz = body.vz;
    const bool hbx = moveH(0, body.vx * dt);
    if (hbx) body.vx = 0;
    const bool hbz = moveH(2, body.vz * dt);
    if (hbz) body.vz = 0;
    if (wasGroundedTick && (hbx || hbz)) {   // упор в стену на земле: локомоция не поворачивает остаток скорости (vr_loco)
      hBlock_ = true; hBlockT_ = time_;
      const int axis = hbx ? 0 : 2, sgn = (axis == 0 ? pvx : pvz) > 0 ? 1 : -1;   // в какую стену упёрлись (знак скорости до гашения)
      if (axis == hBlockAxis_ && sgn != hBlockSign_ && time_ - hBlockPrevT_ < p_.shuttleWindow) ++shuttleCnt_;   // «челнок»: противоположная стена сразу после предыдущей
      hBlockAxis_ = axis; hBlockSign_ = sgn; hBlockPrevT_ = time_;
    }
    if (wasGroundedTick && body.vy <= 0.0 && p_.stepDown > 0) {   // спуск по склону/лестнице: пол держится (ME EnlargeCollision прижимает pawn к полу на MaxStepHeight) — без «шажочков» и потери скорости
      bool blocked; const double d = sweep(1, -p_.stepDown, blocked);
      if (blocked && d < -1e-6) { body.c += d; cam_.y -= d; body.vy = 0; body.grounded = true; snapped = true; }
    }
    const bool hit = snapped || move(1, body.vy * dt);
    const bool wasAir = !body.grounded;
    if (hit) {
      body.grounded = vyPre < 0;
      body.vy = 0;
      if (body.grounded && wasAir) {
        events.landed = true; events.landSpeed = -vyPre;
        if (startSlopeSlide(body.c - body.hh, events.landSpeed)) { freeExit_ = 1; return; }
      }
    } else body.grounded = false;
    if (wasGroundedTick && !body.grounded) airFromVent_ = time_ - underCeilT_ <= 0.5;   // сошли с края прямо из-под низкого потолка
    if (hookState_ == HookState::Rope && p_.hookPosClamp) ropeClamp();
    if (!body.grounded) scanWall();
    if (!body.grounded) markBounce();
    relieveWedge();
    const bool crouchSticky = time_ - crouchDownT_ < 0.25;   // дребезг входа приседа: вставать не раньше 0.25 с после приседа
    if (body.grounded && (crouchHeld_ || (crouchSticky && prof_ == Tuck)) && p_.groundCrouch > 0.5 && !body.climbing) {   // присед удержан: сидим, пока не отпустили
      if (prof_ == Stand) crouchDown();
      freeExit_ = 2; return;
    }
    if (prof_ == Stand) {   // вышли из узкого места — радиус растёт обратно
      if (body.r < p_.standR - 1e-9) { const double nr = std::min(p_.standR, body.r + 0.02); if (fits(body.x, body.c, body.z, body.hh, nr) && standPlay(body.x, body.c, body.z, body.hh, nr)) body.r = nr; }
      freeExit_ = 3; return;
    }
    if (body.grounded) {
      if (standAt(body.c - body.hh)) { stuckLowT_ = 0; freeExit_ = 4; return; }
      if (wedgeRelief && roomToStand()) {   // 04.11: остались сжаты на ровном месте (лог 201-209 с: hh=35, над головой 1 м, бег 7 м/с) - standAt отказал по люфту; встаём, если капсула просто помещается
        stuckLowT_ += dt;
        if (stuckLowT_ > 0.6) {
          const double feet = body.c - body.hh, c = feet + p_.standHH;
          for (double r = p_.standR; r >= p_.squeezeR - 1e-9; r -= 0.02)
            if (fits(body.x, c, body.z, p_.standHH, r)) { applyStand(body.x, feet, body.z, r); stuckLowT_ = 0; freeExit_ = 5; return; }
        }
      } else stuckLowT_ = 0;
      unfold(dt);   // встать целиком нельзя (потолок/объекты вокруг): встаём насколько можно и выбираемся к месту, где поместимся
      freeExit_ = 6; return;
    }
    if (prof_ == Tuck && body.hh <= p_.crouchHH + 1e-6 && (crouchHeld_ || crouchSticky) && time_ - crouchDownT_ < 0.5) { freeExit_ = 7; return; }   // присед на земле не отменяем в воздухе (игра на тик считает пешку «в воздухе» после сжатия цилиндра)
    if (!jumped_) { if (prof_ == Tuck && roomToStand() && fits(body.x, body.c, body.z, p_.standHH, p_.standR) && standPlay(body.x, body.c, body.z, p_.standHH, p_.standR)) applyStand(body.x, baseY(), body.z); freeExit_ = 8; return; }
    freeExit_ = 9;
    if (vyPre < p_.standUpVelocity) landingLookAhead(vyPre);        // Burst: пол в пределах стоячих ног → посадка стоя
  }
  // ---- прыжок от стены (Chakram contact wall-jump): касание боковой стены в воздухе, отрыв от неё + вверх
  static double comp(const V3& v, int i) { return i == 0 ? v.x : i == 1 ? v.y : v.z; }
  void scanWall() {   // ближайшая стена в пределах wallJumpContactDist (axis-aligned: нормаль ±x/±z); запоминаем до отрыва на wallJumpCoyote
    const WallHit wh = q()->scanWall(aabb(), p_.wallJumpContactDist);
    const int ax = wh.found ? wh.axis : -1, sg = wh.sign;
    const double coord = wh.coord, top = wh.top, gap = wh.gap;
    if (ax >= 0) { wallAxis_ = ax; wallSign_ = sg; wallCoord_ = coord; wallSeenT_ = time_; wallTop_ = top; wallGap_ = std::max(0.0, gap); }
  }
  bool tryWallJump() {
    if (!p_.wallJumpEnabled || body.grounded || body.climbing || sinceGround_ < p_.wallJumpMinAir || wallAxis_ < 0 || time_ - wallSeenT_ > p_.wallJumpCoyote + 1e-9) return false;
    if (wallLockOn_ && wallAxis_ == wallLockAxis_ && wallSign_ == wallLockSign_ && std::fabs(wallCoord_ - wallLockCoord_) <= p_.wallJumpSamePlane + 1e-9) return false;
    doWallJump(wallAxis_, wallSign_, wallCoord_);
    return true;
  }
  void doWallJump(int axis, int sign, double coord) {
    const double keep = std::clamp(p_.wallJumpRetention, 0.0, 1.0);
    if (axis == 0) { body.vx = sign * p_.wallJumpAway; body.vz *= keep; }
    else { body.vz = sign * p_.wallJumpAway; body.vx *= keep; }
    body.vy = p_.wallJumpUp;
    wallLockOn_ = true; wallLockAxis_ = axis; wallLockSign_ = sign; wallLockCoord_ = coord;
    wallAxis_ = -1; runEndT_ = -1e9;
    airLock_ = p_.wallJumpAirLock;
    jumpBuf_ = 0; jumpedSinceGround_ = true; jumped_ = true;
    events.jumped = true; events.wallJumped = true;
  }
  bool tryRunJump() {   // койот прыжка от стены после схода с бега по ней (Chakram WallJumpCoyoteTime 0.3 с), блокировка той же стены не мешает
    if (!p_.wallJumpEnabled || body.grounded || body.climbing || time_ - runEndT_ > p_.wallRunJumpCoyote + 1e-9) return false;
    doWallJump(runAxis_, runSign_, runCoord_);
    return true;
  }
  // ---- отпрыг вверх (замена бега вверх по стене; условия из TdMove_WallClimb ME): лицом к высокой стене на ходу, прыжок -> рывок вверх вдоль стены
  // ---- отпрыг от опоры под ногами (аналог SpringBoard ME, по схеме Страйда): пока в воздухе под ногами была поверхность — короткое окно дабл-джампа, один раз за прыжок
  // ---- геометрия спрингборда ME: две ступени впереди по курсу (ME: 64 uu ±20, затем 80–148 uu, расстояние ~112 uu ±20). Высоты — от земли, с которой прыгнули.
  char springProf_[56] = {0}; double springE_[2] = {-1, -1};   // профиль высот впереди (диагностика): символ на 0.2 м, высота в 0.1 м (0-9,a-z), «.» — нет опоры
  bool springGeom() {
    double dx = body.vx, dz = body.vz, l = std::sqrt(dx * dx + dz * dz);
    if (l < 0.5) { dx = inFx_; dz = inFz_; l = std::sqrt(dx * dx + dz * dz); }
    if (l < 1e-6) return false;
    dx /= l; dz /= l;
    double e1 = -1, e2 = -1, h1 = 0; int pi = 0;
    for (double d = -1.6; d <= 4.2; d += 0.1) {   // начинаем позади: над первой ступенью её край уже за спиной
      V3 hp, hn; const double px = body.x + dx * d, pz = body.z + dz * d;
      const bool hitOk = q()->rayFirst({px, groundFeet_ + 2.2, pz}, {px, groundFeet_ - 0.3, pz}, hp, hn) && hn.y >= 0.8;
      if (pi < 47 && ((int)std::lround((d + 1.6) * 10)) % 2 == 0) { const int hv = hitOk ? std::clamp((int)std::lround((hp.y - groundFeet_) * 10), 0, 35) : -1; springProf_[pi++] = hv < 0 ? '.' : (char)(hv < 10 ? '0' + hv : 'a' + hv - 10); springProf_[pi] = 0; }
      if (!hitOk) continue;
      const double h = hp.y - groundFeet_;
      if (e1 < 0 && h >= p_.springH1Min && h <= p_.springH1Max) { e1 = d; h1 = h; }
      else if (e1 >= 0 && h >= p_.springH2Min && h <= p_.springH2Max && h > h1 + 0.1) { e2 = d; springE_[0] = e1; springE_[1] = e2; break; }
    }
    springE_[0] = e1; springE_[1] = e2;
    return e1 >= 0 && e2 >= 0 && e2 - e1 >= p_.springGapMin && e2 - e1 <= p_.springGapMax;
  }
  void markBounce() {
    if (!p_.bounceEnabled || body.climbing || sinceGround_ < p_.bounceMinAir) return;
    const double feet = body.c - body.hh; V3 hp, hn;
    if (q()->rayFirst({body.x, feet + 0.1, body.z}, {body.x, feet - p_.bounceReach, body.z}, hp, hn) && hn.y > 0.5) bounceSeenT_ = time_;
  }
  bool springArmed_ = false, springNear_ = false, bounceBlock_ = false;
  bool tryBounce() {
    if (bounceBlock_) return false;   // над колючкой опора под ногами — сама колючка: отпрыг (двойной прыжок) выключен
    if (springArmed_ && !bounceUsed_ && !body.grounded && !body.climbing && sinceGround_ >= p_.bounceMinAir && sinceGround_ <= p_.springSecondWindow) {   // второй усиленный прыжок после спрингборда: без опоры под ногами и без окна
      springArmed_ = false; bounceUsed_ = true; body.vy = p_.jumpSpeed * p_.springSpeedMul;
      double hx = body.vx, hz = body.vz, hl = std::sqrt(hx * hx + hz * hz);
      if (hl < 0.3) { hx = inFx_; hz = inFz_; hl = std::sqrt(hx * hx + hz * hz); }
      if (hl > 1e-6) { const double sp = std::max(p_.bounceXYMin, std::sqrt(body.vx * body.vx + body.vz * body.vz)); body.vx = hx / hl * sp; body.vz = hz / hl * sp; }
      jumpBuf_ = 0; jumped_ = true; events.jumped = true; events.bounced = true;
      return true;
    }
    if (!p_.bounceEnabled || bounceUsed_ || body.grounded || body.climbing || sinceGround_ < p_.bounceMinAir) return false;
    const bool spring = springGeom();   // профиль пишется на каждое нажатие в воздухе (диагностика), даже если окно уже истекло
    if (time_ - bounceSeenT_ > p_.bounceWindow) return false;
    if (p_.bounceNeedsSpring && !spring) return false;
    body.vy = p_.jumpSpeed * (spring ? p_.springSpeedMul : p_.bounceSpeedMul);
    {   // ME SpringBoard: горизонтальная скорость не ниже SpringBoardJumpXYMin (400 uu/с), курс — по скорости, иначе по взгляду
      double hx = body.vx, hz = body.vz, hl = std::sqrt(hx * hx + hz * hz);
      if (hl < 0.3) { hx = inFx_; hz = inFz_; hl = std::sqrt(hx * hx + hz * hz); }
      if (hl > 1e-6) { const double sp = std::max(p_.bounceXYMin, std::sqrt(body.vx * body.vx + body.vz * body.vz)); body.vx = hx / hl * sp; body.vz = hz / hl * sp; }
    }
    bounceUsed_ = true; jumpBuf_ = 0; jumped_ = true;
    events.jumped = true; events.bounced = true;
    return true;
  }
  bool tryKickTurn() {
    if (kickTurnUsed_ || body.grounded || body.climbing || time_ - kickT_ < 0.12 || time_ - kickT_ > p_.wallKickTurnWindow) return false;
    const double l = std::sqrt(inFx_ * inFx_ + inFz_ * inFz_); if (l < 0.2) return false;
    if ((inFx_ * kickNx_ + inFz_ * kickNz_) / l < -0.2) return false;   // смотрим в стену, по которой лезем: прыжок в неё не нужен
    body.vx = inFx_ / l * p_.wallKickTurnSpeed; body.vz = inFz_ / l * p_.wallKickTurnSpeed; body.vy = p_.jumpSpeed * p_.wallKickTurnUp;
    kickClingT_ = 0; kickTurnUsed_ = true; jumpBuf_ = 0; jumped_ = true;
    events.jumped = true; events.wallKicked = true;
    return true;
  }
  bool kickAuto_ = false;
  bool tryWallKickUp() {   // курс головы, затем направление скорости (бег боком/взгляд мимо)
    if (kickAuto_) {   // авто в полёте: только по скорости и только при реальном движении на стену (иначе перебивает воллран)
      const double vl = std::sqrt(body.vx * body.vx + body.vz * body.vz);
      if (vl >= 0.5 && p_.wallKickNeedFacing) { const double hl = std::sqrt(inFx_ * inFx_ + inFz_ * inFz_); if (hl > 1e-6 && (inFx_ * body.vx + inFz_ * body.vz) / (hl * vl) < p_.wallKickAirFaceCos) return false; }   // взгляд не туда, куда летим — стена не цепляет
      return vl >= 0.5 ? kickProbe(body.vx, body.vz) : false;
    }
    if (p_.wallKickByVelocity) {   // как в ME: направление — по скорости тела (физика, а не взгляд); стоя у стены (скорость ~0) — по взгляду
      const double vl = std::sqrt(body.vx * body.vx + body.vz * body.vz);
      return vl >= 0.5 ? kickProbe(body.vx, body.vz) : kickProbe(inFx_, inFz_);
    }
    if (kickProbe(inFx_, inFz_)) return true;
    if (p_.wallKickNeedFacing) return false;   // без запасного варианта по скорости: только лицом к стене
    const int w0 = kickWhy_;
    if (kickProbe(body.vx, body.vz)) return true;
    if (kickWhy_ == 1) kickWhy_ = w0;
    return false;
  }
  bool grabAvailable(double nx, double nz) const {   // рядом есть за что взяться руками: держим или помним точку хвата перед собой
    if (!p_.wallKickYieldGrab) return false;
    if (grab_[0] || grab_[1]) return true;
    for (int i = 0; i < 2; ++i) {
      if (time_ - memT_[i] > p_.gripMemory + 1e-9) continue;
      const double dx = memA_[i].x - body.x, dz = memA_[i].z - body.z, dl = std::sqrt(dx * dx + dz * dz);
      if (dl < 1e-6) return true;
      if (dl <= body.r + p_.wallKickDist + 0.6 && (dx * nx + dz * nz) / dl < -0.2) return true;   // точка у самой стены впереди нас (нормаль смотрит на игрока)
    }
    return false;
  }
  bool kickProbe(double dirX, double dirZ) {   // стена ищется лучами ВДОЛЬ КУРСА (любой угол стены), а не по осям мира: ME-уровни не выровнены по осям
    kickWhy_ = 1;
    kickD_[0] = kickD_[1] = kickD_[2] = -1; kickInto_ = 0; kickFace_ = 0; kickTop_ = -1;   // диагностика не должна показывать числа прошлого тика (путала разбор 19.11)
    if (!p_.wallKickEnabled) { kickWhy_ = 14; return false; }   // выключен у двери (barge)
    if (body.climbing) { kickWhy_ = 15; return false; }         // уже держимся руками — рывок не нужен
    if (body.grounded) kickAirLock_ = false;
    if (kickAirLock_) { kickWhy_ = 2; return false; }
    const double hl = std::sqrt(dirX * dirX + dirZ * dirZ);
    if (hl < 0.2) { kickWhy_ = 16; return false; }
    const double hx = dirX / hl, hz = dirZ / hl, feet = body.c - body.hh, reach = body.r + p_.wallKickDist;
    V3 wp[2], wn[2]; const double hs[2] = {p_.wallKickProbeLo, p_.wallKickProbeHi};   // пояс и над ним (ME-стены часто с цоколем и нишами)
    kickD_[2] = -1;
    for (int k = 0; k < 2; ++k) {
      const V3 A{body.x, feet + hs[k], body.z}, B{body.x + hx * reach, feet + hs[k], body.z + hz * reach};
      Hit sh; kickD_[k] = -1;
      if (!q()->sphereSweep(A, B, p_.wallKickProbeR, sh)) { kickWhy_ = 3 + k; return false; }   // 3/4: нет стены на этой высоте (сфера, а не луч: цепляет ниши, колонны, цоколь)
      wp[k] = sh.p; wn[k] = sh.n; kickD_[k] = (sh.p.x - body.x) * hx + (sh.p.z - body.z) * hz;
      const double r = p_.wallKickProbeR;
      const Aabb contact{{sh.p.x-r, feet, sh.p.z-r}, {sh.p.x+r, feet+hs[k]+r, sh.p.z+r}};
      if (!p_.ladderAutoClimb && q()->ladderAt(contact)) { kickWhy_ = 11; return false; }
      if (std::fabs(wn[k].y) > 0.5) { kickWhy_ = 6; return false; }
    }
    double nx = wn[0].x, nz = wn[0].z; const double nl = std::sqrt(nx * nx + nz * nz);
    double nx1 = wn[1].x, nz1 = wn[1].z; const double nl1 = std::sqrt(nx1 * nx1 + nz1 * nz1);
    if (nl < 1e-6 || nl1 < 1e-6) return false;
    nx /= nl; nz /= nl; nx1 /= nl1; nz1 /= nl1;   // горизонтальная нормаль стены (от стены)
    if (nx * nx1 + nz * nz1 < p_.wallKickPlanarCos) { kickWhy_ = 7; return false; }   // на двух высотах разные плоскости (карниз/скос)
    if (kickAuto_ && kickD_[0] > body.r + p_.wallKickAutoDist + 1e-9) { kickWhy_ = 17; return false; }   // авто в полёте — только у самой стены: иначе рывок начинается в отдалении и руки не достают до стены (разбор 19.11 вечер: «поднимало на отдалении от объекта»)
    if (p_.wallKickYieldsToRun) {   // воллран приоритетнее залезания: если скорость вдоль стены уже годится для бега по стене — отпрыг вверх не берём
      const double vl2 = std::sqrt(body.vx * body.vx + body.vz * body.vz), into0 = -(body.vx * nx + body.vz * nz);
      const double tang = std::sqrt(std::max(0.0, vl2 * vl2 - into0 * into0));
      if (tang >= p_.wallRunMinAlong && tang >= p_.wallRunAngleCos * vl2) { kickWhy_ = 10; return false; }
    }
    const double d0 = (wp[0].x - body.x) * hx + (wp[0].z - body.z) * hz, d2 = (wp[1].x - body.x) * hx + (wp[1].z - body.z) * hz;
    if (std::fabs(d2 - d0) > p_.wallKickPlanarDist) { kickWhy_ = 7; return false; }   // стена отступила/выступила между высотами (карниз/скос)
    {   // верх стены: луч вниз внутри стены у найденной точки — поднимаемся ровно так, чтобы руки достали до кромки (а не на «среднюю» высоту)
      V3 tp, tn; const V3 inside{wp[1].x - nx * 0.1, 0, wp[1].z - nz * 0.1};
      kickTop_ = -1;
      if (q()->rayFirst({inside.x, feet + 4.5, inside.z}, {inside.x, feet + 1.0, inside.z}, tp, tn) && tp.y - feet < 4.45 && tn.y > 0.5) kickTop_ = tp.y - feet;   // edge = horizontal surface strictly below ray start; taller wall / vertical vent = no edge
    }
    if (p_.wallKickYieldGrab && grabAvailable(nx, nz)) { kickWhy_ = 13; return false; }   // рядом есть за что взяться руками — рывок не нужен
    if (kickTop_ > 0 && kickTop_ <= p_.wallKickMinWall) { kickWhy_ = 12; return false; }   // кромка в пределах рук: это хват/запрыгивание, а не залезание
    const double into = -(body.vx * nx + body.vz * nz), face = -(hx * nx + hz * nz);
    kickInto_ = into; kickFace_ = face;
    const bool fromStand = p_.wallKickFromStand && !kickAuto_;   // ME: с земли порога скорости нет — присасываемся к стене (400 uu/с)
    if (kickAuto_ && into < p_.wallKickAutoMinSpeed) { kickWhy_ = 8; return false; }
    if (!fromStand && into < p_.wallKickMinSpeed) { kickWhy_ = 8; return false; }
    if (face < p_.wallKickFaceCos) { kickWhy_ = 9; return false; }
    const double vInto = fromStand ? std::max(into, p_.wallKickSuck) : into;
    const double k = std::clamp(vInto / std::max(1e-6, p_.wallKickSpeedFull), 0.0, 1.0);
    double H = p_.wallKickRiseMin + (p_.wallKickRiseMax - p_.wallKickRiseMin) * k;
    if (kickTop_ > 0) H = std::clamp(kickTop_ - p_.wallKickHandReach, p_.wallKickRiseMin, p_.wallKickRiseMax + 1.2);
    kickFlat_ = kickTop_ < 0 || kickTop_ - p_.wallKickHandReach > p_.wallKickRiseMax + 1.5;   // ровная стена: сверху залезать некуда — в конце к стене не прижимаем, мувмент не обрываем
    if (kickFlat_) H = std::max(H, p_.wallKickRiseMax);   // и можно забраться чуть выше
    const double keep = std::clamp(p_.wallKickTangentKeep, 0.0, 1.0);
    const double tx = body.vx + into * nx, tz = body.vz + into * nz;   // скорость вдоль стены
    body.vx = nx * p_.wallKickAway + tx * keep; body.vz = nz * p_.wallKickAway + tz * keep;
    body.vy = std::sqrt(2.0 * p_.gravity * H);
    body.grounded = false;
    kickAirLock_ = true; kickWhy_ = 0; kickT_ = time_; kickTurnUsed_ = false;
    if (p_.wallKickCling > 0) {   // «бег вверх по стене»: прижим к стене и сниженная гравитация, подъём идёт вдоль стены, а не отлётом
      kickClingT_ = p_.wallKickCling; kickNx_ = nx; kickNz_ = nz;
      body.vy = std::sqrt(2.0 * p_.gravity * p_.wallKickClingGrav * H) * p_.wallKickRiseSpeed;   // множитель скорости подъёма: 1 — рассчитанная под высоту, больше — быстрее и выше
      body.vx = tx * keep - nx * p_.wallKickPress; body.vz = tz * keep - nz * p_.wallKickPress;
    }
    jumpBuf_ = 0; jumpedSinceGround_ = true; jumped_ = true;
    events.jumped = true; events.wallKicked = true;
    return true;
  }
  // ---- бег по стене: вход в воздухе при касании, скорость вдоль стены; Chakram — числа, TRS — без руки/кнопки (скорость от намерения), Burst — взгляд
  void tryWallRun(const Input& in, double dt) {
    runWhy_ = 0;
    if (!p_.wallRunEnabled || wallRunCd_ > 0 || body.grounded || body.climbing || wallAxis_ < 0) return;
    if (time_ - wallSeenT_ > std::max(dt * 1.5, p_.wallRunEntryGrace)) return;
    // у стены в воздухе: дальше любой отказ записывается в runWhy_ (для логов vrtest)
    if (p_.wallRunBlockGate > 0 && time_ - hBlockT_ < p_.wallRunBlockGate) { runWhy_ = 11; return; }   // свежий наземный упор в стену: прыжок остаётся прыжком, «отпрыг» с воллрана не срабатывает (T-4EF43132, 16.11)
    if (wallLockOn_ && wallAxis_ == wallLockAxis_ && wallSign_ == wallLockSign_ && std::fabs(wallCoord_ - wallLockCoord_) <= p_.wallJumpSamePlane + 1e-9) { runWhy_ = 3; return; }
    const bool assist = hookState_ != HookState::Idle || time_ - hookEndT_ <= p_.wallRunHookAssist;   // с хука стик/взгляд вдоль стены не требуются
    const bool ax0 = wallAxis_ == 0;
    const double vt = ax0 ? body.vz : body.vx, vh = std::sqrt(body.vx * body.vx + body.vz * body.vz);
    if (std::fabs(vt) < p_.wallRunMinAlong * (assist ? 0.6 : 1.0)) { runWhy_ = 4; return; }
    if (std::fabs(vt) < p_.wallRunAngleCos * vh) { runWhy_ = 5; return; }
    if (!assist && in.moveIntent < p_.wallRunMinIntent && std::fabs(vt) < p_.wallRunIntentFreeSpeed) { runWhy_ = 2; return; }   // быстрое движение вдоль стены — уже намерение
    const double dir = vt > 0 ? 1.0 : -1.0, rx = ax0 ? 0.0 : dir, rz = ax0 ? dir : 0.0;
    const double fl = std::sqrt(in.fx * in.fx + in.fz * in.fz);
    if (!assist && fl > 1e-6 && (in.fx * rx + in.fz * rz) / fl < p_.wallRunHeadCos) { runWhy_ = 6; return; }
    if (heightBelow() < p_.wallRunMinHeight || wallTop_ < body.c) { runWhy_ = 7; return; }
    {   // как в ME (WallRunningMinWallHeight 192 uu): стена не ниже 1.9 м над ногами и сплошная на высоте тела и головы — «пяточка» (цоколь, карниз, край у ног) не считается
      const double feet0 = body.c - body.hh, feet = (groundFeet_ <= feet0 && feet0 - groundFeet_ <= 1.5) ? groundFeet_ : feet0;   // высота стены — от земли, с которой прыгнули (в прыжке ноги подняты ~на метр, и обычная стена казалась низкой)
      if (wallTop_ - feet < p_.wallRunMinWallHeight) { runWhy_ = 8; return; }
      const double wc = wallCoord_, bx = wallAxis_ == 0 ? body.x : body.z; const double dir = wc >= bx ? 1.0 : -1.0, reach = std::fabs(wc - bx) + 0.15;
      const double hs[3] = {feet + 0.9, body.c, feet + std::min(1.7, p_.wallRunMinWallHeight - 0.1)};
      for (double hy : hs) {
        V3 hp, hn; const V3 A{body.x, hy, body.z}, B = wallAxis_ == 0 ? V3{body.x + dir * reach, hy, body.z} : V3{body.x, hy, body.z + dir * reach};
        if (!q()->rayFirst(A, B, hp, hn) || std::fabs((wallAxis_ == 0 ? hp.x : hp.z) - wc) > p_.wallRunSolidTol) { runWhy_ = 9; return; }
      }
    }
    runAxis_ = wallAxis_; runSign_ = wallSign_; runCoord_ = wallCoord_; runDir_ = dir; runAlong_ = std::fabs(vt);
    runVz0_ = runRiseT_ = 0;
    if (p_.wallRunMeHeight > 0) {   // ME (TdMove_WallRun): вертикаль набирается до ~1.7 м от места прыжка, vz = sqrt(2*h*820 uu/с²), h — 1.7 м минус уже набранная высота
      const double gained = std::max(0.0, (body.c - body.hh) - groundFeet_), h = std::max(0.0, p_.wallRunMeHeight - gained);
      runVz0_ = std::sqrt(2.0 * h * p_.wallRunMeGrav); runRiseT_ = runVz0_ / p_.wallRunMeGrav;
    }
    runT_ = runLost_ = runIntentLost_ = 0; runEndWhy_ = 0; runBypass_ = 0; runAssist_ = assist || std::fabs(vt) >= p_.wallRunIntentFreeSpeed;
    wallLockOn_ = true; wallLockAxis_ = runAxis_; wallLockSign_ = runSign_; wallLockCoord_ = runCoord_;   // та же стена — не раньше приземления
    mode_ = Mode::WallRun;
    events.wallRunBegan = true;
  }
  void endWallRun() {
    mode_ = Mode::Free;
    wallRunCd_ = p_.wallRunCooldown;
    runEndT_ = time_;
    events.wallRunEnded = true;
  }
  // ход вдоль стены: мелкое препятствие (труба, обвязка, уступ) обходим сдвигом вверх/вниз или от стены, а не сходим с бега (лог 31.10: сход «препятствие по ходу» через 0.4 с на ровном месте)
  bool wallRunAdvance(int axis, double delta) {
    bool bl;
    const double d = sweep(axis, delta, bl);
    if (axis == 0) body.x += d; else body.z += d;
    if (!bl) return false;
    const double rest = delta - d, lim = p_.wallRunBypass;
    if (lim <= 0) return true;
    const int sideAxis = axis == 0 ? 2 : 0;
    for (double h = 0.05; h <= lim + 1e-9; h += 0.05) {
      for (int k = 0; k < 3; ++k) {
        const Body keep = body;
        if (k == 0) body.c += h; else if (k == 1) body.c -= h; else (sideAxis == 0 ? body.x : body.z) += runSign_ * h * 0.5;   // k==2: от стены
        bool b2 = false;
        if (fits(body.x, body.c, body.z, body.hh, body.r)) {
          const double d2 = sweep(axis, rest, b2);
          if (!b2) { if (axis == 0) body.x += d2; else body.z += d2; ++runBypass_; return false; }
        }
        body = keep;
      }
    }
    return true;
  }
  void wallRunStep(double dt, const Input& in) {
    runT_ += dt;
    sinceGround_ += dt;
    scanWall();
    const bool same = wallAxis_ == runAxis_ && wallSign_ == runSign_ && wallSeenT_ == time_;
    runLost_ = same ? 0.0 : runLost_ + dt;
    runIntentLost_ = (!runAssist_ && in.moveIntent < p_.wallRunMinIntent) ? runIntentLost_ + dt : 0.0;
    if (runAlong_ < p_.wallRunTarget) runAlong_ = std::min(p_.wallRunTarget, runAlong_ + p_.wallRunAccel * dt);
    else runAlong_ = std::max(p_.wallRunTarget, runAlong_ - p_.wallRunOverDecay * dt);
    runAlong_ = std::min(runAlong_, p_.wallRunMaxSpeed);
    double vy;
    const bool meRise = p_.wallRunMeHeight > 0;
    const double riseT = meRise ? runRiseT_ : p_.wallRunRiseTime;
    if (runT_ < riseT) vy = meRise ? runVz0_ - p_.wallRunMeGrav * runT_ : p_.wallRunRise * (1.0 - runT_ / p_.wallRunRiseTime);
    else if (meRise && runT_ < p_.wallRunRiseTime) vy = 0.0;   // апекс достигнут, дальше спуск по прежней шкале (с момента wallRunRiseTime)
    else {
      const double u = runT_ - (meRise ? p_.wallRunRiseTime : riseT), sc = p_.wallRunGravFrom + (1.0 - p_.wallRunGravFrom) * std::min(1.0, u / p_.wallRunGravRamp);
      vy = std::max(-p_.gravity * sc * u, -2.0 * p_.gravity);
    }
    double nv = 0;   // прилипание: держим зазор wallRunClearance (положительный — к стене)
    if (same) {
      if (wallGap_ > p_.wallRunClearance + 0.0025) nv = std::min(p_.wallRunStick, (wallGap_ - p_.wallRunClearance) / dt);
      else if (wallGap_ < p_.wallRunClearance - 0.0025) nv = -std::min(p_.wallRunStick, (p_.wallRunClearance - wallGap_) / dt);
    }
    const double vn = -runSign_ * nv;
    if (runAxis_ == 0) { body.vz = runDir_ * runAlong_; body.vx = vn; } else { body.vx = runDir_ * runAlong_; body.vz = vn; }
    body.vy = vy;
    if (runT_ < p_.wallRunJumpDelay) jumpBuf_ = 0;
    if (jumpBuf_ > 0) {   // прыжок от стены: вдоль сохраняется, от стены 3.5, вверх 6
      doWallJump(runAxis_, runSign_, runCoord_);
      runEndWhy_ = 7;
      endWallRun();
      return;
    }
    bool end = false;
    const bool bt = runAxis_ == 0 ? wallRunAdvance(2, body.vz * dt) : wallRunAdvance(0, body.vx * dt);
    if (runAxis_ == 0) moveH(0, body.vx * dt); else moveH(2, body.vz * dt);
    if (bt) { end = true; runEndWhy_ = 1; }   // угол/препятствие по ходу
    if (move(1, body.vy * dt)) {
      if (body.vy < 0) { body.grounded = true; events.landed = true; events.landSpeed = -body.vy; }
      body.vy = 0; end = true; runEndWhy_ = 2;
    }
    const double fl = std::sqrt(in.fx * in.fx + in.fz * in.fz);
    const double rx = runAxis_ == 0 ? 0.0 : runDir_, rz = runAxis_ == 0 ? runDir_ : 0.0;
    if (fl > 1e-6 && (in.fx * rx + in.fz * rz) / fl < p_.wallRunHeadExitCos) { end = true; if (!runEndWhy_) runEndWhy_ = 3; }
    if (runT_ > p_.wallRunMaxTime) { end = true; if (!runEndWhy_) runEndWhy_ = 4; }
    if (runLost_ > p_.wallRunLostTime) { end = true; if (!runEndWhy_) runEndWhy_ = 5; }
    if (runIntentLost_ > p_.wallRunLostTime) { end = true; if (!runEndWhy_) runEndWhy_ = 6; }
    if (end) endWallRun();
  }
  // ---- прыжок с виса (TRS ProcessWallJump): v = boost * (wH * (−скорость руки) + wB * скорость тела за 0.5 с с маской по вертикали)
  void hangJump() {
    const int d = order_.empty() ? -1 : order_.back();
    const V3 hv = d >= 0 ? handH_[d].vel(p_.hangJumpHandTime) : V3{};
    V3 pv = bodyH_.vel(p_.hangJumpBodyTime);
    pv.y *= p_.hangJumpYMask;
    V3 v{p_.hangJumpBoost * (-p_.hangJumpHandWeight * hv.x + p_.hangJumpBodyWeight * pv.x),
         p_.hangJumpBoost * (-p_.hangJumpHandWeight * hv.y + p_.hangJumpBodyWeight * pv.y),
         p_.hangJumpBoost * (-p_.hangJumpHandWeight * hv.z + p_.hangJumpBodyWeight * pv.z)};
    v.y = std::max(v.y, p_.hangJumpMinUp);
    const double sp = len(v);
    if (sp > p_.hangJumpMax) { const double k = p_.hangJumpMax / sp; v.x *= k; v.y *= k; v.z *= k; }
    body.vx = v.x; body.vy = v.y; body.vz = v.z;
    for (int i = 0; i < 2; ++i) grab_[i] = false;
    order_.clear();
    body.climbing = false;
    jumpBuf_ = 0; jumpedSinceGround_ = true; jumped_ = true;
    regrabLock_ = p_.climbRegrabLock; lowGravT_ = p_.hangJumpLowGravTime;
    events.released = true; events.hangJumped = true; events.jumped = true;
  }
  // ---- подкат (Burst: резкий присед головой на скорости >= 3.5 м/с; Chakram: скорость и выход; кнопка — для сидя/без трекинга головы)
  void pushHead(const Input& in) {
    if (!std::isfinite(in.head.y)) return;
    if (headN_ == 64) { for (int i = 1; i < 64; ++i) { headT_[i - 1] = headT_[i]; headYs_[i - 1] = headYs_[i]; } --headN_; }
    headT_[headN_] = time_; headYs_[headN_] = in.head.y; ++headN_;
  }
  double headVelY() const {   // средняя вертикальная скорость головы за slideDuckWindow
    if (headN_ < 2) return 0;
    int i = headN_ - 1;
    while (i > 0 && headT_[headN_ - 1] - headT_[i - 1] <= p_.slideDuckWindow + 1e-9) --i;
    const double dt = headT_[headN_ - 1] - headT_[i];
    return dt > 0.5 * p_.slideDuckWindow ? (headYs_[headN_ - 1] - headYs_[i]) / dt : 0;
  }
  bool slideSurface(double feet, double reach, V3& normal, bool& autoSlide) const {
    const V3 start{body.x, feet + 0.2, body.z}, end{body.x, feet - reach, body.z};
    V3 hit;
    const bool found = q()->rayFirst(start, end, hit, normal)
      && finite3(normal) && normal.y > p_.slideSlopeMinNy && normal.y < 0.985;
    autoSlide = found && downhillSurface(normal) && q()->allowsSlopeSlide(start, end, hit, normal);
    return found;
  }
  bool downhillSurface(const V3& normal) const {
    // Диапазон TdMove_RumpSlide: ниже 0.60 слишком круто, выше 0.90 обычная ходьба.
    return p_.slopeSlideEnabled && normal.y >= 0.60 && normal.y <= p_.slopeSlideMaxNy;
  }
  double slopeSpeedCap() const { return std::min(10.0, p_.slideMaxSpeed); }  // ME MaxSlideSpeed, м/с
  static constexpr double kSlopeSideSpeed = 3.5;
  static constexpr double kSlopeSideAcceleration = 2.2;   // измеренный отклик RumpSlide на Escape_p, м/с²
  void slopeVelocity(double nx, double nz, double down, double side) {
    const double cap = slopeSpeedCap();
    side = std::clamp(side, -cap, cap);
    down = std::min(down, std::sqrt(std::max(0.0, cap * cap - side * side)));
    body.vx = nx * down - nz * side;
    body.vz = nz * down + nx * side;
    slideSpeed_ = std::hypot(body.vx, body.vz);
    if (slideSpeed_ > 1e-6) { slideDirX_ = body.vx / slideSpeed_; slideDirZ_ = body.vz / slideSpeed_; }
  }
  bool startSlopeSlide(double feet, double impact) {
    if (!p_.slideEnabled || !p_.slopeSlideEnabled || mode_ != Mode::Free) return false;
    V3 normal;
    bool autoSlide;
    if (!slideSurface(feet, 0.55, normal, autoSlide) || !autoSlide) return false;
    if (impact <= 0 && normal.y > p_.slopeSlideRunMaxNy) {   // 13.11: на бегу (без посадки) пологий проходимый пандус (0.77–0.87) давал микрослоупы по 0.04–0.4 с и съедал скорость: съезжаем, только если склон тянется дальше
      const double nh = std::hypot(normal.x, normal.z); if (nh <= 1e-6) return false;
      const double ux = normal.x / nh, uz = normal.z / nh, drop = nh / normal.y;
      for (const double dd : {0.8, 1.6, 2.4}) {
        V3 hp, hn; const double fy = feet - dd * drop;
        if (!q()->rayFirst({body.x + ux * dd, fy + 0.5, body.z + uz * dd}, {body.x + ux * dd, fy - 0.5, body.z + uz * dd}, hp, hn) || !finite3(hn) || hn.y < 0.60 || hn.y > 0.90) return false;
      }
    }
    const double h = std::hypot(normal.x, normal.z);
    if (h <= 1e-6) return false;
    if (!fits(body.x, feet + p_.slideHH, body.z, p_.slideHH, p_.slideR)) {
      if (impact <= 0 || p_.slideR <= body.r) return false;
      // Узкая капсула в воздухе касается склона ниже, чем капсула слайда.
      const double rise = std::min(0.20, (p_.slideR - body.r) * h / normal.y + 0.03);
      const Aabb raised = aabb(body.x, feet + rise + p_.slideHH, body.z, p_.slideHH, p_.slideR);
      if (!q()->fits(raised)) return false;
      const double down = q()->sweepAxis(raised, 1, -rise);
      if (down <= -rise + 1e-6) return false;
      feet += std::min(rise, rise + down + 0.001);
      if (!fits(body.x, feet + p_.slideHH, body.z, p_.slideHH, p_.slideR)) return false;
    }
    const double nx = normal.x / h, nz = normal.z / h;
    const double along = body.vx * nx + body.vz * nz;
    if (impact <= 0 && along <= 0.25) return false;
    // Проекция входящей скорости на склон. Сохраняем уже набранный ход вниз до ограничения скорости.
    const double projected = (along * normal.y + impact * h) * normal.y;
    const double speed = std::max({p_.slideExitSpeed + 0.3, along, projected});
    const double side = std::clamp(-nz * body.vx + nx * body.vz, -kSlopeSideSpeed, kSlopeSideSpeed);
    body.c = feet + body.hh;
    beginSlide(nx, nz, speed, false);
    slopeSliding_ = true;
    slideDbgNy = slideDbgMinNy = normal.y;
    slopeVelocity(nx, nz, speed, side);
    return true;
  }
  void trySlide(const Input& in) {
    if (!p_.slideEnabled || slideCd_ > 0 || body.climbing || !body.grounded) return;
    const double sp = std::sqrt(body.vx * body.vx + body.vz * body.vz);
    // Падение (высота >= rollMinFall) + присед в любой момент падения или сразу после посадки = кувырок (ME SkillRoll), подката при падении нет;
    // подкат — только когда не падаем. Скорость не важна: даже отвесное падение даёт кувырок на месте.
    const bool highLanding = time_ - lastLandT_ <= std::max(p_.rollWindow, p_.slideLandBuffer) && lastFallH_ >= rollMinFallNow();
    const bool rollRequested = highLanding && rollModeWants(p_.rollMode, rollWanted_ || (in.crouch && !prevCrouch_) || headVelY() < p_.slideDuckVel);   // 07.12 roll.mode: авто/выкл.
    if (!rollRequested && sp > 0.25 && startSlopeSlide(body.c - body.hh, 0)) return;
    if (highLanding) {   // после падения обычного подката нет и за окном кувырка, пока держится буфер приседа
      if (p_.rollMaxFall > 0 && lastFallH_ > std::max(p_.rollMaxFall, rollMinFallNow())) return; // слишком высокое падение не превращать в обычный подкат
      if (time_ - lastLandT_ > p_.rollWindow) return;   // окно кувырка кончилось
      if (!rollRequested) return;
      // Обычный присед мог сжать капсулу в самом тике посадки. Для кувырка
      // полный рост не требуется, но его собственная капсула обязана помещаться.
      if (!fits(body.x, body.c - body.hh + p_.slideHH, body.z, p_.slideHH, p_.slideR)) return;
      double dx = body.vx, dz = body.vz; const double l = std::sqrt(dx * dx + dz * dz);
      const double gl = std::sqrt(inFx_ * inFx_ + inFz_ * inFz_);
      if (p_.rollByGaze && gl > 1e-6) { dx = inFx_ / gl; dz = inFz_ / gl; }   // кувырок по взгляду, а не по скорости (пользователь 22.10: «по диагонали, а должен прямо»)
      else if (l > 0.5) { dx /= l; dz /= l; } else { const double fl = std::sqrt(inFx_ * inFx_ + inFz_ * inFz_); dx = fl > 1e-6 ? inFx_ / fl : 0; dz = fl > 1e-6 ? inFz_ / fl : -1; }
      beginSlide(dx, dz, p_.rollKeepMomentum ? std::max(sp, p_.rollMinSpeed) : std::clamp(sp, p_.rollMinSpeed, p_.rollMaxSpeed), false);
      rolling_ = true; slideMinT_ = p_.rollMinTime; if (p_.rollSpin) { rollSpinT_ = 0; slideMinT_ = std::max(slideMinT_, p_.rollSpinTime); } events.rolled = true; rollWanted_ = false; lastLandT_ = -1e9;
      return;
    }
    if (prof_ != Stand || sp < p_.slideMinSpeed) return;
    const bool buffered = time_ - airCrouchT_ <= p_.slideLandBuffer;
    const bool landSettling = time_ - lastLandT_ <= p_.slideLandDuckIgnore;   // 13.11: микроподкаты — просадка головы при посадке/приседе в воздухе съедала скорость; живой наклон головы сразу после посадки не считается подкатом, буфер приседа до посадки — только пока присед ещё держится
    const bool duck = (!landSettling && headVelY() < p_.slideDuckVel) || (buffered && !airCrouchKey_ && in.crouch), key = (in.crouch && !prevCrouch_) || (buffered && airCrouchKey_);   // присед до посадки сохраняет способ (головой/кнопкой)
    if (!duck && !key) return;
    const double fade = std::clamp((p_.slideBoostTo - sp) / (p_.slideBoostTo - p_.slideBoostFrom), 0.0, 1.0);
    beginSlide(body.vx / sp, body.vz / sp, std::min(p_.slideMaxSpeed, sp + p_.slideBoost * fade), duck && !key);
    slideMinT_ = buffered ? std::max(p_.slideMinTime, p_.slideBufferedMinTime) : p_.slideMinTime;   // ранний присед не должен давать мелкий подкат
  }
  void beginSlide(double dx, double dz, double speed, bool byHead) {
    airCrouchT_ = -1e9; rolling_ = slopeSliding_ = false;
    slideByHead_ = byHead; slideHeadY0_ = head_.y; slideSpeed_ = speed; slideDirX_ = dx; slideDirZ_ = dz;
    // капсула подката на полу; смещение базы гасится офсетом камеры (как у air-tuck)
    const double feet = body.c - body.hh, oldBase = baseY();
    body.hh = p_.slideHH; body.r = p_.slideR; body.c = feet + p_.slideHH; cOff_ = p_.standHH;
    cam_.y += oldBase - baseY();
    prof_ = Tuck; body.tucked = true; jumped_ = false;
    slideT_ = 0; slideMinT_ = p_.slideMinTime; slideAir_ = false; slideAirT_ = 0;
    slideDbgNy = slideDbgMinNy = 1; slideDbgAirT = slideDbgLen = 0; slideDbgEdges = 0;
    mode_ = Mode::Slide;
    events.slideBegan = true;
  }
  // ---- хук. Прицел и захват — Burst (конус 15°, оценка расстояние+угол, видимость), верёвка — Chakram/TRS Adaptive
  // (радиальная скорость поджимается односторонне, трение тангенциальной), подтягивание — взмах руки к цели (TRS IAAGrappleMovingHand).
  bool hookVisible(const V3& o, const V3& t) const {
    V3 wp, wn;
    if (!rayFirst(o, t, wp, wn)) return true;
    return len({wp.x - t.x, wp.y - t.y, wp.z - t.z}) <= 0.01;
  }
  // лучшая точка для руки i в конусе cone (cur — текущая цель: липкость); −1 — нет
  int findHook(const Input& in, int i, double cone, int cur) const {
    if (!p_.hookEnabled || !hooksP() || grab_[i] || body.climbing || !finite3(in.hand[i].pos)) return -1;
    const V3 o = handWorld(in.hand[i]);
    V3 d = in.hand[i].dir;
    if (len(d) < 0.5) d = {o.x - body.x, o.y - (baseY() + head_.y), o.z - body.z};
    const double dl = len(d);
    if (!(dl > 1e-9)) return -1;
    d = {d.x / dl, d.y / dl, d.z / dl};
    double best = 1e18;
    int res = -1;
    for (size_t k = 0; k < hooksP()->size(); ++k) {
      const HookPoint& hp = (*hooksP())[k];
      if (!(hp.priority > 0) || !finite3(hp.pos)) continue;
      const bool sticky = (int)k == cur;
      const V3 t{hp.pos.x - o.x, hp.pos.y - o.y, hp.pos.z - o.z};
      const double dist = len(t);
      const double range = (hp.range > 0 ? hp.range : p_.hookRange) * (sticky ? p_.hookStickyRange : 1.0);
      if (dist < p_.hookMinRange || dist > range) continue;
      const double cs = std::clamp((d.x * t.x + d.y * t.y + d.z * t.z) / dist, -1.0, 1.0);
      const double ang = std::acos(cs) * 180.0 / 3.14159265358979323846;
      if (ang > cone + (sticky ? p_.hookStickyDeg : 0.0)) continue;
      const double score = (dist + ang * p_.hookAimPerDeg) / hp.priority;
      if (score >= best) continue;
      if (!hookVisible(o, hp.pos)) continue;
      best = score;
      res = (int)k;
    }
    return res;
  }
  void hookAimUpdate(const Input& in) {
    for (int i = 0; i < 2; ++i) {
      const int cur = aim_[i];
      aim_[i] = findHook(in, i, p_.hookCone, cur);
      if (aim_[i] >= 0) { aimMem_[i] = aim_[i]; aimMemT_[i] = time_; }
    }
  }
  void endHook() {
    if (hookState_ == HookState::Idle) return;
    if (mode_ == Mode::Pull) {   // выход из подтягивания: потолок скорости
      mode_ = Mode::Free;
      const double s = len({body.vx, body.vy, body.vz});
      if (s > p_.hookPullExit) { const double k = p_.hookPullExit / s; body.vx *= k; body.vy *= k; body.vz *= k; }
    }
    hookState_ = HookState::Idle;
    hookCd_ = p_.hookCooldown; hookEndT_ = time_;
    hookStrain_ = 0;
    events.hookEnded = true;
  }
  void hookTick(const Input& in, double dt) {
    hookCd_ = std::max(0.0, hookCd_ - dt);
    hookAimUpdate(in);
    bool trig[2];
    for (int i = 0; i < 2; ++i) trig[i] = in.hand[i].trigger && finite3(in.hand[i].pos);
    struct Save { bool* p; const bool* t; ~Save() { p[0] = t[0]; p[1] = t[1]; } } save{prevTrig_, trig};
    if (!p_.hookEnabled || body.climbing || (mode_ != Mode::Free && mode_ != Mode::Pull && mode_ != Mode::WallRun && mode_ != Mode::Glide)) { endHook(); return; }
    for (int i = 0; i < 2; ++i) { if (trig[i] && !prevTrig_[i]) { pressT_[i] = time_; pressBlk_[i] = hookCd_ > 0; } if (!trig[i] && prevTrig_[i]) relT_[i] = time_; }
    for (int i = 0; i < 2; ++i) {   // новый захват (повторный триггер другой рукой перехватывает); цель — прицел той же руки; буфер действия: нажатие, цель в памяти прицела, расширенный конус, короткий тап
      const bool tap = !trig[i] && p_.hookTapHold > 0 && relT_[i] >= pressT_[i] && capPress_[i] != pressT_[i] && !pressBlk_[i];
      if ((!trig[i] && !tap) || time_ - pressT_[i] > p_.hookFuzzyWindow + 1e-9 || hookCd_ > 0) continue;
      int a = aim_[i];
      if (a < 0 && aimMem_[i] >= 0 && time_ - aimMemT_[i] <= p_.hookAimMemory + 1e-9) a = aimMem_[i];
      if (a < 0) a = findHook(in, i, p_.hookPressCone, -1);
      if (a < 0) continue;
      if (hookState_ != HookState::Idle) { if (i == hookHand_) continue; endHook(); }
      if (mode_ == Mode::WallRun || mode_ == Mode::Glide) interrupt();
      hookHand_ = i; hookAnchor_ = (*hooksP())[a].pos; hookT_ = 0; hookBlocked_ = 0;
      capPress_[i] = pressT_[i];
      tapUntil_ = tap ? time_ + p_.hookTapHold : 0.0;
      hookState_ = HookState::Captured;
      events.hookCaptured = true;
      break;
    }
    if (hookState_ != HookState::Idle && (mode_ == Mode::WallRun || mode_ == Mode::Glide)) { endHook(); return; }   // эти режимы владеют скоростью — верёвка снимается
    if (hookState_ == HookState::Idle) return;
    hookT_ += dt;
    const int h = hookHand_;
    const V3 hw = handWorld(in.hand[h]);
    const V3 c{body.x, body.c, body.z};
    if ((!trig[h] && time_ >= tapUntil_) || hookT_ > p_.hookMaxHold || len({c.x - hookAnchor_.x, c.y - hookAnchor_.y, c.z - hookAnchor_.z}) > p_.hookRange + p_.hookLeaveDist) { endHook(); return; }
    if (!hookVisible(hw, hookAnchor_)) hookBlocked_ += dt; else hookBlocked_ = 0;
    if (hookBlocked_ >= p_.hookBlockedTime) { endHook(); return; }
    if (hookState_ != HookState::Pull && hookT_ >= p_.hookFlickDelay) {   // рывок руки НА СЕБЯ (от цели к телу) — подтягивание. ЗНАК: в TRS скорость руки хранится как (prev−current)/dt, поэтому его формула "к цели" физически означает "от цели"; здесь hv — истинная скорость
      const V3 hv = handH_[h].vel(p_.hookFlickWindow);
      const V3 td{hookAnchor_.x - hw.x, hookAnchor_.y - hw.y, hookAnchor_.z - hw.z};
      const double sp = len(hv), tl = len(td);
      if (sp >= p_.hookFlickSpeed && tl > 1e-6 && (hv.x * td.x + hv.y * td.y + hv.z * td.z) / (sp * tl) <= -p_.hookFlickCos) {
        hookState_ = HookState::Pull; mode_ = Mode::Pull; pullT_ = 0; body.grounded = false;
        events.hookPulled = true;
        return;
      }
    }
    if (hookState_ == HookState::Captured && !body.grounded && mode_ == Mode::Free) {   // верёвка включается в воздухе (Chakram)
      const double D0 = len({c.x - hookAnchor_.x, c.y - hookAnchor_.y, c.z - hookAnchor_.z});
      ropeLen_ = std::clamp(D0, p_.hookRopeMin, p_.hookRopeMax);
      ropeTarget_ = ropeLen_;   // близко: дуга по моей дистанции до точки
      if (p_.hookArcAuto) ropeTarget_ = std::clamp(std::min(ropeLen_, arcLength(c, len({body.vx, body.vy, body.vz}))), p_.hookRopeMin, ropeLen_);   // далеко: втягиваемся к максимальной безопасной дуге
      ropeMinD_ = D0;
      hookState_ = HookState::Rope;
      events.hookRopeBegan = true;
    } else if (hookState_ == HookState::Rope && body.grounded) hookState_ = HookState::Captured;   // приземление снимает верёвку (TRS), захват остаётся
  }
  double groundAt(double x, double z, double yFrom) const {   // верх поверхности под точкой (пол y=0 и блоки, перекрывающие капсулу по xz), не выше yFrom
    const double top = q()->groundTop(x, z, p_.standR, yFrom);
    return top;
  }
  // максимальная дуга: самая длинная верёвка (не больше hookArcMaxLen), при которой низшая точка качания (с запасом по энергии) не задевает поверхность
  double arcLength(const V3& c, double speed) const {
    const V3 A = hookAnchor_;
    const double dx = c.x - A.x, dz = c.z - A.z, h = std::sqrt(dx * dx + dz * dz);
    const double ux = h > 1e-6 ? dx / h : 1.0, uz = h > 1e-6 ? dz / h : 0.0;
    const double below = c.y <= A.y ? 1.0 : -1.0;
    for (double L = std::min(p_.hookArcMaxLen, p_.hookRopeMax); L >= p_.hookRopeMin - 1e-9; L -= 0.25) {
      const double cos0 = below * std::sqrt(std::max(0.0, 1.0 - (h / L) * (h / L)));   // угол от вертикали при данной длине и горизонтальном смещении
      const double cosm = std::max(-1.0, cos0 - speed * speed / (2.0 * p_.gravity * L));
      const double thm = std::acos(std::clamp(cosm, -1.0, 1.0));
      bool ok = true;
      for (int i = 0; i <= 24 && ok; ++i) {
        const double th = -thm + 2.0 * thm * i / 24.0;
        const double px = A.x + ux * L * std::sin(th), pz = A.z + uz * L * std::sin(th), py = A.y - L * std::cos(th);
        if (py - body.hh < groundAt(px, pz, py + body.hh) + p_.hookArcClearance) ok = false;
      }
      if (ok) return L;
    }
    return p_.hookRopeMin;
  }
  // верёвка (Chakram GenerateMove / TRS Adaptive): центр — центр капсулы; наружу идти нельзя, внутрь — свободно
  void ropeStep(double dt) {
    hookStrain_ = 0;
    V3 out{body.x - hookAnchor_.x, body.c - hookAnchor_.y, body.z - hookAnchor_.z};
    const double D = len(out);
    if (!(D > 1e-6)) return;
    out = {out.x / D, out.y / D, out.z / D};
    const double r0 = body.vx * out.x + body.vy * out.y + body.vz * out.z;
    const double f = std::max(0.0, 1.0 - p_.hookAirFriction * dt);
    V3 tg{(body.vx - out.x * r0) * f, (body.vy - out.y * r0) * f, (body.vz - out.z * r0) * f};
    double r = r0;
    ropeMinD_ = std::min(ropeMinD_, D);
    if (ropeLen_ > ropeTarget_) ropeLen_ += (ropeTarget_ - ropeLen_) * std::min(1.0, p_.hookArcShrink * dt);   // вход на дугу: верёвка плавно к целевой длине
    if (p_.hookRatchet && D < ropeLen_) ropeLen_ += (std::max(D, std::min(ropeLen_, p_.hookRatchetMin)) - ropeLen_) * std::min(1.0, p_.hookRatchetRate * dt);
    const double err = D - ropeLen_;
    if (err > 0) {
      const double target = std::max(-std::min(err * p_.hookRetract, p_.hookMaxRetract), -err / dt);
      if (r > target) { hookStrain_ = std::clamp((r - target) / 0.5, 0.0, 1.0); r = target; }
    }
    body.vx = tg.x + out.x * r; body.vy = tg.y + out.y * r; body.vz = tg.z + out.z * r;
    if (p_.hookMaxSwingSpeed > 0) {
      const double s = len({body.vx, body.vy, body.vz});
      if (s > p_.hookMaxSwingSpeed) { const double k = std::max(p_.hookMaxSwingSpeed, s * 0.9) / s; body.vx *= k; body.vy *= k; body.vz *= k; }
    }
  }
  void ropeClamp() {   // страховка положения: за сферой верёвки (по итогам движения с коллизиями) — вернуть на сферу
    V3 out{body.x - hookAnchor_.x, body.c - hookAnchor_.y, body.z - hookAnchor_.z};
    const double D = len(out), ex = D - std::max(ropeLen_, ropeMinD_) - p_.hookPosSlack;   // пока верёвка втягивается к дуге, не дальше достигнутого сближения
    if (!(D > 1e-6) || ex <= 0) return;
    out = {out.x / D, out.y / D, out.z / D};
    moveH(0, -out.x * ex); moveH(2, -out.z * ex); move(1, -out.y * ex);
    const double r = body.vx * out.x + body.vy * out.y + body.vz * out.z;
    if (r > 0) { body.vx -= out.x * r; body.vy -= out.y * r; body.vz -= out.z * r; }
  }
  // подтягивание к цели: скорость тянется к dir*vmax с ускорением, гравитации нет; кончается рядом с целью / по времени / отпусканием
  void pullStep(double dt) {
    pullT_ += dt;
    V3 d{hookAnchor_.x - body.x, hookAnchor_.y - body.c, hookAnchor_.z - body.z};
    const double dl = len(d);
    if (dl < p_.hookPullArrive || pullT_ > p_.hookPullMaxTime) { endHook(); return; }
    const V3 want{d.x / dl * p_.hookPullSpeed, d.y / dl * p_.hookPullSpeed, d.z / dl * p_.hookPullSpeed};
    V3 dv{want.x - body.vx, want.y - body.vy, want.z - body.vz};
    const double dvl = len(dv);
    if (dvl > 1e-9) { const double k = std::min(dvl, p_.hookPullAccel * dt) / dvl; body.vx += dv.x * k; body.vy += dv.y * k; body.vz += dv.z * k; }
    if (moveH(0, body.vx * dt)) body.vx = 0;
    if (moveH(2, body.vz * dt)) body.vz = 0;
    if (move(1, body.vy * dt)) body.vy = 0;
    sinceGround_ += dt;
    if (!body.grounded) scanWall();   // вход на стену сразу после подтягивания
  }
  // после посадки из глайда инерция не должна спорить со стиком: пока идёт окно, скорость сразу разворачивается по стику (значение сохраняется)
  void landRedirect(const Input& in, double dt) {
    (void)in;
    landRedirectT_ = std::max(0.0, landRedirectT_ - dt);
    if (glideLandPending_ && time_ - glideEndT_ > p_.glideLandAirWindow) glideLandPending_ = false;
    if (glideLandPending_ && body.grounded && mode_ == Mode::Free) { glideLandPending_ = false; landRedirectT_ = p_.glideLandRedirect; }
    if (landRedirectT_ <= 0) return;
    if (!body.grounded || mode_ != Mode::Free) { landRedirectT_ = 0; return; }
    landKeepT_ = std::max(landKeepT_, dt * 1.5); landKeepDecel_ = 0;   // локомотив не трогает скорость (ни разворот стиком, ни своё гашение): тормозим здесь
    const double h = std::sqrt(body.vx * body.vx + body.vz * body.vz);
    if (h < 1e-9) return;
    const double k = std::max(0.0, h - p_.glideLandBrake * dt) / h;
    body.vx *= k; body.vz *= k;
  }
  // ---- глайд (TRS Fly): поза «Т» руками в воздухе (не кнопка), крен рук — поворот
  struct GlidePose { bool ok = false; double bank = 0; bool viaTrig = false; int right = 1; };
  GlidePose glidePose(const Input& in, bool enter) const {
    GlidePose r;
    if (p_.glideByPose) r = glideTPose(in, enter);
    if (!r.ok && p_.glideByTriggers && in.hand[0].trigger && in.hand[1].trigger && finite3(in.hand[0].pos) && finite3(in.hand[1].pos)) {
      r.ok = true; r.viaTrig = true;
      r.bank = std::isfinite(in.stickX) ? std::clamp(in.stickX, -1.0, 1.0) : 0.0;
    }
    return r;
  }
  GlidePose glideTPose(const Input& in, bool enter) const {
    GlidePose r;
    if (!finite3(in.hand[0].pos) || !finite3(in.hand[1].pos) || !std::isfinite(in.head.y)) return r;
    const double fl = std::sqrt(in.fx * in.fx + in.fz * in.fz);
    if (!(fl > 1e-6)) return r;
    const double rx = -in.fz / fl, rz = in.fx / fl;
    const int Rnow = ((in.hand[1].pos.x - in.hand[0].pos.x) * rx + (in.hand[1].pos.z - in.hand[0].pos.z) * rz) >= 0 ? 1 : 0;   // какая рука правая
    const int R = enter ? Rnow : glideRight_;   // в глайде «правая» остаётся той же рукой: поворот рук вбок не меняет знак крена
    r.right = R;
    const V3 a = in.hand[1 - R].pos, b = in.hand[R].pos;
    const double dx = b.x - a.x, dy = b.y - a.y, dz = b.z - a.z;
    const double dist = std::sqrt(dx * dx + dy * dy + dz * dz), hl = std::sqrt(dx * dx + dz * dz);
    if (!(hl > 1e-6)) return r;
    const double bank = (a.y - b.y) / dist;   // правая ниже — крен вправо (+)
    const double bl = in.head.y - a.y, br = in.head.y - b.y;
    r.bank = bank;
    if (!enter) {   // выход (TRS): только сведение рук; повёрнутые вбок/накренённые руки глайд не закрывают. Наше: руки сильно вниз/вверх — тоже выход
      const double mean = in.head.y - 0.5 * (a.y + b.y);
      r.ok = dist >= p_.glideExitSpread && mean <= p_.glideExitMeanBelow && mean >= -p_.glideExitMeanAbove;
      return r;
    }
    const double lo = p_.glideHandBelowMin, hi = p_.glideHandBelowMax;
    r.ok = dist >= p_.glideEnterSpread && (dx * rx + dz * rz) / hl >= p_.glideAxisCos && bl >= lo && bl <= hi && br >= lo && br <= hi && std::fabs(bank) <= p_.glideEnterBank;
    return r;
  }
  void glideTrack(const Input& in, double dt) {
    if (!p_.glideEnabled) { glideHold_ = glideGrace_ = 0; return; }
    if (mode_ == Mode::Glide) {
      const GlidePose e = glidePose(in, false);
      if (e.ok) { glideGrace_ = e.viaTrig ? p_.glideTriggerGrace : p_.glideExitGrace; glideBank_ = e.bank; glideViaTrig_ = e.viaTrig; } else glideGrace_ -= dt;
      return;
    }
    const GlidePose p = glidePose(in, true);
    glidePoseOk_ = p.ok;
    if (!p.ok) glideNeedRelease_ = false;   // после посадки из глайда новый — только после отпускания позы/курков
    if (glideNeedRelease_) { glideHold_ = 0; glideGrace_ = 0; return; }
    if ((mode_ != Mode::Free && mode_ != Mode::WallRun) || body.grounded || body.climbing) { glideHold_ = 0; glideGrace_ = 0; return; }
    if (p.ok && !p.viaTrig) glideRight_ = p.right;
    if (p.ok) { glideHold_ += dt; glideGrace_ = p.viaTrig ? p_.glideTriggerGrace : p_.glideGrace; glideBank_ = p.bank; glideViaTrig_ = p.viaTrig; glideNeed_ = p.viaTrig ? p_.glideTriggerHold : p_.glideHold; }
    else { glideGrace_ -= dt; if (glideGrace_ <= 0) glideHold_ = 0; }
  }
  void tryGlide() {
    if (!p_.glideEnabled || body.grounded || body.climbing || glideHold_ < glideNeed_ - 1e-9 || glideGrace_ <= 0) return;
    if (heightBelow() < p_.glideMinHeight) return;
    interrupt();
    if (prof_ != Stand) standAt(body.c - body.hh);   // в полёте глайдом капсула стоячая (без поджатия): посадка не оставляет «сидя»
    mode_ = Mode::Glide; glideT_ = 0;
    glideGrace_ = glideViaTrig_ ? p_.glideTriggerGrace : p_.glideExitGrace;
    if (glideViaTrig_) endHook();
    events.glideBegan = true;
  }
  void endGlide() { glideEndT_ = time_; glideLandPending_ = true; mode_ = Mode::Free; glideHold_ = 0; glideGrace_ = 0; events.glideEnded = true; }
  void glideStep(double dt, const Input& in) {
    glideT_ += dt;
    const double fl = std::sqrt(in.fx * in.fx + in.fz * in.fz);
    const double fx = fl > 1e-6 ? in.fx / fl : 0, fz = fl > 1e-6 ? in.fz / fl : -1;
    double dx = fx, dz = fz;
    const double s2 = std::sqrt(body.vx * body.vx + body.vz * body.vz);
    if (s2 > 0.5) { dx = fx * (1 - p_.glideVelBlend) + body.vx / s2 * p_.glideVelBlend; dz = fz * (1 - p_.glideVelBlend) + body.vz / s2 * p_.glideVelBlend; }
    const double dl = std::sqrt(dx * dx + dz * dz);
    if (dl > 1e-9) { dx /= dl; dz /= dl; } else { dx = fx; dz = fz; }
    const double steer = std::fabs(glideBank_) < p_.glideBankDead ? 0.0 : std::clamp(glideBank_, -1.0, 1.0);
    body.vx += (dx * p_.glideAccel + (-fz) * p_.glideLateral * steer) * dt;
    body.vz += (dz * p_.glideAccel + fx * p_.glideLateral * steer) * dt;
    double sinkT = p_.glideSink;
    if (glideViaTrig_ && std::isfinite(in.stickY)) sinkT = in.stickY > 0 ? p_.glideSink + p_.glidePitchSink * std::min(1.0, in.stickY) : p_.glideSink * (1.0 + 0.6 * std::max(-1.0, in.stickY));
    const double diff = -sinkT - body.vy;   // вместо гравитации — регулятор к скорости снижения
    body.vy += p_.gravity * std::clamp(std::fabs(diff) / p_.glideLiftRange, 0.0, 1.0) * (diff > 0 ? 1.0 : -1.0) * dt;
    const double s3 = std::sqrt(body.vx * body.vx + body.vy * body.vy + body.vz * body.vz);
    if (s3 > 1.05 * p_.glideMaxSpeed) {
      const double cut = std::min(s3 - p_.glideMaxSpeed, p_.glideBrake * dt), k = (s3 - cut) / s3;
      body.vx *= k; body.vy *= k; body.vz *= k;
    }
    if (moveH(0, body.vx * dt)) body.vx = 0;
    if (moveH(2, body.vz * dt)) body.vz = 0;
    const double vy = body.vy;
    if (move(1, body.vy * dt)) {
      body.vy = 0;
      if (vy < 0) {   // посадка
        body.grounded = true; events.landed = true; events.landSpeed = -vy;
        endGlide(); glideNeedRelease_ = true;
        if (prof_ != Stand) standAt(body.c - body.hh);
        return;
      }
    }
    sinceGround_ += dt;
    if (glideGrace_ <= 0 || (p_.glideMaxTime > 0 && glideT_ > p_.glideMaxTime)) endGlide();
  }
  // ---- пикирование вниз в воздухе и «супергеройская» посадка: триггер как у подката (резкий присед головой / кнопка присед)
  double heightBelow() const {   // расстояние от ног до ближайшей поверхности под капсулой
    const Aabb a = aabb();
    const double top = q()->surfaceBelow(a);
    return a.lo[1] - top;
  }
  bool handsDown(double vel) const {   // обе руки резко вниз (жест пикирования)
    if (!p_.diveByHands || handH_[0].n < 2 || handH_[1].n < 2) return false;
    return handH_[0].vel(p_.diveHandWindow).y <= -vel && handH_[1].vel(p_.diveHandWindow).y <= -vel;
  }
  void tryDive(const Input& in) {
    if (!p_.diveEnabled || diveCd_ > 0 || body.climbing || body.grounded || sinceGround_ < p_.diveMinAir) return;
    const double hb = heightBelow();
    if (hb < p_.diveMinHeight) return;
    const bool glide = mode_ == Mode::Glide;   // из глайда присед пикирует с любой допустимой высоты, жест рук — усиленный
    const bool byCrouch = p_.diveByCrouch && hb >= (glide ? 0.0 : p_.diveCrouchMinHeight) && ((in.crouch && !prevCrouch_) || headVelY() < p_.slideDuckVel);
    if (!byCrouch && !handsDown(glide || time_ - glideEndT_ < p_.diveGlideLock ? p_.diveGlideHandVel : p_.diveHandVel)) return;
    interrupt();
    diveV_ = std::min(p_.diveMaxFall, std::max(-body.vy, p_.diveSpeed));
    body.vx *= p_.diveHorizKeep; body.vz *= p_.diveHorizKeep; body.vy = -diveV_;
    if (p_.tuckEnabled && prof_ == Stand) { enterTuck(); events.tuckBegan = true; }
    mode_ = Mode::Dive;
    events.diveBegan = true;
  }
  void diveStep(double dt, const Input& in) {
    body.vy = -diveV_;
    if (moveH(0, body.vx * dt)) body.vx = 0;
    if (moveH(2, body.vz * dt)) body.vz = 0;
    if (move(1, body.vy * dt)) {   // посадка
      body.grounded = true; body.vy = 0;
      mode_ = Mode::Free;
      diveCd_ = p_.diveCooldown;
      events.landed = true; events.landSpeed = diveV_; events.heroLanded = true;
      heroLock_ = p_.diveLandLock;
      if (prof_ != Stand) standAt(body.c - body.hh);
      const double h = std::sqrt(body.vx * body.vx + body.vz * body.vz);
      if (in.crouch && p_.slideEnabled && prof_ == Stand) {   // присед удержан на посадке — перейти в подкат без потери скорости
        const double fl = std::sqrt(in.fx * in.fx + in.fz * in.fz);
        const double dx = h > 0.5 ? body.vx / h : (fl > 1e-6 ? in.fx / fl : 0), dz = h > 0.5 ? body.vz / h : (fl > 1e-6 ? in.fz / fl : -1);
        beginSlide(dx, dz, std::max(h, p_.slideMinSpeed), false);
        heroLock_ = 0;
      }
    } else body.grounded = false;
    if (!body.grounded) sinceGround_ += dt; else { sinceGround_ = 0; jumpedSinceGround_ = false; jumped_ = false; }
  }
  void slideStep(double dt, const Input& in) {
    slideT_ += dt; slideDbgLen = slideT_;
    if (slideAir_) { slideAirT_ += dt; slideDbgAirT += dt; }
    if (rolling_) { if (!p_.rollKeepMomentum) slideSpeed_ = std::max(0.0, slideSpeed_ - p_.rollDecel * dt); }
    else if (slideT_ > p_.slideCoast && !slideAir_) slideSpeed_ = std::max(0.0, slideSpeed_ - p_.slideDecel * dt);   // в полёте с края скорость держится
    const double reach = std::max(0.45, 0.2 + slideSpeed_ * dt * 3.0);   // как глубоко ищем пол: чем быстрее, тем глубже (крутой спуск уходит из-под ног быстрее)
    // склон под подкатом (видео 25.10): разворачивает вниз по уклону, разгоняет и не даёт подкату кончиться, пока уклон крутой (≥10°); ступени/спуск не считаются «сошли с края»
    double slopeS = 0;
    if (!rolling_ && body.grounded) {
      V3 hn;
      bool autoSlide;
      if (slideSurface(body.c - body.hh, reach - 0.05, hn, autoSlide)) {
        if (slopeSliding_ && !autoSlide) { endSlide(true); return; }
        const double h = std::sqrt(hn.x * hn.x + hn.z * hn.z);
        if (h > 1e-6) {
          slopeSliding_ = autoSlide;
          slopeS = std::sqrt(std::max(0.0, 1.0 - hn.y * hn.y)); slideDbgNy = hn.y; slideDbgMinNy = std::min(slideDbgMinNy, hn.y);
          const double kx = hn.x / h, kz = hn.z / h;
          if (slopeSliding_) {
            const double stick = std::isfinite(in.stickX) ? std::clamp(in.stickX, -1.0, 1.0) : 0.0;
            const double side = -kz * body.vx + kx * body.vz;
            const double step = kSlopeSideAcceleration * dt;
            const double nextSide = side + std::clamp(kSlopeSideSpeed * stick - side, -step, step);
            const double along = kx * body.vx + kz * body.vz;
            slopeVelocity(kx, kz, std::max(p_.slideExitSpeed + 0.3, along + p_.gravity * slopeS * 0.5 * dt), nextSide);
          } else {
            const double k = std::min(1.0, dt * 6.0 * slopeS * 2.5);
            slideDirX_ += (kx - slideDirX_) * k; slideDirZ_ += (kz - slideDirZ_) * k;
            const double dl = std::hypot(slideDirX_, slideDirZ_);
            if (dl > 1e-6) { slideDirX_ /= dl; slideDirZ_ /= dl; }
            slideSpeed_ = std::min(p_.slideMaxSpeed * 1.5, slideSpeed_ + p_.gravity * slopeS * 0.7 * dt);
            if (slopeS > 0.17) slideSpeed_ = std::max(slideSpeed_, p_.slideExitSpeed + 0.3);
          }
        }
      } else slopeSliding_ = false;
    }
    body.vx = slideDirX_ * slideSpeed_; body.vz = slideDirZ_ * slideSpeed_;
    bool end = false;
    // прыжок из подката: горизонталь x1.2, обычный прыжок
    if (jumpBuf_ > 0 && !slideAir_) {
      jumpBuf_ = 0;
      body.vx *= p_.slideJumpBoost; body.vz *= p_.slideJumpBoost;
      body.vy = p_.jumpSpeed; body.grounded = false;
      jumpedSinceGround_ = true; jumped_ = true; events.jumped = true;
      endSlide(false);
      return;
    }
    const bool bx = moveH(0, body.vx * dt), bz = moveH(2, body.vz * dt);   // moveH: пологий уступ/склон берём ступенькой (в играх пол не плоский)
    if (bx || bz) { end = true; slideEndWhy = 1; }                      // стена
    body.vy -= p_.gravity * dt;
    if (move(1, body.vy * dt)) {
      if (slideAir_ && body.vy < 0) {
        body.grounded = true; slideAir_ = false; events.landed = true; events.landSpeed = -body.vy;
        const bool wasAutoSlide = slopeSliding_;
        V3 normal;
        bool autoSlide = false;
        if (!rolling_) slideSurface(body.c - body.hh, reach, normal, autoSlide);
        slopeSliding_ = autoSlide;
        if (slopeSliding_) { slideDbgNy = normal.y; slideDbgMinNy = std::min(slideDbgMinNy, normal.y); }
        if (wasAutoSlide && !autoSlide) { body.vy = 0; endSlide(true); return; }
      }
      body.vy = 0;
    }
    else if (slideAir_) { if (slideAirT_ > p_.slideAirMax) { end = true; slideEndWhy = 6; } }   // летим со скоростью подката
    else {   // пол ушёл вниз: склон или ступени — прилипаем к полу, иначе сошли с края
      bool blocked = false;
      const double down = slopeSliding_ ? sweep(1, -reach, blocked) : 0.0;
      V3 hp, hn; const double feet = body.c - body.hh;
      if (blocked) { body.c += down; body.vy = 0; }
      else if (!slopeSliding_ && body.vy > -4.0 && q()->rayFirst({body.x, feet + 0.15, body.z}, {body.x, feet - reach, body.z}, hp, hn) && hn.y > p_.slideSlopeMinNy) { body.c = hp.y + body.hh; body.vy = 0; slideDbgNy = hn.y; }
      else if (p_.slideEdgeCarry && !rolling_) { body.grounded = false; slideAir_ = true; slideAirT_ = 0; ++slideDbgEdges; slideEndWhy = 2; }   // сошли с края: не обрываем
      else { body.grounded = false; end = true; slideEndWhy = 2; }   // сошли с края
    }
    if (slideT_ >= slideMinT_) {
      if (rolling_ && p_.rollKeepMomentum) { end = true; slideEndWhy = 5; } // bounded roll, even while crouch remains held
      if (!slopeSliding_ && slideSpeed_ < p_.slideExitSpeed && slopeS < 0.17) { end = true; slideEndWhy = 3; }
      if (!slopeSliding_ && slopeS < 0.17 && (slideByHead_ ? head_.y > slideHeadY0_ + p_.slideStandRise : !in.crouch)) { end = true; slideEndWhy = 4; }
    }
    if (end) endSlide(true);
  }
  // новое действие прерывает текущий режим (дэш/пикирование/глайд/хук важнее бега по стене, подката, подтягивания и т.д.)
  void interrupt() {
    switch (mode_) {
      case Mode::Slide: endSlide(true); break;
      case Mode::WallRun: runEndWhy_ = 8; endWallRun(); break;
      case Mode::Glide: endGlide(); break;
      case Mode::Pull: endHook(); break;
      case Mode::Dive: mode_ = Mode::Free; diveCd_ = p_.diveCooldown; break;
      default: break;
    }
  }
  void endSlide(bool tryStand) {
    mode_ = Mode::Free;
    slopeSliding_ = false;
    slideCd_ = p_.slideCooldown;
    events.slideEnded = true;
    if (tryStand && body.grounded) standAt(body.c - body.hh);   // если места нет — остаёмся сжатыми, freeStep встанет позже
  }
  // ---- дэш: наклон стика + клик стика → рывок в эту сторону (курс головы), гравитация на время рывка снята
  void tryDash(const Input& in) {
    const bool edge = in.stickClick && !prevClick_;
    if (!p_.dashEnabled || !edge || dashCd_ > 0 || body.climbing) return;
    const double sx = in.stickX, sy = in.stickY;
    if (!std::isfinite(sx) || !std::isfinite(sy) || !std::isfinite(in.fx) || !std::isfinite(in.fz)) return;
    const double m = std::sqrt(sx * sx + sy * sy);
    if (m < p_.dashStickMin) return;
    if (!body.grounded) { if (dashCharges_ < 1) return; dashCharges_ -= 1; }
    const double fl = std::sqrt(in.fx * in.fx + in.fz * in.fz);
    const double fx = fl > 1e-6 ? in.fx / fl : 0, fz = fl > 1e-6 ? in.fz / fl : -1;
    const double dx = (-fz) * sx + fx * sy, dz = fx * sx + fz * sy;   // вправо = (-fz, fx)
    const double dl = std::sqrt(dx * dx + dz * dz);
    interrupt();
    dashDirX_ = dx / dl; dashDirZ_ = dz / dl;
    dashEntry_ = std::sqrt(body.vx * body.vx + body.vz * body.vz);
    dashT_ = p_.dashTime;
    mode_ = Mode::Dash;
    events.dashed = true;
  }
  void dashStep(double dt) {
    const double sp = std::max(dashEntry_, p_.dashSpeed);
    body.vx = dashDirX_ * sp; body.vz = dashDirZ_ * sp;
    dashT_ -= dt;
    bool stop = dashT_ <= 0;
    const bool bx = moveH(0, body.vx * dt), bz = moveH(2, body.vz * dt);
    if ((bx && std::fabs(dashDirX_) > 0.3) || (bz && std::fabs(dashDirZ_) > 0.3)) stop = true;   // упёрлись
    if (body.grounded) {
      body.vy -= p_.gravity * dt;
      if (move(1, body.vy * dt)) body.vy = 0; else body.grounded = false;
    } else body.vy = 0;
    if (body.grounded) { sinceGround_ = 0; jumpedSinceGround_ = false; } else sinceGround_ += dt;
    if (stop) {
      const double cap = std::max(dashEntry_, p_.dashExitSpeed), s = std::sqrt(body.vx * body.vx + body.vz * body.vz);
      if (s > cap) { body.vx *= cap / s; body.vz *= cap / s; }
      mode_ = Mode::Free;
      dashCd_ = p_.dashCooldown;
      airLock_ = p_.dashAirLock;
      events.dashEnded = true;
    }
  }
  // после отпускания: капсула вокруг головы → обычная поджатая (как после прыжка), если помещается; иначе остаётся вокруг головы
  void headToTuck() {
    const double c = baseY() + p_.standHH;
    if (!fits(body.x, c, body.z, p_.tuckHH, p_.tuckR)) return;
    body.c = c; body.hh = p_.tuckHH; body.r = p_.tuckR; cOff_ = p_.standHH; prof_ = Tuck;
  }
  // свип сжатой капсулой вниз до уровня базы («стоячих ног»): нашли поверхность → встать на неё
  void landingLookAhead(double vyPre) {
    const double dist = (body.c - body.hh) - baseY();
    if (dist <= 0) return;
    bool blocked;
    const double d = sweep(1, -dist, blocked);
    if (!blocked) return;
    const double feet = (body.c - body.hh) + d;
    if (!startSlopeSlide(feet, -vyPre) && !standAt(feet)) return;   // на склоне сразу принимаем низкую позу
    body.grounded = true; body.vy = 0;
    events.landed = true; events.landSpeed = -vyPre;
  }

  // ---- поиск хвата (Burst APlayerHand::HandTryToClimbStep, перенесено на AABB-мир; размеры в метрах)
  // 1) "bar" (ClimbAssetUserData Bars у Burst — лестницы/перекладины): ближайшая точка стержня на луче руки (30 см);
  // 2) сфера r=5 см свипается вдоль руки; плоская поверхность (нормаль >= cos35) — площадка, стена — ищем площадку
  //    выше точки касания (до 30 см), иначе хвата нет; 3) край = пересечение плоскости стены и площадки (хват по кромке);
  //    нет стены за кромкой — хват плоскости; над хватом должно быть место под ладонь (тонкая пластина).
  using Hit = trav::Hit;
  bool sphereSweep(const V3& a, const V3& b, double r, Hit& h) const { return q()->sphereSweep(a, b, r, h); }
  bool findFlatAbove(const V3& stop, V3& fp) const { return q()->findFlatAbove(stop, p_.searchHeight, p_.flatSpace, fp); }
  bool rayFirst(const V3& A, const V3& B, V3& wp, V3& wn) const { return q()->rayFirst(A, B, wp, wn); }
  bool plateFree(const V3& c, double hx, double hy, double hz) const { return q()->plateFree(c, hx, hy, hz); }
  static V3 lerp3(const V3& a, const V3& b, double t) { return {a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t}; }
  mutable bool gripRecover_ = false;
  // Старт sweep внутри геометрии (центр сферы = старт, ME тонкая перекладина): отступаем по нормали на 4/8/16 см до свободного места и повторяем sweep (ME_CONTACT_RECOVERY, Codex).
  bool gripRepair(const V3& a, const V3& b, Hit& h) const {
    const double r = p_.gripSweepR, nl = std::sqrt(h.n.x * h.n.x + h.n.y * h.n.y + h.n.z * h.n.z);
    if (std::fabs(nl - 1) > 1e-5) return false;
    const V3 inf{h.p.x + h.n.x * r, h.p.y + h.n.y * r, h.p.z + h.n.z * r};
    if (std::sqrt((inf.x - a.x) * (inf.x - a.x) + (inf.y - a.y) * (inf.y - a.y) + (inf.z - a.z) * (inf.z - a.z)) > 1e-6) return false;
    auto bx = [&](const V3& c) { return Aabb{{c.x - r, c.y - r, c.z - r}, {c.x + r, c.y + r, c.z + r}}; };
    if (q()->fits(bx(a))) return false;
    for (double d : {0.04, 0.08, 0.16}) {
      const V3 st{a.x + h.n.x * d, a.y + h.n.y * d, a.z + h.n.z * d};
      if (!q()->fits(bx(st))) continue;
      Hit nx;
      if (!q()->sphereSweep(st, b, r, nx) || nx.noClimb || std::fabs(std::sqrt(nx.n.x * nx.n.x + nx.n.y * nx.n.y + nx.n.z * nx.n.z) - 1) > 1e-5) return false;
      const double ag = nx.n.x * h.n.x + nx.n.y * h.n.y + nx.n.z * h.n.z, dd = std::sqrt((nx.p.x - h.p.x) * (nx.p.x - h.p.x) + (nx.p.y - h.p.y) * (nx.p.y - h.p.y) + (nx.p.z - h.p.z) * (nx.p.z - h.p.z));
      if (ag < 0.99 || dd > 0.16 + r + 1e-6) return false;
      h = nx; return true;
    }
    return false;
  }
  // Форма кромки. Толщина: луч с дальней стороны (anchor − n·0.30 → anchor + n·0.01) на 1.5 см ниже верха упирается в заднюю грань; если старт луча внутри геометрии, rayFirst
  // даёт false — это толстая кромка. Забор: толщина ≤ fenceThick и позади нет опоры ближе fenceDrop (иначе подоконник/парапет у пола). Боковые лучи — только для лога.
  EdgeInfo classifyEdge(const V3& anchor, const V3& n, double topY) const {
    EdgeInfo r; r.shape = ShapeCorner;
    const double y = topY - 0.015;
    V3 hp, hn;
    if (rayFirst({anchor.x - n.x * 0.30, y, anchor.z - n.z * 0.30}, {anchor.x + n.x * 0.01, y, anchor.z + n.z * 0.01}, hp, hn)) {
      const double th = std::sqrt((hp.x - anchor.x) * (hp.x - anchor.x) + (hp.z - anchor.z) * (hp.z - anchor.z));
      r.thick = th;
      if (th <= p_.fenceThick) {
        const V3 b{anchor.x - n.x * (th + 0.04), y, anchor.z - n.z * (th + 0.04)};
        V3 dp, dn;
        if (!rayFirst(b, {b.x, b.y - p_.fenceDrop, b.z}, dp, dn)) r.shape = ShapeFence;
      }
    }
    const V3 t{-n.z, 0, n.x};
    for (int k = 0; k < 2; ++k) {   // кромка продолжается вбок: луч вдоль −n на ±8 см вдоль стены ещё упирается в стену
      const double sg = k ? -1.0 : 1.0;
      const V3 c{anchor.x + t.x * 0.08 * sg, y, anchor.z + t.z * 0.08 * sg};
      V3 wp, wn;
      if (rayFirst({c.x + n.x * 0.05, y, c.z + n.z * 0.05}, {c.x - n.x * 0.05, y, c.z - n.z * 0.05}, wp, wn)) r.sides |= 1 << k;
    }
    return r;
  }
  // причина отказа хвата (проба 02.11: «хваты за наклонные поверхности не работают»): 1 нет попадания, 2 noClimb, 3 стена без площадки, 4 стена круче |n.y|>0.5 (наклонная),
  // 5 кромка занята, 6 площадка занята (plateFree), 7 попадание не стена и не площадка; берём самую информативную за проход
  mutable int gripWhy_ = 0; mutable V3 gripHitN_{}, gripHitP_{};
  bool gripPrev_[2] = {false, false}; double gripDownT_[2] = {0, 0};   // окно поиска опоры после нажатия грипа (gripSearchWindow, HMD 26.11)
  mutable double gripR_ = 0; mutable bool gripEscape_ = false;   // лестница радиуса и escape-проход (22.11, T-7B254A29); 0/выкл — прежнее поведение
  void noteWhy(int w) const { if (w > gripWhy_) gripWhy_ = w; }
  mutable bool gripNoBar_ = false;   // магнит хвата: стержни (лестницы/трубы) не ищет — их берёт обычный поиск
  bool tryGrip(const V3& P, const V3& dir, double sweepLen, V3& anchor) const {
    const double dl = len(dir);
    if (!(dl > 1e-9)) return false;
    const V3 D{dir.x / dl, dir.y / dl, dir.z / dl};
    gi_ = EdgeInfo{};
    if (!gripNoBar_ && q()->barPoint(P, D, p_.barMaxDist, anchor)) { gk_ = GripBar; gn_ = V3{}; gn3_ = V3{}; return true; }   // 1) стержни (лестницы): точка стержня на луче руки
    Hit hit;   // 2) край/площадка
    V3 sA{P.x - D.x * p_.gripBack, P.y - D.y * p_.gripBack, P.z - D.z * p_.gripBack};
    const V3 sB{P.x + D.x * (p_.gripAhead + sweepLen), P.y + D.y * (p_.gripAhead + sweepLen), P.z + D.z * (p_.gripAhead + sweepLen)};
    if (!sphereSweep(sA, sB, gripR_ > 0 ? gripR_ : p_.gripSweepR, hit)) {
      noteWhy(1);
      if (gripEscape_ && p_.gripEscape > 0) {   // рука внутри геометрии: поверхность позади руки, повтор от неё (VRunner EscapeTrace)
        Hit eb;
        const V3 eB{P.x - D.x * p_.gripEscape, P.y - D.y * p_.gripEscape, P.z - D.z * p_.gripEscape};
        if (sphereSweep(eB, P, gripR_ > 0 ? gripR_ : p_.gripSweepR, eb) && len({eb.p.x - P.x, eb.p.y - P.y, eb.p.z - P.z}) > 1e-6) {
          const V3 sA2{eb.p.x - D.x * 0.01, eb.p.y - D.y * 0.01, eb.p.z - D.z * 0.01};   // перед поверхностью на 1 см глубже, как VRunner HandPenetrationSurfaceOffset
          if (sphereSweep(sA2, sB, gripR_ > 0 ? gripR_ : p_.gripSweepR, hit)) { gripHitN_ = hit.n; gripHitP_ = hit.p; goto haveHit; }
        }
      }
      return false;
    }
  haveHit:;
    if (gripRecover_ && hit.n.y <= 0.5 && gripRepair(sA, sB, hit)) {}
    gripHitN_ = hit.n; gripHitP_ = hit.p;
    if (hit.noClimb) { noteWhy(2); return false; }
    V3 Fp, Wp, Wn;
    bool haveSurf = false, haveWall = false;
    const bool surfaceHit = hit.n.y >= p_.slopeCos;
    if (surfaceHit) { Fp = hit.p; haveSurf = true; }
    else {
      if (hit.n.y > p_.overhangCos) { haveWall = true; Wp = hit.p; Wn = hit.n; }
      const V3 stop = haveWall ? V3{hit.p.x - hit.n.x * p_.surfaceDepth, hit.p.y - hit.n.y * p_.surfaceDepth, hit.p.z - hit.n.z * p_.surfaceDepth} : hit.p;
      haveSurf = findFlatAbove(stop, Fp);
      if (!haveSurf && gripRecover_ && haveWall && p_.surfaceDepth > 0.005) {   // тонкая кромка: площадка глубже её толщины — ищем ближе к грани (глубина вдвое меньше, до 4 раз; Codex ME_CONTACT_RECOVERY)
        double prev = p_.surfaceDepth;
        for (int k = 0; k < 4 && !haveSurf; ++k) {
          const double depth = std::max(0.005, prev * 0.5);
          if (depth >= prev - 1e-12) break;
          const double d = p_.surfaceDepth - depth;
          haveSurf = findFlatAbove({stop.x + hit.n.x * d, stop.y + hit.n.y * d, stop.z + hit.n.z * d}, Fp);
          prev = depth;
        }
      }
    }
    const double hl = std::sqrt(D.x * D.x + D.z * D.z);
    const V3 Dh = hl > 1e-6 ? V3{D.x / hl, 0, D.z / hl} : V3{0, 0, 0};
    if (!haveWall && haveSurf && hl > 1e-6) {   // стена за кромкой: луч вдоль руки на 1 см ниже площадки
      const V3 end{Fp.x, Fp.y - p_.wallDrop, Fp.z};
      haveWall = rayFirst({end.x - Dh.x * p_.wallDepth, end.y, end.z - Dh.z * p_.wallDepth}, end, Wp, Wn);
    }
    if (haveWall) {
      if (!haveSurf || std::fabs(Wn.y) > 0.5) { noteWhy(!haveSurf ? 3 : 4); return false; }
      const bool ax = std::fabs(Wn.x) > 0.5;
      anchor = {Wp.x, Fp.y, Wp.z};
      const bool freeE = plateFree({anchor.x, anchor.y + 0.01, anchor.z}, ax ? 0.05 : 0.03, 0.001, ax ? 0.03 : 0.05);
      if (freeE) { const double wl = std::sqrt(Wn.x * Wn.x + Wn.z * Wn.z); gk_ = GripEdge; gn_ = wl > 1e-6 ? V3{Wn.x / wl, 0, Wn.z / wl} : V3{}; { const double nl = len(Wn); gn3_ = nl > 1e-6 ? V3{Wn.x / nl, Wn.y / nl, Wn.z / nl} : gn_; } if (wl > 1e-6) gi_ = classifyEdge(anchor, gn_, Fp.y); }
      if (!freeE) noteWhy(5);
      return freeE;
    }
    if (surfaceHit && haveSurf) {
      anchor = Fp;
      const bool freeP = plateFree({Fp.x + Dh.x * 0.03, Fp.y + 0.01, Fp.z + Dh.z * 0.03}, 0.05, 0.001, 0.05);
      if (freeP) { gk_ = GripPlane; gn_ = V3{-Dh.x, 0, -Dh.z}; gn3_ = gn_; } else noteWhy(6);
      return freeP;
    }
    noteWhy(7);
    return false;
  }
  // Трубы: цилиндр вокруг оси по пути кисти, ориентация ладони не нужна. Кромка (GripEdge) важнее трубы: у верха трубы кромка крыши ближе
  // захвата трубы, и принятое подтягивание на уступ должно остаться (ревью 07.12). Стержень/плоскость/промах рядом с трубой — труба.
  bool findGrip(int hand, const Hand& h, const V3& w, V3& anchor) const {
    if (!hasWorld()) return false;
    V3 pa, pn; bool pipe = false;
    if (p_.pipeGrabR > 0) { const V3 pp = hasPrev_[hand] ? prevW_[hand] : w; pipe = q()->pipePoint(pp, w, p_.pipeGrabR, p_.pipeRadius, pa, pn); }
    const bool ok = findGripBase(hand, h, w, anchor);
    // 07.12 днём (лог 18:56: 10 хватов трубы — все стержнем, 0 трубой): та же труба лежит в мире и плитой стержня шириной ~0.74 м,
    // кисть у края плиты дальше pipeGrabR от оси — стержень. Стержень рядом с трубой = труба (захват по положению кисти, радиус шире).
    if (!pipe && ok && gk_ == GripBar && p_.pipeGrabR > 0) pipe = q()->pipePoint(w, w, std::max(p_.pipeGrabR, 0.45), p_.pipeRadius, pa, pn) || q()->pipePoint(anchor, anchor, std::max(p_.pipeGrabR, 0.45), p_.pipeRadius, pa, pn);   // 08.12: кисть выше трубы — по точке стержня (она внутри высоты трубы)
    // 07.12 (лог плейтеста: у трубы все хваты были кромкой, поза трубы не включалась): кромка побеждает трубу, только если над ней
    // свободно (крыша, на которую вылезают). Крепления и углы коллизии самой трубы сверху закрыты продолжением трубы — там побеждает труба.
    const bool edgeWins = ok && gk_ == GripEdge && q()->plateFree(V3{anchor.x - gn_.x * 0.15, anchor.y + 0.25, anchor.z - gn_.z * 0.15}, 0.08, 0.12, 0.08);
    if (pipe && !edgeWins) { anchor = pa; gk_ = GripPipe; gn_ = pn; gn3_ = pn; gi_ = EdgeInfo{}; gripWhy_ = 0; return true; }
    return ok;
  }
  bool findGripBase(int hand, const Hand& h, const V3& w, V3& anchor) const {
    gripWhy_ = 0; gripHitN_ = V3{}; gripHitP_ = V3{};
    V3 d = h.dir;
    if (len(d) < 0.5) d = {w.x - body.x, w.y - (baseY() + head_.y), w.z - body.z};   // нет ориентации ладони — направление «голова→рука»
    const V3 pv = hasPrev_[hand] ? prevW_[hand] : w;
    const double dist = len({w.x - pv.x, w.y - pv.y, w.z - pv.z});
    const int steps = std::max(1, (int)std::ceil(dist / p_.substep));
    const double sweepLen = std::clamp(p_.sweepMin + dist, p_.sweepMin, p_.sweepMax);
    const int ladder = p_.gripRSteps > 0.5 ? (int)std::min(6.0, p_.gripRSteps) : 1;   // большой радиус ловит небрежный замах, малый — тонкую кромку; 0/1 — прежний фиксированный gripSweepR
    for (int s = 0; s < ladder; ++s) {
      gripR_ = ladder > 1 ? p_.gripRHi + (p_.gripRLo - p_.gripRHi) * (double(s) / (ladder - 1)) : p_.gripSweepR;
      for (int i = 1; i <= steps; ++i)
        if (tryGrip(lerp3(pv, w, double(i) / steps), d, sweepLen, anchor)) return true;
      if (!p_.gripRecovery) continue;
      gripRecover_ = true;   // обычный поиск не нашёл: второй проход с восстановлением контакта (тонкие перекладины)
      bool ok = false;
      for (int i = 1; i <= steps && !ok; ++i) ok = tryGrip(lerp3(pv, w, double(i) / steps), d, sweepLen, anchor);
      gripRecover_ = false;
      if (ok) return true;
    }
    if (p_.gripEscape <= 0) { gripR_ = 0; return false; }
    gripR_ = ladder > 1 ? p_.gripRLo : p_.gripSweepR; gripEscape_ = true;   // третий проход: рука внутри геометрии — проба назад от поверхности (VRunner 35 см)
    bool esc = false;
    for (int i = 1; i <= steps && !esc; ++i) esc = tryGrip(lerp3(pv, w, double(i) / steps), d, sweepLen, anchor);
    gripEscape_ = false; gripR_ = 0;
    return esc;
  }
  // ---- магнит хвата (07.12, «часто не могут схватить забор или пролетают мимо»): только при сжатом грипе, когда обычный поиск и память не нашли опору.
  // Кромка (стена + верх) ищется в пределах gripMagnetR от отрезка пути кисти за кадр: 1) свип по направлению движения кисти (кисть влетела в грань,
  // а ладонь смотрела в сторону); 2) горизонтально от головы к кисти; 3) сверху вниз над кистью, впереди и позади неё по линии голова→кисть (кисть прошла над тонким верхом забора).
  // Только кромки (GripEdge): плоскость/пол магнит не берёт. Пока кисть ещё приближается к найденной кромке (ближайшая точка пути — конец отрезка),
  // хват откладывается до следующего кадра: обычный поиск возьмёт ближе, без рывка тела (откат 26.11 «телепорт при хвате»).
  static V3 segClosest(const V3& a, const V3& b, const V3& p, double& t) {
    const V3 d{b.x - a.x, b.y - a.y, b.z - a.z};
    const double dd = d.x * d.x + d.y * d.y + d.z * d.z;
    t = dd > 1e-12 ? std::clamp(((p.x - a.x) * d.x + (p.y - a.y) * d.y + (p.z - a.z) * d.z) / dd, 0.0, 1.0) : 1.0;
    return {a.x + d.x * t, a.y + d.y * t, a.z + d.z * t};
  }
  // верх под точкой: сфера радиуса R/2 опускается сверху (широкая — тонкий верх забора в 2–3 см не проскакивает между пробами), затем ближняя к игроку
  // грань под верхом — кромка. Старт сферы внутри геометрии — пропуск (трасса ME в этом случае даёт «попадание» в точке старта).
  bool magnetTop(const V3& P, const V3& Dh, double off, double R, V3& anchor) const {
    const double rs = 0.5 * R;
    const V3 A{P.x + Dh.x * off, P.y + 0.05, P.z + Dh.z * off};
    if (!q()->fits(Aabb{{A.x - rs, A.y - rs, A.z - rs}, {A.x + rs, A.y + rs, A.z + rs}})) return false;
    Hit h;
    if (!sphereSweep(A, {A.x, P.y - R, A.z}, rs, h) || h.noClimb || h.n.y < p_.slopeCos) return false;
    const double y = h.p.y - std::max(0.01, p_.wallDrop), back = std::fabs(off) + R;
    V3 Wp, Wn;
    if (!rayFirst({h.p.x - Dh.x * back, y, h.p.z - Dh.z * back}, {h.p.x + Dh.x * 0.02, y, h.p.z + Dh.z * 0.02}, Wp, Wn)) return false;
    if (std::fabs(Wn.y) > 0.5 || Wn.x * Dh.x + Wn.z * Dh.z > -0.5) return false;   // грань стоит вертикально и смотрит на игрока
    anchor = {Wp.x, h.p.y, Wp.z};
    const bool ax = std::fabs(Wn.x) > 0.5;
    if (!plateFree({anchor.x, anchor.y + 0.01, anchor.z}, ax ? 0.05 : 0.03, 0.001, ax ? 0.03 : 0.05)) return false;
    const double wl = std::sqrt(Wn.x * Wn.x + Wn.z * Wn.z);
    gk_ = GripEdge; gn_ = V3{Wn.x / wl, 0, Wn.z / wl}; { const double nl = len(Wn); gn3_ = V3{Wn.x / nl, Wn.y / nl, Wn.z / nl}; }
    gi_ = classifyEdge(anchor, gn_, anchor.y);
    return true;
  }
  mutable bool magnetWait_ = false;   // последний вызов нашёл кромку, но кисть к ней ещё приближается (для теста/лога)
  bool magnetGrip(int hand, const Hand& h, const V3& w, V3& anchor) const {
    magnetWait_ = false;
    const double R = p_.gripMagnetR;
    if (!(R > 0) || !hasWorld()) return false;
    const V3 pv = hasPrev_[hand] ? prevW_[hand] : w;
    const V3 mv{w.x - pv.x, w.y - pv.y, w.z - pv.z};
    const double ml = len(mv);
    const V3 eye{body.x, baseY() + head_.y, body.z};
    double hx = w.x - eye.x, hz = w.z - eye.z, hl = std::sqrt(hx * hx + hz * hz);
    if (hl < 0.05) { hx = h.dir.x; hz = h.dir.z; hl = std::sqrt(hx * hx + hz * hz); }
    const V3 Dh = hl > 1e-6 ? V3{hx / hl, 0, hz / hl} : V3{0, 0, 0};
    const int steps = std::max(1, (int)std::ceil(ml / p_.substep));
    const int saveWhy = gripWhy_; const V3 saveN = gripHitN_, saveP = gripHitP_;
    gripNoBar_ = true;
    bool got = false;
    auto accept = [&](const V3& a) {   // кромка в пределах R от пути кисти и только кромка
      if (gk_ != GripEdge) return false;
      double t; const V3 c = segClosest(pv, w, a, t);
      if (len({a.x - c.x, a.y - c.y, a.z - c.z}) > R + 1e-9) return false;
      if (ml > 0.003 && t >= 1.0 - 1e-9 && len({a.x - w.x, a.y - w.y, a.z - w.z}) < len({a.x - pv.x, a.y - pv.y, a.z - pv.z}) - 1e-6) { magnetWait_ = true; return false; }
      return true;
    };
    V3 a;
    if (ml > 1e-3 && tryGrip(pv, mv, ml, a) && accept(a)) { anchor = a; got = true; }
    for (int i = 1; i <= steps && !got; ++i) {
      const V3 P = lerp3(pv, w, double(i) / steps);
      if (hl > 1e-6 && tryGrip(P, Dh, std::max(0.0, R - p_.gripAhead), a) && accept(a)) { anchor = a; got = true; break; }
      if (hl > 1e-6) for (double off : {0.0, 0.5 * R, -0.5 * R})
        if (magnetTop(P, Dh, off, R, a) && accept(a)) { anchor = a; got = true; break; }
    }
    gripNoBar_ = false;
    gripWhy_ = saveWhy; gripHitN_ = saveN; gripHitP_ = saveP;   // причина промаха — от обычного поиска
    return got;
  }
  V3 handWorld(const Hand& h) const { return {body.x + (h.pos.x - head_.x), baseY() + h.pos.y, body.z + (h.pos.z - head_.z)}; }

  void updateHands(const Input& in) {
    const bool wasClimbing = body.climbing;
    for (int i = 0; i < 2; ++i) {
      const Hand& h = in.hand[i];
      if (!finite3(h.pos)) continue;  // битая рука: состояние хвата не трогаем
      if (h.grip && !gripPrev_[i]) gripDownT_[i] = time_;   // фронт нажатия грипа: от него отсчитывается окно поиска опоры (gripSearchWindow)
      gripPrev_[i] = h.grip;
      if (grab_[i] && !h.grip) {
        grab_[i] = false;
        order_.erase(std::remove(order_.begin(), order_.end(), i), order_.end());
      }
    }
    if (p_.gripMemory > 0 && p_.climbEnabled)   // пока рука не сжата — запоминаем последнюю точку, за которую можно было бы схватиться
      for (int i = 0; i < 2; ++i) {
        const Hand& h = in.hand[i];
        if (!finite3(h.pos) || grab_[i] || h.grip || regrabLock_ > 0) continue;
        V3 a;
        if (findGrip(i, h, handWorld(h), a)) { memA_[i] = a; memT_[i] = time_; memK_[i] = gk_; memN_[i] = gn_; memN3_[i] = gn3_; memI_[i] = gi_; }
      }
    // новый хват (допустим и когда другая рука уже висит); ведёт последняя схваченная
    for (int i = 0; i < 2; ++i) {
      const Hand& h = in.hand[i];
      if (!p_.climbEnabled || regrabLock_ > 0 || !finite3(h.pos) || grab_[i] || !h.grip) continue;
      if (p_.gripSearchWindow > 0 && time_ - gripDownT_[i] > p_.gripSearchWindow) continue;   // HMD 26.11: грип держат дольше окна — это кулак, опору не ищем до нового нажатия
      const V3 w = handWorld(h);
      V3 a;
      bool got = findGrip(i, h, w, a);
      GripKind gk = gk_; V3 gn = gn_, gn3 = gn3_; EdgeInfo gi = gi_;
      if (!got && time_ - memT_[i] <= p_.gripMemory && len({w.x - memA_[i].x, w.y - memA_[i].y, w.z - memA_[i].z}) <= p_.gripMemoryDist) { a = memA_[i]; got = true; gk = memK_[i]; gn = memN_[i]; gn3 = memN3_[i]; gi = memI_[i]; }   // поймали кромку чуть раньше, чем сжали кулак — хват засчитывается
      if (!got && magnetGrip(i, h, w, a)) { got = true; gk = gk_; gn = gn_; gn3 = gn3_; gi = gi_; events.gripMagnet[i] = true; }   // магнит: кромка в пределах gripMagnetR от пути кисти
      if (!got && magnetWait_) continue;   // кисть ещё летит к кромке — не промах, ждём следующего кадра
      if (!got && time_ - gripMissT_[i] > 0.4) { gripMissT_[i] = time_; events.gripMissed[i] = true; gripMissWhy_[i] = gripWhy_; gripMissN_[i] = gripHitN_; gripMissP_[i] = gripHitP_; gripMissHand_[i] = w; }
      if (got) {
        grab_[i] = true; anchor_[i] = a; kind_[i] = gk; nrm_[i] = gn; nrm3_[i] = gn3; info_[i] = gi;
        offset_[i] = {w.x - a.x, w.y - a.y, w.z - a.z};   // PositionOffset = −(начальный разрыв): в первый кадр тело не рвётся
        order_.push_back(i);
        events.grabbed[i] = true;
      }
    }
    if (!wasClimbing && (grab_[0] || grab_[1]) && !fits(body.x, baseY() + head_.y, body.z, p_.headHH, p_.tuckR)) {
      for (int i = 0; i < 2; ++i) { grab_[i] = false; events.grabbed[i] = false; }   // капсуле вокруг головы тут не поместиться — хвата нет
      order_.clear();
    }
    const bool any = grab_[0] || grab_[1];
    if (any) {
      if (!wasClimbing) {   // вход в лазание: капсула сжимается вокруг головы, база остаётся
        const double base = baseY();
        if (prof_ == Stand) events.tuckBegan = true;
        prof_ = Head; body.tucked = true; body.hh = p_.headHH; body.r = p_.tuckR;
        cOff_ = head_.y; body.c = base + cOff_;
        jumped_ = true; jumpedSinceGround_ = true;       // после отпускания — падение сжатым, посадка по правилу Burst
        climbT0_ = time_; carryVx_ = body.vx; carryVz_ = body.vz;
      }
      body.climbing = true;
      body.grounded = false;
    } else if (wasClimbing) {   // последняя рука отпущена: скорость сохраняется (бросок), падаем сжатым
      body.climbing = false;
      events.released = true;
      const double sp = std::sqrt(body.vx * body.vx + body.vy * body.vy + body.vz * body.vz);
      if (sp > p_.maxReleaseSpeed) { const double k = p_.maxReleaseSpeed / sp; body.vx *= k; body.vy *= k; body.vz *= k; }
      if (p_.climbCarryTime > 0 && time_ - climbT0_ <= p_.climbCarryTime) {   // короткий хват (подъём на объект) не должен съедать разгон: восстанавливаем скорость бега с входа
        const double eh = std::hypot(carryVx_, carryVz_), ch = std::hypot(body.vx, body.vz);
        if (eh > ch && eh > 1e-6) {
          const double dx = ch > 1.0 ? body.vx / ch : carryVx_ / eh, dz = ch > 1.0 ? body.vz / ch : carryVz_ / eh, tgt = std::min(eh, p_.maxReleaseSpeed);
          body.vx = dx * tgt; body.vz = dz * tgt;
        }
      }
    }
  }

  // Burst TickClimbing: тело двигается на (якорь − рука + PositionOffset) ведущей (последней) руки
  void climbStep(double dt, const Input& in) {
    const int d = order_.empty() ? -1 : order_.back();
    V3 actual;
    if (d >= 0 && finite3(in.hand[d].pos)) {
      const V3 hw = handWorld(in.hand[d]);
      V3 delta{anchor_[d].x - hw.x + offset_[d].x, anchor_[d].y - hw.y + offset_[d].y, anchor_[d].z - hw.z + offset_[d].z};
      const double dl = len(delta), maxStep = dt * p_.maxClimbSpeed;
      if (dl > maxStep) { const double k = maxStep / dl; delta.x *= k; delta.y *= k; delta.z *= k; }
      const V3 before{body.x, body.c, body.z};
      move(0, delta.x); move(2, delta.z); move(1, delta.y);
      actual = {body.x - before.x, body.c - before.y, body.z - before.z};
    }
    // затухание PositionOffset: 2 м/с + 30% от скорости выше 0.5 м/с — разрыв рука↔якорь выбирается плавно
    const double follow = p_.offsetFollow * std::max(0.0, len(actual) - p_.offsetSlack * dt);
    for (int i = 0; i < 2; ++i) {
      if (!grab_[i]) continue;
      const double l = len(offset_[i]);
      const double speed = p_.offsetEase > 0 ? std::clamp(l * p_.offsetEase, p_.offsetMinSpeed, p_.offsetRate) : p_.offsetRate;   // ease-out: чем ближе рука к точке, тем медленнее
      const double dec = follow + speed * dt;
      if (l <= dec) offset_[i] = V3{};
      else { const double k = (l - dec) / l; offset_[i].x *= k; offset_[i].y *= k; offset_[i].z *= k; }
    }
    // скорость = сглаженный сдвиг/dt
    const double a = std::min(1.0, p_.velSmooth * dt);
    body.vx += (actual.x / dt - body.vx) * a;
    body.vy += (actual.y / dt - body.vy) * a;
    body.vz += (actual.z / dt - body.vz) * a;
  }
};

}  // namespace trav
