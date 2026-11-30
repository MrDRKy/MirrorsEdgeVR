// Стик-отклик (22.11): плавный вход без ступеньки на 0.2, ease-in величины, slew цели, доворот с места по alignRate,
// кривая отзывчивости разворота от скорости. M02: при полном стике цель и поведение прежние.
// 26.11: пакет ОТКАЧЕН по HMD-жалобе — умолчания = поведение до 23.11; кривая 22.11 включается параметрами (Curve22()).
#include "harness.hpp"
#include "../core/vr_loco.hpp"
using namespace mevr;
namespace {
const float kPi = 3.14159265f;
LocoIn Fwd() { LocoIn i; i.fx = 0; i.fz = -1; i.stickY = 1; return i; }
float Speed(const Loco& l) { return std::sqrt(l.vx * l.vx + l.vz * l.vz); }
// Значения кривой 22.11 (как было по умолчанию в пакете 23.11): включение через params_live loco.*
void Curve22(LocoParams& p) { p.gateIn = 0.15f; p.gateOut = 0.30f; p.magExpo = 0.5f; p.targetSlew = 9.0f; p.alignRate = 8.0f; p.turnRefLow = 0; p.turnRefTop = 7.2f; }
float SteadySpeed(float mag, bool swing, bool curve = true) {
    Loco l; if (curve) Curve22(l.p); LocoIn i = Fwd(); i.stickY = mag; i.runIntensity = swing ? 1.0f : 0.0f;
    for (int k = 0; k < 72 * 6; ++k) l.step(i);
    return Speed(l);
}
}
// Откат 26.11: умолчания — жёсткий порог 0.2, линейная ходьба, мгновенная цель и курс, спад разворота 19.11 (1−0.3·clamp((v−3)/4)).
TEST(stick_response_defaults_restore_pre_23_11_behavior) {
    const LocoParams d;
    CHECK_NEAR(d.gateIn, 0.2f, 1e-6f); CHECK_NEAR(d.gateOut, 0.2f, 1e-6f);
    CHECK_NEAR(d.magExpo, 0.0f, 1e-6f); CHECK_NEAR(d.targetSlew, 0.0f, 1e-6f); CHECK_NEAR(d.alignRate, 0.0f, 1e-6f);
    CHECK_NEAR(d.sideDamp, 0.0f, 1e-6f); CHECK_NEAR(d.headPush, 0.0f, 1e-6f);
    CHECK(SteadySpeed(0.19f, false, false) < 0.01f);
    CHECK_NEAR(SteadySpeed(0.21f, false, false), 3.0f * 0.21f, 0.05f);   // прежняя ступенька: линейно сразу за 0.2
    CHECK_NEAR(SteadySpeed(0.5f, false, false), 1.5f, 0.05f);           // прежняя линейная ходьба
    Loco r; r.vx = 0; r.vz = -1.0f;
    LocoIn j = Fwd(); j.stickX = 1; j.stickY = 0;
    r.step(j);
    CHECK(std::atan2(r.vx, -r.vz) > 1.2f);                               // alignRate=0: мгновенная подмена курса
    for (float cur : {1.0f, 3.0f, 4.0f, 5.5f, 7.0f, 9.0f}) {             // turnScaleAt = формула 19.11 ровно
        Loco t; const float legacy = t.p.turnScale * (1.0f - 0.3f * std::clamp((cur - 3.0f) / 4.0f, 0.0f, 1.0f));
        CHECK_NEAR(t.turnScaleAt(cur), legacy, 1e-4f);
    }
}
// Гейт smoothstep (включено): ниже gateIn (0.15) цель 0, на подходе к 0.2 нет ступеньки «0 → полная ходьба».
TEST(stick_response_gate_opens_smoothly_without_step_at_point_two) {
    CHECK(SteadySpeed(0.14f, false) < 0.01f);   // гейт закрыт
    CHECK(SteadySpeed(0.19f, false) < 0.20f);   // чуть ниже 0.2: почти ноль
    CHECK(SteadySpeed(0.21f, false) < 0.50f);   // старое: 3.0 м/с сразу за порогом
    CHECK(SteadySpeed(0.5f, false) > SteadySpeed(0.21f, false));   // кривая растёт монотонно
}
// M02-сохранность: полный стик + мах даёт прежнюю цель max(walk, run) без ослабления; отпущенный стик сбрасывает память.
TEST(stick_response_full_stick_keeps_old_run_target_and_resets_memory) {
    for (bool curve : {false, true}) {
        Loco l; if (curve) Curve22(l.p); LocoIn i = Fwd(); i.runIntensity = 1;
        for (int k = 0; k < 72 * 5; ++k) l.step(i);
        const float oldTarget = std::max(l.p.walk, l.p.run * 0.5f * 2.0f);   // stickDot=1, strong=1
        CHECK_NEAR(Speed(l), oldTarget, 0.05f);
        CHECK(l.mem > 5.0f);
        i.runIntensity = 1; i.stickY = 0.1f; l.step(i);                     // mag <= порога: память сброшена
        CHECK_NEAR(l.mem, 0.0f, 1e-6f);
    }
}
// Ease-in величины ходьбы (magExpo=0.5): полстика дают не 1.5, а 1.125 м/с; полный стик — прежние 3.
TEST(stick_response_walk_ease_in_half_stick) {
    CHECK_NEAR(SteadySpeed(0.5f, false), 3.0f * 0.5f * 0.75f, 0.06f);
    CHECK(SteadySpeed(0.5f, false) < 1.4f);     // старое линейное 1.5
    CHECK_NEAR(SteadySpeed(1.0f, false), 3.0f, 0.06f);
}
// Slew цели: разгон «на полный газ» ускоряют на 100 м/с² — скорость следует за целью, и видно её сглаживание 9 м/с².
TEST(stick_response_target_slew_limits_target_jump) {
    Loco l; Curve22(l.p); l.p.accelUp = 100.0f; l.p.memWindow = 0;   // скорость = цель, кроме slew
    LocoIn i = Fwd(); i.runIntensity = 0;
    float prev = Speed(l), maxStep = 0;
    for (int k = 0; k < 72; ++k) { l.step(i); const float sp = Speed(l); maxStep = std::fmax(maxStep, std::fabs(sp - prev)); prev = sp; }
    CHECK(maxStep <= 9.0f / 72.0f + 1e-3f);            // цель не прыгает больше 9 м/с² * dt
}
// При обычном разгоне slew цели не удлиняет прежние ~1.44 с до полного бега.
TEST(stick_response_full_throttle_ramp_keeps_old_time) {
    for (bool curve : {false, true}) {
        Loco l; if (curve) Curve22(l.p); LocoIn i = Fwd(); i.runIntensity = 1;
        int ticks = 0;
        for (; ticks < 72 * 4; ++ticks) { l.step(i); if (Speed(l) >= 7.2f * 0.99f) break; }
        CHECK(ticks >= 80 && ticks <= 144);
    }
}
// Плавный доворот с места: на 1 м/с разворот на 90° за тик ограничен alignRate (8 рад/с ≈ 6.4°), а не мгновенный.
TEST(stick_response_low_speed_heading_is_rate_limited) {
    Loco l; Curve22(l.p); l.vx = 0; l.vz = -1.0f;
    LocoIn i = Fwd(); i.stickX = 1; i.stickY = 0; i.runIntensity = 0;
    l.step(i);
    const float ang = std::atan2(l.vx, -l.vz);          // отклонение от прежнего курса, рад
    CHECK(std::fabs(ang) <= 8.0f / 72.0f + 0.02f);      // тик не больше alignRate*dt
    CHECK(std::fabs(ang) > 0.02f);                      // но и не мгновенные 90°
}
// Кривая поворота от скорости (включено: turnRefLow=0, turnRefTop=7.2): у нуля turnNear, на turnRefTop — turnFar, монотонный спад.
TEST(stick_response_turn_scale_follows_speed_curve) {
    auto rate = [](float cur) {
        Loco l; Curve22(l.p); l.vx = 0; l.vz = -cur;
        l.p.turnMax = 100; l.p.turnFloor = 0; l.p.frictionPull = 0; l.p.alignRate = 0;   // виден чистый ts*угол
        LocoIn i = Fwd(); i.stickX = 1; i.stickY = 0; i.runIntensity = 0;
        const float before = 1.0f / 72.0f;
        l.step(i);
        const float ang = std::atan2(l.vx, -l.vz);      // стик вправо от курса −Z: поворот на 90°, ограничен ts
        return ang / before;
    };
    const float r2 = rate(2.0f), r5 = rate(5.0f), r72 = rate(7.2f);
    CHECK(r2 > r5 && r5 > r72);
    CHECK_NEAR(r72, 3.15f * kPi / 2, 0.08f);                        // на top = turnFar
    CHECK_NEAR(r5, (4.5f + (3.15f - 4.5f) * (5.0f / 7.2f)) * kPi / 2, 0.08f);
    CHECK(r2 < 6.8f);                                               // старое плоское 4.5*π/2 ≈ 7.07
}
