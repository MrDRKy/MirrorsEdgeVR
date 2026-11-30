#include "harness.hpp"
#include "../core/sniper_laser.hpp"
#include "../core/weapon_aim.hpp"
#include <cmath>

using namespace mevr;

namespace {
uint32_t ARGB(uint32_t a) { return (a << 24) | 0x00FF3030; }   // красный лазер, меняется только альфа
}

TEST(sniper_laser_ray_end_on_hit_is_hit_point_with_length) {
    const float mz[3] = {100.f, 0.f, 0.f}, dir[3] = {1.f, 0.f, 0.f}, hit[3] = {600.f, 0.f, 0.f};
    const LaserRay r = LaserRayEnd(mz, dir, true, hit, 100000.f);
    CHECK(r.ok);
    CHECK(std::fabs(r.end[0] - 600.f) < 1e-4f && std::fabs(r.end[1]) < 1e-6f && std::fabs(r.end[2]) < 1e-6f);
    CHECK(std::fabs(r.len - 500.f) < 1e-3f);
}

TEST(sniper_laser_ray_miss_extends_to_max_distance_along_normalized_dir) {
    const float mz[3] = {0.f, 0.f, 0.f}, dir[3] = {0.f, 0.f, 2.f};   // не единичный: нормализация обязательна
    const LaserRay r = LaserRayEnd(mz, dir, false, nullptr, 10000.f);
    CHECK(!r.ok);
    CHECK(std::fabs(r.len - 10000.f) < 1e-3f);
    CHECK(std::fabs(r.end[2] - 10000.f) < 1e-2f);
}

TEST(sniper_laser_ray_bad_dir_and_nan_hit_are_miss_at_muzzle) {
    const float mz[3] = {10.f, 20.f, 30.f};
    const float zero[3] = {0.f, 0.f, 0.f};
    const LaserRay a = LaserRayEnd(mz, zero, false, nullptr, 5000.f);
    CHECK(!a.ok);
    for (int i = 0; i < 3; ++i) CHECK(std::fabs(a.end[i] - mz[i]) < 1e-5f);   // без направления луч нулевой длины
    const float nanHit[3] = {0.f, 0.f, std::nanf("")};
    const float dir[3] = {1.f, 0.f, 0.f};
    const LaserRay b = LaserRayEnd(mz, dir, true, nanHit, 5000.f);   // NaN-точка «попадания» = промах
    CHECK(!b.ok);
    CHECK(std::fabs(b.end[0] - 5010.f) < 1e-2f);
}

TEST(sniper_laser_fade_is_one_near_and_clamped_far) {
    CHECK(LaserFade(5.f, 30.f, 500.f, 0.45f) == 1.f);
    CHECK(LaserFade(-1.f, 30.f, 500.f, 0.45f) == 1.f);
    const float mid = LaserFade(265.f, 30.f, 500.f, 0.45f);   // середина диапазона
    CHECK(std::fabs(mid - (1.f + (0.45f - 1.f) * 0.5f)) < 1e-4f);
    CHECK(LaserFade(500.f, 30.f, 500.f, 0.45f) == 0.45f);
    CHECK(LaserFade(5000.f, 30.f, 500.f, 0.45f) == 0.45f);
    CHECK(LaserFade(100.f, 30.f, 20.f, 0.45f) == 1.f);   // кривой диапазон — без затухания
    CHECK(LaserFade(100.f, 30.f, 500.f, 1.f) == 1.f);    // fadeMin >= 1 — без затухания
}

TEST(sniper_laser_clip_keeps_segment_in_front_and_rejects_behind) {
    Vec3 a{0.f, 0.f, -2.f}, b{1.f, 2.f, -3.f};   // оба перед глазом (z < nearZ)
    CHECK(ClipSegNearZ(a, b, -0.06f));
    CHECK(std::fabs(a.z + 2.f) < 1e-6f && std::fabs(b.z + 3.f) < 1e-6f);
    Vec3 c{0.f, 0.f, 1.f}, d{1.f, 1.f, 2.f};   // оба за глазом
    CHECK(!ClipSegNearZ(c, d, -0.06f));
    Vec3 e{0.f, 0.f, -1.f}, f{0.f, 0.f, 1.f};   // пересекает плоскость: точка e обрезается к nearZ
    CHECK(ClipSegNearZ(e, f, -0.06f));
    CHECK(std::fabs(f.z + 0.06f) < 1e-6f);   // за плоскость зашла f: она и обрезается, e (перед глазом) не трогается
    CHECK(std::fabs(e.z + 1.f) < 1e-6f);
    CHECK(std::fabs(f.x) < 1e-6f);
}

