#include "harness.hpp"
#include "../core/glass_break.hpp"

// «Сфера удара вокруг origin» (docs/specs/ME_GLASS_CONTACT_BREAK_2026_11_21.md, 22.11-вечер):
// контакт = кисть в сфере панели (d3<=contactR); punch = вход извне + замах, направленный
// В панель (txy) + ext «кисть вытянута к панели» (режет бег вдоль стены с размахом);
// ram = тело к панели (память) при статичной кисти + ext. Стоя 2 удара, в движении 1, рам сразу.

namespace {

struct Panes {
    mevr::GlassPaneIn arr[2];
    Panes() {
        arr[0].id = 0xA1; arr[0].p[0] = 200; arr[0].p[1] = 0;   arr[0].p[2] = 100;
        arr[1].id = 0xA2; arr[1].p[0] = 200; arr[1].p[1] = 512; arr[1].p[2] = 100;
    }
};

mevr::GlassTickIn In(const mevr::GlassPaneIn* panes, int count) {
    mevr::GlassTickIn in{panes, count};
    in.dt = 1.0 / 72.0;
    in.pawn[0] = 0; in.pawn[1] = 0; in.pawn[2] = 100;
    in.handOk[0] = true; in.handOk[1] = false;
    in.hand[0][0] = 60; in.hand[0][1] = 0; in.hand[0][2] = 100;   // вне сферы (d3=140)
    return in;
}

// Один тик: кисть руки 0 движется со скоростью тело+rel (см/с), затем Step.
mevr::GlassEventOut Swing(mevr::GlassBreak& s, mevr::GlassTickIn& in, double rx, double ry = 0, double rz = 0) {
    const double v[3] = {in.bodyVel[0] + rx, in.bodyVel[1] + ry, in.bodyVel[2] + rz};
    for (int k = 0; k < 3; ++k) in.hand[0][k] += v[k] * in.dt;
    return s.Step(in);
}

// Замах из вне-сферы в панель 0xA1 (+X, к origin): тики до ПЕРВОГО события или 12 тиков.
mevr::GlassEventOut PunchIn(mevr::GlassBreak& s, mevr::GlassTickIn& in, double sp) {
    mevr::GlassEventOut o;
    for (int i = 0; i < 12; ++i) {
        o = Swing(s, in, sp);
        if (o.type != mevr::GlassEv::None) return o;
    }
    return o;   // событий не было: последний тик несёт диагностику отказа
}

// Кисть из сферы наружу (прыжок гасится телепорт-гардом и помечает «вне сфер»).
void LeaveSphere(mevr::GlassBreak& s, mevr::GlassTickIn& in) {
    in.hand[0][0] = 60; in.hand[0][1] = 0; in.hand[0][2] = 100;
    s.Step(in); s.Step(in);
}

void Idle(mevr::GlassBreak& s, mevr::GlassTickIn& in, int ticks) {
    for (int i = 0; i < ticks; ++i) s.Step(in);
}

} // namespace

TEST(punch_entering_sphere_from_outside_breaks_policy) {
    Panes pn; auto in = In(pn.arr, 2);
    mevr::GlassBreak s; s.Step(in);                 // priming вне сферы
    const auto o = PunchIn(s, in, 600);             // замах в панель
    CHECK(o.type == mevr::GlassEv::Punch);
    CHECK(o.pane == 0xA1);
    CHECK(o.hand == 0);
    CHECK(o.hits == 1);
    CHECK(o.firstHold && !o.breakNow);              // стоя — держит первый удар
    CHECK(o.contactDist > 0 && o.contactDist <= in.par.contactR);
}

TEST(punch_with_moving_body_breaks_first_hit) {
    Panes pn; auto in = In(pn.arr, 2);
    in.bodyVel[0] = 400;
    mevr::GlassBreak s; s.Step(in);
    const auto o = PunchIn(s, in, 600);
    CHECK(o.type == mevr::GlassEv::Punch);
    CHECK(o.breakNow);                              // в движении — с одного удара
    CHECK(!o.firstHold);
}

TEST(standing_second_punch_breaks) {
    Panes pn; auto in = In(pn.arr, 2);
    mevr::GlassBreak s; s.Step(in);
    auto o = PunchIn(s, in, 600);
    CHECK(o.firstHold && o.hits == 1);
    LeaveSphere(s, in);
    Idle(s, in, 30);                                 // > cooldown
    o = PunchIn(s, in, 600);
    CHECK(o.type == mevr::GlassEv::Punch);
    CHECK(o.breakNow && o.hits == 2 && !o.firstHold);
}

TEST(far_swing_inside_sphere_still_requires_entry) {
    Panes pn; auto in = In(pn.arr, 2);
    in.hand[0][0] = 100;                             // стартуем ВНУТРИ сферы (d3=100)
    mevr::GlassBreak s; s.Step(in);
    const auto o = Swing(s, in, 600);                // быстрый замах, но входа извне не было
    CHECK(o.type == mevr::GlassEv::None);
    CHECK(!o.breakNow && !o.firstHold);
    CHECK(o.deny == 4);                              // notEntered
    LeaveSphere(s, in);                              // вышли — «вход извне» снова возможен
    const auto o2 = PunchIn(s, in, 600);
    CHECK(o2.type == mevr::GlassEv::Punch);
}

TEST(short_punches_inside_sphere_break_on_second_standing_hit) {
    Panes pn; auto in = In(pn.arr, 2);
    in.pawn[0] = 155;
    in.hand[0][0] = 187.5;
    in.hand[0][2] = 71;
    mevr::GlassBreak s; Idle(s, in, 25);
    auto o = Swing(s, in, 395);  // d3 ≈ 30, dxy кисти ≈ 7, тела = 45: отказ в логе 37.437
    CHECK(o.type == mevr::GlassEv::Punch && o.pane == pn.arr[0].id);
    CHECK(o.firstHold && o.hits == 1 && !o.breakNow);
    Swing(s, in, -395);
    Idle(s, in, 32);
    o = Swing(s, in, 395);
    CHECK(o.type == mevr::GlassEv::Punch && o.pane == pn.arr[0].id);
    CHECK(o.breakNow && o.hits == 2 && !o.firstHold);
}

