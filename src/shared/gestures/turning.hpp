// Повороты на стик (snap, догоняющий snap, плавный, ratchet, snap с затемнением, быстрый разворот 180°, виньетка).
// Независимый численный модуль по TURNING_SPEC.md. Вращение рига вокруг головы делает вызывающий код.
// Градусы, секунды. Положительный угол — вправо (по часовой сверху).
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <string>

namespace turn {

enum class Mode { Off, Snap, Chase, Smooth, Ratchet, Blink };

struct Config {
  Mode mode = Mode::Snap;
  double snapAngleDeg = 30.0;       // угол снапа/шага (Burst 30)
  double snapCooldown = 0.12;       // пауза между снапами, с
  double activate = 0.7;            // порог срабатывания снапа
  double release = 0.4;             // порог возврата (гистерезис)
  double deadzone = 0.15;           // мёртвая зона оси
  double smoothSpeedDeg = 120.0;    // плавный поворот, град/с (TRS ~120, Burst 70)
  double smoothRampTime = 0.25;     // разгон/торможение до полной скорости, с; 0 — мгновенно
  double smoothCurve = 1.5;         // показатель кривой отклонения (1 — линейно)
  bool smoothAnalog = true;         // false — только знак (как TRS)
  double smoothDigitalMin = 0.3;    // порог для режима «только знак» (TRS 0.3)
  double chaseSpeedDeg = 200.0;     // довод цели, град/с (TRS 3.5 рад/с)
  double chaseMaxPendingDeg = 90.0; // ожидающий остаток больше — новый ввод отбрасывается (TRS)
  double ratchetDelay = 0.35;       // задержка до повтора при удержании, с
  double ratchetRate = 0.18;        // период повторов, с
  double blinkTime = 0.18;          // полная длительность затемнения, с (поворот в середине)
  bool invert = false;
  bool quickTurnEnabled = true;
  double quickTurnAxisY = -0.9;     // флик стика вниз для разворота на 180°
  double quickTurnSeconds = 0.2;
  double vignetteMax = 0.6;         // 0 — виньетки нет
  double vignetteAttack = 0.12;     // с до максимума
  double vignetteDecay = 0.35;      // с до нуля
  double vignetteSpeedFull = 120.0; // угловая скорость, при которой цель = vignetteMax, град/с
};

// Настройка по имени (меню/профиль): ключи — имена полей Config; mode — off|snap|chase|smooth|ratchet|blink или 0..5; bool — true/false/1/0.
// Возвращает false, если ключ неизвестен или значение не число.
inline bool applySetting(Config& c, const std::string& key, const std::string& val) {
  if (key == "mode") {
    static const char* nm[] = {"off", "snap", "chase", "smooth", "ratchet", "blink"};
    static const Mode md[] = {Mode::Off, Mode::Snap, Mode::Chase, Mode::Smooth, Mode::Ratchet, Mode::Blink};
    for (int i = 0; i < 6; ++i) if (val == nm[i]) { c.mode = md[i]; return true; }
    char* e = nullptr; const long v = std::strtol(val.c_str(), &e, 10);
    if (val.empty() || *e != 0 || v < 0 || v > 5) return false;
    c.mode = md[v]; return true;
  }
  bool bv = false, isBool = true;
  if (val == "true" || val == "1") bv = true; else if (val == "false" || val == "0") bv = false; else isBool = false;
  char* e = nullptr; const double dv = std::strtod(val.c_str(), &e);
  const bool isNum = !val.empty() && *e == 0;
  if (!isBool && !isNum) return false;
  const double num = isBool ? (bv ? 1.0 : 0.0) : dv;
  struct D { const char* n; double* p; };
  const D ds[] = {{"snapAngleDeg", &c.snapAngleDeg}, {"snapCooldown", &c.snapCooldown}, {"activate", &c.activate}, {"release", &c.release}, {"deadzone", &c.deadzone},
                  {"smoothSpeedDeg", &c.smoothSpeedDeg}, {"smoothRampTime", &c.smoothRampTime}, {"smoothCurve", &c.smoothCurve}, {"smoothDigitalMin", &c.smoothDigitalMin},
                  {"chaseSpeedDeg", &c.chaseSpeedDeg}, {"chaseMaxPendingDeg", &c.chaseMaxPendingDeg}, {"ratchetDelay", &c.ratchetDelay}, {"ratchetRate", &c.ratchetRate},
                  {"blinkTime", &c.blinkTime}, {"quickTurnAxisY", &c.quickTurnAxisY}, {"quickTurnSeconds", &c.quickTurnSeconds}, {"vignetteMax", &c.vignetteMax},
                  {"vignetteAttack", &c.vignetteAttack}, {"vignetteDecay", &c.vignetteDecay}, {"vignetteSpeedFull", &c.vignetteSpeedFull}};
  for (const D& d : ds) if (key == d.n) { *d.p = num; return true; }
  struct B { const char* n; bool* p; };
  const B bs[] = {{"smoothAnalog", &c.smoothAnalog}, {"invert", &c.invert}, {"quickTurnEnabled", &c.quickTurnEnabled}};
  for (const B& b : bs) if (key == b.n) { *b.p = num != 0.0; return true; }
  return false;
}

struct Input {
  double dt = 0;
  double axisX = 0;  // стик поворота, вправо +
  double axisY = 0;  // вперёд +
  bool quickTurnButton = false;
};

class Controller {
 public:
  explicit Controller(const Config& c = Config{}) : c_(c) {}
  void reset() { *this = Controller(c_); }
  const Config& config() const { return c_; }
  void setConfig(const Config& c) { c_ = c; }