TEST(sniper_laser_project_eye_point_matches_menu_projection) {
    // та же формула, что ProjectPointToEye для точки перед глазом (fov ±45°, панель 1000x1000)
    const QuadVert v = ProjectEyePoint({0.f, 0.f, -1.f}, -1.f, 1.f, 1.f, -1.f, 0.f, 0.f, 1000.f, 1000.f);
    CHECK(std::fabs(v.x - 500.f) < 1e-3f);
    CHECK(std::fabs(v.y - 500.f) < 1e-3f);
    CHECK(std::fabs(v.rhw - 1.f) < 1e-5f);
    const QuadVert w = ProjectEyePoint({0.5f, 0.5f, -1.f}, -1.f, 1.f, 1.f, -1.f, 0.f, 0.f, 1000.f, 1000.f);
    CHECK(std::fabs(w.x - 750.f) < 1e-3f);   // x вправо
    CHECK(std::fabs(w.y - 250.f) < 1e-3f);   // y вверх
}

TEST(sniper_laser_strip_is_perpendicular_quad_with_end_colors) {
    const QuadVert a{100.f, 500.f, 2.f, 0.f, 0.f}, b{700.f, 500.f, 4.f, 0.f, 0.f};
    LaserVert v[4];
    CHECK(LaserStrip(a, b, 2.f, ARGB(200), ARGB(100), v));
    CHECK(std::fabs(v[0].x - 100.f) < 1e-5f && std::fabs(v[0].y - 502.f) < 1e-5f);   // перпендикуляр ±2 px
    CHECK(std::fabs(v[1].x - 100.f) < 1e-5f && std::fabs(v[1].y - 498.f) < 1e-5f);
    CHECK(std::fabs(v[2].x - 700.f) < 1e-5f && std::fabs(v[2].y - 498.f) < 1e-5f);
    CHECK(std::fabs(v[3].x - 700.f) < 1e-5f && std::fabs(v[3].y - 502.f) < 1e-5f);
    CHECK(v[0].c == ARGB(200) && v[3].c == ARGB(100));
    CHECK(std::fabs(v[0].rhw - 2.f) < 1e-6f && std::fabs(v[2].rhw - 4.f) < 1e-6f);   // глубина концов сохранена
}

TEST(sniper_laser_strip_rejects_degenerate_and_bad_input) {
    const QuadVert a{100.f, 500.f, 2.f, 0.f, 0.f};
    LaserVert v[4];
    CHECK(!LaserStrip(a, a, 2.f, 0xFFFFFFFFu, 0xFFFFFFFFu, v));                      // нулевая длина
    CHECK(!LaserStrip(a, {700.f, 500.f, -1.f, 0.f, 0.f}, 2.f, 0xFFFFFFFFu, 0xFFFFFFFFu, v));   // кривой rhw
    CHECK(!LaserStrip(a, {700.f, 500.f, 2.f, 0.f, 0.f}, 0.f, 0xFFFFFFFFu, 0xFFFFFFFFu, v));    // нулевая ширина
    CHECK(!LaserStrip(a, {std::nanf(""), 500.f, 2.f, 0.f, 0.f}, 2.f, 0xFFFFFFFFu, 0xFFFFFFFFu, v));
}

TEST(sniper_laser_dot_fan_is_center_plus_closed_ring) {
    LaserVert v[18];
    const int n = LaserDotFan(300.f, 400.f, 1.5f, 5.f, 0x80FF0000u, v);
    CHECK(n == 18);
    CHECK(std::fabs(v[0].x - 300.f) < 1e-6f && std::fabs(v[0].y - 400.f) < 1e-6f && v[0].c == 0x80FF0000u);
    for (int i = 1; i < 18; ++i) {
        const float dx = v[i].x - 300.f, dy = v[i].y - 400.f;
        CHECK(std::fabs(std::sqrt(dx * dx + dy * dy) - 5.f) < 1e-3f);   // кольцо радиуса 5 px
    }
    CHECK(std::fabs(v[17].x - v[1].x) < 1e-4f && std::fabs(v[17].y - v[1].y) < 1e-4f);   // кольцо замкнуто
    CHECK(LaserDotFan(300.f, 400.f, 1.5f, 0.4f, 0xFFFFFFFFu, v) == 0);   // радиус меньше пикселя — не рисуем
}

