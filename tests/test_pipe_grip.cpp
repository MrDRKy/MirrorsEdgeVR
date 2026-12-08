#include "harness.hpp"
#include "../core/pipe_grip.hpp"
#include "../src/shared/gestures/traversal.hpp"
#include "../core/drive_core.hpp"
// Хват вертикальной трубы (TdLadderVolume тип 1): захват цилиндром по пути кисти, точка на поверхности, поза обхвата.
// Труба как в Edge_p: вдоль стены, линия хвата в 0.20 м от стены; здесь стена позади трубы по +x, игрок со стороны -x.
using namespace mevr;
namespace {
using grip::Vec; using grip::Dot;
double Len(Vec a) { return std::sqrt(Dot(a, a)); }
const pipe::Pipe kPipe{1.0, 0.0, -1.0, 0.0, 0.0, 6.0};   // линия хвата x=1.0, нормаль к игроку -x, высота 0..6 м
const double kR = 0.05;
bool Cap(Vec a, Vec b, Vec& an, Vec& n, double grabR = 0.30) { return pipe::Capture(kPipe, a, b, kR, grabR, 80.0, an, n); }
}
TEST(pipe_capture_inside_cylinder_any_height_lands_on_surface_at_hand_height) {
    Vec an, n;
    for (double y : {0.3, 1.7, 4.2, 5.9}) {
        CHECK(Cap({0.85, y, 0.0}, {0.85, y, 0.0}, an, n));        // кисть в 20 см от оси (ось x=1.05)
        CHECK_NEAR(an.y, y, 1e-9);
        CHECK_NEAR(an.x, 1.0, 1e-9); CHECK_NEAR(an.z, 0.0, 1e-9); // передняя поверхность — прежняя линия хвата
        CHECK_NEAR(n.x, -1.0, 1e-9);
    }
}
TEST(pipe_capture_rejects_outside_radius_and_height) {
    Vec an, n;
    CHECK(!Cap({0.70, 1.0, 0.0}, {0.70, 1.0, 0.0}, an, n));       // 35 см от оси
    CHECK(!Cap({1.0, 6.5, 0.0}, {1.0, 6.5, 0.0}, an, n));         // выше трубы
    CHECK(!Cap({1.0, 1.0, 0.0}, {1.0, 1.0, 0.0}, an, n, 0.0));    // ключ 0 — выкл
}
TEST(pipe_capture_sweep_catches_fast_hand_passing_the_pipe_between_frames) {
    Vec an, n;
    // прыжок/падение: кисть пролетела мимо трубы за кадр (оба конца дальше 30 см от оси), путь прошёл в 10 см
    CHECK(Cap({0.95, 2.0, -0.6}, {0.95, 1.6, 0.6}, an, n));
    CHECK(an.y < 2.0 && an.y > 1.6);
    CHECK_NEAR(an.y, 1.8, 1e-6);
    // по высоте: кисть падала сверху в трубу — отрезок обрезается по верху трубы
    CHECK(Cap({0.9, 6.4, 0.0}, {0.9, 5.8, 0.0}, an, n));
    CHECK(an.y <= 6.0 + 1e-9);
}
TEST(pipe_capture_side_hand_wraps_but_never_behind_into_wall) {
    Vec an, n;
    CHECK(Cap({1.05, 1.0, 0.2}, {1.05, 1.0, 0.2}, an, n));        // кисть сбоку трубы
    CHECK_NEAR(n.z, std::sin(80.0 * 3.14159265358979 / 180.0), 1e-9); CHECK(n.x < 0);   // 90° ограничено 80° от нормали: чуть со стороны игрока
    CHECK(Cap({1.2, 1.0, 0.05}, {1.2, 1.0, 0.05}, an, n));        // кисть за трубой (в стене)
    CHECK(n.x < -0.15);                                           // точка всё равно со стороны игрока
    CHECK_NEAR(std::hypot(an.x - 1.05, an.z), kR, 1e-9);          // на поверхности
}
TEST(pipe_pose_palm_wraps_cylinder_on_own_side) {
    // игрок прямо перед трубой (к игроку -x), рука справа: сторона +z
    const Vec an{1.0, 1.5, 0.0}, c{-1, 0, 0}, toPl{-1, 0, 0}, side{0, 0, 1};
    const grip::Pose p = pipe::Compute(an, c, kR, toPl, side);
    CHECK(p.on);
    CHECK(std::fabs(Len(p.fingers) - 1) < 1e-9 && std::fabs(Len(p.palm) - 1) < 1e-9);
    CHECK(std::fabs(Dot(p.fingers, p.palm)) < 1e-9);
    CHECK(std::fabs(p.fingers.y) < 1e-9 && std::fabs(p.palm.y) < 1e-9);   // ось трубы вертикальна: пальцы и ладонь горизонтальны
    CHECK(p.palm.z < -0.6);                                       // ладонь смотрит на ось с правой стороны (минимум 45°)
    CHECK(p.fingers.x > 0.6);                                     // пальцы уходят за трубу, от игрока
    // центр ладони у поверхности: запястье + пальцы*0.07 в r+0.025 от оси
    const Vec pc{p.wrist.x + p.fingers.x * 0.07, p.wrist.y, p.wrist.z + p.fingers.z * 0.07};
    CHECK_NEAR(std::hypot(pc.x - 1.05, pc.z), kR + 0.025, 1e-9);
    CHECK_NEAR(p.wrist.y, 1.5, 1e-9);
    CHECK(p.curl[0] > 0.2 && p.curl[0] < 0.6 && p.curl[4] < p.curl[0]);   // 08.12 (2): раскрыто, не кулак
    // левая рука — зеркально
    const grip::Pose l = pipe::Compute(an, c, kR, toPl, {0, 0, -1});
    CHECK(l.palm.z > 0.6 && l.fingers.x > 0.6);
}
TEST(pipe_pose_curl_depends_on_radius) {
    CHECK(pipe::CurlForRadius(0.03) > pipe::CurlForRadius(0.08));
    CHECK(pipe::CurlForRadius(0.0) <= 0.9 && pipe::CurlForRadius(1.0) >= 0.2);
    CHECK(pipe::CurlForRadius(0.05) <= 0.5);   // 08.12 (2): труба 5 см — пальцы раскрыты, не кулак
}
// Traversal: хват трубы в мире без опор, кроме пола; трубы — через pipePoint
namespace {
struct PipeWorld : trav::BoxWorld {
    std::vector<pipe::Pipe> pipes{kPipe};
    using trav::BoxWorld::BoxWorld;
    bool pipePoint(const trav::V3& a, const trav::V3& b, double grabR, double r, trav::V3& anchor, trav::V3& n) const override {
        Vec an, nn; if (!pipe::Capture(pipes[0], {a.x, a.y, a.z}, {b.x, b.y, b.z}, r, grabR, 80.0, an, nn)) return false;
        anchor = {an.x, an.y, an.z}; n = {nn.x, nn.y, nn.z}; return true;
    }
};
struct Case {
    trav::World w; PipeWorld pw{&w}; trav::Params p; trav::Traversal t;
    explicit Case(trav::Params q = {}) : p(q), t(p, &w) { w.boxes.push_back({{-5, -1, -5}, {5, 0, 5}}); t.useQuery(&pw); }
    void Tick(trav::V3 pos, bool grip, trav::V3 dir = {-1, 0, 0}) {
        trav::Input in; in.dt = 1. / 72; in.hand[1].pos = pos; in.hand[1].grip = grip; in.hand[1].dir = dir; in.hand[0].pos = {0.0, 1.0, -0.3};
        t.step(in);
    }
};
}
TEST(pipe_traversal_grabs_with_palm_facing_away_and_reports_pipe_kind) {
    Case c;
    c.Tick({0.85, 1.4, 0.0}, false, {-1, 0, 0});   // ладонь смотрит от трубы — луч стержня бы промахнулся
    c.Tick({0.85, 1.4, 0.0}, true, {-1, 0, 0});
    CHECK(c.t.holding(1));
    CHECK(c.t.gripKindOf(1) == trav::Traversal::GripPipe);
    const auto a = c.t.anchorOf(1), n = c.t.gripNormalOf(1);
    CHECK_NEAR(std::hypot(a.x - 1.05, a.z), kR, 1e-9);
    CHECK(n.x < -0.9);
}
TEST(pipe_traversal_grip_buffer_counts_pipe_touched_just_before_press) {
    Case c;
    for (int k = 0; k < 3; ++k) c.Tick({0.9, 1.4, 0.0}, false);   // кисть у трубы без грипа
    for (int k = 0; k < 8; ++k) c.Tick({0.72, 1.4, 0.0}, false);  // отвёл на 33 см от оси (вне захвата) за 0.11 с до сжатия
    c.Tick({0.72, 1.4, 0.0}, true);                              // сжал там: прямого захвата нет, засчитывает буфер gripMemory (0.2 с, 0.3 м от точки)
    CHECK(c.t.holding(1) && c.t.gripKindOf(1) == trav::Traversal::GripPipe);
}
// 07.12 ревью: у верха трубы кромка крыши ближе 0.3 м от оси — принятое подтягивание на уступ (GripEdge) не должно уступать трубе
TEST(pipe_traversal_roof_edge_at_pipe_top_stays_edge) {
    Case c;
    c.w.boxes.push_back({{1.2, -1.0, -2.0}, {3.0, 5.0, 2.0}});   // здание за трубой, крыша y=5.0; труба (y до 6) выходит выше крыши
    c.Tick({1.12, 4.97, 0.0}, false, {1, 0, 0});
    c.Tick({1.12, 4.97, 0.0}, true, {1, 0, 0});
    CHECK(c.t.holding(1));
    CHECK(c.t.gripKindOf(1) == trav::Traversal::GripEdge);
}
TEST(pipe_traversal_mid_pipe_with_wall_behind_is_pipe) {
    Case c;
    c.w.boxes.push_back({{1.2, -1.0, -2.0}, {3.0, 5.0, 2.0}});
    c.Tick({1.12, 2.5, 0.0}, false, {1, 0, 0});
    c.Tick({1.12, 2.5, 0.0}, true, {1, 0, 0});
    CHECK(c.t.holding(1) && c.t.gripKindOf(1) == trav::Traversal::GripPipe);   // стена (плоскость) трубу не перебивает
}
// 07.12, лог плейтеста: у трубы с коллизией (столб + крепление) все хваты были кромкой — поза трубы не включалась.
// Кромка крепления закрыта сверху самой трубой -> труба побеждает; без трубного захвата там та же кромка (контроль смысла).
TEST(pipe_traversal_bracket_edge_under_pipe_column_is_pipe) {
    auto build = [](Case& c) {
        c.w.boxes.push_back({{1.05, -1.0, -0.08}, {1.25, 6.0, 0.08}});   // коллизия трубы-столба за осью
        c.w.boxes.push_back({{0.90, 2.40, -0.10}, {1.05, 2.50, 0.10}});  // крепление торчит к игроку, верх y=2.5
        c.Tick({0.92, 2.53, 0.0}, false, {1, 0, 0}); c.Tick({0.92, 2.53, 0.0}, true, {1, 0, 0});
    };
    trav::Params q; q.pipeGrabR = 0; Case off(q); build(off);
    const bool edgeWithoutPipe = off.t.holding(1) && off.t.gripKindOf(1) == trav::Traversal::GripEdge;
    Case on; build(on);
    CHECK(on.t.holding(1));
    CHECK(on.t.gripKindOf(1) == trav::Traversal::GripPipe);
    CHECK(edgeWithoutPipe);   // контроль: без трубного захвата это кромка
}
TEST(pipe_traversal_bar_plate_edge_next_to_pipe_is_pipe) {   // 07.12: плита стержня шире цилиндра захвата — край плиты у трубы = труба
    auto build = [](Case& c) {
        trav::Box b; b.bar = true; b.min = {1.0, -0.5, -0.37}; b.max = {1.1, 6.0, 0.37}; c.w.boxes.push_back(b);
        c.Tick({0.9, 1.4, 0.33}, false, {1, 0, 0}); c.Tick({0.9, 1.4, 0.33}, true, {1, 0, 0});
    };
    trav::Params q; q.pipeGrabR = 0; Case off(q); build(off);
    CHECK(off.t.holding(1) && off.t.gripKindOf(1) == trav::Traversal::GripBar);   // контроль: без трубы это стержень
    Case on; build(on);
    CHECK(on.t.holding(1));
    CHECK(on.t.gripKindOf(1) == trav::Traversal::GripPipe);
}
TEST(pipe_traversal_key_zero_falls_back_to_old_bar_path) {
    trav::Params q; q.pipeGrabR = 0; Case c(q);
    c.Tick({0.85, 1.4, 0.0}, false); c.Tick({0.85, 1.4, 0.0}, true);
    CHECK(!c.t.holding(1));   // в этом мире стержней нет: без трубного захвата хвата нет
}
// 08.12 ночь (пробная копия, телепорт к трубе Edge_p + сим лазания: 48 хватов, все стержнем): игра ходит в мир через обёртку
// DriveCore::HookWrap, а та не пересылала pipePoint — вызов уходил в базовую заглушку false. Тесты выше шли мимо обёртки.
TEST(pipe_traversal_through_drive_core_wrapper_grabs_pipe) {
    trav::World w; w.boxes.push_back({{-5, -1, -5}, {5, 0, 5}});
    PipeWorld pw{&w};
    mevr::DriveCore dc(&pw);
    auto& t = dc.trv();
    for (int k = 0; k < 2; ++k) {
        trav::Input in; in.dt = 1. / 72; in.hand[1].pos = {0.85, 1.4, 0.0}; in.hand[1].grip = k == 1; in.hand[1].dir = {-1, 0, 0}; in.hand[0].pos = {0.0, 1.0, -0.3};
        t.step(in);
    }
    CHECK(t.holding(1));
    CHECK(t.gripKindOf(1) == trav::Traversal::GripPipe);
}
// 08.12 ночь (pipe_run9: у верха трубы 1 хват стержнем, якорь на верхнем крае плиты y=yHi): кисть выше цилиндра захвата,
// а луч стержня берёт верх плиты — это всё ещё труба (точка стержня всегда внутри высоты трубы).
TEST(pipe_traversal_bar_plate_top_above_pipe_range_is_pipe) {
    auto build = [](Case& c) {
        trav::Box b; b.bar = true; b.min = {1.0, -0.5, -0.37}; b.max = {1.1, 6.0, 0.37}; c.w.boxes.push_back(b);
        c.Tick({0.95, 6.15, 0.30}, false, {0.5, -0.86, 0}); c.Tick({0.95, 6.15, 0.30}, true, {0.5, -0.86, 0});
    };
    trav::Params q; q.pipeGrabR = 0; Case off(q); build(off);
    CHECK(off.t.holding(1) && off.t.gripKindOf(1) == trav::Traversal::GripBar);   // контроль: без трубы — стержень за верх плиты
    Case on; build(on);
    CHECK(on.t.holding(1));
    CHECK(on.t.gripKindOf(1) == trav::Traversal::GripPipe);
    CHECK(on.t.anchorOf(1).y <= 6.0 + 1e-9);
}
// 08.12 Stormdrain: прыжок мимо вертикальной трубы, руки на хвате в 0.37-0.47 м от оси (родной TdLadderVolume трубы 0.64 м) —
// с прежним pipeGrabR=0.30 хват не срабатывал. Умолчание теперь ловит такую руку и по-прежнему не тянет руку за метр.
TEST(pipe_capture_default_radius_catches_jump_pass_at_45cm) {
    const trav::Params d; Vec an, n;
    CHECK(d.pipeGrabR >= 0.45);
    CHECK(Cap({0.70, 1.5, -0.25}, {0.70, 1.5, -0.25}, an, n, d.pipeGrabR));   // 0.35 от оси по нормали, 0.25 вбок: 0.43 м
    CHECK(!Cap({0.0, 1.5, 0.0}, {0.0, 1.5, 0.0}, an, n, d.pipeGrabR));        // 1.05 м — мимо
}