  double yawDeg() const { return yaw_; }
  double deltaYawDeg() const { return delta_; }  // приращение за последний шаг
  double vignette() const { return vig_; }       // 0..1 (умножить на силу эффекта игры)
  double blink() const { return blink_; }        // 0..1 затемнение для snap с затемнением

  void step(const Input& in) {
    if (!(in.dt > 0) || !std::isfinite(in.dt)) return;
    const double dt = std::min(in.dt, 0.25);
    delta_ = 0;
    smoothMove_ = 0;
    double x = std::isfinite(in.axisX) ? in.axisX : 0.0;
    const double y = std::isfinite(in.axisY) ? in.axisY : 0.0;
    if (c_.invert) x = -x;
    const double ax = std::fabs(x);
    const double sign = x >= 0 ? 1.0 : -1.0;
    cd_ = std::max(0.0, cd_ - dt);

    quick(in, y, dt);

    switch (c_.mode) {
      case Mode::Snap: case Mode::Chase: case Mode::Ratchet: case Mode::Blink: discrete(ax, sign, dt); break;
      case Mode::Smooth: smooth(ax, sign, dt); break;
      case Mode::Off: break;
    }
    chase(dt);
    blinkStep(dt);

    yaw_ += delta_;
    // виньетка — от угловой скорости плавных поворотов (мгновенные снапы её не дают)
    const double speed = std::fabs(smoothMove_) / dt;
    const double target = c_.vignetteMax > 0 ? c_.vignetteMax * std::min(1.0, speed / std::max(1e-6, c_.vignetteSpeedFull)) : 0.0;
    if (target > vig_) vig_ = std::min(target, vig_ + (c_.vignetteAttack > 0 ? c_.vignetteMax / c_.vignetteAttack : 1e9) * dt);
    else vig_ = std::max(target, vig_ - (c_.vignetteDecay > 0 ? c_.vignetteMax / c_.vignetteDecay : 1e9) * dt);
    vig_ = std::clamp(vig_, 0.0, 1.0);
  }

 private:
  Config c_;
  double yaw_ = 0, delta_ = 0, vig_ = 0, blink_ = 0;
  double cd_ = 0, pending_ = 0, omega_ = 0, heldT_ = 0, smoothMove_ = 0;
  double blinkE_ = 0, blinkAngle_ = 0, quickRem_ = 0, lastSign_ = 1.0;
  bool armed_ = true, repeating_ = false, blinkOn_ = false, blinkApplied_ = false, quickArmed_ = true, prevBtn_ = false;

