#include "harness.hpp"
#include "../core/vr_loco.hpp"
using namespace mevr;
namespace {
LocoIn Fwd() { LocoIn i; i.stickY = 1; i.fx = 0; i.fz = -1; return i; }
}
TEST(vr_loco_small_lateral_stick_while_running_keeps_forward_course) {
    for (float direction : {-1.f, 1.f}) {
        Loco loco; loco.p.sideDamp = 1.f;   // 26.11: гашение бока выключено по умолчанию (откат 23.11), тест проверяет включённый режим
        LocoIn in;
        in.stickY = .98f;
        in.runIntensity = 1.f;
        for (int tick = 0; tick < 144; ++tick) loco.step(in);
        in.stickX = .20f * direction;
        for (int tick = 0; tick < 72; ++tick) loco.step(in);
        CHECK(loco.vx * direction > 0);
        CHECK(std::fabs(loco.vx) < .4f);
        CHECK(loco.vz < -6.5f);
    }
}
TEST(vr_loco_walk_stick_accelerates_to_3_mps_along_head) {
    Loco l; LocoIn i = Fwd(); i.runIntensity = 0;
    for (int k = 0; k < 144; ++k) l.step(i);
    CHECK_NEAR(l.vz, -3.0f, 0.05f);
    CHECK_NEAR(l.vx, 0.0f, 0.01f);
}
TEST(vr_loco_run_target_is_arm_swing_times_7) {
    Loco l; LocoIn i = Fwd(); i.runIntensity = 1;
    for (int k = 0; k < 288; ++k) l.step(i);
    CHECK_NEAR(l.vz, -7.2f, 0.1f);
}
TEST(vr_loco_backward_stick_halves_run_target_to_zero_and_walks_back) {
    Loco l; LocoIn i = Fwd(); i.stickY = -1; i.runIntensity = 1;
    for (int k = 0; k < 288; ++k) l.step(i);
    CHECK_NEAR(l.vz, 3.0f, 0.1f);   // ходьба назад 3 м/с, мах не добавляет (stickDot=-1)
}
TEST(vr_loco_no_stick_brakes_to_zero) {
    Loco l; l.vz = -5; LocoIn i = Fwd(); i.stickY = 0;
    for (int k = 0; k < 144; ++k) l.step(i);
    CHECK_NEAR(l.vz, 0.0f, 0.01f);
}
TEST(vr_loco_owned_velocity_untouched) {
    Loco l; l.vz = -4; LocoIn i = Fwd(); i.ownsVelocity = true;
    CHECK(!l.step(i));
    CHECK_NEAR(l.vz, -4.0f, 1e-6f);
}
TEST(vr_loco_air_control_is_weak_and_capped) {
    Loco l; l.vz = -6.9f; LocoIn i = Fwd(); i.grounded = false;
    for (int k = 0; k < 288; ++k) l.step(i);
    CHECK(std::sqrt(l.vx * l.vx + l.vz * l.vz) <= 7.001f);
    Loco m; LocoIn j = Fwd(); j.grounded = false; m.step(j);
    CHECK(std::fabs(m.vz) < 0.02f);   // 1 м/с² * 1/72 с
}
TEST(vr_loco_air_control_preserves_momentum_inherited_from_glide_or_jump) {
    Loco l; l.vz=-14; LocoIn i=Fwd();i.grounded=false;
    l.step(i);
    CHECK_NEAR(std::hypot(l.vx,l.vz),14.0,1e-4); // управление не срезает входную скорость до airMax
    for(int k=0;k<72;++k)l.step(i);
    CHECK(std::hypot(l.vx,l.vz)<=14.001); // но airAccel не разгоняет унаследованный overspeed
    CHECK(std::hypot(l.vx,l.vz)>13.9);
}
TEST(vr_loco_landing_does_not_instantly_reset_inherited_horizontal_speed) {
    Loco l;l.vz=-14;LocoIn i=Fwd();i.grounded=true;
    l.step(i);
    CHECK(std::hypot(l.vx,l.vz)>13.9);
    CHECK(std::hypot(l.vx,l.vz)<=14.001);
}
TEST(vr_loco_head_turn_fast_holds_previous_run_target) {
    Loco l; LocoIn i = Fwd(); i.runIntensity = 1;
    for (int k = 0; k < 72; ++k) l.step(i);
    const float held = l.heldRun;
    i.runIntensity = 0; i.headTurnFast = true;
    for (int k = 0; k < 288; ++k) l.step(i);
    CHECK_NEAR(l.heldRun, held, 1e-6f);
    CHECK_NEAR(l.vz, -7.2f, 0.1f);
}
TEST(vr_loco_velocity_direction_turns_toward_stick_direction) {
    Loco l; l.vz = -5; LocoIn i = Fwd(); i.stickX = 1; i.stickY = 0; i.runIntensity = 1;   // стик вправо
    i.fx = 0; i.fz = -1;
    for (int k = 0; k < 144; ++k) l.step(i);
    CHECK(l.vx > 2.0f);
}
namespace {
// Бег 7 м/с, помеха (воздух/Traversal) n тиков со скоростью 1.6 м/с, затем земля: сколько тиков до 6 м/с (макс. 300).
int TicksToSix(Loco& l, bool owns, int disruptTicks) {
    LocoIn i = Fwd(); i.runIntensity = 1;
    for (int k = 0; k < 288; ++k) l.step(i);
    i.grounded = !owns ? false : true; i.ownsVelocity = owns;
    for (int k = 0; k < disruptTicks; ++k) { l.step(i); l.vx = 0; l.vz = -1.6f; }
    i.grounded = true; i.ownsVelocity = false;
    for (int k = 0; k < 300; ++k) { l.step(i); if (-l.vz >= 6.0f) return k + 1; }
    return 300;
}
}
TEST(vr_loco_speed_memory_regains_run_speed_fast_after_disruption) {
    Loco a; a.p.memWindow = 0; const int slow = TicksToSix(a, false, 40);
    Loco b; const int fast = TicksToSix(b, false, 40);
    CHECK(slow > 55);                // без памяти: (6-1.6)/5 ≈ 0.9 с
    CHECK(fast < 35 && fast + 20 < slow);   // с памятью: (6-1.6)/12 ≈ 0.37 с
    Loco c; const int own = TicksToSix(c, true, 40);   // помеха = Traversal ведёт тело (воллклаймб/хват)
    CHECK(own < 35);
}
TEST(vr_loco_speed_memory_is_forgotten_after_stop_walk_or_long_air) {
    LocoIn i = Fwd(); i.runIntensity = 1;
    Loco s; for (int k = 0; k < 288; ++k) s.step(i);
    i.stickY = 0; for (int k = 0; k < 10; ++k) s.step(i);   // намеренная остановка
    CHECK(s.mem == 0.0f);
    Loco w; i.stickY = 1; for (int k = 0; k < 288; ++k) w.step(i);
    i.grounded = false; for (int k = 0; k < 10; ++k) { w.step(i); w.vx = 0; w.vz = -1.6f; }
    i.grounded = true; i.runIntensity = 0; for (int k = 0; k < 144; ++k) { w.step(i); w.vx = 0; w.vz = -1.6f; }   // 2 с шагом: окно 1.5 с вышло
    CHECK(w.mem == 0.0f);
    Loco a; i.runIntensity = 1; for (int k = 0; k < 288; ++k) a.step(i);
    i.grounded = false; for (int k = 0; k < 72 * 4; ++k) { a.step(i); a.vx = 0; a.vz = -1.6f; }   // 4 с в воздухе: дольше memAirMax
    CHECK(a.mem == 0.0f);
}
TEST(vr_loco_speed_memory_never_exceeds_target_and_needs_full_stick) {
    Loco l; LocoIn i = Fwd(); i.runIntensity = 1;
    for (int k = 0; k < 288; ++k) l.step(i);
    i.grounded = false; for (int k = 0; k < 20; ++k) { l.step(i); l.vx = 0; l.vz = -1.6f; }
    i.grounded = true; i.stickY = 0.5f; i.runIntensity = 0;   // полстика, без маха: цель ходьбы 1.5 м/с — память не ускоряет
    for (int k = 0; k < 144; ++k) l.step(i);
    CHECK(-l.vz < 4.0f);
    CHECK(!l.boosting);
}
TEST(vr_loco_strong_swing_adds_small_bonus_only_when_enabled) {
    auto run=[](float strong,float over){
        mevr::Loco l;l.p.strongSwing=strong;mevr::LocoIn in;in.dt=1.0f/72;in.fx=0;in.fz=-1;in.stickY=1;in.runIntensity=1;in.runOver=over;
        for(int i=0;i<72*8;++i)l.step(in);return std::hypot(l.vx,l.vz);};
    CHECK_NEAR(run(0,1),run(0,0),0.01f);                         // выкл: мах сильнее полного ничего не даёт
    CHECK_NEAR(run(1,0),7.2f,0.05f);                            // вкл, но обычный мах: как раньше
    const float half=run(1,0.5f),full=run(1,1.0f);
    CHECK(half>7.2f+0.1f);CHECK(full>half);CHECK(full<7.2f*1.11f);   // добавка растёт, но с убывающей отдачей и не выше 1+gain
}

