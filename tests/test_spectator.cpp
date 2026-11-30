#include "harness.hpp"
#include "../core/vr_menu.hpp"
#include "../core/spectator_layout.hpp"
#include "../core/spectator_cam.hpp"
#include "../core/panel_uv.hpp"
#include "../core/quiet_log.hpp"
using namespace mevr;

static bool Rect(const PanelRect& r, int x, int y, int w, int h) { return r.x == x && r.y == y && r.w == w && r.h == h; }

// S1: пункт меню
TEST(spectator_menu_item_off_by_default_and_not_reset_on) {
    VrMenu m = VrMenu::Default(); int found = 0;
    for (MenuTab& t : m.tabs) for (MenuItem& it : t.items) if (it.file == "spectator.on") {
        ++found; CHECK(it.kind == MenuKind::Toggle); CHECK(it.def == 0); CHECK(it.value == 0);
    }
    CHECK(found == 1);
    for (MenuTab& t : m.tabs) for (MenuItem& it : t.items) if (it.file == "spectator.on") it.value = 1;
    m.ResetDefaults();
    for (MenuTab& t : m.tabs) for (MenuItem& it : t.items) if (it.file == "spectator.on") CHECK(it.value == 0);
}

// F1: какие кадры — кадры спектатора
TEST(spectator_frame_schedule) {
    CHECK(!IsSpecFrame(0, 4, false)); CHECK(!IsSpecFrame(4, 4, false));
    CHECK(IsSpecFrame(0, 4, true)); CHECK(!IsSpecFrame(1, 4, true)); CHECK(!IsSpecFrame(3, 4, true)); CHECK(IsSpecFrame(4, 4, true)); CHECK(IsSpecFrame(8, 4, true));
    CHECK(IsSpecFrame(2, 0, true) && !IsSpecFrame(1, 0, true));   // every<2 считается 2 (глаза не должны пропадать каждый кадр)
    CHECK(IsSpecFrame(2, 1, true) && !IsSpecFrame(3, 1, true));
}

// F2: панель спектатора внутри кадра
TEST(spectator_rect_in_frame) {
    CHECK(Rect(SpecRectFor(PanelRect{0, 0, 3840, 2160}), 0, 540, 1920, 1080));
    CHECK(Rect(SpecRectFor(PanelRect{100, 50, 3840, 2160}), 100, 590, 1920, 1080));
    CHECK(Rect(SpecRectFor(PanelRect{0, 0, 3840, 600}), 0, 0, 1920, 600));   // высота ограничена вьюпортом
}

// F3: план дублирования
TEST(spectator_dup_plan_eye_frames_equal_old_viewports) {
    DupPanel p[3]; const PanelRect was{0, 0, 3840, 2160};
    CHECK(PlanDupPanels(was, false, false, p) == 2);
    CHECK(Rect(p[0].r, 0, 0, 1920, 2160) && p[0].view == 0); CHECK(Rect(p[1].r, 1920, 0, 1920, 2160) && p[1].view == 1);
    const PanelRect off{100, 0, 3840, 2160};   // как в старом Dup: X = was.X + e*Width/2
    CHECK(PlanDupPanels(off, false, true, p) == 2);   // не кадр спектатора: камера не нужна
    CHECK(p[0].r.x == 100 && p[1].r.x == 2020);
}
TEST(spectator_dup_plan_spec_frame) {
    DupPanel p[3]; const PanelRect was{0, 0, 3840, 2160};
    CHECK(PlanDupPanels(was, true, true, p) == 1); CHECK(Rect(p[0].r, 0, 540, 1920, 1080) && p[0].view == 2);
    CHECK(PlanDupPanels(was, true, false, p) == 2);   // камера не валидна: обычные глаза
    CHECK(Rect(p[0].r, 0, 0, 1920, 2160) && p[0].view == 0); CHECK(Rect(p[1].r, 1920, 0, 1920, 2160) && p[1].view == 1);
}

// F4: источник зеркала
TEST(spectator_mirror_source_choice) {
    CHECK(ChooseMirror(true, true) == MirrorSource::Spectator);
    CHECK(ChooseMirror(true, false) == MirrorSource::RightEye);
    CHECK(ChooseMirror(false, true) == MirrorSource::RightEye);
    CHECK(ChooseMirror(false, false) == MirrorSource::RightEye);
}

