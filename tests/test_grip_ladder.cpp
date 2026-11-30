#include "harness.hpp"
#include "../src/shared/gestures/traversal.hpp"
using namespace trav;

namespace {
// Стена x 1.0..1.6 (толщина 60 см), кромка top y=0.2; рука в (0.7, hy, 0) смотрит +x, кулак сжат.
// Свейп руки заканчивается на x=0.87 (gripBack/gripAhead/sweepMin при статичной руке):
// фикс r=0.12 до грани не дотягивается, лестница первым r=0.18 берёт кромку с запасом по высоте.
struct GripCase {
    World w; BoxWorld bw{&w}; Params p; Traversal t;
    static Params Make(double rSteps, double rHi, double rLo, double escape) {
        Params p; p.gripRSteps = rSteps; p.gripRHi = rHi; p.gripRLo = rLo; p.gripEscape = escape;
        return p;
    }
    GripCase(double rSteps, double rHi, double rLo, double escape) : p(Make(rSteps, rHi, rLo, escape)), t(p, &w) {
        w.boxes.push_back({{1.0, -1.0, -1.0}, {1.6, 0.2, 1.0}});
        t.useQuery(&bw);
    }
    double jumpAtGrip = -1;   // смещение тела за тик входа в хват, м (-1 — хвата не было)
    bool GripAt(double hy, double hx = 0.7) {
        for (int n = 0; n < 30; ++n) {
            Input in; in.dt = 1. / 72;
            in.hand[1].pos = {hx, hy, 0}; in.hand[1].grip = true; in.hand[1].dir = {1, 0, 0};
            const double bx = t.body.x, by = t.baseY(), bz = t.body.z; const bool was = t.body.climbing;   // база рига (пол трекинга): то, что видит игрок; центр капсулы на входе меняется по профилю
            t.step(in);
            if (t.body.climbing) { if (!was) jumpAtGrip = std::sqrt((t.body.x - bx) * (t.body.x - bx) + (t.baseY() - by) * (t.baseY() - by) + (t.body.z - bz) * (t.body.z - bz)); return true; }
        }
        return false;
    }
};
}

// Откат 26.11 (HMD-жалоба «телепорт при самом хвате»): по умолчанию лестница радиуса и escape выключены — прежний фиксированный gripSweepR.
TEST(grip_ladder_and_escape_off_by_default) {
    Params p;
    CHECK(p.gripRSteps < 0.5);
    CHECK(p.gripEscape <= 0);
    GripCase g(p.gripRSteps, p.gripRHi, p.gripRLo, p.gripEscape);
    CHECK(!g.GripAt(0.25));   // кромка в 30 см от кисти не ловится, как до 23.11
}

// Жалоба (2): вход в хват не переставляет тело дальше допуска за кадр. Рука у самой кромки — прежний путь.
TEST(grip_entry_does_not_teleport_body_by_default) {
    Params p;
    GripCase g(p.gripRSteps, p.gripRHi, p.gripRLo, p.gripEscape);
    CHECK(g.GripAt(0.25, 0.92));
    std::printf("GRIP_ENTRY default: смещение тела за тик хвата %.3f м\n", g.jumpAtGrip);
    CHECK(g.jumpAtGrip >= 0 && g.jumpAtGrip < 0.05);
}

TEST(grip_ladder_catches_high_hand_where_fixed_radius_misses) {   // лестница 0.18: кромка в 10..25 см над статичной рукой берётся
    GripCase g(3, 0.18, 0.10, 0);
    CHECK(g.GripAt(0.25));   // 5 см над кромкой
    GripCase g2(3, 0.18, 0.10, 0);
    CHECK(g2.GripAt(0.30));  // 10 см над кромкой
}

TEST(grip_ladder_off_keeps_fixed_radius_behaviour) {   // rSteps=0 и r=0.12 (прежние значения): тот же случай не хватается
    GripCase g(0, 0.12, 0.12, 0);
    CHECK(!g.GripAt(0.25));
    CHECK(!g.GripAt(0.30));
}