// ---- Отзывчивость разворота (запрос 19.11): на полном бегу разворот на 90° быстрее, без рывка курса за кадр.
TEST(vr_loco_full_run_90_turn_completes_under_08s_and_not_jerky) {
    Loco l; LocoIn i = Fwd(); i.runIntensity = 1;
    for (int k = 0; k < 288; ++k) l.step(i);              // полный бег 7.2 м/с вдоль -Z
    CHECK_NEAR(l.vz, -7.2f, 0.1f);
    i.stickY = 0; i.stickX = 1;                           // стик вправо: цель +X
    double t = 0; double turn90 = -1; double maxTurnPerTick = 0;
    float pvx = l.vx, pvz = l.vz;
    for (int k = 0; k < 72 * 3; ++k) {
        l.step(i); t += 1.0 / 72;
        const float sp = std::hypot(l.vx, l.vz), spP = std::hypot(pvx, pvz);
        if (sp > 1e-3f && spP > 1e-3f) maxTurnPerTick = std::fmax(maxTurnPerTick, std::acos(std::clamp((l.vx * pvx + l.vz * pvz) / (sp * spP), -1.0f, 1.0f)));
        const float cosA = sp > 1e-6f ? (l.vx * 1.0f + l.vz * 0.0f) / sp : -1;   // косинус к цели +X
        if (turn90 < 0 && cosA > std::cos(10.0f * 3.14159265f / 180.0f)) turn90 = t;
        pvx = l.vx; pvz = l.vz;
    }
    CHECK(turn90 >= 0 && turn90 <= 0.8f);                 // крупный разворот не медленнее прежнего
    CHECK(maxTurnPerTick < 6.0f * 3.14159265f / 180.0f);  // без «дёрганости»: поворот за тик ограничен
}
// Малые коррекции курса (стик ~20°, фактическая цель ~11° из-за кривой стика) на полном бегу —
// главный источник «инертности»: заметная часть коррекции проходит быстро.
TEST(vr_loco_full_run_small_heading_correction_is_prompt) {
    Loco l; LocoIn i = Fwd(); i.runIntensity = 1;
    for (int k = 0; k < 288; ++k) l.step(i);              // полный бег 7.2 м/с вдоль -Z
    i.stickY = 1; i.stickX = 0.364f;                      // стик ~20° вправо
    double t = 0; double corr = -1;
    for (int k = 0; k < 72 * 2; ++k) {
        l.step(i); t += 1.0 / 72;
        const float sp = std::hypot(l.vx, l.vz);
        if (sp > 1e-3f && l.vx / sp > 0.14f) { corr = t; break; }   // курс довернут на ~8° к цели
    }
    CHECK(corr >= 0 && corr <= 0.2f);                     // было ~0.35+ с при дефолтах 15.10
}
