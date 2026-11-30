#include "harness.hpp"
#include "../game/weapon_shape.hpp"
#include <cmath>
#include <thread>
#include <chrono>
using mevr_game::WeaponShape;
using mevr::arm::V3;
namespace {
void Reset() { WeaponShape::sWeightOn = false; WeaponShape::sRecoilOn = false; WeaponShape::Reset(); }
}
TEST(shape_off_leaves_hand_untouched) {
    Reset(); V3 w{1, 2, 3}, f{1, 0, 0}, n{0, 0, 1};
    WeaponShape::Apply(w, f, n, true);
    CHECK(w.x == 1 && w.y == 2 && w.z == 3 && f.x == 1 && n.z == 1);
}
TEST(shape_weight_lags_then_converges) {
    Reset(); WeaponShape::sWeightOn = true; WeaponShape::sStrength = 1.f;
    V3 w{0, 0, 0}, f{1, 0, 0}, n{0, 0, 1}; WeaponShape::Apply(w, f, n, true);   // первый кадр = привязка
    V3 w2{50, 0, 0}, f2{1, 0, 0}, n2{0, 0, 1}; WeaponShape::Apply(w2, f2, n2, true);
    CHECK(w2.x < 50.f);   // рука отстаёт от цели
    for (int i = 0; i < 400; ++i) { V3 a{50, 0, 0}, b{1, 0, 0}, c{0, 0, 1}; WeaponShape::Apply(a, b, c, true); w2 = a; std::this_thread::sleep_for(std::chrono::milliseconds(1)); }
    CHECK(std::fabs(w2.x - 50.f) < 1.f);
    Reset();
}
TEST(shape_cached_pass_does_not_step_again) {
    Reset(); WeaponShape::sWeightOn = true;
    V3 w{0, 0, 0}, f{1, 0, 0}, n{0, 0, 1}; WeaponShape::Apply(w, f, n, true);
    V3 a{100, 0, 0}, b{1, 0, 0}, c{0, 0, 1}; WeaponShape::Apply(a, b, c, true);
    V3 d{100, 0, 0}, e{1, 0, 0}, g{0, 0, 1}; WeaponShape::Apply(d, e, g, false);
    CHECK(std::fabs(d.x - a.x) < 1e-4f);   // визуальный проход берёт кэш, а не 100
    Reset();
}
TEST(shape_recoil_raises_barrel_toward_world_up_and_returns) {
    Reset(); WeaponShape::sRecoilOn = true; WeaponShape::sRecoilScale = 1.f;
    V3 w{0, 0, 0}, f{1, 0, 0}, n{0, 0, 1};   // ствол вдоль +X, палец вверх; S = F x N = (0,-1,0)
    WeaponShape::Apply(w, f, n, true);
    CHECK(WeaponShape::OnShot("TdWeapon_Pistol_Colt1911"));
    float maxZ = 0;
    for (int i = 0; i < 20; ++i) { V3 a{0, 0, 0}, b{1, 0, 0}, c{0, 0, 1}; WeaponShape::Apply(a, b, c, true); maxZ = std::max(maxZ, b.z); std::this_thread::sleep_for(std::chrono::milliseconds(8)); }
    CHECK(maxZ > 0.02f);   // ствол ушёл вверх, не вниз
    for (int i = 0; i < 300; ++i) { V3 a{0, 0, 0}, b{1, 0, 0}, c{0, 0, 1}; WeaponShape::Apply(a, b, c, true); std::this_thread::sleep_for(std::chrono::milliseconds(8)); }
    V3 a{0, 0, 0}, b{1, 0, 0}, c{0, 0, 1}; WeaponShape::Apply(a, b, c, true);
    CHECK(std::fabs(b.z) < 0.01f);
    Reset();
}
TEST(shape_parse_keys) {
    CHECK(WeaponShape::ParseKey("weight.on", 1)); CHECK(WeaponShape::sWeightOn.load());
    CHECK(WeaponShape::ParseKey("recoil.scale", 9)); CHECK(WeaponShape::sRecoilScale.load() <= 3.f);
    CHECK(!WeaponShape::ParseKey("dropOnRelease", 1));
    Reset();
}
TEST(shape_support_hand_steers_barrel_only_while_gripping) {
    Reset(); WeaponShape::sSupportOn = true; WeaponShape::SetWeaponClass("TdWeapon_Rifle_Test");   // двуручное: у пистолета вторая рука прицел не ведёт
    const float muzzle[3] = {50.f, 0.f, 0.f}; WeaponShape::SetMuzzle(true, muzzle);
    const float near0[3] = {6.f, 4.f, 0.f};            // рядом с точкой опоры (6 см вперёд от кисти)
    V3 w{0, 0, 0}, f{1, 0, 0}, n{0, 0, 1};
    WeaponShape::SetSupport(true, near0, 0.f); WeaponShape::Apply(w, f, n, true);
    { V3 a{0, 0, 0}, b{1, 0, 0}, c{0, 0, 1}; WeaponShape::Apply(a, b, c, true); CHECK(std::fabs(b.y) < 1e-3f); }   // без грипа руль не вмешивается
    WeaponShape::SetSupport(true, near0, 1.f);
    for (int i = 0; i < 40; ++i) { V3 a{0, 0, 0}, b{1, 0, 0}, c{0, 0, 1}; WeaponShape::Apply(a, b, c, true); std::this_thread::sleep_for(std::chrono::milliseconds(8)); }
    const float far1[3] = {6.f, 14.f, 0.f};            // опорная кисть сдвинулась вбок на 10 см
    WeaponShape::SetSupport(true, far1, 1.f);
    V3 a{0, 0, 0}, b{1, 0, 0}, c{0, 0, 1};
    for (int i = 0; i < 80; ++i) { a = {0, 0, 0}; b = {1, 0, 0}; c = {0, 0, 1}; WeaponShape::Apply(a, b, c, true); std::this_thread::sleep_for(std::chrono::milliseconds(8)); }
    CHECK(std::fabs(b.y) > 0.05f);                      // ствол повернулся за опорной рукой
    WeaponShape::SetSupport(true, far1, 0.f);              // грип отпущен (hybrid: долгое удержание = hold) — вес уходит
    for (int i = 0; i < 120; ++i) { a = {0, 0, 0}; b = {1, 0, 0}; c = {0, 0, 1}; WeaponShape::Apply(a, b, c, true); std::this_thread::sleep_for(std::chrono::milliseconds(8)); }
    CHECK(std::fabs(b.y) < 0.02f);
    Reset();
}
TEST(rifle_support_uses_weapon_length_and_releases_for_occupied_hand) {
    Reset(); WeaponShape::sSupportOn = true; WeaponShape::SetWeaponClass("TdWeapon_AssaultRifle_FNSCARL");
    const float muzzle[3] = {55.f, 0.f, 0.f}, left[3] = {30.f, 3.f, 0.f};
    WeaponShape::SetMuzzle(true, muzzle);
    auto frames = [&](float grip, bool occupied, int n) {
        WeaponShape::SetSupport(true, left, grip, occupied);
        for (int i = 0; i < n; ++i) { V3 w{0,0,0}, f{1,0,0}, p{0,0,1}; WeaponShape::Apply(w,f,p,true); std::this_thread::sleep_for(std::chrono::milliseconds(8)); }
    };
    frames(0.f, false, 3); frames(1.f, false, 30);
    CHECK(WeaponShape::SupportWeight() > 0.9f);
    CHECK(WeaponShape::OffhandWeight() > 0.9f);
    frames(1.f, true, 45);
    CHECK(WeaponShape::SupportWeight() < 0.05f);
    frames(0.f, false, 3); WeaponShape::SetMuzzle(false, muzzle); frames(1.f, false, 30);
    CHECK(WeaponShape::SupportWeight() < 0.05f);
    Reset();
}
TEST(rifle_support_does_not_rotate_when_hands_are_closer_than_five_cm) {
    Reset(); WeaponShape::sSupportOn = true; WeaponShape::SetWeaponClass("TdWeapon_AssaultRifle_FNSCARL");
    const float muzzle[3] = {20.f, 0.f, 0.f}, near0[3] = {3.f, 0.f, 0.f}, near1[3] = {0.f, 3.f, 0.f};
    WeaponShape::SetMuzzle(true, muzzle);
    auto frames = [&](const float* p, float grip, int n) {
        WeaponShape::SetSupport(true, p, grip);
        for (int i = 0; i < n; ++i) { V3 w{0,0,0}, f{1,0,0}, n{0,0,1}; WeaponShape::Apply(w,f,n,true); std::this_thread::sleep_for(std::chrono::milliseconds(8)); }
    };
    frames(near0, 0.f, 3); frames(near0, 1.f, 30); frames(near1, 1.f, 10);
    CHECK(WeaponShape::SupportWeight() > 0.9f);
    CHECK(WeaponShape::SupportAimAngleDeg() < 0.1);
    Reset();
}
TEST(rifle_release_blends_aim_back_to_leading_hand) {
    Reset(); WeaponShape::sSupportOn = true; WeaponShape::SetWeaponClass("TdWeapon_AssaultRifle_FNSCARL");
    const float muzzle[3] = {55,0,0}, begin[3] = {30,0,0}, turned[3] = {30,8,0};
    WeaponShape::SetMuzzle(true, muzzle);
    auto frames = [&](const float* p, float grip, int n) {
        WeaponShape::SetSupport(true, p, grip);
        for (int i = 0; i < n; ++i) { V3 w{0,0,0}, f{1,0,0}, p0{0,0,1}; WeaponShape::Apply(w,f,p0,true); std::this_thread::sleep_for(std::chrono::milliseconds(8)); }
    };
    frames(begin, 0, 3); frames(begin, 1, 30); frames(turned, 1, 15);
    const double before = WeaponShape::SupportAimAngleDeg(); CHECK(before > 5);
    frames(turned, 0, 1); const double first = WeaponShape::SupportAimAngleDeg();
    CHECK(first > before * 0.75 && first < before);
    frames(turned, 0, 45); CHECK(WeaponShape::SupportAimAngleDeg() < 0.1);
    WeaponShape::sSupportOn = false; Reset();
}
TEST(shape_weight_is_relative_to_body_origin_no_lag_when_body_moves) {
    Reset(); WeaponShape::sWeightOn = true;
    const double o0[3] = {0, 0, 0}, o1[3] = {500, 0, 0};
    WeaponShape::SetOrigin(o0); V3 w{0, 0, 0}, f{1, 0, 0}, n{0, 0, 1}; WeaponShape::Apply(w, f, n, true);
    WeaponShape::SetOrigin(o1); V3 a{500, 0, 0}, b{1, 0, 0}, c{0, 0, 1}; WeaponShape::Apply(a, b, c, true);   // тело и рука сместились вместе на 5 м
    CHECK(std::fabs(a.x - 500.f) < 1e-3f);       // оружие не отстаёт от тела
    WeaponShape::ClearOrigin(); Reset();
}
TEST(shape_visual_pass_applies_delta_to_its_own_input) {
    Reset(); WeaponShape::sWeightOn = true;
    V3 w{0, 0, 0}, f{1, 0, 0}, n{0, 0, 1}; WeaponShape::Apply(w, f, n, true);
    V3 a{50, 0, 0}, b{1, 0, 0}, c{0, 0, 1}; WeaponShape::Apply(a, b, c, true);   // отстаёт: дельта отрицательная
    const float lag = a.x - 50.f; CHECK(lag < 0.f);
    V3 d{80, 0, 0}, e{1, 0, 0}, g{0, 0, 1}; WeaponShape::Apply(d, e, g, false);  // другой вход визуального прохода: та же дельта
    CHECK(std::fabs((d.x - 80.f) - lag) < 1e-3f);
    Reset();
}
TEST(shape_support_works_with_body_origin) {   // ревью п.1: sup был абсолютным при target относительно плеча
    Reset(); WeaponShape::sSupportOn = true; WeaponShape::SetWeaponClass("TdWeapon_Rifle_Test");
    const double org[3] = {1000, 2000, 300}; WeaponShape::SetOrigin(org);
    const float muzzle[3] = {1050, 2000, 300}; WeaponShape::SetMuzzle(true, muzzle);
    const float near0[3] = {1000 + 6.f, 2000 + 4.f, 300.f};
    V3 w{1000, 2000, 300}, f{1, 0, 0}, n{0, 0, 1};
    WeaponShape::SetSupport(true, near0, 0.f); WeaponShape::Apply(w, f, n, true);
    WeaponShape::SetSupport(true, near0, 1.f);
    for (int i = 0; i < 40; ++i) { V3 a{1000, 2000, 300}, b{1, 0, 0}, c{0, 0, 1}; WeaponShape::Apply(a, b, c, true); std::this_thread::sleep_for(std::chrono::milliseconds(8)); }
    const float far1[3] = {1000 + 6.f, 2000 + 14.f, 300.f}; WeaponShape::SetSupport(true, far1, 1.f);
    V3 a{}, b{}, c{};
    for (int i = 0; i < 80; ++i) { a = {1000, 2000, 300}; b = {1, 0, 0}; c = {0, 0, 1}; WeaponShape::Apply(a, b, c, true); std::this_thread::sleep_for(std::chrono::milliseconds(8)); }
    CHECK(std::fabs(b.y) > 0.05f);
    WeaponShape::ClearOrigin(); Reset();
}
TEST(shape_recoil_raises_barrel_even_when_palm_is_horizontal) {   // ревью п.2: ладонь вбок (N=Y), ствол вдоль +X
    Reset(); WeaponShape::sRecoilOn = true; WeaponShape::sRecoilScale = 1.f;
    V3 w{0, 0, 0}, f{1, 0, 0}, n{0, 1, 0}; WeaponShape::Apply(w, f, n, true);
    WeaponShape::OnShot("TdWeapon_Pistol_Colt1911");
    float maxZ = 0, minZ = 0;
    for (int i = 0; i < 25; ++i) { V3 a{0, 0, 0}, b{1, 0, 0}, c{0, 1, 0}; WeaponShape::Apply(a, b, c, true); maxZ = std::max(maxZ, b.z); minZ = std::min(minZ, b.z); std::this_thread::sleep_for(std::chrono::milliseconds(8)); }
    CHECK(maxZ > 0.02f); CHECK(minZ > -0.01f);   // только вверх, без обратного хода вниз
    Reset(); WeaponShape::sRecoilOn = true;
    V3 w2{0, 0, 0}, f2{1, 0, 0}, n2{0, -1, 0}; WeaponShape::Apply(w2, f2, n2, true);   // ладонь в другую сторону — тот же знак
    WeaponShape::OnShot("TdWeapon_Pistol_Colt1911"); float mz = 0;
    for (int i = 0; i < 25; ++i) { V3 a{0, 0, 0}, b{1, 0, 0}, c{0, -1, 0}; WeaponShape::Apply(a, b, c, true); mz = std::max(mz, b.z); std::this_thread::sleep_for(std::chrono::milliseconds(8)); }
    CHECK(mz > 0.02f);
    Reset();
}
TEST(shape_nan_wrist_gives_no_correction) {   // ревью п.6
    Reset(); WeaponShape::sWeightOn = true;
    V3 w{0, 0, 0}, f{1, 0, 0}, n{0, 0, 1}; WeaponShape::Apply(w, f, n, true);
    V3 a{NAN, 0, 0}, b{1, 0, 0}, c{0, 0, 1}; WeaponShape::Apply(a, b, c, true);
    V3 d{10, 0, 0}, e{1, 0, 0}, g{0, 0, 1}; WeaponShape::Apply(d, e, g, false);
    CHECK(std::isfinite(d.x) && std::fabs(d.x - 10.f) < 1e-3f);
    Reset();
}
TEST(shape_weight_class_follows_set_weapon_class_without_shots) {   // ревью п.4
    Reset(); WeaponShape::sWeightOn = true; WeaponShape::sStrength = 1.f;
    auto lag = [&](const char* cls) { Reset(); WeaponShape::sWeightOn = true; WeaponShape::SetWeaponClass(cls); V3 w{0, 0, 0}, f{1, 0, 0}, n{0, 0, 1}; WeaponShape::Apply(w, f, n, true);
        std::this_thread::sleep_for(std::chrono::milliseconds(20)); V3 a{50, 0, 0}, b{1, 0, 0}, c{0, 0, 1}; WeaponShape::Apply(a, b, c, true); return 50.f - a.x; };
    CHECK(lag("mp_weapon_lmg") > lag("mp_weapon_semipistol"));   // тяжёлое отстаёт сильнее лёгкого
    Reset();
}
// 31.10: пистолет — опорная кисть всегда в одной точке относительно ведущей (база + настройка), прицел не ведёт, зона хвата +30%.
static void ZeroOffhand() { for (auto& v : WeaponShape::sOffPos) v = 0.f; for (auto& v : WeaponShape::sOffRot) v = 0.f; }   // пользовательские умолчания в тестах не участвуют
static void PistolFrames(int n, const float* leftReal, float grip, V3 leadPos = V3{0, 0, 0}, int lead = 1) {
    WeaponShape::SetSupport(true, leftReal, grip);
    for (int i = 0; i < n; ++i) { V3 w = leadPos, f{1, 0, 0}, nn{0, 0, 1}; WeaponShape::Apply(w, f, nn, true); WeaponShape::SetLeadFinal(w, f, nn);
        V3 lw{leftReal[0], leftReal[1], leftReal[2]}, lf{1, 0, 0}, ln{0, 0, 1}; WeaponShape::AttachSupport(lw, lf, ln, true, lead); std::this_thread::sleep_for(std::chrono::milliseconds(8)); }
}
TEST(pistol_offhand_always_snaps_to_the_same_spot_and_does_not_steer) {
    Reset(); ZeroOffhand(); WeaponShape::sSupportOn = true; WeaponShape::SetWeaponClass("TdWeapon_Pistol_Colt1911");
    const float real1[3] = {3.f, 2.f, 12.f};                                       // рука подошла сбоку-сверху, не точно в точку
    PistolFrames(5, real1, 0.f); PistolFrames(30, real1, 1.f);                    // сначала рука подходит без грипа, потом грип
    CHECK(WeaponShape::OffhandAttached());
    V3 lw{3, 2, 12}, lf{1, 0, 0}, ln{0, 0, 1}; CHECK(WeaponShape::AttachSupport(lw, lf, ln, true, 1));
    CHECK(std::fabs(lw.x) < 0.3f && std::fabs(lw.y) < 0.3f && std::fabs(lw.z - 9.f) < 0.3f);   // место хвата не зависит от того, где была рука
    CHECK(ln.z < -0.9f);                                                                       // ладонь развёрнута к ведущей (180° вокруг пальцев)
    V3 a{0, 0, 0}, b{1, 0, 0}, c{0, 0, 1}; WeaponShape::Apply(a, b, c, true); CHECK(std::fabs(b.y) < 1e-3f && std::fabs(b.z) < 1e-3f);   // прицел не ведёт
    PistolFrames(5, real1, 1.f, V3{50, 0, 0});                                                   // ведущую сдвинули на 50 см
    V3 lw2{53, 2, 12}, lf2{1, 0, 0}, ln2{0, 0, 1}; CHECK(WeaponShape::AttachSupport(lw2, lf2, ln2, true, 1));
    CHECK(std::fabs(lw2.x - 50.f) < 0.3f && std::fabs(lw2.z - 9.f) < 0.3f);
    Reset();
}
TEST(pistol_support_mirrors_side_offset_for_a_left_leading_grip) {
    for (int lead = 0; lead < 2; ++lead) {
        Reset();
        ZeroOffhand();
        WeaponShape::sSupportOn = true;
        WeaponShape::SetWeaponClass("TdWeapon_Pistol_Colt1911");
        WeaponShape::sOffPos[2] = 2.f;
        const float real[3] = {0.f, 0.f, 9.f};
        PistolFrames(5, real, 0.f, V3{}, lead);
        PistolFrames(35, real, 1.f, V3{}, lead);
        V3 w{0, 0, 9}, f{1, 0, 0}, n{0, 0, 1};
        CHECK(WeaponShape::AttachSupport(w, f, n, true, lead));
        CHECK_NEAR(w.y, lead ? 2.f : -2.f, .3f);
    }
    WeaponShape::ResetOffhand();
    Reset();
}
TEST(pistol_offhand_zone_is_30_percent_bigger_and_far_hand_releases) {
    Reset(); ZeroOffhand(); WeaponShape::sSupportOn = true; WeaponShape::SetWeaponClass("TdWeapon_Pistol_Colt1911");
    const float edge[3] = {0.f, 0.f, 9.f + 11.f};                                  // 11 см от точки хвата: раньше (9 см) не брал, теперь (11.7 см) берёт
    PistolFrames(5, edge, 0.f); PistolFrames(30, edge, 1.f);
    CHECK(WeaponShape::OffhandAttached());
    const float far1[3] = {0.f, 0.f, 9.f + 40.f};                                  // ушла дальше 26 см
    PistolFrames(60, far1, 1.f);
    CHECK(!WeaponShape::OffhandAttached());
    Reset();
}
TEST(pistol_offhand_user_offset_moves_attached_hand_in_its_own_axes) {
    Reset(); ZeroOffhand(); WeaponShape::sSupportOn = true; WeaponShape::SetWeaponClass("TdWeapon_Pistol_Colt1911");
    const float real1[3] = {0.f, 0.f, 9.f}; PistolFrames(5, real1, 0.f); PistolFrames(30, real1, 1.f);
    WeaponShape::sOffPos[0] = 2.f; WeaponShape::sOffRot[2] = 90.f;
    V3 lw{0, 0, 9}, lf{1, 0, 0}, ln{0, 0, 1}; CHECK(WeaponShape::AttachSupport(lw, lf, ln, true, 1));
    CHECK(std::fabs(lw.x - 2.f) < 0.3f && std::fabs(lw.z - 9.f) < 0.3f);          // +2 см вдоль пальцев кисти
    CHECK(std::fabs(lf.x - 1.f) < 1e-3f);                                          // крен вокруг оси пальцев: пальцы смотрят туда же
    CHECK(std::fabs(ln.z) < 0.1f);                                                  // а ладонь повернулась на 90°
    CHECK(WeaponShape::OffhandWeight() > 0.9f);
    WeaponShape::ResetOffhand(); CHECK(WeaponShape::sOffCurl.load() == 0.6f && WeaponShape::sOffPos[0].load() == 1.f && WeaponShape::sOffRot[1].load() == 5.f);   // сохранённые умолчания пользователя
    Reset();
}
// 31.10: зона подбора оружия с пола и множитель отдачи при хвате второй рукой — параметры
TEST(shape_recoil_random_and_support_keys_parse_and_clamp) {
    CHECK(WeaponShape::ParseKey("recoil.random", 2.f)); CHECK(WeaponShape::sRecoilRandom.load() == 2.f);
    CHECK(WeaponShape::ParseKey("recoil.support", 0.25f)); CHECK(WeaponShape::sRecoilSupport.load() == 0.25f);
    CHECK(WeaponShape::ParseKey("recoil.random", 99.f)); CHECK(WeaponShape::sRecoilRandom.load() <= 3.f);
    WeaponShape::ParseKey("recoil.random", 1.f); WeaponShape::ParseKey("recoil.support", 0.5f);
}