TEST(grip_escape_pass_does_not_break_ladder) {   // escape-проход включён: те же случаи хвата, регресса нет
    GripCase g(3, 0.18, 0.10, 0.35);
    CHECK(g.GripAt(0.25));
    CHECK(g.GripAt(0.30));
}

namespace {
// Бросок вверх с хвата: кисть идёт строго вниз 3 м/с (тело — вверх), через throwTicks тиков кулак разжат.
// Возврат: скорость тела после отпускания. Без бокового движения кисти горизонталь — только остаток выбора разрыва кисть↔якорь.
V3 ThrowUp(GripCase& g, double hx, double hy, int throwTicks) {
    if (!g.GripAt(hy, hx)) return {0, 0, 0};
    V3 hp{hx, hy, 0};
    for (int n = 0; n < throwTicks; ++n) {
        Input in; in.dt = 1. / 72; hp.y -= 3.0 / 72;
        in.hand[1].pos = hp; in.hand[1].grip = true; in.hand[1].dir = {1, 0, 0};
        g.t.step(in);
    }
    Input in; in.dt = 1. / 72; in.hand[1].pos = hp; in.hand[1].grip = false; in.hand[1].dir = {1, 0, 0};
    g.t.step(in);
    return {g.t.body.vx, g.t.body.vy, g.t.body.vz};
}
}
// Жалоба (2) «бросаю вверх, а кидает вбок»: при умолчаниях быстрый бросок вверх сразу после хвата почти не даёт горизонтали.
TEST(grip_throw_up_has_no_side_kick_by_default) {
    Params p;
    GripCase g(p.gripRSteps, p.gripRHi, p.gripRLo, p.gripEscape);
    const V3 v = ThrowUp(g, 0.92, 0.25, 8);
    std::printf("GRIP_THROW default: v=(%.2f, %.2f, %.2f)\n", v.x, v.y, v.z);
    CHECK(v.y > 1.0);
    CHECK(std::hypot(v.x, v.z) < 0.35 * v.y);
}
// Включённая лестница: кромка в 30 см от кисти — выбор разрыва PositionOffset (offsetRate) примешивается к скорости броска.
TEST(grip_throw_up_side_kick_with_ladder_diagnostic) {
    GripCase g(3, 0.18, 0.10, 0);
    const V3 v = ThrowUp(g, 0.7, 0.25, 8);
    std::printf("GRIP_THROW ladder(вкл.): v=(%.2f, %.2f, %.2f)\n", v.x, v.y, v.z);
}

namespace {
// Перенос рига за 0.2 с после хвата при неподвижной кисти — выбор разрыва кисть↔якорь (PositionOffset), что игрок видит как «рывок при хвате».
double SettleShift(GripCase& g, double hx, double hy) {
    if (!g.GripAt(hy, hx)) return -1;
    const double bx = g.t.body.x, by = g.t.baseY(), bz = g.t.body.z;
    for (int n = 0; n < 15; ++n) { Input in; in.dt = 1. / 72; in.hand[1].pos = {hx, hy, 0}; in.hand[1].grip = true; in.hand[1].dir = {1, 0, 0}; g.t.step(in); }
    return std::sqrt((g.t.body.x - bx) * (g.t.body.x - bx) + (g.t.baseY() - by) * (g.t.baseY() - by) + (g.t.body.z - bz) * (g.t.body.z - bz));
}
}
// Доказательство причины: включённая лестница (0.18) берёт кромку в 30 см от кисти — тело переносится к якорю на ~разрыв.
TEST(grip_ladder_far_catch_entry_shift_diagnostic) {
    GripCase g(3, 0.18, 0.10, 0);
    CHECK(g.GripAt(0.25));
    GripCase g2(3, 0.18, 0.10, 0); const double far = SettleShift(g2, 0.7, 0.25);
    Params p; GripCase g3(p.gripRSteps, p.gripRHi, p.gripRLo, p.gripEscape); const double near = SettleShift(g3, 0.92, 0.25);
    std::printf("GRIP_ENTRY за 0.2 с после хвата: ladder(вкл., 30 см) %.3f м | default (у кромки) %.3f м; тик входа %.3f м\n", far, near, g.jumpAtGrip);
    CHECK(near >= 0 && near < far);
}