TEST(short_punch_while_moving_breaks_the_panel_in_reach) {
    Panes pn; auto in = In(pn.arr, 2);
    in.pawn[0] = 155;
    in.hand[0][0] = 187.5;
    in.hand[0][2] = 71;
    mevr::GlassBreak s; Idle(s, in, 25);
    in.bodyVel[1] = -240;
    const auto o = Swing(s, in, 395);
    CHECK(o.type == mevr::GlassEv::Punch && o.pane == pn.arr[0].id);
    CHECK(o.breakNow && o.hits == 1);
}

TEST(short_punch_does_not_count_twice_across_panels_or_tracking_gap) {
    Panes pn; auto in = In(pn.arr, 2);
    pn.arr[1].p[0] = 230;
    pn.arr[1].p[1] = 0;
    in.pawn[0] = 145;
    in.hand[0][0] = 182;
    mevr::GlassBreak s; Idle(s, in, 25);
    const auto first = Swing(s, in, 395);
    CHECK(first.type == mevr::GlassEv::Punch && first.pane == pn.arr[0].id);
    in.handOk[0] = false;
    CHECK(Swing(s, in, 395).type == mevr::GlassEv::None);
    in.handOk[0] = true;
    for (int i = 0; i < 6; ++i) CHECK(Swing(s, in, 395).type == mevr::GlassEv::None);
    in.hand[0][0] = 219;
    Idle(s, in, 6);
    const auto second = Swing(s, in, 395);
    CHECK(second.type == mevr::GlassEv::Punch && second.pane == pn.arr[1].id);
    CHECK(second.firstHold && second.hits == 1);
}

TEST(close_parallel_run_swing_and_tracking_jitter_do_not_punch) {
    Panes pn; auto in = In(pn.arr, 2);
    in.pawn[0] = 155;
    in.hand[0][0] = 155;
    in.hand[0][1] = -28;
    mevr::GlassBreak s; Idle(s, in, 25);
    in.bodyVel[1] = 280;
    for (int i = 0; i < 6; ++i) {
        in.pawn[1] += in.bodyVel[1] * in.dt;
        CHECK(Swing(s, in, 0, 330).type == mevr::GlassEv::None);
    }

    in.bodyVel[1] = 0;
    in.hand[0][0] = 188;
    in.hand[0][1] = 0;
    Idle(s, in, 5);
    for (int i = 0; i < 12; ++i)
        CHECK(Swing(s, in, i % 2 == 0 ? 50 : -50).type == mevr::GlassEv::None);
}

TEST(run_past_with_directed_swing_denied_by_ext) {
    Panes pn; auto in = In(pn.arr, 2);
    in.pawn[0] = 140; in.pawn[1] = 0; in.pawn[2] = 100;   // тело в 60 см от стены
    in.hand[0][0] = 140; in.hand[0][1] = 150;             // кисть у тела, вне сферы
    mevr::GlassBreak s; s.Step(in);
    mevr::GlassEventOut o;
    for (int i = 0; i < 10; ++i) o = Swing(s, in, 149, -373);   // замах В origin (s=400, txy=400)
    CHECK(o.type == mevr::GlassEv::None);            // но кисть не вытянута — не событие
    CHECK(o.deny == 3);                              // ext
}

TEST(along_wall_swing_near_glass_denied) {
    Panes pn; auto in = In(pn.arr, 2);
    in.pawn[0] = 140;                                // тело у самой стены
    in.hand[0][0] = 140; in.hand[0][1] = -130;       // кисть у тела, вне сферы
    mevr::GlassBreak s; s.Step(in);
    mevr::GlassEventOut o;
    for (int i = 0; i < 12; ++i) o = Swing(s, in, 0, 600);   // мах вдоль стекла
    CHECK(o.type == mevr::GlassEv::None);
    CHECK(o.deny == 3);                              // ext
}

TEST(standing_punch_near_glass_ext_near_exception) {
    Panes pn; auto in = In(pn.arr, 2);
    in.pawn[0] = 145;                                // тело у самого стекла (dxyB<60)
    mevr::GlassBreak s; s.Step(in);
    const auto o = PunchIn(s, in, 600);              // бьём из контакта — ext не нужен
    CHECK(o.type == mevr::GlassEv::Punch);
    CHECK(o.pane == 0xA1);
}

TEST(ram_with_static_extended_hand_breaks_instantly) {
    Panes pn; auto in = In(pn.arr, 2);
    in.bodyVel[0] = 500;                              // врезание на бегу
    in.hand[0][0] = 140;                             // кисть вытянута вперёд (в сфере, d3=60)
    mevr::GlassBreak s; s.Step(in);
    const auto o = Swing(s, in, 0);                  // кисть едет с телом = статична
    CHECK(o.type == mevr::GlassEv::Ram);
    CHECK(o.breakNow);
    CHECK(o.pane == 0xA1);
}

TEST(ram_uses_memory_when_body_decelerates_at_wall) {
    Panes pn; auto in = In(pn.arr, 2);
    in.hand[0][0] = 40;                              // вне сферы
    in.bodyVel[0] = 500;                              // разбег: память рама пишет пик
    mevr::GlassBreak s; s.Step(in);
    in.bodyVel[0] = 100;                              // тело уже затормозило о стену
    for (int i = 0; i < 6; ++i) { in.hand[0][0] += 15.0; s.Step(in); }   // кисть дошла (~0.08 с)
    const auto o = Swing(s, in, 0);
    CHECK(o.type == mevr::GlassEv::Ram);
    CHECK(o.breakNow);
}

TEST(ram_denied_when_hand_near_body) {
    Panes pn; auto in = In(pn.arr, 2);
    in.pawn[0] = 140;                                 // тело в 60 см от стекла
    in.hand[0][0] = 140; in.hand[0][1] = -130;       // кисть у тела, вне сферы
    in.bodyVel[0] = 500;                              // летит в панель
    mevr::GlassBreak s; s.Step(in);
    for (int i = 0; i < 3; ++i) { in.hand[0][1] += 20.0; s.Step(in); }   // кисть скользнула в сферу
    const auto o = Swing(s, in, 0);                  // статична, тело к панели 500
    CHECK(o.type == mevr::GlassEv::None);            // пробег с рукой у стекла — не рам
    CHECK(o.deny == 3);                              // ext
}

