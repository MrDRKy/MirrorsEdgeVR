#pragma once
// Перекладина ME (Swing, D58): висим на хвате, тело — маятник вокруг оси перекладины (docs/research/ME_SWING_2026_10_24.md).
// Две механики на сравнение (переключатель файлом swing.mode):
//  Pendulum — физика: подлёт задаёт размах, раскачка корпусом в такт добавляет энергию, отпускание грипа отдаёт касательную скорость.
//  Throw    — «как в AC»: рывок корпуса/рук вперёд из висения даёт мгновенный запуск вперёд-вверх; раскачки нет.
// Мир: метры, «вдоль» — по направлению размаха (горизонталь), «вверх» — вертикаль. θ=0 — висим строго вниз, θ>0 — вперёд.
#include <algorithm>
#include <cmath>
namespace mevr {
// Перекладина уровня (мир Traversal: x,z горизонталь, y вверх, м). Ось проходит через (px,y,pz) вдоль (dx,dz); n=(nx,nz) — горизонталь поперёк оси (направление размаха).
struct SwingBar {
    bool set = false;
    double px = 0, pz = 0, dx = 1, dz = 0, nx = 0, nz = 1, y = 0, s0 = -1, s1 = 1;
    void Set(double x, double z, double dirX, double dirZ, double sMin, double sMax, double height) {
        const double l = std::hypot(dirX, dirZ); if (!(l > 1e-6)) return;
        px = x; pz = z; dx = dirX / l; dz = dirZ / l; nx = -dz; nz = dx; s0 = sMin; s1 = sMax; y = height; set = true;
    }
    double Along(double x, double z) const { return (x - px) * dx + (z - pz) * dz; }
    double Lat(double x, double z) const { return (x - px) * nx + (z - pz) * nz; }
    // рука (мир) в радиусе r от оси и в пределах длины; тело должно быть ниже перекладины
    bool Grabs(double hx, double hy, double hz, double r) const {
        if (!set) return false; const double s = Along(hx, hz), l = Lat(hx, hz), v = hy - y;
        return s >= s0 - 0.15 && s <= s1 + 0.15 && std::hypot(l, v) <= r;
    }
};
enum class SwingMode { Pendulum, Throw };
struct SwingParams {
    double length = 0.94, hangDrop = 0.31 /* центр тела ниже круга маятника: голова ~0.55 м под перекладиной, руки тянутся вверх */, g = 9.81, damping = 0.10, maxAngle = 1.35,
           pump = 5.0,                 // рад/с² на 1 м/с скорости корпуса в такт
           startAngle = 0.0,           // 0 — начальный угол из скорости подлёта
           approachRef = 5.0,          // м/с подлёта для полного начального размаха (нативно 500 uu/с)
           startMaxAngle = 0.9,        // начальный размах от подлёта, рад
           exitGain = 1.5, exitUp = 0.5, twist = 1.6,   // twist — усиление кручения тела вокруг руки (угловая скорость × длина)
           exitSpeed = 6.0,            // ME ExitVelocityModifier=600 uu/с: касательная скорость вылета = 6·cosθ (не зависит от омеги)
             // множитель касательной скорости при отпускании; добавка вверх при выходе вперёд (м/с)
           throwMin = 1.2, throwGain = 1.3, throwBase = 5.5, throwUp = 4.32, throwCooldown = 0.5, throwArm = 0.2, throwRelease = 0.4,   // throwArm 0.3->0.2 (17.11 HMD): хват с разгоном + отпускание на первом пике должны успеть вооружиться
            releaseArm = 0.45,   // буфер после взмаха: отпускание в течение этого времени после energetic-движения = прыжок (17.11 HMD: 0.18 не хватало на пике маятника)
           launchFwd = 7.5, launchUp = 2.0, dropFwd = 1.0;   // фиксированный вылет с перекладины (м/с): к трубе, не зависит от силы рывка   // рывок засчитывается не раньше throwArm с после хвата (иначе движение рук при хвате сразу бросает)
};
struct SwingIn {
    double dt = 1.0 / 72;
    bool grip = true;             // хотя бы одна рука держит хват
    double bodyVel = 0;           // скорость корпуса вдоль размаха (м/с, + вперёд) — для раскачки; в Throw — скорость рывка
    SwingMode mode = SwingMode::Pendulum;
};
struct SwingOut {
    bool hanging = false, released = false;
    double theta = 0, omega = 0;
    double along = 0, up = 0;     // положение центра тела относительно оси хвата (м): вдоль размаха, вверх (≤0)
    double relAlong = 0, relUp = 0;   // при released: скорость выхода (м/с)
    bool thrown = false;
};
class SwingModel {
public:
    explicit SwingModel(SwingParams p = {}) : p_(p) {}
    // approachAlong — скорость подлёта вдоль размаха (м/с, + к перекладине по направлению размаха)
    void Begin(double approachAlong) {
        hanging_ = true; t_ = 0; thrownCd_ = 0; lungeT_ = 0; peak_ = 0;
        const double k = std::clamp(std::fabs(approachAlong) / p_.approachRef, 0.0, 1.0);
        theta_ = -p_.startMaxAngle * std::max(k, 0.15); omega_ = std::copysign(1.0, approachAlong) > 0 ? 0.0 : 0.0;
        omega_ = k * p_.startMaxAngle * std::sqrt(p_.g / p_.length) * 0.5;   // отдача вперёд на старте
    }
    void End() { hanging_ = false; }
    bool hanging() const { return hanging_; }
    double theta() const { return theta_; }
    SwingOut Step(const SwingIn& in) {
        SwingOut o;
        if (!hanging_ || !(in.dt > 0) || !std::isfinite(in.dt)) return o;
        const double dt = std::min(in.dt, 0.05); t_ += dt; thrownCd_ = std::max(0.0, thrownCd_ - dt);
        if (in.mode == SwingMode::Pendulum) {
            double acc = -p_.g / p_.length * std::sin(theta_) - p_.damping * omega_;
            if (in.bodyVel * omega_ >= 0) acc += p_.pump * in.bodyVel; else acc += 0.25 * p_.pump * in.bodyVel;   // в такт — раскачка, против — слабое торможение
            omega_ += acc * dt; theta_ += omega_ * dt;
            if (std::fabs(theta_) > p_.maxAngle) { theta_ = std::copysign(p_.maxAngle, theta_); if (omega_ * theta_ > 0) omega_ = 0; }
        } else {   // Throw: тело спокойно висит и затухает; рывок вперёд — запуск
            theta_ += (0.0 - theta_) * (1.0 - std::exp(-dt / 0.12)); omega_ = 0.0;   // бросок: тело спокойно висит, без собственного размаха
            lungeT_ = in.bodyVel >= p_.throwMin ? lungeT_ + dt : 0.0;
            peak_ = std::max(in.bodyVel, peak_ * std::exp(-dt / 0.4));   // недавний пик рывка: отпускание грипа вместе с броском руками тоже бросает
            if (in.grip && thrownCd_ <= 0 && t_ >= p_.throwArm && in.bodyVel >= p_.throwMin) {
                o.released = o.thrown = true; hanging_ = false;
                o.relAlong = p_.throwBase + p_.throwGain * in.bodyVel; o.relUp = p_.throwUp;
                thrownCd_ = p_.throwCooldown; Fill(o); return o;
            }
        }
        if (!in.grip && in.mode == SwingMode::Throw && t_ >= 0.15 && peak_ >= p_.throwRelease) {   // отпустили грип в момент рывка — тот же бросок, что и по детекции рывка
            o.released = o.thrown = true; hanging_ = false; o.relAlong = p_.throwBase + p_.throwGain * peak_; o.relUp = p_.throwUp; thrownCd_ = p_.throwCooldown; Fill(o); return o;
        }
        if (!in.grip) {   // отпустили — касательная скорость маятника
            const double vTan = p_.exitSpeed * std::cos(theta_);   // как JumpOff в ME: направление — касательная к дуге вперёд, модуль 6·cosθ
            o.relAlong = vTan * std::cos(theta_); o.relUp = std::max(vTan * std::sin(theta_), 0.0) + p_.exitUp;
            o.released = true; hanging_ = false;
        }
        Fill(o); return o;
    }
private:
    void Fill(SwingOut& o) const {
        o.hanging = hanging_; o.theta = theta_; o.omega = omega_;
        o.along = p_.length * std::sin(theta_); o.up = -p_.length * std::cos(theta_);
    }
    SwingParams p_; bool hanging_ = false; double theta_ = 0, omega_ = 0, t_ = 0, thrownCd_ = 0, lungeT_ = 0, peak_ = 0;
};
}  // namespace mevr
