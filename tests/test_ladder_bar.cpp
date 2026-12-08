#include "harness.hpp"
#include "../core/ladder_bar.hpp"
// Замеры пробы [laddergeo] 13.11 (build/runs/laddergeo3_*): первая поверхность вдоль WallNormal от линии ступеней, м; вбок от -0.5 до +0.5 шагом 0.05.
namespace {
using Hits = std::vector<mevr::LadderHit>;
Hits Flat(double d, double halfSpan = 0.5) { Hits h; for (int la = -10; la <= 10; ++la) if (std::fabs(0.05 * la) <= halfSpan + 1e-9) h.push_back({0.05 * la, d}); return h; }
}
TEST(ladder_bar_ladder_sits_just_behind_front_face_not_behind_step_line) {
    // обучение, лестница 28 ступеней: плита лестницы шириной +-0.20 м, передняя грань +0.18 м; старый расчёт ставил стержень на -0.11 (на 29 см глубже грани)
    const double d = mevr::LadderBarDepth(0, Flat(0.18, 0.20));
    CHECK_NEAR(d, 0.15, 1e-9);
    CHECK_NEAR(mevr::LadderBarDepth(0, Flat(0.20, 0.20)), 0.17, 1e-9);   // лестница 4 ступени
}
TEST(ladder_bar_ladder_without_hits_uses_measured_default) {
    CHECK_NEAR(mevr::LadderBarDepth(0, {}), 0.15, 1e-9);
    CHECK_NEAR(mevr::LadderBarDepth(0, Flat(-0.55, 0.20)), 0.15, 1e-9);   // попадание далеко за линией ступеней — не лестница
    CHECK_NEAR(mevr::LadderBarDepth(1, Flat(-0.58)), 0.20, 1e-9);         // стены за трубой нет рядом
}
TEST(ladder_bar_ladder_without_own_collision_stays_in_front_of_the_wall) {
    // Escape_p 15.11, тип 0: у лестницы нет плиты, луч попадает в стену за ней на -8..-1 см от линии ступеней; старый расчёт ставил стержень на -0.04 (в стене) - руки утоплены
    Hits h; const int cm[21] = {-5, -6, -6, -6, -6, -6, -5, -5, -5, -5, -5, -4, -4, -4, -4, -4, -3, -3, -3, -3, -3}; for (int i = 0; i < 21; ++i) h.push_back({0.05 * (i - 10), cm[i] / 100.0});
    CHECK_NEAR(mevr::LadderBarDepth(0, h), 0.15, 1e-9);
    CHECK_NEAR(mevr::LadderBarDepth(0, Flat(0.08)), 0.20, 1e-9);   // стена ближе линии ступеней: не ближе 12 см к стене
}
TEST(ladder_bar_pipe_stands_off_the_wall_and_ignores_pipe_collision) {
    // обучение, труба 1: стена -0.02 м, сама труба (вбок +-0.05) даёт +0.32; принятое положение стержня +0.20 сохраняется
    Hits h = Flat(-0.02); for (auto& q : h) if (std::fabs(q.lateral) < 0.06) q.depth = 0.32;
    CHECK_NEAR(mevr::LadderBarDepth(1, h), 0.20, 1e-9);
    CHECK_NEAR(mevr::LadderBarDepth(1, Flat(-0.02)), 0.20, 1e-9);        // труба 2: у трубы нет коллизии
    CHECK_NEAR(mevr::LadderBarDepth(1, Flat(0.08)), 0.30, 1e-9);         // первый уровень: линия ступеней на 8 см в стене
    CHECK_NEAR(mevr::LadderBarDepth(1, {}), 0.20, 1e-9);
}
TEST(ladder_bar_box_is_a_plate_across_wall_normal) {
    // первый уровень: WallNormal UE (1,0,0) = (0,-1) в мире Traversal; раньше плита стояла поперёк стены (тонкая по x, +-0.37 по z)
    const trav::Box b = mevr::LadderBarBox({-16.32, 53.45, 56.31}, 0.0, -1.0, 0.30, 0.35, 49.9, 56.6);
    CHECK(b.bar);
    CHECK_NEAR(b.max.z - b.min.z, 0.04, 1e-9);
    CHECK_NEAR(b.max.x - b.min.x, 0.74, 1e-9);
    CHECK_NEAR(0.5 * (b.min.z + b.max.z), 56.31 - 0.30, 1e-9);
    CHECK_NEAR(0.5 * (b.min.x + b.max.x), -16.32, 1e-9);
    CHECK_NEAR(b.min.y, 49.9 - 0.3, 1e-9); CHECK_NEAR(b.max.y, 56.6 + 0.8, 1e-9);
}
TEST(ladder_bar_tutorial_pipe_keeps_accepted_position) {
    // обучение, труба: WallNormal UE (0,-1,0) = (-1,0); прежний принятый стержень x[-31.29..-31.25] z[78.53..79.27]
    const trav::Box b = mevr::LadderBarBox({-31.07, 45.5, 78.90}, -1.0, 0.0, mevr::LadderBarDepth(1, Flat(-0.02)), 0.35, 42.64, 48.40);
    CHECK_NEAR(b.min.x, -31.29, 1e-9); CHECK_NEAR(b.max.x, -31.25, 1e-9);
    CHECK_NEAR(b.min.z, 78.53, 1e-9); CHECK_NEAR(b.max.z, 79.27, 1e-9);
}
TEST(ladder_bar_normal_converts_from_ue_and_rejects_zero) {
    double nx = 0, nz = 0;
    CHECK(mevr::LadderNormalFromUe(1.0f, 0.0f, &nx, &nz)); CHECK_NEAR(nx, 0.0, 1e-9); CHECK_NEAR(nz, -1.0, 1e-9);
    CHECK(mevr::LadderNormalFromUe(0.0f, -2.0f, &nx, &nz)); CHECK_NEAR(nx, -1.0, 1e-9); CHECK_NEAR(nz, 0.0, 1e-9);
    CHECK(!mevr::LadderNormalFromUe(0.0f, 0.0f, &nx, &nz));
}
TEST(ladder_bar_pipe_off_a_recessed_wall_uses_native_pipe_depth) {
    // Stormdrain_p 08.12: стена в 23 см ЗА линией ступеней (профиль -23 по всей ширине), стержень вставал на -0.01 — «хватается у стенки».
    // Руки игрока тянулись к трубе в 0.33-0.35 м перед линией; тело на трубе игра ставит в 0.62 м (XYOffsetPipe), как в Edge_p, где труба на 0.30.
    CHECK_NEAR(mevr::LadderBarDepth(1, Flat(-0.23)), 0.30, 1e-9);
    CHECK_NEAR(mevr::LadderBarDepth(1, Flat(-0.02)), 0.20, 1e-9);   // обычная стена у линии — без изменений
}