TEST(slow_swing_not_a_punch) {
    Panes pn; auto in = In(pn.arr, 2);
    mevr::GlassBreak s; s.Step(in);
    const auto o = PunchIn(s, in, 200);              // вошли в сферу, но медленно
    CHECK(o.type == mevr::GlassEv::None);
    CHECK(o.deny == 1);                               // slow
}

TEST(origin_above_punch_zone_still_in_sphere) {
    mevr::GlassPaneIn pn[1]; pn[0].id = 0xC1; pn[0].p[0] = 200; pn[0].p[1] = 0; pn[0].p[2] = 190;
    auto in = In(pn, 1);      // origin на 90 см выше кисти (стена 21.11)
    mevr::GlassBreak s; s.Step(in);
    const auto o = PunchIn(s, in, 600);
    CHECK(o.type == mevr::GlassEv::Punch);
    CHECK(o.pane == 0xC1);
    CHECK(o.firstHold);
}

TEST(ram_bypasses_punch_cooldown) {
    Panes pn; auto in = In(pn.arr, 2);
    mevr::GlassBreak s; s.Step(in);
    auto o = PunchIn(s, in, 600);
    CHECK(o.firstHold);
    in.bodyVel[0] = 500;                              // тут же врезались вытянутой рукой
    in.hand[0][0] = 140;
    s.Step(in);
    o = Swing(s, in, 0);
    CHECK(o.type == mevr::GlassEv::Ram);
    CHECK(o.breakNow);
}

TEST(cooldown_guards_one_swing_counted_once) {
    Panes pn; auto in = In(pn.arr, 2);
    mevr::GlassBreak s; s.Step(in);
    const auto ev = PunchIn(s, in, 600);              // один длинный замах — первое событие
    CHECK(ev.firstHold && ev.hits == 1);
    mevr::GlassEventOut o;
    for (int i = 0; i < 12; ++i) o = Swing(s, in, 600);   // тот же замах дальше по сфере
    CHECK(o.type == mevr::GlassEv::None);            // кулдаун: один замах = один удар
    CHECK(o.deny == 5);
    LeaveSphere(s, in);
    Idle(s, in, 30);
    const auto ev2 = PunchIn(s, in, 600);
    CHECK(ev2.breakNow && ev2.hits == 2);
}

TEST(counter_resets_after_gap_outside_sphere) {
    Panes pn; auto in = In(pn.arr, 2);
    mevr::GlassBreak s; s.Step(in);
    auto o = PunchIn(s, in, 600);
    CHECK(o.firstHold && o.hits == 1);
    in.hand[0][0] = 40;                              // прочь от стекла
    Idle(s, in, 160);                                 // ~2.2 с > holdReset
    LeaveSphere(s, in);
    o = PunchIn(s, in, 600);
    CHECK(o.firstHold);                              // счётчик сброшен: снова «1-й удар»
    CHECK(o.hits == 1 && !o.breakNow);
}

TEST(hand_teleport_does_not_fire) {
    Panes pn; auto in = In(pn.arr, 2);
    mevr::GlassBreak s; s.Step(in);
    in.hand[0][0] = 180;                              // скачок 120 см за тик — глитч трекинга
    const auto o = Swing(s, in, 0);
    CHECK(o.type == mevr::GlassEv::None);
    CHECK(!o.breakNow && !o.firstHold);
    LeaveSphere(s, in);
    const auto o2 = PunchIn(s, in, 600);             // после глитча обычный замах работает
    CHECK(o2.type == mevr::GlassEv::Punch && o2.firstHold);
}

TEST(two_hand_push_is_not_a_glass_event) {
    Panes pn; auto in = In(pn.arr, 2);
    in.handOk[1] = true;
    in.hand[1][0] = 64; in.hand[1][1] = -6; in.hand[1][2] = 96;
    mevr::GlassBreak s; s.Step(in);
    mevr::GlassEventOut o;
    for (int i = 0; i < 12; ++i) {                    // обе кисти входят в сферу, толкают 100 см/с
        const double v0[3] = {in.bodyVel[0] + 100, in.bodyVel[1], in.bodyVel[2]};
        for (int k = 0; k < 3; ++k) { in.hand[0][k] += v0[k] * in.dt; in.hand[1][k] += v0[k] * in.dt; }
        o = s.Step(in);
    }
    CHECK(o.type == mevr::GlassEv::None);
}

TEST(no_event_without_history_or_panes) {
    Panes pn;
    { auto in = In(pn.arr, 2);
      mevr::GlassBreak s;                             // нет истории кисти: первый тик только priming
      CHECK(Swing(s, in, 600).type == mevr::GlassEv::None); }
    { auto in = In(nullptr, 0);
      mevr::GlassBreak s; s.Step(in);
      CHECK(Swing(s, in, 600).type == mevr::GlassEv::None); }
}

TEST(parse_glass_ini_applies_known_keys) {
    mevr::GlassBreakParams p;
    const int n = mevr::ParseGlassIni(
        "contactR=140\npunch=300\ntxyMin=100\ntxyFrac=0.6\nextFrac=0.5\nextNear=70\nenteredWin=0.3\n"
        "ram=400\nramHold=0.4\nhandStill=90\nwalk=200\ncooldown=0.5\nholdReset=3\nteleport=1200\n"
        "мусор\n\ncontactR=0\npunch=-5\nнеизвестный=7\n", p);
    CHECK(n == 14);
    CHECK(p.contactR == 140 && p.punch == 300);
    CHECK(p.txyMin == 100 && p.txyFrac == 0.6);
    CHECK(p.extFrac == 0.5 && p.extNear == 70 && p.enteredWin == 0.3);
    CHECK(p.ram == 400 && p.ramHold == 0.4 && p.handStill == 90);
    CHECK(p.walk == 200 && p.cooldown == 0.5 && p.holdReset == 3 && p.teleport == 1200);
    mevr::GlassBreakParams d;
    mevr::GlassBreakParams keep = d;
    CHECK(mevr::ParseGlassIni("", d) == 0);
    CHECK(d.contactR == keep.contactR && d.punch == keep.punch);
}