TEST(rifle_hand_remains_attached_to_weapon_until_grip_release) {
    Reset(); WeaponShape::sSupportOn = true; WeaponShape::SetWeaponClass("TdWeapon_AssaultRifle_FNSCARL");
    const float muzzle[3]={55,0,0}, begin[3]={38,0,0}, moved[3]={38,60,0}; WeaponShape::SetMuzzle(true,muzzle);
    auto step=[&](const float* pos,float grip,int count) {
        WeaponShape::SetSupport(true,pos,grip);
        for(int i=0;i<count;++i) { V3 w{0,0,0},f{1,0,0},p{0,0,1}; WeaponShape::Apply(w,f,p,true); WeaponShape::SetLeadFinal(w,f,p); V3 lw{pos[0],pos[1],pos[2]},lf{1,0,0},lp{0,0,1}; WeaponShape::AttachSupport(lw,lf,lp,true, 1); std::this_thread::sleep_for(std::chrono::milliseconds(8)); }
    };
    step(begin,0,3); step(begin,1,30); CHECK(WeaponShape::OffhandAttached()); CHECK(WeaponShape::NativeOffhandWeight()>0.9f);
    step(moved,1,45); CHECK(WeaponShape::SupportWeight()>0.9f); CHECK(WeaponShape::OffhandAttached());
    V3 w{38,60,0},f{1,0,0},p{0,0,1}; CHECK(WeaponShape::AttachSupport(w,f,p,false, 1)); CHECK(std::fabs(w.y-60)>1);
    step(moved,0,45); CHECK(WeaponShape::SupportWeight()<0.05f); CHECK(!WeaponShape::OffhandAttached()); CHECK(WeaponShape::NativeOffhandWeight()<0.05f);
    step(begin,0,3); step(begin,1,30); CHECK(WeaponShape::OffhandAttached());
    WeaponShape::SetSupport(false,begin,1); V3 rw{0,0,0},rf{1,0,0},rp{0,0,1}; WeaponShape::Apply(rw,rf,rp,true); WeaponShape::SetLeadFinal(rw,rf,rp);
    V3 lw{38,0,0},lf{1,0,0},lp{0,0,1}; CHECK(!WeaponShape::AttachSupport(lw,lf,lp,true, 1)); CHECK(!WeaponShape::OffhandAttached());
    WeaponShape::sSupportOn=false; Reset();
}

