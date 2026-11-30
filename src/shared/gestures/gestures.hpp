// gestures.hpp — независимый C++17 модуль: кинематика контроллеров Quest, намерение бежать
// махами рук (при активном стике) и необязательный jump candidate.
//
// Выход — только числа (run intensity, одноимпульсный jump candidate, диагностика).
// Игровой ввод, физика и камера здесь не затрагиваются. Без внешних зависимостей, без WinAPI/OpenXR.
//
// СИСТЕМА КООРДИНАТ. Все позы — в ФИЗИЧЕСКОМ tracking-пространстве (метры, y вверх, правая тройка,
// «вперёд головы» = −Z головы, как в OpenXR). НЕ игровые координаты и НЕ мировые с учётом
// искусственного вращения/сдвига origin: адаптер обязан подавать позы до применения locomotion-origin
// и менять originGeneration при recenter, смене STAGE/LOCAL, телепорте и любом ином изменении
// tracking-пространства. Все значения параметров — ЭКСПЕРИМЕНТАЛЬНЫЕ (не приняты пользователем).
//
// ИДЕЯ. Рука считается относительно опорной точки шеи: ref = headPos + R_head * neckOffset. Движение
// головы целиком (шаг, приседание) вычитается; поворот головы вокруг шеи не двигает ref.
// Скорость руки берётся как приращение смещения (rel_k − rel_{k−1}) в неподвижном tracking-пространстве
// и проецируется на ось замаха, заданную в системе «heading» (right, up, forward), где heading — только
// yaw головы. Проекция берётся от ПРИРАЩЕНИЯ, а не от позиции, поэтому поворот головы при неподвижной
// руке не создаёт движения. Ограничение: если пользователь поворачивает всё тело с руками, это даёт
// движение рук в tracking-пространстве; ловится ограничением yaw-скорости головы (taint), а также
// требованием ≥ minStrokes ходов в окне.
//
// Ограничения: поза контроллера (ориентация) не используется; наклон корпуса при неподвижных руках может
// дать ложный ход; physical walking подавлением не помечается (вычитается как перенос головы).
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace vrgest {

struct Vec2 { double x = 0, y = 0; };
struct Vec3 { double x = 0, y = 0, z = 0; };
struct Quat { double x = 0, y = 0, z = 0, w = 1; };  // порядок как в OpenXR

enum HandId : int { Left = 0, Right = 1 };

struct HandInput {
  bool tracked = false;  // pose valid (position valid + tracked)
  bool busy = false;     // рука занята: хват/бой/UI — не участвует в жестах
  Vec3 pos;              // метры, tracking-пространство
};

// Общая проверка head pose для трекера и его адаптеров. Границы нормы
// соответствуют прежнему контракту update; адаптер может отменить cached sample.
inline double HeadPoseNorm(const Vec3& p, const Quat& q) {
  if (!std::isfinite(p.x)||!std::isfinite(p.y)||!std::isfinite(p.z)||
      !std::isfinite(q.x)||!std::isfinite(q.y)||!std::isfinite(q.z)||!std::isfinite(q.w)) return 0;
  const double n=std::sqrt(q.x*q.x+q.y*q.y+q.z*q.z+q.w*q.w);
  return n>.5 && n<2. ? n : 0;
}

struct Input {
  double time = 0;                // монотонное время, секунды
  std::uint64_t originGeneration = 0;
  bool headTracked = false;
  Vec3 headPos;
  Quat headRot;
  HandInput hand[2];
  Vec2 stick;                     // стик перемещения
  bool gameplayActive = false;    // явный gate: игровой процесс идёт (по умолчанию закрыт)
  bool menuOpen = false;
  bool cutscene = false;
};

// Причины блокировки текущего обновления (диагностика).
enum Block : std::uint32_t {
  BlockConfigInvalid = 1u << 0,
  BlockBadSample = 1u << 1,
  BlockDuplicateTime = 1u << 2,
  BlockGameplayInactive = 1u << 3,
  BlockMenu = 1u << 4,
  BlockCutscene = 1u << 5,
  BlockStickNeutral = 1u << 6,
  BlockHeadLost = 1u << 7,
  BlockSettling = 1u << 8,
  BlockHeadTurnFast = 1u << 9,
  BlockNoUsableHand = 1u << 10,
  BlockJumpDisarmed = 1u << 11,
};

// События сброса, случившиеся именно в этом обновлении.
enum ResetEvent : std::uint32_t {
  ResetStart = 1u << 0,
  ResetTimeBackward = 1u << 1,
  ResetTimeGap = 1u << 2,
  ResetOriginChanged = 1u << 3,
  ResetHeadLost = 1u << 4,
  ResetBadSample = 1u << 5,
  ResetDiscontinuity = 1u << 6,
  ResetGate = 1u << 7,
  ResetLeftHand = 1u << 8,   // сброс состояния левой руки (потеря/занята/разрыв)
  ResetRightHand = 1u << 9,
};

// Legacy — подсчёт ходов по оси замаха (исходная реализация). TRS — как в проекте TRS (разбор 2026-10-11):
// скорость бега из длины ПУТИ обеих рук за ~0.16 с (любое направление) с ограничением скорости нарастания;
// прыжок — синхронный взмах обеих рук вдоль оси, перевзвод без требования спокойных рук.
enum class Style { Legacy = 0, TRS = 1 };

struct RunConfig {
  Vec3 axis{0, 0, 1};            // ось замаха в heading-системе (right, up, forward); нормализуется
  double filterTau = 0.02;       // сглаживание проекции, с
  double hysteresis = 0.03;      // м: разворот подтверждается после отката на столько
  double minStroke = 0.10;       // м: минимальный ход (между разворотами)
  double minAvgSpeed = 0.25;     // м/с: средняя скорость хода
  double maxStrokeDuration = 1.0;
  double window = 1.0;           // с: окно подсчёта ходов
  int minStrokes = 3;            // ходов в окне для активации
  int minHands = 1;              // сколько рук должны участвовать (1 или 2)
  double fullStrokeTravel = 0.30;  // м: ход с весом 1
  double fullRate = 5.0;         // взвешенных ходов/с для intensity = 1
  // --- Style::TRS (скорость по пути рук); для Legacy не используются
  double pathWindow = 0.16;      // с: окно длины пути руки
  double pathDeadzone = 0.15;    // м/с на руку: ниже — шум трекинга, не считается
  double startSpeed = 0.6;       // м/с (сумма рук): ниже — intent нет
  double fullSpeed = 3.0;        // м/с (сумма рук): intensity = 1
  double riseRate = 20.0;        // м/с²: ограничение скорости нарастания суммы
  double fallRate = 8.0;         // м/с²: ограничение скорости спада
};

struct JumpConfig {
  bool rearmBeforeCooldown = false; // запомнить завершённый перевзвод до конца cooldown (ME-профиль)
  bool enabled = false;          // без явной настройки жест выключен
  Vec3 axis{0, 1, 0};            // направление взмаха в heading-системе; нормализуется
  double window = 0.10;          // с: окно измерения скорости (≤ 0.2)
  double minSpeed = 1.8;         // м/с вдоль axis относительно шеи
  int handsRequired = 1;         // 1 или 2
  double coincidence = 0.15;     // с: допустимый разброс между руками
  double rearmFraction = 0.3;    // доля minSpeed, ниже которой скорость считается спокойной
  double rearmHold = 0.10;       // с спокойствия для перевзвода
  double cooldown = 0.50;        // с минимального интервала между импульсами
  // --- Style::TRS; для Legacy не используются
  double minAxisCos = 0.75;      // скорость вдоль оси ≥ cos × полная скорость руки (направление взмаха выдержано)
  double minHandsDot = 0.5;      // косинус угла между скоростями рук (обе руки в одну сторону)
  double minFront = -0.2;        // м: рука не дальше этого позади плоскости головы (вдоль курса)
  bool requireStick = true;      // как в TRS: прыжок только при активном стике
};

struct Config {
  double stickOn = 0.35;
  double stickOff = 0.20;
  double maxGap = 0.10;              // с: больший разрыв между сэмплами — сброс
  double settleTime = 0.20;          // с: «тишина» после общего сброса
  double handResumeSettle = 0.20;    // с: после возврата отслеживания руки
  double maxHeadSpeed = 6.0;         // м/с: быстрее — разрыв (телепорт/recenter без generation)
  double maxHandRelSpeed = 28.0;     // м/с относительно шеи: быстрее — глитч трекинга (28.11: было 15 — сильный взмах прыжка 16–25 м/с на кадре отбрасывался, видео 17:42; настоящая рука до ~12 м/с, скачки трекинга — метры за кадр)
  Vec3 neckOffsetHead{0.0, -0.10, 0.08};  // от центра глаз к шее, локально в системе головы
  double maxHeadYawRate = 3.49;      // рад/с (≈200°/с): быстрее — ходы в процессе помечаются
  double yawHold = 0.15;             // с: удержание пометки после быстрого поворота
  Style style = Style::Legacy;
  RunConfig run;
  JumpConfig jump;

  // Пресет «как в TRS». Числа экспериментальные: у TRS порог руки 4 м/с до его аппаратной нормировки HandScale
  // (неизвестной для Quest), здесь стартово 2 м/с (среднее за 0.15 с) — подбирать по записи (replay --tune).
  static Config trs() {
    Config c;
    c.style = Style::TRS;
    c.jump.enabled = true;
    c.jump.axis = {0, 1, 0};  // взмах рук вверх
    c.jump.window = 0.15;
    c.jump.minSpeed = 2.88;  // 2.4 × 1.2: на 20% менее чувствителен по результатам прогона в шлеме 2026-10-12
    c.jump.handsRequired = 2;
    c.jump.rearmFraction = 0.5;
    c.jump.rearmHold = 0.0;
    c.jump.cooldown = 0.40;
    return c;
  }
};

struct Output {
  double runIntensity = 0;       // 0..1
  double runOver = 0;            // 0..1: на сколько мах сильнее полного (интенсивность без зажима минус 1); отключаемая проба «очень сильный мах слегка ускоряет»
  bool runIntent = false;        // runIntensity > 0
  bool jumpCandidate = false;    // true ровно на одном обновлении импульса
  std::uint32_t blocked = 0;     // Block*
  std::uint32_t resets = 0;      // ResetEvent
  bool stickActive = false;
  int strokesInWindow = 0;
  double jumpSpeed[2] = {0, 0};  // м/с вдоль jump.axis, диагностика (0 если неизвестно)
  double swingSpeed = 0;         // м/с: сглаженная сумма скоростей пути рук (Style::TRS), иначе 0
  bool jumpArmed = false;        // прыжок сейчас может сработать (взведён и стик/гейты в порядке)
};

namespace detail {

constexpr double kNever = -1e300;

inline bool fin(double v) { return std::isfinite(v); }
inline bool fin(const Vec3& v) { return fin(v.x) && fin(v.y) && fin(v.z); }
inline bool fin(const Quat& q) { return fin(q.x) && fin(q.y) && fin(q.z) && fin(q.w); }
inline Vec3 sub(const Vec3& a, const Vec3& b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline Vec3 add(const Vec3& a, const Vec3& b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline Vec3 mul(const Vec3& a, double s) { return {a.x * s, a.y * s, a.z * s}; }
inline double dot(const Vec3& a, const Vec3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline Vec3 cross(const Vec3& a, const Vec3& b) {
  return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
inline double len(const Vec3& a) { return std::sqrt(dot(a, a)); }

inline Vec3 rotate(const Quat& q, const Vec3& v) {  // q должен быть единичным
  const Vec3 qv{q.x, q.y, q.z};
  const Vec3 t = mul(cross(qv, v), 2.0);
  return add(add(v, mul(t, q.w)), cross(qv, t));
}

inline bool normalizeAxis(Vec3& a) {
  const double l = len(a);
  if (!fin(l) || l < 1e-6) return false;
  a = mul(a, 1.0 / l);
  return true;
}

inline double wrapPi(double a) {
  const double kPi = 3.14159265358979323846;
  while (a > kPi) a -= 2 * kPi;
  while (a < -kPi) a += 2 * kPi;
  return a;
}

struct Stroke {
  double travel = 0, startT = 0, endT = 0;
};

// Зигзаг по скаляру: подтверждает развороты с гистерезисом; ход = расстояние между разворотами.
struct ZigZag {
  bool init = false;
  int dir = 0;
  double lo = 0, hi = 0, loT = 0, hiT = 0;
  double ext = 0, extT = 0, turnPos = 0, turnT = 0;
  bool tainted = false;  // в текущем ходе был быстрый поворот головы

  void reset() { *this = ZigZag{}; }

  bool update(double s, double t, double hyst, Stroke& out) {
    if (!init) {
      init = true;
      lo = hi = s;
      loT = hiT = t;
      return false;
    }
    if (dir == 0) {
      if (s < lo) { lo = s; loT = t; }
      if (s > hi) { hi = s; hiT = t; }
      if (s - lo >= hyst) {
        dir = 1; turnPos = lo; turnT = loT; ext = s; extT = t;
      } else if (hi - s >= hyst) {
        dir = -1; turnPos = hi; turnT = hiT; ext = s; extT = t;
      }
      return false;
    }
    if (dir > 0) {
      if (s >= ext) { ext = s; extT = t; return false; }
      if (ext - s >= hyst) {
        out = {ext - turnPos, turnT, extT};
        turnPos = ext; turnT = extT; dir = -1; ext = s; extT = t;
        return true;
      }
      return false;
    }
    if (s <= ext) { ext = s; extT = t; return false; }
    if (s - ext >= hyst) {
      out = {turnPos - ext, turnT, extT};
      turnPos = ext; turnT = extT; dir = 1; ext = s; extT = t;
      return true;
    }
    return false;
  }
};

struct Sample {
  double t = 0, s = 0;  // s — накопленная проекция на ось прыжка
  double path = 0;      // накопленная длина пути руки (в системе шеи)
  Vec3 v;               // накопленное смещение руки (в системе шеи)
};

struct HandState {
  bool havePrev = false;
  Vec3 prevRel;
  double settleUntil = kNever;
  double accRun = 0, filtRun = 0;
  bool filtInit = false;
  ZigZag zz;
  double accJump = 0;
  double accPath = 0;
  Vec3 accVec;
  Vec3 latestVelocity; // последний фактический sample, не усреднённое окно
  Sample ring[64];
  int ringCount = 0, ringHead = 0;  // ringHead — индекс следующей записи
  double lastExceed = kNever;
  Vec3 exceedDir;                   // направление скорости в момент превышения порога (TRS-прыжок)
  bool usable = false;
  bool frontOk = true;
  double speed = 0;
  bool lowNow = false;

  void clearMotion() {
    havePrev = false;
    accRun = filtRun = accJump = accPath = 0;
    accVec = Vec3{};
    latestVelocity = Vec3{};
    filtInit = false;
    zz.reset();
    ringCount = ringHead = 0;
    lastExceed = kNever;
    speed = 0;
  }
  void push(double t) {
    const Sample smp{t, accJump, accPath, accVec};
    if (ringCount > 0) {
      const Sample& last = ring[(ringHead + 63) % 64];
      if (t - last.t < 0.004) { ring[(ringHead + 63) % 64] = smp; return; }
    }
    ring[ringHead] = smp;
    ringHead = (ringHead + 1) % 64;
    if (ringCount < 64) ++ringCount;
  }
  // значения на момент tq (линейная интерполяция); false если истории не хватает
  bool at(double tq, Sample& out) const {
    if (ringCount < 2) return false;
    const Sample* newer = &ring[(ringHead + 63) % 64];
    for (int i = 1; i < ringCount; ++i) {
      const Sample* older = &ring[(ringHead + 64 - 1 - i) % 64];
      if (older->t <= tq) {
        if (newer->t <= older->t) return false;
        const double a = (tq - older->t) / (newer->t - older->t);
        out.t = tq;
        out.s = older->s + a * (newer->s - older->s);
        out.path = older->path + a * (newer->path - older->path);
        out.v = {older->v.x + a * (newer->v.x - older->v.x), older->v.y + a * (newer->v.y - older->v.y),
                 older->v.z + a * (newer->v.z - older->v.z)};
        return true;
      }
      newer = older;
    }
    return false;
  }
  bool valueAt(double tq, double& out) const {
    Sample s;
    if (!at(tq, s)) return false;
    out = s.s;
    return true;
  }
};

struct StrokeRec {
  double endT = 0, weight = 0;
  int hand = 0;
};

}  // namespace detail

class GestureTracker {
 public:
  explicit GestureTracker(const Config& cfg = Config{}) { setConfig(cfg); }

  // Возвращает false и блокирует выход, если конфигурация некорректна.
  bool setConfig(const Config& cfg) {
    cfg_ = cfg;
    cfgOk_ = validate(cfg_);
    resetAllState();
    return cfgOk_;
  }
  const Config& config() const { return cfg_; }
  void setJumpMinSpeed(double v) { if (std::isfinite(v) && v > 0) cfg_.jump.minSpeed = v; }   // порог прыжка на лету, без сброса состояния
  bool configValid() const { return cfgOk_; }

  static bool validate(Config& c) {
    using detail::fin;
    const double v[] = {c.stickOn, c.stickOff, c.maxGap, c.settleTime, c.handResumeSettle,
                        c.maxHeadSpeed, c.maxHandRelSpeed, c.maxHeadYawRate, c.yawHold,
                        c.run.filterTau, c.run.hysteresis, c.run.minStroke, c.run.minAvgSpeed,
                        c.run.maxStrokeDuration, c.run.window, c.run.fullStrokeTravel,
                        c.run.fullRate, c.jump.window, c.jump.minSpeed, c.jump.coincidence,
                        c.jump.rearmFraction, c.jump.rearmHold, c.jump.cooldown};
    for (double x : v)
      if (!fin(x) || x < 0) return false;
    if (!fin(c.neckOffsetHead)) return false;
    {
      const RunConfig& r = c.run;
      const JumpConfig& j = c.jump;
      const double nn[] = {r.pathWindow, r.pathDeadzone, r.startSpeed, r.fullSpeed, r.riseRate, r.fallRate,
                           j.minAxisCos, j.minHandsDot, j.minFront};
      for (double x : nn)
        if (!fin(x)) return false;
      if (r.pathWindow <= 0 || r.pathWindow > 0.5 || r.pathDeadzone < 0 || r.startSpeed < 0 ||
          r.fullSpeed <= r.startSpeed || r.riseRate <= 0 || r.fallRate <= 0)
        return false;
      if (j.minAxisCos < 0 || j.minAxisCos > 1 || j.minHandsDot < -1 || j.minHandsDot > 1) return false;
    }
    if (!(c.stickOff < c.stickOn && c.stickOn <= 1.0)) return false;
    if (c.maxGap <= 0 || c.run.hysteresis <= 0 || c.run.window <= 0 || c.run.fullStrokeTravel <= 0 ||
        c.run.fullRate <= 0 || c.run.maxStrokeDuration <= 0 || c.maxHeadSpeed <= 0 ||
        c.maxHandRelSpeed <= 0 || c.maxHeadYawRate <= 0)
      return false;
    if (c.run.minStrokes < 1 || c.run.minHands < 1 || c.run.minHands > 2) return false;
    if (!detail::normalizeAxis(c.run.axis)) return false;
    if (c.jump.enabled) {
      if (c.jump.window <= 0 || c.jump.window > 0.2 || c.jump.minSpeed <= 0) return false;
      if (c.jump.handsRequired < 1 || c.jump.handsRequired > 2) return false;
      if (c.jump.rearmFraction >= 1.0) return false;
      if (!detail::normalizeAxis(c.jump.axis)) return false;
    }
    return true;
  }

  void reset() { resetAllState(); }

  Output update(const Input& in) {
    using namespace detail;
    Output out;
    if (!cfgOk_) {
      out.blocked = BlockConfigInvalid;
      return out;
    }
    // --- обязательные скаляры
    if (!fin(in.time) || !fin(in.stick.x) || !fin(in.stick.y)) {
      resetAllState();
      out.blocked |= BlockBadSample;
      out.resets |= ResetBadSample;
      return out;
    }
    const double t = in.time;

    // --- время
    std::uint32_t resetReason = 0;
    if (!init_) {
      resetReason = ResetStart;
    } else {
      const double dt = t - lastT_;
      if (dt == 0.0) {
        Output dup = lastOut_;
        dup.jumpCandidate = false;
        dup.resets = 0;
        dup.blocked |= BlockDuplicateTime;
        return dup;
      }
      if (dt < 0.0) resetReason = ResetTimeBackward;
      else if (dt > cfg_.maxGap) resetReason = ResetTimeGap;
      else if (in.originGeneration != lastGen_) resetReason = ResetOriginChanged;
    }
    if (resetReason) {
      clearForReset();
      out.resets |= resetReason;
      settleUntil_ = t + cfg_.settleTime;
    }
    const double dt = (init_ && !resetReason) ? t - lastT_ : 0.0;
    init_ = true;
    lastT_ = t;
    lastGen_ = in.originGeneration;

    // --- gate
    std::uint32_t gateBlock = 0;
    if (!in.gameplayActive) gateBlock |= BlockGameplayInactive;
    if (in.menuOpen) gateBlock |= BlockMenu;
    if (in.cutscene) gateBlock |= BlockCutscene;
    if (gateBlock) {
      if (!gateWasClosed_) out.resets |= ResetGate;
      gateWasClosed_ = true;
      clearForReset();
      settleUntil_ = t + cfg_.settleTime;
      out.blocked |= gateBlock;
      return finish(out);
    }
    gateWasClosed_ = false;

    // --- голова
    const double qn = in.headTracked ? HeadPoseNorm(in.headPos,in.headRot) : 0;
    const bool headOk = qn>0;
    if (in.headTracked && !headOk) out.blocked |= BlockBadSample;
    if (!headOk) {
      if (headWasOk_ || (out.blocked & BlockBadSample)) out.resets |= ResetHeadLost;
      clearForReset();
      settleUntil_ = t + cfg_.settleTime;
      out.blocked |= BlockHeadLost;
      return finish(out);
    }
    headWasOk_ = true;
    const Quat q{in.headRot.x / qn, in.headRot.y / qn, in.headRot.z / qn, in.headRot.w / qn};

    // heading из горизонтальной проекции вектора «вправо» (устойчив при взгляде вверх/вниз)
    Vec3 right = rotate(q, {1, 0, 0});
    right.y = 0;
    const double rl = len(right);
    if (rl > 0.2) {
      right = mul(right, 1.0 / rl);
      heading_ = right;
      headingValid_ = true;
    } else {
      // крен ~90° (лёжа на боку): «вправо» вертикален, берём горизонтальную проекцию «вперёд»
      Vec3 f = rotate(q, {0, 0, -1});
      f.y = 0;
      const double fl = len(f);
      if (fl > 0.2) {
        heading_ = {-f.z / fl, 0, f.x / fl};  // right = cross(forward, up)
        headingValid_ = true;
      }
    }
    if (!headingValid_) {
      clearForReset();
      settleUntil_ = t + cfg_.settleTime;
      out.blocked |= BlockSettling;
      return finish(out);
    }
    const Vec3 fwd{heading_.z, 0, -heading_.x};  // cross(up, right)
    const Vec3 up{0, 1, 0};

    const Vec3 ref = add(in.headPos, rotate(q, cfg_.neckOffsetHead));
    if (havePrevHead_ && dt > 0) {
      if (len(sub(in.headPos, prevHeadPos_)) / dt > cfg_.maxHeadSpeed) {
        // телепорт/recenter без смены generation
        clearForReset();
        out.resets |= ResetDiscontinuity;
        settleUntil_ = t + cfg_.settleTime;
        havePrevHead_ = false;
      }
    }
    double yawRate = 0;
    const double yaw = std::atan2(heading_.z, heading_.x);
    if (havePrevHead_ && dt > 0) yawRate = wrapPi(yaw - prevYaw_) / dt;
    prevHeadPos_ = in.headPos;
    prevYaw_ = yaw;
    havePrevHead_ = true;
    if (std::fabs(yawRate) > cfg_.maxHeadYawRate) suppressUntil_ = t + cfg_.yawHold;
    const bool suppressed = t < suppressUntil_;

    // --- стик
    const double sm = std::hypot(in.stick.x, in.stick.y);
    if (!stickActive_ && sm >= cfg_.stickOn) {
      stickActive_ = true;
      stickSince_ = t;
    } else if (stickActive_ && sm < cfg_.stickOff) {
      stickActive_ = false;
      nStrokes_ = 0;
    }
    out.stickActive = stickActive_;

    const bool settling = t < settleUntil_;
    if (settling) out.blocked |= BlockSettling;
    if (suppressed) out.blocked |= BlockHeadTurnFast;
    if (!stickActive_) out.blocked |= BlockStickNeutral;

    // --- руки
    const Vec3 runAxis = add(add(mul(heading_, cfg_.run.axis.x), mul(up, cfg_.run.axis.y)),
                             mul(fwd, cfg_.run.axis.z));
    const Vec3 jumpAxis = add(add(mul(heading_, cfg_.jump.axis.x), mul(up, cfg_.jump.axis.y)),
                              mul(fwd, cfg_.jump.axis.z));
    int usableCount = 0;
    for (int i = 0; i < 2; ++i) {
      HandState& h = hand_[i];
      const HandInput& hi = in.hand[i];
      bool ok = hi.tracked && !hi.busy;
      const std::uint32_t resetBit = i == 0 ? ResetLeftHand : ResetRightHand;
      if (hi.tracked && !fin(hi.pos)) {
        ok = false;
        out.blocked |= BlockBadSample;
      }
      h.usable = false;
      if (!ok) {
        if (h.havePrev || h.ringCount > 0) out.resets |= resetBit;
        h.clearMotion();
        h.settleUntil = t + cfg_.handResumeSettle;
        removeStrokesOf(i);
        continue;
      }
      const Vec3 rel = sub(hi.pos, ref);
      if (h.havePrev && dt > 0) {
        const Vec3 d = sub(rel, h.prevRel);
        if (len(d) / dt > cfg_.maxHandRelSpeed) {
          out.resets |= resetBit | ResetDiscontinuity;
          h.clearMotion();
          h.settleUntil = t + cfg_.handResumeSettle;
          removeStrokesOf(i);
        }
      }
      if (!h.havePrev) {
        h.prevRel = rel;
        h.havePrev = true;
        h.settleUntil = std::max(h.settleUntil, t + cfg_.handResumeSettle);
        h.push(t);
        continue;
      }
      const Vec3 d = sub(rel, h.prevRel);
      h.prevRel = rel;
      h.accRun += dot(d, runAxis);
      h.accJump += dot(d, jumpAxis);
      h.accPath += len(d);
      h.accVec = add(h.accVec, d);
      h.latestVelocity = dt > 0 ? mul(d, 1.0 / dt) : Vec3{};
      h.frontOk = dot(sub(hi.pos, in.headPos), fwd) >= cfg_.jump.minFront;
      const double alpha = dt > 0 ? 1.0 - std::exp(-dt / std::max(cfg_.run.filterTau, 1e-6)) : 1.0;
      if (!h.filtInit) { h.filtRun = h.accRun; h.filtInit = true; }
      else h.filtRun += alpha * (h.accRun - h.filtRun);
      h.push(t);

      const bool handSettling = t < h.settleUntil;
      h.usable = !settling && !handSettling && !suppressed;
      if (suppressed) h.zz.tainted = true;
      if (settling || handSettling) {
        h.zz.reset();
        h.zz.init = true;  // следующий цикл начнёт с текущей точки
        h.zz.lo = h.zz.hi = h.filtRun;
        h.zz.loT = h.zz.hiT = t;
      } else {
        Stroke s;
        if (h.zz.update(h.filtRun, t, cfg_.run.hysteresis, s)) {
          const bool tainted = h.zz.tainted;
          h.zz.tainted = false;
          const double dur = s.endT - s.startT;
          if (!tainted && stickActive_ && s.startT >= stickSince_ && dur > 0 &&
              dur <= cfg_.run.maxStrokeDuration && s.travel >= cfg_.run.minStroke &&
              s.travel / dur >= cfg_.run.minAvgSpeed) {
            addStroke({s.endT,
                       std::clamp(s.travel / cfg_.run.fullStrokeTravel, 0.25, 1.0), i});
          }
        }
      }
      if (h.usable) ++usableCount;
    }
    if (usableCount == 0) out.blocked |= BlockNoUsableHand;

    // --- intensity
    pruneStrokes(t);
    out.strokesInWindow = nStrokes_;
    if (stickActive_ && !settling && !suppressed && usableCount > 0 && nStrokes_ >= cfg_.run.minStrokes) {
      double sum = 0;
      bool hands[2] = {false, false};
      for (int k = 0; k < nStrokes_; ++k) {
        sum += strokes_[k].weight;
        hands[strokes_[k].hand] = true;
      }
      const int nh = (hands[0] ? 1 : 0) + (hands[1] ? 1 : 0);
      if (nh >= cfg_.run.minHands)
        { const double rawI = sum / (cfg_.run.window * cfg_.run.fullRate); out.runIntensity = std::clamp(rawI, 0.0, 1.0); out.runOver = std::clamp(rawI - 1.0, 0.0, 1.0); }
    }
    if (cfg_.style == Style::TRS) {
      // скорость по длине пути обеих рук за pathWindow, как GetHandSwingVelocity в TRS; ходы не считаются
      double raw = 0;
      const bool gated = stickActive_ && !settling && !suppressed;
      const double wEff = std::min(cfg_.run.pathWindow, t - stickSince_);
      if (gated && wEff >= 0.04) {
        for (int i = 0; i < 2; ++i) {
          const HandState& h = hand_[i];
          Sample old;
          if (!h.usable || !h.at(t - wEff, old)) continue;
          raw += std::max(0.0, (h.accPath - old.path) / wEff - cfg_.run.pathDeadzone);
        }
      }
      if (!stickActive_ || settling) {
        swingFilt_ = 0;
      } else if (dt > 0) {
        swingFilt_ += std::clamp(raw - swingFilt_, -cfg_.run.fallRate * dt, cfg_.run.riseRate * dt);
      }
      out.swingSpeed = swingFilt_;
      out.runIntensity = 0; out.runOver = 0;
      if (gated && swingFilt_ > cfg_.run.startSpeed) {
        const double rawI = (swingFilt_ - cfg_.run.startSpeed) / (cfg_.run.fullSpeed - cfg_.run.startSpeed);
        out.runIntensity = std::clamp(rawI, 0.0, 1.0); out.runOver = std::clamp(rawI - 1.0, 0.0, 1.0);
      }
    }
    out.runIntent = out.runIntensity > 0;

    // --- jump
    if (cfg_.jump.enabled) {
      if (cfg_.style == Style::TRS) updateJumpTRS(t, settling, suppressed, out);
      else updateJump(t, settling, suppressed, out);
    }

    return finish(out);
  }

 private:
  Output finish(Output& out) {
    out.runIntent = out.runIntensity > 0;
    lastOut_ = out;
    return out;
  }

  void updateJump(double t, bool settling, bool suppressed, Output& out) {
    using namespace detail;
    const JumpConfig& j = cfg_.jump;
    int avail = 0, exceeding = 0, low = 0;
    for (int i = 0; i < 2; ++i) {
      HandState& h = hand_[i];
      h.speed = 0;
      h.lowNow = false;
      if (!h.usable) { h.lastExceed = kNever; continue; }
      double sOld;
      if (!h.valueAt(t - j.window, sOld)) { continue; }  // истории не хватает: скорость неизвестна
      h.speed = (h.accJump - sOld) / j.window;
      out.jumpSpeed[i] = h.speed;
      ++avail;
      if (h.speed >= j.minSpeed) h.lastExceed = t;
      h.lowNow = std::fabs(h.speed) < j.rearmFraction * j.minSpeed;
      if (h.lowNow) ++low;
      if (t - h.lastExceed <= j.coincidence) ++exceeding;
    }
    if (settling || suppressed) {
      lowSince_ = kNever;
      return;
    }
    if (avail > 0 && low == avail) {
      if (lowSince_ == kNever) lowSince_ = t;
    } else {
      lowSince_ = kNever;
    }
    if (!armed_) {
      if (lowSince_ != kNever && t - lowSince_ >= j.rearmHold && t - firedT_ >= j.cooldown)
        armed_ = true;
      else
        out.blocked |= BlockJumpDisarmed;
    }
    if (armed_ && avail >= j.handsRequired && exceeding >= j.handsRequired) {
      out.jumpCandidate = true;
      armed_ = false;
      firedT_ = t;
      lowSince_ = kNever;
      for (auto& h : hand_) h.lastExceed = kNever;
    }
  }

  // Прыжок в стиле TRS (UJumpAbilityActivator): обе (или handsRequired) руки быстро идут вдоль оси,
  // направление выдержано (скорость вдоль оси ≥ minAxisCos × полная), руки согласованы (cos ≥ minHandsDot),
  // руки перед головой (≥ minFront), стик зажат (requireStick). Перевзвод — по знаковой скорости вдоль оси
  // (< rearmFraction·minSpeed у всех рук), а не по полному покою: прыжок работает и во время бега махами.
  void updateJumpTRS(double t, bool settling, bool suppressed, Output& out) {
    using namespace detail;
    const JumpConfig& j = cfg_.jump;
    const Vec3 up{0, 1, 0};
    const Vec3 fwd{heading_.z, 0, -heading_.x};
    const Vec3 axis = add(add(mul(heading_, j.axis.x), mul(up, j.axis.y)), mul(fwd, j.axis.z));
    int avail = 0, low = 0;
    Vec3 dirs[2];
    bool fresh[2] = {false, false};
    for (int i = 0; i < 2; ++i) {
      HandState& h = hand_[i];
      h.speed = 0;
      if (!h.usable) { h.lastExceed = kNever; continue; }
      Sample old;
      if (!h.at(t - j.window, old)) continue;
      const Vec3 vel = mul(sub(h.accVec, old.v), 1.0 / j.window);
      const double full = len(vel);
      const double along = dot(vel, axis);
      h.speed = along;
      out.jumpSpeed[i] = along;
      ++avail;
      if (along < j.rearmFraction * j.minSpeed) ++low;
      const bool movingNow = !j.rearmBeforeCooldown || dot(h.latestVelocity, axis) >= j.rearmFraction * j.minSpeed;
      if (along >= j.minSpeed && along >= j.minAxisCos * full && h.frontOk && movingNow) {
        h.lastExceed = t;
        h.exceedDir = mul(vel, 1.0 / full);
        fresh[i] = true;
      }
      dirs[i] = h.exceedDir;
    }
    if (settling || suppressed) {
      lowSince_ = kNever;
      return;
    }
    if (avail > 0 && low == avail) {
      if (lowSince_ == kNever) lowSince_ = t;
    } else {
      lowSince_ = kNever;
    }
    if (!armed_) {
      if (lowSince_ != kNever && t - lowSince_ >= j.rearmHold &&
          (j.rearmBeforeCooldown || t - firedT_ >= j.cooldown)) armed_ = true;
      else out.blocked |= BlockJumpDisarmed;
    }
    const bool stickOk = !j.requireStick || stickActive_;
    const bool cooling = t - firedT_ < j.cooldown;
    out.jumpArmed = armed_ && stickOk && !cooling;
    if (!armed_ || cooling) {
      if (cooling) out.blocked |= BlockJumpDisarmed;
      // взмахи, пришедшиеся на кулдаун/неперевзведённое состояние, не должны «догнать» позже
      for (auto& h : hand_) h.lastExceed = kNever;
      return;
    }
    int exceeding = 0;
    for (int i = 0; i < 2; ++i)
      if (hand_[i].usable && t - hand_[i].lastExceed <= j.coincidence) ++exceeding;
    bool handsAgree = true;
    if (j.handsRequired >= 2 && exceeding >= 2) handsAgree = dot(dirs[0], dirs[1]) >= j.minHandsDot;
    (void)fresh;
    if (armed_ && stickOk && avail >= j.handsRequired && exceeding >= j.handsRequired && handsAgree) {
      out.jumpCandidate = true;
      armed_ = false;
      firedT_ = t;
      lowSince_ = kNever;
      for (auto& h : hand_) h.lastExceed = kNever;
    }
  }

  void addStroke(const detail::StrokeRec& r) {
    if (nStrokes_ == kMaxStrokes) {
      for (int k = 1; k < kMaxStrokes; ++k) strokes_[k - 1] = strokes_[k];
      --nStrokes_;
    }
    strokes_[nStrokes_++] = r;
  }
  void pruneStrokes(double t) {
    int w = 0;
    for (int k = 0; k < nStrokes_; ++k)
      if (t - strokes_[k].endT <= cfg_.run.window) strokes_[w++] = strokes_[k];
    nStrokes_ = w;
  }
  void removeStrokesOf(int hand) {
    int w = 0;
    for (int k = 0; k < nStrokes_; ++k)
      if (strokes_[k].hand != hand) strokes_[w++] = strokes_[k];
    nStrokes_ = w;
  }

  // Сбрасывает распознавание (но не лайфцикл времени/generation).
  void clearForReset() {
    for (auto& h : hand_) { h.clearMotion(); h.settleUntil = detail::kNever; }
    nStrokes_ = 0;
    havePrevHead_ = false;
    stickActive_ = false;
    suppressUntil_ = detail::kNever;
    armed_ = false;
    firedT_ = detail::kNever;
    lowSince_ = detail::kNever;
    swingFilt_ = 0;
  }
  void resetAllState() {
    clearForReset();
    init_ = false;
    headWasOk_ = false;
    gateWasClosed_ = false;
    headingValid_ = false;
    settleUntil_ = detail::kNever;
    lastOut_ = Output{};
  }

  static constexpr int kMaxStrokes = 32;
  Config cfg_;
  bool cfgOk_ = false;
  bool init_ = false;
  double lastT_ = 0;
  std::uint64_t lastGen_ = 0;
  bool gateWasClosed_ = false;
  bool headWasOk_ = false;
  bool havePrevHead_ = false;
  Vec3 prevHeadPos_;
  double prevYaw_ = 0;
  Vec3 heading_{1, 0, 0};
  bool headingValid_ = false;
  double settleUntil_ = detail::kNever;
  double suppressUntil_ = detail::kNever;
  bool stickActive_ = false;
  double stickSince_ = 0;
  detail::HandState hand_[2];
  detail::StrokeRec strokes_[kMaxStrokes];
  int nStrokes_ = 0;
  bool armed_ = false;
  double firedT_ = detail::kNever;
  double lowSince_ = detail::kNever;
  double swingFilt_ = 0;
  Output lastOut_;
};

}  // namespace vrgest