TEST(swept_punch_catches_panel_after_hand_passes_origin) {
    Panes pn; auto in = In(pn.arr, 2);
    in.pawn[0] = 155;
    in.hand[0][0] = 198;
    in.hand[0][2] = 71;
    mevr::GlassBreak s; Idle(s, in, 25);
    in.airborne = true;
    const auto hit = Swing(s, in, 205);
    CHECK(hit.type == mevr::GlassEv::Punch && hit.breakNow);
}

TEST(surface_sweep_distinguishes_corner_and_neighbor) {
    const mevr::GlassSurface panels[] = {
        {1, {-1540,-7104,4560}, {5,65,177}},
        {2, {-1540,-6976,4560}, {5,65,177}},
    };
    const double extent[] = {0,0,0};
    const double start[] = {-1560,-7049,4720}, end[] = {-1520,-7049,4720};
    const auto hit = mevr::SweepGlassSurface(panels, 2, start, end, extent);
    CHECK(hit.pane == 1 && hit.axis == 0);
    CHECK_NEAR(hit.point[0], -1540, 0.001);
    const double startNext[] = {-1560,-6976,4560}, endNext[] = {-1520,-6976,4560};
    CHECK(mevr::SweepGlassSurface(panels, 2, startNext, endNext, extent).pane == 2);
    const double aboveA[] = {-1560,-7104,4750}, aboveB[] = {-1520,-7104,4750};
    CHECK(mevr::SweepGlassSurface(panels, 2, aboveA, aboveB, extent).pane == 0);
}

TEST(surface_sweep_torso_hits_before_center_reaches_glass) {
    const mevr::GlassSurface panel{1, {-1540,-7104,4560}, {5,65,177}};
    const double torso[] = {22,22,18};
    const double start[] = {-1570,-7175,4510}, end[] = {-1558,-7175,4510};
    CHECK(mevr::SweepGlassSurface(&panel, 1, start, end, torso).pane == 1);
    const double parallel[] = {-1570,-7090,4510};
    CHECK(mevr::SweepGlassSurface(&panel, 1, start, parallel, torso).pane == 0);
}

TEST(glass_floor_is_not_a_breakable_wall_surface) {
    const mevr::GlassSurface floor{7, {0, 0, 0}, {100, 100, 2}};
    const double from[] = {0, 0, 45}, to[] = {0, 0, -25}, extent[] = {20, 20, 15};
    CHECK(mevr::SweepGlassSurface(&floor, 1, from, to, extent).pane == 0);
}
TEST(glass_native_hit_uses_the_wall_normal_from_either_side) {
    const double diagonal = std::sqrt(.5);
    const double point[] = {17, -4, 33}, outward[] = {diagonal, diagonal, 0};
    const double inwardSpeed[] = {-400, -400, 0}, tangent[] = {400, -400, 0};
    const auto hit = mevr::GlassWallTraceContact(8, point, outward, inwardSpeed, 350);
    CHECK(hit.pane == 8);
    CHECK_NEAR(hit.point[2], 33, .0001);
    CHECK_NEAR(hit.inward[0], -diagonal, .0001);
    CHECK_NEAR(hit.inward[1], -diagonal, .0001);
    CHECK(mevr::GlassWallTraceContact(8, point, outward, tangent, 350).pane == 0);
    const double reverse[] = {-diagonal, -diagonal, 0}, reverseSpeed[] = {400, 400, 0};
    CHECK(mevr::GlassWallTraceContact(8, point, reverse, reverseSpeed, 350).pane == 8);
    const double floor[] = {0, 0, 1}, fall[] = {0, 0, -600};
    CHECK(mevr::GlassWallTraceContact(8, point, floor, fall, 350).pane == 0);
    CHECK(mevr::GlassWallTraceContact(0, point, outward, inwardSpeed, 350).pane == 0);
}

// Контракт порядка (T-16F6A5F3, 24.11): контакт торса с ЗАРЕГИСТРИРОВАННОЙ разбиваемой
// панелью решается ДО единственного шага ядра движения; после штатного повреждения
// коллизия объёма тела перепроверяется трассой. Если нативная коллизия сохраняется —
// скорость не восстанавливаем произвольно, позицию не пишем, стену не игнорируем
// (WallStands: блокер остаётся нативным). PathOpen — панель открыта, тело идёт нативно.
TEST(torso_recheck_after_damage_decides_by_trace_and_leaves_native_wall) {
    // контакт до шага не подтверждён — кандидат не при чём, ничего не делаем
    CHECK(mevr::GlassTorsoVerdictAfterDamage({false, false, false}) == mevr::GlassTorsoVerdict::NotBlocked);
    CHECK(mevr::GlassTorsoVerdictAfterDamage({false, true, true}) == mevr::GlassTorsoVerdict::NotBlocked);
    // панель скрыта штатным уроном, трасса объёма свободна — путь открыт, ничего не пишем
    CHECK(mevr::GlassTorsoVerdictAfterDamage({true, false, true}) == mevr::GlassTorsoVerdict::PathOpen);
    // штатная коллизия сохраняется — стена остаётся, скорость/позицию не трогаем
    CHECK(mevr::GlassTorsoVerdictAfterDamage({true, true, true}) == mevr::GlassTorsoVerdict::WallStands);
    // трасса свободна, но панель НЕ скрыта штатным уроном — открытие не подтверждено
    // (нативное состояние коллизии не разрешено): консервативно стена остаётся
    CHECK(mevr::GlassTorsoVerdictAfterDamage({true, true, false}) == mevr::GlassTorsoVerdict::WallStands);
    CHECK(mevr::GlassTorsoVerdictAfterDamage({true, false, false}) == mevr::GlassTorsoVerdict::WallStands);
}

