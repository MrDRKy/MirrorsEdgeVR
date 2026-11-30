#include "harness.hpp"
#include "../core/body_drive.hpp"
using namespace mevr;
namespace {
BodyDriveIn In(float head, float ref, float g, bool allow = true) {
    BodyDriveIn i; i.head_yaw = head; i.ref_yaw = ref; i.game_yaw = g; i.game_valid = true; i.allow = allow; i.dt = 1.f / 72; return i;
}
}
TEST(body_drive_target_follows_head_from_current_game_yaw) {
    BodyDrive d;
    auto o = d.Update(In(0.f, 0.f, 0.3f));
    CHECK(o.write); CHECK_NEAR(o.target, 0.3f, 1e-5);        // первый кадр: курс тела = курс игры
    o = d.Update(In(0.5f, 0.f, 0.3f));
    CHECK_NEAR(o.target, 0.8f, 1e-5);                         // голова повернулась на +0.5 -> взгляд/тело +0.5
}
TEST(body_drive_not_allowed_never_writes_and_tracks_game) {
    BodyDrive d;
    auto o = d.Update(In(0.2f, 0.f, 1.0f, false));
    CHECK(!o.write); CHECK(!d.active());
    o = d.Update(In(0.2f, 0.f, 1.0f, true));
    CHECK(o.write); CHECK_NEAR(o.target, 1.0f, 1e-5);        // при возврате взгляд не прыгает
}
TEST(body_drive_recalibration_keeps_world_heading) {
    BodyDrive d;
    d.Update(In(0.f, 0.f, 0.f));
    auto o = d.Update(In(0.4f, 0.f, 0.f));
    CHECK_NEAR(o.target, 0.4f, 1e-5);
    o = d.Update(In(0.4f, 0.4f, 0.4f));                      // ref := голова (рекалибровка)
    CHECK_NEAR(o.target, 0.4f, 1e-4);
}
TEST(body_drive_right_stick_turns_right_and_invalid_input_is_safe) {
    BodyDrive d;
    d.Update(In(0.f, 0.f, 0.f));
    auto in = In(0.f, 0.f, 0.f); in.turn_stick = 1.f;
    float t = 0; for (int i = 0; i < 72; ++i) t = d.Update(in).target;
    CHECK(t < -1.5f && t > -2.5f);                            // ~120 град/с вправо = отрицательный «влево+»
    auto bad = In(NAN, 0.f, 0.f); auto o = d.Update(bad); CHECK(!o.write);
    bad = In(0.f, 0.f, NAN); o = d.Update(bad); CHECK(!o.write);
}
TEST(body_follow_maps_room_motion_like_the_eye_mapping) {
    auto f = BodyFollow(0.f, -0.1f, 0.f, 0.f, 100.f, 1000.f);   // шаг вперёд (-z STAGE), база смотрит в +X мира
    CHECK(f.ok); CHECK_NEAR(f.dx, 10.f, 1e-3); CHECK_NEAR(f.dy, 0.f, 1e-3);
    f = BodyFollow(0.1f, 0.f, 0.f, 0.f, 100.f, 1000.f);         // шаг вправо -> +Y мира (UE: вправо +Y)
    CHECK_NEAR(f.dx, 0.f, 1e-3); CHECK_NEAR(f.dy, 10.f, 1e-3);
    f = BodyFollow(0.f, -0.1f, 0.f, kPi / 2, 100.f, 1000.f);    // база повёрнута влево на 90 град: вперёд = -Y
    CHECK_NEAR(f.dx, 0.f, 1e-3); CHECK_NEAR(f.dy, -10.f, 1e-3);
}
TEST(body_follow_caps_step_and_rejects_nan) {
    auto f = BodyFollow(0.f, -1.f, 0.f, 0.f, 100.f, 20.f);
    CHECK_NEAR(f.dx, 20.f, 1e-3);
    CHECK(!BodyFollow(NAN, 0.f, 0.f, 0.f, 100.f, 20.f).ok);
}