TEST(sniper_laser_ue_point_converts_to_traversal_metres) {
    const float p[3] = {300.f, 200.f, 100.f};   // UE: 3 м вперёд, 2 м вправо, 1 м вверх
    const Vec3 v = UePointM(p, 100.f);
    CHECK(std::fabs(v.x - 2.f) < 1e-5f);    // X вправо = UE Y
    CHECK(std::fabs(v.y - 1.f) < 1e-5f);    // Y вверх = UE Z
    CHECK(std::fabs(v.z + 3.f) < 1e-5f);    // -Z вперёд = -UE X
    const Vec3 s = UePointM(p, 0.f);        // нулевой масштаб — считаем 100
    CHECK(std::fabs(s.x - 2.f) < 1e-5f);
}

// --- 30.11 (задача SNIPER): лазер упирается в невидимую коллизию (лог 651 с: «попал: StaticMeshActor
// длина=0 см» — невидимый меш прямо у дула в снайперском гнезде). Политика: невидимые (bHidden)
// препятствия перешагиваем повторной трассой, точку ставим на первом ВИДИМОМ попадании.
TEST(sniper_laser_pick_first_visible_hit) {
    LaserTraceHit h[3];
    h[0].hit = true; h[0].hidden = true;  h[0].loc[0] = 50.f;     // невидимая стена у гнезда
    h[1].hit = true; h[1].hidden = false; h[1].loc[0] = 9000.f;   // машина колонны
    h[2].hit = false; h[2].hidden = false;                        // за машиной трасса не нужна
    CHECK(LaserPickVisible(h, 3) == 1);
    LaserTraceHit v[1]; v[0].hit = true; v[0].hidden = false; v[0].loc[0] = 70.f;
    CHECK(LaserPickVisible(v, 1) == 0);    // первое попадание видно — оно и есть точка
}
TEST(sniper_laser_all_hidden_or_miss_is_miss) {
    LaserTraceHit h[2];
    h[0].hit = true; h[0].hidden = true; h[1].hit = true; h[1].hidden = true;
    CHECK(LaserPickVisible(h, 2) == -1);   // всё скрытое — точки не ставим
    LaserTraceHit m[1]; m[0].hit = false;
    CHECK(LaserPickVisible(m, 1) == -1);   // промах
    CHECK(LaserPickVisible(nullptr, 0) == -1);
}
TEST(sniper_laser_skip_start_steps_past_hidden_hit) {
    const float loc[3] = {100.f, 6.f, 0.f}, dir[3] = {1.f, 0.f, 0.f};
    float st[3] = {};
    LaserSkipStart(loc, dir, 40.f, st);
    CHECK(std::fabs(st[0] - 140.f) < 1e-4f && std::fabs(st[1] - 6.f) < 1e-4f && std::fabs(st[2]) < 1e-6f);
    LaserSkipStart(loc, dir, -1.f, st);   // кривой шаг — не сдвигаемся (остаёмся у точки)
    CHECK(std::fabs(st[0] - 100.f) < 1e-4f);
}
// Выстрел «из глаза через ось ствола» (оригинальный путь игры: трасса пули стартует в глазу, а не в
// дуле — GetWeaponStartTraceLocation возвращает камеру): направление = из глаза в далёкую точку оси.
TEST(sniper_laser_eye_through_barrel_dir) {
    using mevr::arm::V3;
    const V3 eye{0.f, 0.f, 0.f}, muzzle{60.f, 0.f, 10.f}; const V3 barrel{1.f, 0.f, 0.f};
    const V3 d = mevr::EyeThroughBarrelDir(eye, muzzle, barrel, 15000.f);
    CHECK(std::fabs(mevr::arm::Len(d) - 1.f) < 1e-5f);              // единичный
    CHECK(d.x > 0.999f);                                            // цель далеко по стволу — почти вдоль ствола
    CHECK(d.z > 0.f);                                               // но из глаза ниже точки: чуть вверх
    const V3 onAxis{100.f, 0.f, 10.f};                              // глаз на оси ствола — направление = ствол
    const V3 e = mevr::EyeThroughBarrelDir(onAxis, muzzle, barrel, 15000.f);
    CHECK(std::fabs(e.x - 1.f) < 1e-4f && std::fabs(e.z) < 1e-4f);
}