TEST(torso_ram_before_core_step_breaks_immediately_without_hand) {
    // рам торса (hand=-1) — событие немедленного разбития: только зарегистрированная
    // панель, без ручного счётчика «стоя 2» (он для кистей)
    mevr::GlassBreak glass;
    mevr::GlassSurfaceHit contact;
    contact.pane = 0xB7;
    const auto ev = glass.RegisterSurface(contact, -1, false, 4.0);
    CHECK(ev.type == mevr::GlassEv::Ram && ev.breakNow && ev.pane == 0xB7);
    // повторный контакт той же панели на следующем тике не даёт вторую поломку:
    // торс-флаг (torsoSpent_) держится, пока тело не замедлилось ниже walk —
    // урон не дублируется, даже если нативная коллизия панели сохраняется
    CHECK(glass.RegisterSurface(contact, -1, false, 4.016).type == mevr::GlassEv::None);
    // тело замедлилось ниже walk — флаг снят, новый заход на рам снова бьёт
    glass.ObserveTorsoSpeed(100);
    CHECK(glass.RegisterSurface(contact, -1, false, 5.0).breakNow);
}

TEST(surface_hits_count_per_actor_and_torso_needs_no_hand) {
    // 26.11 (требование пользователя «пусть лучше ломается»): первый удар рукой стоя
    // разбивает сразу; прежний «стоя 2 удара» доступен только через holdHits=2.
    mevr::GlassBreak glass;
    mevr::GlassSurfaceHit first, second;
    first.pane = 1; second.pane = 2;
    const auto punch = glass.RegisterSurface(first, 0, false, 1.0);
    CHECK(punch.breakNow && !punch.firstHold);
    CHECK(glass.RegisterSurface(first, 0, false, 1.1).type == mevr::GlassEv::None);   // кулдаун взмаха
    const auto ram = glass.RegisterSurface(second, -1, false, 1.6);
    CHECK(ram.type == mevr::GlassEv::Ram && ram.breakNow && ram.hand == -1);
    CHECK(glass.RegisterSurface(second, -1, false, 1.62).type == mevr::GlassEv::None);   // та же панель — без дубля
    glass.ObserveTorsoSpeed(50);
    CHECK(glass.RegisterSurface(second, -1, false, 2.0).breakNow);
}

TEST(hold_hits_two_restores_standing_double_punch) {
    mevr::GlassBreak glass;
    mevr::GlassBreakParams p; p.holdHits = 2;
    glass.SetParams(p);
    mevr::GlassSurfaceHit c; c.pane = 7;
    CHECK(glass.RegisterSurface(c, 0, false, 1.0).firstHold);
    CHECK(glass.RegisterSurface(c, 0, false, 1.5).breakNow);
}

TEST(torso_ram_second_pane_while_still_running_breaks) {
    // hmd 26.11 «а сейчас я остановился»: торс-флаг был общим — после первой панели
    // вторая на том же забеге (скорость не падала ниже walk) не разбивалась и стопала.
    mevr::GlassBreak glass;
    mevr::GlassSurfaceHit a, b; a.pane = 0x10; b.pane = 0x20;
    CHECK(glass.RegisterSurface(a, -1, false, 1.0).breakNow);
    CHECK(glass.RegisterSurface(b, -1, false, 1.02).breakNow);
    CHECK(glass.RegisterSurface(a, -1, false, 1.04).type == mevr::GlassEv::None);
}

namespace {
mevr::GlassSurface ThinPaneX() {   // плоскость x=200, ширина по y ±64, высота z 100±150
    mevr::GlassSurface s; s.id = 0xC1;
    s.center[0] = 200; s.center[1] = 0; s.center[2] = 100;
    s.half[0] = 2; s.half[1] = 64; s.half[2] = 150;
    return s;
}
}

TEST(body_contact_ahead_of_running_body_breaks_before_touch) {
    const auto pane = ThinPaneX();
    const double c[3] = {120, 0, 100}, v[3] = {500, 0, 0};
    const auto hit = mevr::GlassBodyContact(&pane, 1, c, 35, 90, v, 150, 0.12, 15);
    CHECK(hit.pane == 0xC1);
    CHECK(hit.axis == 0 && hit.inward[0] == 1 && hit.point[0] == 200);
}

TEST(body_contact_pressing_slowly_against_glass_still_breaks) {
    const auto pane = ThinPaneX();
    const double c[3] = {160, 10, 100}, v[3] = {160, 0, 0};   // зазор 3 см, нажим 1.6 м/с
    CHECK(mevr::GlassBodyContact(&pane, 1, c, 35, 90, v, 150, 0.12, 15).pane == 0xC1);
    const double back[3] = {245, 0, 100}, vb[3] = {-300, 0, 0};   // с обратной стороны — тоже
    const auto h = mevr::GlassBodyContact(&pane, 1, back, 35, 90, vb, 150, 0.12, 15);
    CHECK(h.pane == 0xC1 && h.inward[0] == -1);
}

TEST(body_contact_denials) {
    const auto pane = ThinPaneX();
    const double c[3] = {120, 0, 100};
    const double slow[3] = {100, 0, 0}, along[3] = {0, 500, 0}, away[3] = {-500, 0, 0};
    CHECK(!mevr::GlassBodyContact(&pane, 1, c, 35, 90, slow, 150, 0.12, 15).pane);
    CHECK(!mevr::GlassBodyContact(&pane, 1, c, 35, 90, along, 150, 0.12, 15).pane);
    CHECK(!mevr::GlassBodyContact(&pane, 1, c, 35, 90, away, 150, 0.12, 15).pane);
    const double run[3] = {500, 0, 0};
    const double above[3] = {120, 0, 400};        // тело над панелью (низ 310 > верх 250)
    const double aside[3] = {120, 200, 100};      // мимо края панели
    const double far[3] = {-100, 0, 100};         // далеко: 298 > 35+15+60
    CHECK(!mevr::GlassBodyContact(&pane, 1, above, 35, 90, run, 150, 0.12, 15).pane);
    CHECK(!mevr::GlassBodyContact(&pane, 1, aside, 35, 90, run, 150, 0.12, 15).pane);
    CHECK(!mevr::GlassBodyContact(&pane, 1, far, 35, 90, run, 150, 0.12, 15).pane);
    mevr::GlassSurface floor = pane; floor.half[0] = 64; floor.half[2] = 2;   // горизонтальная — не стена
    const double down[3] = {200, 0, 140}, fall[3] = {0, 0, -500};
    CHECK(!mevr::GlassBodyContact(&floor, 1, down, 35, 90, fall, 150, 0.12, 15).pane);
}