  void quick(const Input& in, double y, double dt) {
    if (c_.quickTurnEnabled) {
      if (y > -0.5) quickArmed_ = true;
      const bool fire = (quickArmed_ && y <= c_.quickTurnAxisY) || (in.quickTurnButton && !prevBtn_);
      if (fire && quickRem_ == 0) { quickRem_ = 180.0 * lastSign_; quickArmed_ = false; }
    }
    prevBtn_ = in.quickTurnButton;
    if (quickRem_ != 0) {
      const double s = std::min(std::fabs(quickRem_), 180.0 / std::max(1e-3, c_.quickTurnSeconds) * dt);
      const double d = quickRem_ > 0 ? s : -s;
      quickRem_ -= d;
      if (std::fabs(quickRem_) < 1e-9) quickRem_ = 0;
      delta_ += d; smoothMove_ += d;
    }
  }

  void fire(double sign) {
    const double angle = c_.snapAngleDeg * sign;
    lastSign_ = sign;
    switch (c_.mode) {
      case Mode::Snap: case Mode::Ratchet: delta_ += angle; cd_ = c_.snapCooldown; break;
      case Mode::Chase:
        if (std::fabs(pending_ + angle) <= c_.chaseMaxPendingDeg + 1e-9) pending_ += angle;
        break;
      case Mode::Blink:
        if (!blinkOn_) { blinkOn_ = true; blinkApplied_ = false; blinkE_ = 0; blinkAngle_ = angle; cd_ = c_.snapCooldown; }
        break;
      default: break;
    }
  }

  void discrete(double ax, double sign, double dt) {
    if (ax < c_.release) { armed_ = true; repeating_ = false; heldT_ = 0; }
    if (armed_ && ax >= c_.activate && cd_ <= 0 && !blinkOn_) {
      armed_ = false; heldT_ = 0; repeating_ = false;
      fire(sign);
    } else if (c_.mode == Mode::Ratchet && !armed_ && ax >= c_.release) {
      heldT_ += dt;
      const double need = repeating_ ? c_.ratchetRate : c_.ratchetDelay;
      if (heldT_ >= need) { heldT_ = repeating_ ? heldT_ - need : 0.0; repeating_ = true; fire(sign); }
    }
  }

  void chase(double dt) {
    if (pending_ == 0) return;
    const double s = std::min(std::fabs(pending_), c_.chaseSpeedDeg * dt);
    const double d = pending_ > 0 ? s : -s;
    pending_ -= d;
    if (std::fabs(pending_) < 1e-9) pending_ = 0;
    delta_ += d; smoothMove_ += d;
  }

  void blinkStep(double dt) {
    if (!blinkOn_) { blink_ = 0; return; }
    blinkE_ += dt;
    const double T = std::max(1e-3, c_.blinkTime);
    if (!blinkApplied_ && blinkE_ >= T * 0.5) { delta_ += blinkAngle_; blinkApplied_ = true; }
    if (blinkE_ >= T) { blinkOn_ = false; blink_ = 0; return; }
    blink_ = std::clamp(1.0 - std::fabs(2.0 * blinkE_ / T - 1.0), 0.0, 1.0);
  }

  void smooth(double ax, double sign, double dt) {
    double m = 0;
    if (c_.smoothAnalog) m = ax <= c_.deadzone ? 0.0 : std::pow(std::min(1.0, (ax - c_.deadzone) / std::max(1e-6, 1.0 - c_.deadzone)), c_.smoothCurve);
    else m = ax >= c_.smoothDigitalMin ? 1.0 : 0.0;
    if (m > 0) lastSign_ = sign;
    const double target = sign * c_.smoothSpeedDeg * m;
    if (c_.smoothRampTime > 0) {
      const double accel = c_.smoothSpeedDeg / c_.smoothRampTime * dt, diff = target - omega_;
      omega_ += std::fabs(diff) <= accel ? diff : (diff > 0 ? accel : -accel);
    } else omega_ = target;
    const double d = omega_ * dt;
    delta_ += d; smoothMove_ += d;
  }
};

}  // namespace turn