TEST(rifle_quick_regrab_recaptures_new_support_position) {   // прежний режим «как взял — так держит» (weapon.offhand.lgFixed=0)
    WeaponShape::sLgFixed = 0.f; Reset(); WeaponShape::sSupportOn=true; WeaponShape::SetWeaponClass("TdWeapon_AssaultRifle_FNSCARL");
    const float muzzle[3]={55,0,0},first[3]={20,0,0},next[3]={35,0,0}; WeaponShape::SetMuzzle(true,muzzle);
    auto sample=[&](const float* p,float g,int count){for(int i=0;i<count;++i){WeaponShape::SetSupport(true,p,g);V3 w{0,0,0},f{1,0,0},n{0,0,1};WeaponShape::Apply(w,f,n,true);WeaponShape::SetLeadFinal(w,f,n); V3 l{p[0],p[1],p[2]},lf{1,0,0},ln{0,0,1};WeaponShape::AttachSupport(l,lf,ln,true, 1);std::this_thread::sleep_for(std::chrono::milliseconds(8));}};
    sample(first,0,3); sample(first,1,30); sample(next,0,1); sample(next,1,30);
    V3 l{35,0,0},lf{1,0,0},ln{0,0,1}; CHECK(WeaponShape::AttachSupport(l,lf,ln,false, 1)); CHECK(std::fabs(l.x-35)<1);
    WeaponShape::sSupportOn=false;Reset(); WeaponShape::sLgFixed = 1.f;
}
TEST(rifle_support_hand_goes_to_fixed_place_wherever_it_was_taken) {   // 12.11: длинное оружие — кисть всегда под стволом в одном месте
    WeaponShape::ResetLongGun(); Reset(); WeaponShape::sSupportOn=true; WeaponShape::SetWeaponClass("TdWeapon_Heavy_TestGun");
    const float muzzle[3]={60,0,0}; WeaponShape::SetMuzzle(true,muzzle);
    float xs[2] = {};
    const float takes[2][3] = {{24,0,0},{31,0,0}};   // 29.11: хват берётся только у заданного места (радиус 8 см), в пределах него положение всегда одно
    for (int t = 0; t < 2; ++t) {
        auto sample=[&](const float* p,float g,int count){for(int i=0;i<count;++i){WeaponShape::SetSupport(true,p,g);V3 w{0,0,0},f{1,0,0},n{0,0,1};WeaponShape::Apply(w,f,n,true);WeaponShape::SetLeadFinal(w,f,n); V3 l{p[0],p[1],p[2]},lf{1,0,0},ln{0,0,1};WeaponShape::AttachSupport(l,lf,ln,true, 1); std::this_thread::sleep_for(std::chrono::milliseconds(14));}};
        sample(takes[t],0,3); sample(takes[t],1,40);
        V3 l{takes[t][0],takes[t][1],takes[t][2]},lf{1,0,0},ln{0,0,1}; CHECK(WeaponShape::AttachSupport(l,lf,ln,false, 1)); xs[t] = (float)l.x;
        sample(takes[t],0,60);
    }
    CHECK(std::fabs(xs[0]-xs[1])<0.5f); CHECK(std::fabs(xs[0]-(60*0.45f-8.5f))<1.0f);
    WeaponShape::sSupportOn=false; Reset();
}

