#include "harness.hpp"
#include "../core/longgun_support.hpp"
using namespace mevr::wpn;
TEST(longgun_support_sits_under_barrel_at_fixed_fraction) {
    mevr::LongGunGrip g; g.along = 0.5; g.downCm = 2.0; g.sideCm = 0;
    V3 w, f, n; CHECK(mevr::LongGunSupportPose({0, 0, 0}, {60, 0, 0}, g, &w, &f, &n));
    CHECK(Len(f - V3{1, 0, 0}) < 1e-9 && Len(n - V3{0, 0, 1}) < 1e-9);      // пальцы вдоль ствола, ладонь вверх на ствол
    CHECK(Len((w + f * g.palmToWristCm) - V3{30, 0, -2}) < 1e-9);               // центр ладони: середина ствола, 2 см ниже
}
TEST(longgun_support_does_not_depend_on_where_the_real_hand_was) {
    mevr::LongGunGrip g; V3 w1, f1, n1, w2, f2, n2;
    CHECK(mevr::LongGunSupportPose({5, 5, 100}, {65, 5, 100}, g, &w1, &f1, &n1));
    CHECK(mevr::LongGunSupportPose({105, 5, 200}, {165, 5, 200}, g, &w2, &f2, &n2));   // то же оружие, сдвинуто: тот же оффсет
    CHECK(Len((w2 - V3{100, 0, 100}) - w1) < 1e-9 && Len(f1 - f2) < 1e-9);
}
TEST(longgun_support_knobs_move_and_rotate_hand) {
    mevr::LongGunGrip g; g.sideCm = 3.0; g.rollDeg = 90; V3 w0, f0, n0, w, f, n;
    mevr::LongGunGrip z; mevr::LongGunSupportPose({0, 0, 0}, {60, 0, 0}, z, &w0, &f0, &n0);
    CHECK(mevr::LongGunSupportPose({0, 0, 0}, {60, 0, 0}, g, &w, &f, &n));
    CHECK(std::fabs(Len(w - w0) - 3.0) < 1e-6);                  // боковая ручка сдвигает ровно на 3 см
    CHECK(std::fabs(Dot(n, n0)) < 1e-9 && Len(f - f0) < 1e-9);   // крен 90° вокруг пальцев: ладонь повернулась, пальцы нет
}
// HMD 26.11 (видео 08:39–08:52): на MP5K левая должна держать ПЕРЕДНЮЮ вертикальную рукоятку — дальше вдоль ствола, ниже, ладонь вбок к рукоятке.
TEST(longgun_other_long_guns_keep_default_grip) {
    const mevr::LongGunGrip g = mevr::LongGunGripFor("TdWeapon_Heavy_TestGun"), base;
    CHECK(g.along == base.along && g.downCm == base.downCm && g.rollDeg == base.rollDeg && g.sideCm == base.sideCm);
}
// 29.11: штурмовые винтовки/пулемёт/SMG получают профиль цевья (не общий по умолчанию), MP5K остаётся со своей рукояткой.
TEST(longgun_assault_rifles_get_forend_profile_mp5k_keeps_foregrip) {
    const mevr::LongGunGrip r = mevr::LongGunGripFor("TdWeapon_AssaultRifle_FNSCARL"), rf = mevr::RifleForendFor("TdWeapon_AssaultRifle_FNSCARL"), mp = mevr::LongGunGripFor("TdWeapon_AssaultRifle_MP5K");
    CHECK(r.along == rf.along && r.rollDeg == rf.rollDeg);
    CHECK(r.along == 0.71 && mevr::RifleForendFor("TdWeapon_AssaultRifle_HKG36").along == 0.77 && mevr::RifleForendFor("TdWeapon_AssaultRifle_Other").along == mevr::RifleForendDefault().along);
    CHECK(mevr::HasRifleForend("TdWeapon_Machinegun_FNMinimi") && mevr::HasRifleForend("TdWeapon_SMG_SteyrTMP") && !mevr::HasRifleForend("TdWeapon_AssaultRifle_MP5K"));
    CHECK(mp.along == mevr::Mp5kForegripDefault().along);
}
TEST(longgun_support_rejects_degenerate_barrel) {
    mevr::LongGunGrip g; V3 w, f, n;
    CHECK(!mevr::LongGunSupportPose({0, 0, 0}, {1, 0, 0}, g, &w, &f, &n));
}
// 27.11 (HMD 22:42, дробовик): ладонь на цевье снизу — ниже линии ствола, примерно на середине дула (Remington870: дуло ~80 см от ведущей кисти).
// 28.11 (видео 13:07, показ на Remington): реальная левая в конце показа (лог 95.500) — (-104.2,-13357.9,6609.2) при кисти (-74.6,-13381.1,6611.5) и дуле (-143.7,-13346.9,6607.7).
TEST(longgun_pump_wrist_matches_user_demonstrated_pose) {
    const mevr::LongGunGrip g = mevr::LongGunGripFor("TdWeapon_Shotgun_Remington870");
    V3 w, f, n; CHECK(mevr::LongGunSupportPose({-74.6, -13381.1, 6611.5}, {-143.7, -13346.9, 6607.7}, g, &w, &f, &n));
    const double dx = w.x + 104.2, dy = w.y + 13357.9, dz = w.z - 6609.2;
    CHECK(std::sqrt(dx * dx + dy * dy + dz * dz) < 1.5);   // запястье модели в пределах 1.5 см от показанного места (прежняя оценка side 0 — около 8 см)
}
// 27.11 (видео 2:05–2:09): пользователь поставил левую так, как надо; реальная левая при хвате по логу 137.078 — (-146.1,-13388.6,6620.5) при кисти (-132.5,-13412.2,6619.4) и дуле (-166.5,-13389.0,6625.8).
// 28.11: обратная задача — по позе кисти восстановить профиль (замер показа пользователя: положение И поворот).
TEST(longgun_grip_from_pose_round_trips_position_and_rotation) {
    const V3 mains[] = {{0, 0, 0}, {-157.3, -13413.5, 6622.3}, {10, 20, 30}};
    const V3 muzzles[] = {{41, 0, 0}, {-187.1, -13387.3, 6613.6}, {10, 70, 55}};
    mevr::LongGunGrip gs[4]; gs[0] = mevr::Mp5kForegripDefault(); gs[1] = mevr::PumpForendDefault();
    gs[2].along = 0.7; gs[2].downCm = 3; gs[2].sideCm = -9; gs[2].pitchDeg = 20; gs[2].yawDeg = -55; gs[2].rollDeg = 130;
    gs[3].along = 0.3; gs[3].downCm = 1; gs[3].sideCm = 6; gs[3].pitchDeg = -35; gs[3].yawDeg = 80; gs[3].rollDeg = -70;
    for (int m = 0; m < 3; ++m) for (const auto& g : gs) {
        V3 w, f, n; CHECK(mevr::LongGunSupportPose(mains[m], muzzles[m], g, &w, &f, &n));
        mevr::LongGunGrip r; CHECK(mevr::LongGunGripFromPose(mains[m], muzzles[m], w, f, n, &r));
        V3 w2, f2, n2; CHECK(mevr::LongGunSupportPose(mains[m], muzzles[m], r, &w2, &f2, &n2));
        CHECK(Len(w - w2) < 1e-6 && Len(f - f2) < 1e-6 && Len(n - n2) < 1e-6);   // та же кисть
        CHECK(std::fabs(r.along - g.along) < 1e-6 && std::fabs(r.downCm - g.downCm) < 1e-6 && std::fabs(r.sideCm - g.sideCm) < 1e-6);
    }
}
// 28.11 16:26 (показ пользователя, лог [weapon-поза-кисти]): положение И поворот настоящей левой в осях профиля; прежние профили проверялись только по запястью.
TEST(longgun_mp5k_profile_matches_demonstrated_grip_including_rotation) {
    const mevr::LongGunGrip g = mevr::LongGunGripFor("TdWeapon_AssaultRifle_MP5K");
    CHECK(std::fabs(g.along - 0.74) < 0.02 && std::fabs(g.downCm - 2.8) < 0.3 && std::fabs(g.sideCm + 4.8) < 0.3);
    CHECK(std::fabs(g.pitchDeg + 5) < 2 && std::fabs(g.yawDeg - 32) < 2 && std::fabs(g.rollDeg + 97) < 2);
    V3 w, f, n; CHECK(mevr::LongGunSupportPose({0, 0, 0}, {41, 0, 0}, g, &w, &f, &n));
    CHECK(f.x < 0.9 && std::fabs(f.y) > 0.4);               // пальцы НЕ вдоль ствола: повёрнуты к рукояти (yaw ~32°)
    CHECK(std::fabs(n.z) < 0.3);                              // ладонь вбок, не вверх
}
TEST(longgun_pump_profile_matches_demonstrated_grip_including_rotation) {
    const mevr::LongGunGrip g = mevr::LongGunGripFor("TdWeapon_Shotgun_Remington870");
    CHECK(mevr::HasPumpForend("TdWeapon_Shotgun_Neostead") && !mevr::HasPumpForend("TdWeapon_AssaultRifle_MP5K"));
    CHECK(std::fabs(g.along - 0.55) < 0.02 && std::fabs(g.downCm - 3.6) < 0.3 && std::fabs(g.sideCm + 3.3) < 0.3);
    CHECK(std::fabs(g.pitchDeg + 31) < 2 && std::fabs(g.yawDeg - 41) < 2 && std::fabs(g.rollDeg + 23) < 2);
    V3 w, f, n; CHECK(mevr::LongGunSupportPose({0, 0, 0}, {80, 0, 0}, g, &w, &f, &n));
    CHECK(f.x < 0.85 && f.z < -0.3);                          // пальцы вниз и в сторону от ствола
}