TEST(glass_near_body_ignores_facing_and_uses_surface) {
    const auto pane = ThinPaneX();
    const double near_[3] = {80, 60, 100}, side[3] = {-200, 0, 100}, high[3] = {150, 0, 600};
    CHECK(mevr::GlassNearBody(&pane, 1, near_, 90, 150));   // 118 см до плоскости
    CHECK(!mevr::GlassNearBody(&pane, 1, side, 90, 150));
    CHECK(!mevr::GlassNearBody(&pane, 1, high, 90, 150));
}

TEST(glass_rescan_due_independent_of_door) {
    CHECK(!mevr::GlassRescanDue(400, 1000));
    CHECK(mevr::GlassRescanDue(1200, 300));
    CHECK(!mevr::GlassRescanDue(1200, 100));
    CHECK(mevr::GlassRescanDue(4100, 0));
}

TEST(parse_glass_ini_hold_hits) {
    mevr::GlassBreakParams p;
    CHECK(p.holdHits == 1);
    CHECK(mevr::ParseGlassIni("holdHits=2\n", p) == 1 && p.holdHits == 2);
}

// Синхронное освобождение коллизии в тик удара (T-16F6A5F3, ревью 25.11): освобождается
// ТОЛЬКО модель панели, доказанная нативным разрушением в этом сеансе, при живом событии
// урона на месте. Наличие SeqEvent_TakeDamage само по себе разрушением НЕ доказано: дамп
// цепочки в native-glass-02 относился к другому актёру (3BEAED80, Broken_01), цепочка
// тараненной 3BEA5A00 не читалась. Косяк/соседняя/пол не были первым блокером — не
// освобождаются; неразрушаемая — нет доказательства модели; скорость и позицию не пишем.
TEST(release_confirmed_on_impact_requires_all_confirmations) {
    CHECK(mevr::GlassReleaseConfirmedOnImpact({true, true, true, false, true}));    // единственный положительный
    CHECK(!mevr::GlassReleaseConfirmedOnImpact({false, true, true, false, true}));  // урон не принят — стена стоит
    CHECK(!mevr::GlassReleaseConfirmedOnImpact({true, false, true, false, true})); // первым блокер не подтверждён (косяк/соседняя/пол)
    CHECK(!mevr::GlassReleaseConfirmedOnImpact({true, true, false, false, true}));  // нет живого события урона
    CHECK(!mevr::GlassReleaseConfirmedOnImpact({true, true, true, true, true}));    // уже скрыта — открыл натив, повторно не трогаем
    CHECK(!mevr::GlassReleaseConfirmedOnImpact({true, true, true, false, false}));  // событие есть, модель НЕ доказана — НЕ освобождаем
}

TEST(release_off_by_default_until_model_proven_natively) {
    // Ревью 25.11: наличие SeqEvent_TakeDamage на панели — даже вместе с принятым уроном
    // и первым блокером — НЕ является доказательством разрушения. До нативного факта
    // (наш урон -> штатное скрытие) модель не доказана: modelProven=false по умолчанию,
    // синхронное освобождение выключено.
    CHECK(!mevr::GlassReleaseConfirmedOnImpact({true, true, true, false}));
    CHECK(!mevr::GlassReleaseConfirmedOnImpact({true, true, true, false, false}));
    // модель доказана нативом в этом сеансе — те же подтверждения открывают освобождение
    CHECK(mevr::GlassReleaseConfirmedOnImpact({true, true, true, false, true}));
}

TEST(static_model_releases_first_contact_only_with_live_direct_chain) {
    // Этап 25.11 (native-learned-glass-01): модель S_OfficeGlassWallPlane_01 доказана
    // нативным прогоном — первая панель подтверждается БЕЗ ожидания второго контакта,
    // но только при живых прямых связях SeqEvent_TakeDamage -> ToggleHidden и
    // ActorFactory у самого актёра. Изученная нативным скрытием модель сохраняет прежнее
    // поведение; неизвестный меш без нативного факта — освобождения нет, живых связей
    // недостаточно (связь action->actor из [chain]-дампа не видна и критерием не служит).
    CHECK(mevr::GlassModelProvenForRelease(true, false, false));    // обучение: прежнее консервативное поведение
    CHECK(mevr::GlassModelProvenForRelease(true, true, false));     // изученная модель связи повторно не требует
    CHECK(mevr::GlassModelProvenForRelease(false, true, true));     // статическая модель + живые прямые связи — первый контакт
    CHECK(!mevr::GlassModelProvenForRelease(false, true, false));   // точный меш есть, прямых связей нет — НЕ освобождаем
    CHECK(!mevr::GlassModelProvenForRelease(false, false, true));   // живые связи у неизвестного меша — НЕ освобождаем
    CHECK(!mevr::GlassModelProvenForRelease(false, false, false));  // неизвестная модель — освобождение выключено
}