// S3: камера центра головы
TEST(spectator_cam_center_orientation_and_fov) {
    EyeView l, r; l.pose.p = {-0.032f, 1.60f, 0.10f}; r.pose.p = {0.032f, 1.62f, 0.12f};
    Pose head; head.p = {0, 1.61f, 0.11f}; head.q = Mul(QuatYawZ(0.5f), FromAxisAngle({1, 0, 0}, 0.3f));   // курс + крен/наклон: жёстко с головой
    const float hf = 110.f, asp = 16.f / 9.f;
    const EyeView s = MakeSpectatorView(l, r, head, hf, asp);
    CHECK_NEAR(s.pose.p.x, 0.f, 1e-5); CHECK_NEAR(s.pose.p.y, 1.61f, 1e-5); CHECK_NEAR(s.pose.p.z, 0.11f, 1e-5);
    CHECK_NEAR(s.pose.q.x, head.q.x, 1e-6); CHECK_NEAR(s.pose.q.y, head.q.y, 1e-6); CHECK_NEAR(s.pose.q.z, head.q.z, 1e-6); CHECK_NEAR(s.pose.q.w, head.q.w, 1e-6);
    const float half = 55.f * kPi / 180.f;
    CHECK_NEAR(s.fov.left, -half, 1e-5); CHECK_NEAR(s.fov.right, half, 1e-5);
    const float tv = std::tan(half) / asp;   // вертикаль по аспекту 16:9
    CHECK_NEAR(s.fov.up, std::atan(tv), 1e-5); CHECK_NEAR(s.fov.down, -std::atan(tv), 1e-5);
}

// S4: UV панели
TEST(spectator_panel_uv_matches_old_formula_for_eyes) {
    const float c1[4] = {0.5f, -0.5f, 0.5f, 0.5f};   // u = ndc.x*0.5+0.5, v = -ndc.y*0.5+0.5
    for (int e = 0; e < 2; ++e) {
        float o[4] = {}; const PanelUv uv = UvOf(PanelRect{e * 1920, 0, 1920, 2160}, 3840, 2160);
        PanelScreenBias(c1, uv, o);
        CHECK_NEAR(o[0], c1[0] * 0.5f, 1e-6); CHECK_NEAR(o[1], c1[1], 1e-6); CHECK_NEAR(o[2], c1[2], 1e-6); CHECK_NEAR(o[3], c1[3] * 0.5f + 0.5f * e, 1e-6);
    }
}
TEST(spectator_panel_uv_maps_ndc_corners_to_panel_corners) {
    const float c1[4] = {0.5f, -0.5f, 0.5f, 0.5f}; float o[4] = {};
    const PanelRect spec = SpecRectFor(PanelRect{0, 0, 3840, 2160});
    PanelScreenBias(c1, UvOf(spec, 3840, 2160), o);
    auto U = [&](float nx) { return nx * o[0] + o[3]; }; auto V = [&](float ny) { return ny * o[1] + o[2]; };
    CHECK_NEAR(U(-1), 0.0, 1e-5); CHECK_NEAR(U(1), 0.5, 1e-5);
    CHECK_NEAR(V(1), 540.0 / 2160.0, 1e-5); CHECK_NEAR(V(-1), 1620.0 / 2160.0, 1e-5);
}

// F10: частота кадров спектатора настраивается в меню
TEST(spectator_menu_every_stepper) {
    VrMenu m = VrMenu::Default(); int found = 0;
    for (MenuTab& t : m.tabs) for (MenuItem& it : t.items) if (it.key == "host.spec_every") {
        ++found; CHECK(it.kind == MenuKind::Stepper); CHECK(it.def == 4); CHECK(it.min == 2); CHECK(it.max == 12); CHECK(it.step == 1);
    }
    CHECK(found == 1);
}
TEST(spectator_parse_every) {
    CHECK(ParseSpecEvery("host.hands = 1\nhost.spec_every = 3\nhost.haptics = 1\n", 4) == 3);
    CHECK(ParseSpecEvery("host.spec_every = 3\r\n", 4) == 3);
    CHECK(ParseSpecEvery("host.hands = 1\n", 4) == 4);          // нет строки: fallback
    CHECK(ParseSpecEvery("", 5) == 5);
    CHECK(ParseSpecEvery("host.spec_every = abc\n", 4) == 4);    // мусор: fallback
    CHECK(ParseSpecEvery("host.spec_every = 1\n", 4) == 2);      // клэмп снизу
    CHECK(ParseSpecEvery("host.spec_every = 99\n", 4) == 30);    // клэмп сверху
    CHECK(ParseSpecEvery("host.spec_everyX = 3\n", 4) == 4);     // другой ключ
    CHECK(ParseSpecEvery("host.spec_every = 3\n", 1) == 3);
    CHECK(ParseSpecEvery("", 0) == 2);                             // fallback тоже клэмпится
}

// F11: тихий режим — в журнал игры идёт только [spectator]; частые диагностики молчат
TEST(spectator_quiet_log_filter) {
    CHECK(QuietLogAllowed("[spectator] режим=%d"));
    CHECK(!QuietLogAllowed("[camrel] %f"));
    CHECK(!QuietLogAllowed("[armshift] рука %d"));
    CHECK(!QuietLogAllowed("[nearprobe] eye0"));
    CHECK(!QuietLogAllowed("body: drive=%d"));
    CHECK(!QuietLogAllowed(""));
    CHECK(!QuietLogAllowed(nullptr));
}
