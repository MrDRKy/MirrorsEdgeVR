#include "harness.hpp"
#include "../src/shared/skate/skate_board_fsm.hpp"
using namespace mevr;
using S = SkateBoardState;
namespace {
SkateBoardIn In(float dt = 0.05f) { SkateBoardIn i; i.allow = true; i.grounded = true; i.dt = dt; return i; }
// Берёт доску левой рукой: тик без грипа в слоте, затем тик с фронтом грипа.
SkateBoardOut PickLeft(SkateBoardFsm& f) {
    auto in = In(); in.l_slot_dist = 0.05f; f.Update(in);
    in.grip_l = true; return f.Update(in);
}
// Взять и отпустить грип вне слота (рука отведена): возвращает результат тика отпускания.
SkateBoardOut ReleaseAway(SkateBoardFsm& f, bool grounded) {
    PickLeft(f);   // сначала берём из слота, затем отводим руку и держим грип
    auto in = In(); in.grip_l = true; in.l_slot_dist = 0.6f; in.grounded = grounded; f.Update(in);
    in.grip_l = false; return f.Update(in);
}
}
TEST(skate_fsm_f1_starts_stowed) {
    SkateBoardFsm f; auto o = f.Update(In());
    CHECK(o.state == S::Stowed); CHECK(!o.board_visible); CHECK(!o.riding); CHECK(!o.consume_grip_l); CHECK(!o.consume_grip_r);
}
TEST(skate_fsm_f2_pickup_in_slot_with_press_edge) {
    SkateBoardFsm f; auto o = PickLeft(f);
    CHECK(o.state == S::InHand); CHECK(o.hand == 1); CHECK(o.consume_grip_l); CHECK(o.board_visible); CHECK(o.ev_picked);
    SkateBoardFsm g; auto in = In(); in.r_slot_dist = 0.05f; g.Update(in); in.grip_r = true; o = g.Update(in);
    CHECK(o.state == S::InHand); CHECK(o.hand == 2); CHECK(o.consume_grip_r); CHECK(!o.consume_grip_l);
}
TEST(skate_fsm_f3_no_pickup_without_edge_far_or_blocked) {
    SkateBoardFsm a; auto in = In(); in.grip_l = true; in.l_slot_dist = 0.6f; a.Update(in);   // грип зажат вне слота
    in.l_slot_dist = 0.05f; auto o = a.Update(in); CHECK(o.state == S::Stowed);                // вошёл в слот с зажатым грипом
    SkateBoardFsm b; in = In(); in.l_slot_dist = 0.6f; b.Update(in); in.grip_l = true; CHECK(b.Update(in).state == S::Stowed);   // далеко
    SkateBoardFsm c; in = In(); in.l_slot_dist = 0.05f; in.grab_available_l = true; c.Update(in);
    in.grip_l = true; o = c.Update(in); CHECK(o.state == S::Stowed); CHECK(!o.consume_grip_l);   // рядом уступ — грип для ME
    SkateBoardFsm d; in = In(); in.l_slot_dist = 0.05f; in.allow = false; d.Update(in); in.grip_l = true; CHECK(d.Update(in).state == S::Stowed);
}
TEST(skate_fsm_f4_both_hands_closer_wins_tie_left) {
    SkateBoardFsm f; auto in = In(); in.l_slot_dist = 0.10f; in.r_slot_dist = 0.05f; f.Update(in);
    in.grip_l = in.grip_r = true; auto o = f.Update(in); CHECK(o.state == S::InHand); CHECK(o.hand == 2);
    SkateBoardFsm g; in = In(); in.l_slot_dist = 0.05f; in.r_slot_dist = 0.05f; g.Update(in);
    in.grip_l = in.grip_r = true; o = g.Update(in); CHECK(o.hand == 1);
}
TEST(skate_fsm_f5_inhand_holds_while_grip_even_away_from_slot) {
    SkateBoardFsm f; PickLeft(f); auto in = In(); in.grip_l = true; in.l_slot_dist = 0.8f;
    SkateBoardOut o; for (int i = 0; i < 40; i++) { o = f.Update(in); CHECK(o.state == S::InHand); CHECK(o.consume_grip_l); }
}
TEST(skate_fsm_f6_release_on_ground_throws_then_riding) {
    SkateBoardFsm f; auto o = ReleaseAway(f, true);
    CHECK(o.state == S::Placing); CHECK(!o.place_from_air); CHECK(o.ev_thrown); CHECK(!o.riding);
    auto in = In(); in.l_slot_dist = 0.6f; float prev = o.place_t;
    for (int i = 0; i < 4; i++) { o = f.Update(in); CHECK(o.place_t >= prev); CHECK(o.place_t <= 1.f); prev = o.place_t; }
    CHECK(o.state == S::Placing);   // 0.2 с < 0.3 с
    o = f.Update(in); o = f.Update(in);   // 0.3 с
    CHECK(o.state == S::Riding); CHECK(o.riding); CHECK(o.ev_mounted); CHECK_NEAR(o.place_t, 1.f, 1e-3);
}
TEST(skate_fsm_f7_release_in_air_places_under_feet) {
    SkateBoardFsm f; auto o = ReleaseAway(f, false);
    CHECK(o.state == S::Placing); CHECK(o.place_from_air); CHECK(o.ev_placed_air);
    auto in = In(); in.grounded = false; for (int i = 0; i < 6; i++) o = f.Update(in);
    CHECK(o.state == S::Air); CHECK(o.riding);
    SkateBoardFsm g; ReleaseAway(g, false); in = In(); in.grounded = true; for (int i = 0; i < 6; i++) o = g.Update(in);   // приземлился во время постановки
    CHECK(o.state == S::Riding);
}
TEST(skate_fsm_f8_release_in_slot_stows_back) {
    SkateBoardFsm f; PickLeft(f); auto in = In(); in.l_slot_dist = 0.05f; in.grip_l = false;
    auto o = f.Update(in); CHECK(o.state == S::Stowed); CHECK(o.ev_stowed); CHECK(!o.riding); CHECK(!o.board_visible);
}
TEST(skate_fsm_f9_air_ground_debounce) {
    SkateBoardFsm f; ReleaseAway(f, true); auto in = In(); SkateBoardOut o;
    for (int i = 0; i < 8; i++) o = f.Update(in); CHECK(o.state == S::Riding);
    in.grounded = false; o = f.Update(in); CHECK(o.state == S::Riding);   // 0.05 с < 0.08 с — всплеск
    in.grounded = true; o = f.Update(in); CHECK(o.state == S::Riding);
    in.grounded = false; o = f.Update(in); o = f.Update(in); CHECK(o.state == S::Air); CHECK(o.ev_airborne);
    in.grounded = true; o = f.Update(in); CHECK(o.state == S::Air);
    o = f.Update(in); CHECK(o.state == S::Riding); CHECK(o.ev_landed);
}
TEST(skate_fsm_f10_dismount_from_any_state) {
    for (int st = 0; st < 4; st++) {
        SkateBoardFsm f; SkateBoardOut o; auto in = In();
        if (st == 0) PickLeft(f);
        if (st == 1) ReleaseAway(f, true);
        if (st >= 2) { ReleaseAway(f, true); for (int i = 0; i < 8; i++) f.Update(in); }
        if (st == 3) { in.grounded = false; f.Update(in); f.Update(in); in.grounded = false; }
        in = In(); if (st == 3) in.grounded = false; in.grip_l = (st == 0); in.dismount = true;
        o = f.Update(in);
        CHECK(o.state == S::Stowed); CHECK(!o.board_visible); CHECK(!o.riding); CHECK(o.ev_stowed);
    }
    SkateBoardFsm g; auto in = In(); in.dismount = true; auto o = g.Update(in); CHECK(o.state == S::Stowed); CHECK(!o.ev_stowed);
}
TEST(skate_fsm_f11_no_repick_after_dismount_without_new_edge) {
    SkateBoardFsm f; PickLeft(f); auto in = In(); in.grip_l = true; in.l_slot_dist = 0.05f; in.dismount = true; f.Update(in);
    in.dismount = false; auto o = f.Update(in); CHECK(o.state == S::Stowed);   // грип всё ещё зажат
    in.grip_l = false; f.Update(in); in.grip_l = true; o = f.Update(in); CHECK(o.state == S::InHand);   // новый фронт
}
TEST(skate_fsm_f12_not_allowed_or_nan_forces_stowed) {
    SkateBoardFsm f; PickLeft(f); auto in = In(); in.allow = false; auto o = f.Update(in);
    CHECK(o.state == S::Stowed); CHECK(!o.consume_grip_l); CHECK(!o.riding);
    SkateBoardFsm g; PickLeft(g); in = In(); in.l_slot_dist = NAN; o = g.Update(in); CHECK(o.state == S::Stowed);
    SkateBoardFsm h; auto in2 = In(); in2.l_slot_dist = NAN; in2.grip_l = true; o = h.Update(in2);   // фронт грипа при NaN — не берём
    CHECK(o.state == S::Stowed); CHECK(!o.consume_grip_l);
}
TEST(skate_fsm_f13_grips_free_outside_inhand) {
    SkateBoardFsm f; ReleaseAway(f, true); auto in = In(); in.grip_l = true; in.grip_r = true; in.l_slot_dist = 0.05f; SkateBoardOut o;
    for (int i = 0; i < 12; i++) { o = f.Update(in); CHECK(!o.consume_grip_l); CHECK(!o.consume_grip_r); }
    CHECK(o.state == S::Riding);
}
TEST(skate_fsm_f14_jump_during_throw_ends_in_air) {
    SkateBoardFsm f; ReleaseAway(f, true); auto in = In(); in.grounded = false; SkateBoardOut o;
    for (int i = 0; i < 6; i++) o = f.Update(in);
    CHECK(o.state == S::Air);
}
