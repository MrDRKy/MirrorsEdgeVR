// Отодвигание головы от стены (22.11, перенос Burst): выталкивание за ≤2 тика, плавный возврат без осцилляций,
// наклон над низким препятствием, выключение при ownsVelocity и файле-выключателе. Мир — солидные AABB через TraceIf.
#include "harness.hpp"
#include "../core/head_wall.hpp"
#include "../core/vr_loco.hpp"
using namespace mevr;
namespace {
double VLen(const trav::V3& v) { return std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z); }
// Солидный AABB: свип бокса (half) методом слэбов; старт внутри — нормаль 0, как у MovementTrace.
struct BoxTrace : TraceIf {
    trav::V3 lo, hi;
    BoxTrace(trav::V3 a, trav::V3 b) : lo(a), hi(b) {}
    TraceHit Trace(const trav::V3& s, const trav::V3& e, const trav::V3& h) const override {
        TraceHit out;
        auto g = [](const trav::V3& v, int i) { return i == 0 ? v.x : i == 1 ? v.y : v.z; };
        auto inside = [&](const trav::V3& p) {
            for (int i = 0; i < 3; ++i) { const double c = g(p, i); if (!(c > g(lo, i) - g(h, i) && c < g(hi, i) + g(h, i))) return false; }
            return true;
        };
        if (inside(s)) { out.hit = true; out.loc = s; return out; }   // старт внутри: нормаль нулевая
        double t0 = -1e-9, t1 = 1; int axis = -1; double sg = 1;
        for (int i = 0; i < 3; ++i) {
            const double b0 = g(lo, i) - g(h, i), b1 = g(hi, i) + g(h, i), s0 = g(s, i), d = g(e, i) - s0;
            if (std::fabs(d) < 1e-12) { if (s0 <= b0 || s0 >= b1) return out; continue; }
            double tn = (b0 - s0) / d, tf = (b1 - s0) / d;
            if (tn > tf) std::swap(tn, tf);
            if (tn > t0) { t0 = tn; axis = i; sg = d > 0 ? -1.0 : 1.0; }
            if (tf < t1) t1 = tf;
            if (t0 > t1) return out;
        }
        if (axis < 0 || t0 > 1) return out;
        if (t0 < 0) t0 = 0;   // старт ровно на касании и движение внутрь — попадание в этот же тик
        out.hit = true;
        out.loc = {s.x + (e.x - s.x) * t0, s.y + (e.y - s.y) * t0, s.z + (e.z - s.z) * t0};
        if (axis == 0) out.n.x = sg; else if (axis == 1) out.n.y = sg; else out.n.z = sg;
        return out;
    }
};
const BoxTrace kWall({-1000, -1000, -1000}, {0, 1000, 1000});   // стена x<=0 во всю высоту
HeadWallIn BaseIn() { HeadWallIn i; i.dt = 1.0 / 72; i.r = 0.15; i.leanDepth = 0.25; i.returnSpeed = 2.0; return i; }
}
// Голова входит в стену на 3 м/с: в том же/следующем тике смещение возвращает её к поверхности.
TEST(head_wall_pushes_head_out_of_wall_within_two_ticks) {
    HeadWall hw; HeadWallIn in = BaseIn();
    trav::V3 raw{0.30, 1.0, 0.0}; in.head = raw; in.havePrev = true;
    HeadWallOut o;
    for (int k = 0; k < 8; ++k) {
        in.prevHead = raw; raw.x -= 3.0 * in.dt; in.head = raw;
        o = hw.Step(in, &kWall);
        CHECK(raw.x + o.off.x >= in.r - 0.002);   // глубина фактической головы не больше 2 мм
    }
    CHECK(o.off.x > 0.01);                        // смещение накопилось
    CHECK_NEAR(o.off.y, 0.0, 1e-12); CHECK_NEAR(o.off.z, 0.0, 1e-12);   // толкает только по нормали
}
// Отход от стены: смещение отдаётся не быстрее headReturn, без перелёта, осцилляции и повторного вдавливания.
TEST(head_wall_returns_offset_smoothly_without_overshoot) {
    HeadWall hw; HeadWallIn in = BaseIn();
    trav::V3 raw{0.30, 1.0, 0.0}; in.head = raw; in.havePrev = true; HeadWallOut o;
    for (int k = 0; k < 9; ++k) { in.prevHead = raw; raw.x -= 0.04; in.head = raw; o = hw.Step(in, &kWall); }
    CHECK(o.off.x > 0.04);
    raw.x = 0.60; in.head = raw; in.havePrev = true; double prev = hw.offset().x;
    for (int k = 0; k < 40 && hw.offset().x > 1e-9; ++k) {
        in.prevHead = raw; in.head = raw;
        o = hw.Step(in, &kWall);
        const double step = prev - o.off.x;
        CHECK(step >= -1e-9);                                   // только к нулю, без перелёта
        CHECK(step <= in.returnSpeed * in.dt + 1e-6);           // не быстрее headReturn
        CHECK(raw.x + o.off.x >= in.r - 1e-9);                  // голова не входит в стену обратно
        prev = o.off.x;
    }
    CHECK_NEAR(hw.offset().x, 0.0, 1e-6);
}
// Наклон над столом: короткое горизонтальное проникновение ≤ headLeanDepth при свободном верхе не толкает;
// глубже допуска — отодвигает.
TEST(head_wall_allows_short_lean_over_table_when_above_is_free) {
    const BoxTrace table({-1000, -1000, -1000}, {0, 1.2, 1000});   // стол: верх на 1.2 м
    HeadWall hw; HeadWallIn in = BaseIn();
    in.prevHead = {0.30, 1.30, 0}; in.head = {0.10, 1.30, 0}; in.havePrev = true;
    HeadWallOut o = hw.Step(in, &table);
    CHECK(o.leanAllowed); CHECK(VLen(o.off) < 1e-9);
    HeadWall deep; HeadWallIn d = BaseIn();
    d.prevHead = {0.30, 1.30, 0}; d.head = {-0.20, 1.30, 0}; d.havePrev = true;
    const HeadWallOut od = deep.Step(d, &table);
    CHECK(od.off.x > 0.2); CHECK(!od.leanAllowed);
}
// ownsVelocity (воллклаймб/хват/трос): у стены висим — смещения нет.
TEST(head_wall_is_off_while_owns_velocity) {
    HeadWall hw; HeadWallIn in = BaseIn(); in.ownsVelocity = true;
    in.prevHead = {0.30, 1.0, 0}; in.head = {0.10, 1.0, 0}; in.havePrev = true;
    const HeadWallOut o = hw.Step(in, &kWall);
    CHECK(VLen(o.off) < 1e-12); CHECK(!o.pushing); CHECK(hw.offset().x == 0.0);
}
// Бег вдоль стены с задеванием: смещение только по нормали, вдоль стены ничего не добавляется.
TEST(head_wall_grazing_has_no_tangential_push) {
    HeadWall hw; HeadWallIn in = BaseIn(); trav::V3 raw{0.30, 1.0, 0.0};
    in.head = raw; in.havePrev = true; HeadWallOut o;
    for (int k = 0; k < 6; ++k) { in.prevHead = raw; raw.x -= 0.04; in.head = raw; o = hw.Step(in, &kWall); }
    for (int k = 0; k < 20; ++k) {
        in.prevHead = raw; raw.z += 0.04; in.head = raw;
        o = hw.Step(in, &kWall);
        CHECK_NEAR(o.off.z, 0.0, 1e-12); CHECK_NEAR(o.off.y, 0.0, 1e-12);
        CHECK(o.off.x <= in.r + 1e-6);
        CHECK(raw.x + o.off.x >= in.r - 1e-9);
    }
}
// 26.11, HMD-жалоба «телепорт при самом хвате»: при входе в хват (ownsVelocity) накопленное смещение снимается ОДНИМ тиком,
// а drive_service применяет к цели pawn дельту off−applied — тело прыгает на |off|. Включённый headPush это даёт:
TEST(head_wall_grab_entry_drops_offset_in_one_tick_when_enabled) {
    HeadWall hw; HeadWallIn in = BaseIn();
    in.prevHead = {0.30, 1.0, 0}; in.head = {0.10, 1.0, 0}; in.havePrev = true;
    const HeadWallOut before = hw.Step(in, &kWall);
    in.ownsVelocity = true; in.prevHead = in.head;
    const HeadWallOut after = hw.Step(in, &kWall);
    const double jump = VLen({after.off.x - before.off.x, after.off.y - before.off.y, after.off.z - before.off.z});
    std::printf("HEAD_WALL вход в хват: скачок цели pawn %.3f м за тик\n", jump);
    CHECK(jump > 0.03);   // причина подтверждена: разрыв больше допуска
}
// Откат 26.11: по умолчанию loco.headPush=0 → enable=false → смещение всегда 0, вход в хват ничего не переставляет.
TEST(head_wall_default_off_no_jump_at_grab) {
    CHECK_NEAR(LocoParams{}.headPush, 0.0f, 1e-6f);
    HeadWall hw; HeadWallIn in = BaseIn(); in.enable = LocoParams{}.headPush > 0.5f;
    in.prevHead = {0.30, 1.0, 0}; in.head = {0.10, 1.0, 0}; in.havePrev = true;
    const HeadWallOut before = hw.Step(in, &kWall);
    in.ownsVelocity = true; in.prevHead = in.head;
    const HeadWallOut after = hw.Step(in, &kWall);
    CHECK(VLen(before.off) < 1e-12); CHECK(VLen(after.off) < 1e-12);
}
// Откат: enable=false (loco.headPush=0 / headpush.off) — смещение мгновенно снимается.
TEST(head_wall_switch_off_removes_offset) {
    HeadWall hw; HeadWallIn in = BaseIn();
    in.prevHead = {0.30, 1.0, 0}; in.head = {0.10, 1.0, 0}; in.havePrev = true;
    HeadWallOut o = hw.Step(in, &kWall); CHECK(o.off.x > 0.01);
    in.enable = false; in.prevHead = in.head;
    o = hw.Step(in, &kWall);
    CHECK(VLen(o.off) < 1e-12); CHECK(hw.offset().x == 0.0);
}