// Связанный живой осколок успешного удара (эпизод hmd-093306 71.609->71.625 (6.6->0) ->
// 71.640 fragmentOpened; 74.640->74.656; 110.937): осколок штатной цепи — первый блокер
// торса, а очистка шла в BargeTick после core->step. Разрешаем освобождение ТОЛЬКО при
// полной связи; дверь/пол/чужие осколки и не-оскольный меш не проходят.
TEST(linked_fragment_confirmed_requires_full_linkage) {
    using F = mevr::GlassLinkedFragmentCheck;
    CHECK(mevr::IsBrokenGlassFragmentMesh("S_OfficeGlassWallPlane_Broken_01"));
    CHECK(!mevr::IsBrokenGlassFragmentMesh("S_OfficeGlassWallPlane_01"));
    CHECK(!mevr::IsBrokenGlassFragmentMesh("S_SP01_Door_01"));
    CHECK(mevr::IsBrokenGlassFragmentMesh(nullptr) == false);
    // Полная связь: разрешено (первый и следующий тик решаются одинаково — до шага ядра)
    CHECK(mevr::GlassLinkedFragmentReleaseConfirmed(F{true, true, true, true}));
    // Дверь/пол/чужой осколок: нет связи с нашим свежим успешным ударом — коллизия сохраняется
    CHECK(!mevr::GlassLinkedFragmentReleaseConfirmed(F{true, false, true, true}));
    // Соседний несвязанный осколок той же стены: не на месте удара (плоскость+трасса)
    CHECK(!mevr::GlassLinkedFragmentReleaseConfirmed(F{true, true, false, true}));
    // Нет живой цепи урона у самого осколка
    CHECK(!mevr::GlassLinkedFragmentReleaseConfirmed(F{true, true, true, false}));
    // Меш не семейство Broken_
    CHECK(!mevr::GlassLinkedFragmentReleaseConfirmed(F{false, true, true, true}));
}

TEST(release_in_impact_tick_does_not_wait_for_native_hide) {
    // native-glass-02: после урона панель ещё не скрыта (hidden=0), трасса объёма упирается
    // в ту же панель -> вердикт консервативно WallStands (натив сам проём не открыл).
    // Освобождение в тот же тик вердикту не противоречит: вердикт описывает натив,
    // освобождение — модель, доказанную нативным разрушением ранее в этом сеансе.
    const mevr::GlassTorsoRecheck recheck{true, true, false};
    CHECK(mevr::GlassTorsoVerdictAfterDamage(recheck) == mevr::GlassTorsoVerdict::WallStands);
    CHECK(mevr::GlassReleaseConfirmedOnImpact({true, true, true, false, true}));
    // скрытие пришло (нативная цепочка отработала) — освобождать уже нечего
    CHECK(!mevr::GlassReleaseConfirmedOnImpact({true, true, true, true, true}));
}

// Жизненный цикл строго связанного осколка (T-16F6A5F3, hmd-102924): собственная цепь
// SeqEvent_TakeDamage осколка (дамп 29.719, Broken_01: TdPlaySound, ToggleHidden ×2,
// ActorFactory, Destroy) закрывает эффект только по принятому штатному урону —
// 57.938 рука -> 58.844 hiddenAfter=1; 57.531 -> 58.453; 80.406 торс -> 81.313, все
// fallback=0 (осколкам наша страховка скрытие не ставит). В тик освобождения шлётся
// ОДИН штатный TakeDamage; повторного нет: завершённый/уже скрытый осколок не трогаем,
// чужой (связь не подтверждена) — тем более.
TEST(linked_fragment_lifecycle_closes_with_single_native_damage) {
    using F = mevr::GlassLinkedFragmentCheck;
    const F linked{true, true, true, true};
    CHECK(mevr::GlassLinkedFragmentFinishDamage(linked, false, false));   // единственный положительный
    CHECK(!mevr::GlassLinkedFragmentFinishDamage(linked, true, false));   // уже завершён — повторного урона нет
    CHECK(!mevr::GlassLinkedFragmentFinishDamage(linked, false, true));   // уже скрыт нативом — не трогаем
    CHECK(!mevr::GlassLinkedFragmentFinishDamage(F{true, false, true, true}, false, false)); // не наш свежий удар
    CHECK(!mevr::GlassLinkedFragmentFinishDamage(F{true, true, false, true}, false, false)); // не на плоскости удара
    CHECK(!mevr::GlassLinkedFragmentFinishDamage(F{true, true, true, false}, false, false)); // нет живой цепи
    CHECK(!mevr::GlassLinkedFragmentFinishDamage(F{false, true, true, true}, false, false)); // меш не Broken_
}

// Узкий fallback торса (T-16F6A5F3, вечер 25.11): chest sweep/trace цели не нашёл, но
// трасса объёма тела упёрлась первым блокером в ЗАРЕГИСТРИРОВАННОЕ живое стекло.
// Контакт подтверждается только фактом блокера + боковой нормалью + скоростью внутрь
// (GlassWallTraceContact): рама/косяк раньше стекла (незарегистрированный блокер), пол/
// потолок (вертикальная нормаль) и движение вдоль (нет составляющей внутрь) событие
// НЕ дают; область разрушения не расширяется — только сам первый блокер.
TEST(torso_blocker_fallback_only_registered_live_glass_with_side_normal) {
    const double point[3] = {100, 50, 200};
    const double side[3] = {1, 0, 0};                      // боковая нормаль панели (стена вдоль Y)
    const double into[3] = {-400, 100, 0};                 // скорость внутрь (против нормали)
    const double along[3] = {0, 400, 0};                   // движение вдоль стены
    const double down[3] = {0, 0, -600};
    const double floorN[3] = {0, 0, 1};
    CHECK(mevr::GlassTorsoBlockerFallback(0x51, true, point, side, into, 350).pane == 0x51);
    CHECK(mevr::GlassTorsoBlockerFallback(0x51, true, point, side, along, 350).pane == 0);  // вдоль — мимо
    CHECK(mevr::GlassTorsoBlockerFallback(0x51, true, point, floorN, down, 350).pane == 0); // пол — не стекло
    CHECK(mevr::GlassTorsoBlockerFallback(0x51, false, point, side, into, 350).pane == 0);  // рама/косяк раньше стекла
    CHECK(mevr::GlassTorsoBlockerFallback(0, true, point, side, into, 350).pane == 0);      // блокера нет
}