TEST(weapon_config_restore_defaults_before_profile_reload) {
    WeaponShape::ParseKey("weight.on",1); WeaponShape::ParseKey("support.on",1); WeaponShape::ParseKey("recoil.on",1); WeaponShape::ParseKey("weight.rotation",1.2); WeaponShape::ParseKey("recoil.random",2);
    WeaponShape::RestoreDefaults();
    CHECK(!WeaponShape::sWeightOn.load()); CHECK(!WeaponShape::sSupportOn.load()); CHECK(!WeaponShape::sRecoilOn.load());
    CHECK_NEAR(WeaponShape::sRotationScale.load(),0.25,1e-6); CHECK_NEAR(WeaponShape::sRecoilRandom.load(),1,1e-6);
    CHECK(WeaponShape::ParseKey("weight.on",1)); CHECK(WeaponShape::sWeightOn.load()); WeaponShape::RestoreDefaults(); WeaponShape::Reset();
}

// 29.11 (HMD 14:09): двуручное оружие садилось «каждый раз по-разному и чаще не там» — место хвата фиксировалось по первому сырому отсчёту дула.
// Теперь дуло усредняется с момента взятия оружия (вторая рука ещё не рядом): шум в первых кадрах не должен менять место посадки.
TEST(rifle_grip_ignores_noisy_first_muzzle_samples) {
    WeaponShape::ResetLongGun(); Reset(); WeaponShape::sSupportOn=true; WeaponShape::SetWeaponClass("TdWeapon_Heavy_TestGun");
    const float bad[3]={20,0,0}, good[3]={60,0,0}; const float hand[3]={30,0,0};
    auto tick=[&](const float* mz,float g,int count){for(int i=0;i<count;++i){WeaponShape::SetMuzzle(true,mz);WeaponShape::SetSupport(true,hand,g);V3 w{0,0,0},f{1,0,0},n{0,0,1};WeaponShape::Apply(w,f,n,true);WeaponShape::SetLeadFinal(w,f,n); V3 l{hand[0],hand[1],hand[2]},lf{1,0,0},ln{0,0,1};WeaponShape::AttachSupport(l,lf,ln,true, 1);std::this_thread::sleep_for(std::chrono::milliseconds(14));}};
    tick(bad,0,2); tick(good,0,60); tick(good,1,40);   // шум 2 кадра, потом честное дуло в покое, затем вторая рука
    V3 l{hand[0],hand[1],hand[2]},lf{1,0,0},ln{0,0,1}; CHECK(WeaponShape::AttachSupport(l,lf,ln,false, 1));
    CHECK(std::fabs(l.x-(60*0.45f-8.5f))<2.0f);   // место по настоящему дулу 60, а не по сырому 20
    WeaponShape::sSupportOn=false; Reset();
}
