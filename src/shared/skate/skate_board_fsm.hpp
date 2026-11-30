#pragma once
// FSM доски (достать из-за спины → в руке → бросок/постановка → езда/воздух). Чистая логика, переносимая.
// Спека: docs/specs/ME_SKATE_MECHANIC.md (4g).
#include <cmath>
namespace mevr {
enum class SkateBoardState { Stowed, InHand, Placing, Riding, Air };
struct SkateBoardIn {
    bool allow = false, grounded = true, grip_l = false, grip_r = false;
    bool grab_available_l = false, grab_available_r = false, dismount = false;
    float l_slot_dist = 1e9f, r_slot_dist = 1e9f, dt = 0.014f;
};
struct SkateBoardOut {
    SkateBoardState state = SkateBoardState::Stowed;
    bool riding = false, board_visible = false, place_from_air = false, consume_grip_l = false, consume_grip_r = false;
    int hand = 0; float place_t = 0;
    bool ev_picked = false, ev_thrown = false, ev_placed_air = false, ev_stowed = false, ev_mounted = false, ev_airborne = false, ev_landed = false;
};
class SkateBoardFsm {
public:
    float slot_radius = 0.25f, place_time = 0.3f, air_debounce = 0.08f;
    SkateBoardOut Update(const SkateBoardIn& in) {
        SkateBoardOut o;
        const bool edge_l = in.grip_l && !pg_l_, edge_r = in.grip_r && !pg_r_;
        pg_l_ = in.grip_l; pg_r_ = in.grip_r;   // фронты считаем всегда, в том числе при запрете
        const float dt = (in.dt > 0 && in.dt < 0.25f) ? in.dt : 0.014f;
        const bool ok = in.allow && std::isfinite(in.l_slot_dist) && std::isfinite(in.r_slot_dist);
        if (!ok || in.dismount) {
            if (state_ != SkateBoardState::Stowed) o.ev_stowed = true;
            ToStowed(); return Fill(o);
        }
        switch (state_) {
        case SkateBoardState::Stowed: {
            const bool pl = edge_l && in.l_slot_dist <= slot_radius && !in.grab_available_l;
            const bool pr = edge_r && in.r_slot_dist <= slot_radius && !in.grab_available_r;
            if (pl || pr) {
                hand_ = (pl && (!pr || in.l_slot_dist <= in.r_slot_dist)) ? 1 : 2;
                state_ = SkateBoardState::InHand; o.ev_picked = true;
            }
            break; }
        case SkateBoardState::InHand: {
            const bool held = hand_ == 1 ? in.grip_l : in.grip_r;
            if (held) break;
            const float dist = hand_ == 1 ? in.l_slot_dist : in.r_slot_dist;
            if (dist <= slot_radius) { o.ev_stowed = true; ToStowed(); break; }   // отпустил у слота — убрал обратно
            state_ = SkateBoardState::Placing; t_ = 0; from_air_ = !in.grounded;
            if (from_air_) o.ev_placed_air = true; else o.ev_thrown = true;
            break; }
        case SkateBoardState::Placing:
            t_ += dt;
            if (t_ + 1e-4f >= place_time) {
                state_ = in.grounded ? SkateBoardState::Riding : SkateBoardState::Air; o.ev_mounted = true; air_t_ = ground_t_ = 0;
            }
            break;
        case SkateBoardState::Riding:
            if (!in.grounded) {
                air_t_ += dt;
                if (air_t_ + 1e-4f >= air_debounce) { state_ = SkateBoardState::Air; o.ev_airborne = true; ground_t_ = 0; }
            } else air_t_ = 0;
            break;
        case SkateBoardState::Air:
            if (in.grounded) {
                ground_t_ += dt;
                if (ground_t_ + 1e-4f >= air_debounce) { state_ = SkateBoardState::Riding; o.ev_landed = true; air_t_ = 0; }
            } else ground_t_ = 0;
            break;
        }
        return Fill(o);
    }
private:
    void ToStowed() { state_ = SkateBoardState::Stowed; hand_ = 0; t_ = 0; air_t_ = ground_t_ = 0; from_air_ = false; }
    SkateBoardOut Fill(SkateBoardOut o) const {
        o.state = state_;
        o.riding = state_ == SkateBoardState::Riding || state_ == SkateBoardState::Air;
        o.board_visible = state_ != SkateBoardState::Stowed;
        o.hand = state_ == SkateBoardState::Stowed ? 0 : hand_;
        o.place_from_air = from_air_;
        o.place_t = state_ == SkateBoardState::Placing ? (t_ >= place_time ? 1.f : t_ / place_time)
                  : (o.riding ? 1.f : 0.f);
        o.consume_grip_l = state_ == SkateBoardState::InHand && hand_ == 1;
        o.consume_grip_r = state_ == SkateBoardState::InHand && hand_ == 2;
        return o;
    }
    SkateBoardState state_ = SkateBoardState::Stowed; int hand_ = 0;
    float t_ = 0, air_t_ = 0, ground_t_ = 0; bool from_air_ = false, pg_l_ = false, pg_r_ = false;
};
}  // namespace mevr