// Поздний завершённый удар (T-16F6A5F3, hmd-191424): урон 173.328 принят, нативное скрытие
// пришло к самому 900-мс пределу, 174.250 result blocker=00000000 fragmentOpened=0 — проба
// осколка не нашла цель, связанный остаток остался стоять с коллизией (пинок 02:28 по
// 3C6A4600 «не разбивается»). Ограниченный повтор пробы разрешён только при всех
// положительных фактах той же записи pending: наш принятый урон, живая запись, нативное
// скрытие панели, доказанная модель, живое SeqEvent_TakeDamage на панели (живой Kismet),
// запись о ЦЕЛОЙ панели, ничего не открыто, лимит промахов не исчерпан. Повтор только
// ищет осколок прежней пробой на плоскости контакта; скрытие/сила не меняются
// (панели класса 46A02D00 без нативного скрытия не затрагиваются вовсе).
TEST(late_hidden_pane_keeps_bounded_fragment_reprobe) {
    using R = mevr::GlassLateFinishReprobe;
    const R hit{true, true, true, true, true, false, false, false, 0};    // эпизод 174.250
    CHECK(mevr::GlassFragmentReprobeOnLateHide(hit));                    // повтор разрешён
    CHECK(mevr::GlassFragmentReprobeOnLateHide(R{true, true, true, true, true, false, false, false, 3}));
    CHECK(!mevr::GlassFragmentReprobeOnLateHide(R{true, true, true, true, true, false, false, false, 4})); // лимит исчерпан
    CHECK(!mevr::GlassFragmentReprobeOnLateHide(R{true, true, true, true, false, false, false, false, 0})); // нет живой цепи панели
    CHECK(!mevr::GlassFragmentReprobeOnLateHide(R{true, true, true, false, true, false, false, false, 0})); // модель не доказана
    CHECK(!mevr::GlassFragmentReprobeOnLateHide(R{true, true, false, true, true, false, false, false, 0})); // нет нативного скрытия — ничего не форсируем
    CHECK(!mevr::GlassFragmentReprobeOnLateHide(R{true, false, true, true, true, false, false, false, 0})); // запись умерла
    CHECK(!mevr::GlassFragmentReprobeOnLateHide(R{true, true, true, true, true, true, false, false, 0}));   // запись сама об осколке
    CHECK(!mevr::GlassFragmentReprobeOnLateHide(R{true, true, true, true, true, false, true, false, 0}));   // уже открыто
    CHECK(!mevr::GlassFragmentReprobeOnLateHide(R{false, true, true, true, true, false, false, false, 0})); // не наш урон
}

// Связь осколка по возрасту записи (ревью): обычная запись — прежние 500 мс; запись в
// ограниченном позднем повторе — продление до предела 900+4×25 с запасом тика (1100 мс),
// иначе повтор находил осколок, но завершал только коллизию старым fallback, а жизненный
// цикл (штатный TakeDamage) не доходил.
TEST(fragment_link_age_passage_bounded_late_retry) {
    CHECK(mevr::GlassFragmentLinkAgeOk(900, true));    // первая проба повтора
    CHECK(mevr::GlassFragmentLinkAgeOk(975, true));    // последняя из четырёх
    CHECK(mevr::GlassFragmentLinkAgeOk(1100, true));   // предел с запасом тика
}

TEST(fragment_link_age_rejects_beyond_bound_and_unqualified) {
    CHECK(!mevr::GlassFragmentLinkAgeOk(1101, true));  // за пределом повтора
    CHECK(!mevr::GlassFragmentLinkAgeOk(600, false));  // без квалификации — прежние 500 мс
    CHECK(!mevr::GlassFragmentLinkAgeOk(1101, false));
    CHECK(mevr::GlassFragmentLinkAgeOk(400, false));   // обычная свежая связь работает как раньше
    CHECK(mevr::GlassFragmentLinkAgeOk(400, true));
}

// Незарегистрированная стеклопанель на пути трассы объёма (25.11, hmd-201949 80.219):
// панель 455ADC00 меша S_OfficeGlassWallPlane_01 жива, видима, стоит перед игроком, но
// списка целей не содержит — glassList_ это снимок радиуса 900 на момент пересканирования,
// панель может выпасть между пересканированиями (57.906 она была целью из списка). Правило:
// живая цепочка SeqEvent_TakeDamage -> регистрируем целью; цепочки нет -> только явный
// лог-факт «нативный факт: цепочки нет», видимость не трогаем; общего скрытия нет.
TEST(untracked_glass_pane_with_live_chain_registers) {
    const mevr::GlassUntrackedPaneCheck hit{true, true, true, true, false};   // блокер 80.219
    CHECK(mevr::GlassUntrackedPaneRegister(hit));      // регистрируется как цель
}

TEST(untracked_glass_pane_without_chain_not_registered) {
    const mevr::GlassUntrackedPaneCheck noChain{true, false, true, true, false};
    CHECK(!mevr::GlassUntrackedPaneRegister(noChain)); // лог-факт, видимость не трогаем
}

TEST(untracked_glass_pane_register_gates) {
    CHECK(!mevr::GlassUntrackedPaneRegister({true, true, true, true, true}));    // уже в списке
    CHECK(!mevr::GlassUntrackedPaneRegister({false, true, true, true, false}));  // не стеклоподобный меш
    CHECK(!mevr::GlassUntrackedPaneRegister({true, true, false, true, false}));  // актёр мёртв
    CHECK(!mevr::GlassUntrackedPaneRegister({true, true, true, false, false}));  // панель скрыта
}

// 28.11 (видео 14:59, 10:22): воллклаймб по стеклянному фасаду — игрок выше панели из списка; запас по высоте это закрывает.
TEST(glass_near_body_extra_height_covers_stacked_facade) {
    const auto pane = ThinPaneX();
    const double above[3] = {80, 60, pane.center[2] + pane.half[2] + 90 + 250};
    CHECK(!mevr::GlassNearBody(&pane, 1, above, 90, 150));
    CHECK(mevr::GlassNearBody(&pane, 1, above, 90, 150, 400.0));
    const double farAbove[3] = {80, 60, pane.center[2] + pane.half[2] + 90 + 900};
    CHECK(!mevr::GlassNearBody(&pane, 1, farAbove, 90, 150, 400.0));
}
