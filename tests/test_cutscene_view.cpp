#include "harness.hpp"
#include "../core/cutscene_view.hpp"
#include "../core/cine_modes.hpp"
#include "../core/vr_menu.hpp"
using namespace mevr;
TEST(cine_installed_mode_restores_comfort_and_preserves_tutorial_free_view) {
    CHECK(ResolveCineMode(CineInstalled, CineInstalled, false, false) == CineComfort);
    CHECK(ResolveCineMode(CineInstalled, CineInstalled, true, false) == CineFree);
    CHECK(ResolveCineMode(CineInstalled, CineFree, false, false) == CineFree);
    CHECK(ResolveCineMode(CineInstalled, CineComfort, true, false) == CineComfort);
    CHECK(ResolveCineMode(CineComfort, CineFree, false, false) == CineComfort);
    CHECK(ResolveCineMode(CineFree, CineComfort, false, false) == CineFree);
}

TEST(cine_ropeburn_preserves_comfort_before_and_after_the_grab_window) {
    for (int ignore : {2, 0, 2}) {
        const bool free = RopeburnFreeLook(true, ignore);
        CHECK(free == (ignore == 0));
        CHECK(ResolveCineMode(CineComfort, CineInstalled, false, free) == (ignore ? CineComfort : CineFree));
    }
    CHECK(!RopeburnFreeLook(false, 0));
}
TEST(cine_editor_rules_override_defaults_by_case_insensitive_scene_key) {
    CineModes modes;
    ReadCineModes("scene.Subway_Roof_Spt.InterpData_8 = 1\nscene.Edge_Spt.InterpData = 1\n", modes);
    ReadCineModes("scene.SUBWAY_ROOF_SPT.INTERPDATA_8 = 2 # player\nscene.Edge_Spt.InterpData = 9\nscene.a/b = 2\n", modes);
    CHECK(modes.size() == 2);
    CHECK(modes["subway_roof_spt.interpdata_8"] == CineFree);
    CHECK(modes["edge_spt.interpdata"] == CineComfort);
}
namespace {
constexpr float D = kPi / 180.f;
SceneCam Scene(float deg, Vec3 pos = {}) {
    SceneCam c; const float a = deg * D;
    c.fwd = {std::cos(a), std::sin(a), 0}; c.right = {-std::sin(a), std::cos(a), 0};
    c.up = {0,0,1}; c.pos = pos; c.fx = c.fy = 1; return c;
}
SceneCam SceneP(float degYaw, float degPitch) {
    const float a = degYaw * D, p = degPitch * D, ca = std::cos(a), sa = std::sin(a), cp = std::cos(p), sp = std::sin(p);
    SceneCam c; c.fwd = {cp * ca, cp * sa, sp}; c.up = {-sp * ca, -sp * sa, cp}; c.right = {-sa, ca, 0};
    c.pos = {}; c.fx = c.fy = 1; return c;
}
Pose Head(float deg = 0) { Pose p; p.q = {0,std::sin(deg*D/2),0,std::cos(deg*D/2)}; return p; }
Pose HeadP(float degPitch) { Pose p; p.q = {std::sin(degPitch*D/2),0,0,std::cos(degPitch*D/2)}; return p; }
CineViewSettings Comfort() { CineViewSettings s; s.mode = 1; return s; }
float EyeYawOf(const CutsceneView& v, const SceneCam& c, const Pose& h) {
    EyeFrame e; CHECK(v.Eye(c, h, h, 100, &e));
    return std::atan2(e.fwd.y, e.fwd.x) * 57.29578f;
}
}
TEST(cine_drawn_side_gradient_is_darkest_at_the_selected_edge) {
    constexpr float strength = .6f;
    constexpr float width = CineSideBandW * strength;
    CHECK_NEAR(CineSideAlpha(0, 0, strength, width), strength, .0001f);
    CHECK_NEAR(CineSideAlpha(1, 1, strength, width), strength, .0001f);
    CHECK_NEAR(CineSideAlpha(width / 2, 0, strength, width), .75f * strength, .0001f);
    CHECK_NEAR(CineSideAlpha(1 - width / 2, 1, strength, width), .75f * strength, .0001f);
    CHECK_NEAR(CineSideAlpha(width, 0, strength, width), 0, .0001f);
    CHECK_NEAR(CineSideAlpha(1 - width, 1, strength, width), 0, .0001f);
}
TEST(cine_shade_preserves_the_nasal_edges_and_fills_toward_the_center) {
    CHECK_NEAR(CineShadeStrengthForEye(0,.25f,.75f),.25f,.0001f);
    CHECK_NEAR(CineShadeStrengthForEye(1,.25f,.75f),.75f,.0001f);
    CHECK(CineSideAlpha(.5f,0,1.f)>.5f);
    CHECK(CineVertAlpha(.5f,1,1.f)>.5f);
    CHECK_NEAR(CineVertAlpha(.5f,1,.25f),0.f,.0001f);
    CHECK_NEAR(CineVertAlpha(1.f,1,.7f),.7f,.0001f);
}
TEST(cine_frame_projects_the_camera_direction_in_the_rendered_eye_basis) {
    const EyeFov fov{-kPi / 4, kPi / 4, kPi / 4, -kPi / 4};
    const EyeFrame eye{{0,1,0}, {0,0,1}, {1,0,0}, {}};
    const auto center = CineFrameCenter({1,0,0}, eye, fov);
    CHECK_NEAR(center.x, .5f, .0001f);
    CHECK_NEAR(center.y, .5f, .0001f);
    const auto upperRight = CineFrameCenter({1,.4f,.3f}, eye, fov);
    CHECK_NEAR(upperRight.x, .7f, .0001f);
    CHECK_NEAR(upperRight.y, .35f, .0001f);
    const EyeFrame rolled{{0,0,1}, {0,-1,0}, {1,0,0}, {}};
    const auto lowerRight = CineFrameCenter({1,.4f,.3f}, rolled, fov);
    CHECK_NEAR(lowerRight.x, .65f, .0001f);
    CHECK_NEAR(lowerRight.y, .7f, .0001f);
    const auto offScreen = CineFrameCenter({-.5f,1,0}, eye, fov);
    CHECK_NEAR(offScreen.x, .78f, .0001f);
}
TEST(cine_view_diagnostic_overlay_requires_opt_in) {
    const auto normal = ParseCineViewSettings("host.cine_mode = 1\n");
    CHECK(!normal.calib);
    CHECK(!normal.calibAuto);
    const auto legacy = ParseCineViewSettings("host.cine_calib_auto = 1\nhost.cine_calib = 0\nhost.cine_mode = 1\n");
    CHECK(!legacy.calib);
    CHECK(!legacy.calibAuto);
    auto menu = VrMenu::Default();
    const auto* autoCalib = menu.Find("host.cine_debug_calib");
    CHECK(autoCalib && autoCalib->def == 0 && autoCalib->value == 0);
    const auto diagnostic = ParseCineViewSettings("host.cine_debug_calib = 1\n");
    CHECK(diagnostic.calibAuto);
}
TEST(cine_shade_legacy_key_ignored_new_key_explicit) {
    // 25.11: сохранённый прежним меню auto-default host.cine_vignette=0 больше не гасит все края после явной просьбы пользователя.
    const auto legacy = ParseCineViewSettings("host.cine_mode = 1\nhost.cine_vignette = 0\n");
    CHECK(legacy.vignette);                                            // legacy-ключ игнорируется (как cine_calib_auto)
    CHECK(!ParseCineViewSettings("host.cine_shade = 0\n").vignette);    // новое явное выключение сохраняется
    CHECK(ParseCineViewSettings("host.cine_shade = 1\n").vignette);
    CHECK(ParseCineViewSettings("").vignette);                         // default включён
}
TEST(cine_shade_fill_matches_physical_head_progress) {
    // 25.11: при курсе на входном yaw (yaw_=target) отклонение взгляда = поворот головы (знак XR настоящий),
    // заполнение линейно к порогу 30°. Отличие от старого драйвера — в повёрнутой сцене (см. clears_on_frame).
    CutsceneView view;
    auto settings = Comfort();
    settings.recenterS = 0;
    VrRef ref;
    view.Update(true, 1, Scene(0), Head(), ref, .01f, settings);
    for (float fill : {0.f, .25f, .5f, .7f, 1.f}) {
        view.Update(true, 1, Scene(0), Head(fill * 30), ref, .01f, settings);
        CHECK_NEAR(view.shadeLeft(), fill, .001f);
        CHECK_NEAR(view.shadeRight(), 0, .001f);
        view.Update(true, 1, Scene(0), Head(-fill * 30), ref, .01f, settings);
        CHECK_NEAR(view.shadeRight(), fill, .001f);
        CHECK_NEAR(view.shadeLeft(), 0, .001f);
        view.Update(true, 1, Scene(0), HeadP(-fill * 30), ref, .01f, settings);
        CHECK_NEAR(view.shadeDown(), fill, .001f);
        CHECK_NEAR(view.shadeUp(), 0, .001f);
    }
    view.Update(false, 1, Scene(0), Head(21), ref, .01f, settings);
    CHECK(view.active());
    CHECK_NEAR(view.shadeLeft(), .7f, .001f);
    CHECK_NEAR(view.shadeDown(), 0, .001f);
}
TEST(cine_shade_clears_on_frame_after_scene_rotation) {
    // 19:14 [02:27][02:43]: «смотрю буквально на неё — чёрный глаз» нельзя: взгляд точно на рамке — 0,
    // даже если курс уже доворачивался или сместился. Старый драйвер (поворот головы от входа) даёт здесь темноту.
    CutsceneView v; auto s=Comfort(); VrRef r;   // recenterS=1 по умолчанию, лимит 30°
    v.Update(true,1,Scene(0),Head(),r,.01f,s);
    v.Update(true,1,Scene(90),Head(-90),r,.01f,s);   // голова на 90° от входа, взгляд UE +90 = точно на рамке
    CHECK_NEAR(v.shadeLeft(),0,.001);
    CHECK_NEAR(v.shadeRight(),0,.001);
    CHECK_NEAR(v.shadeUp(),0,.001);
    CHECK_NEAR(v.shadeDown(),0,.001);
    CutsceneView w;
    w.Update(true,1,Scene(0),Head(),r,.01f,s);
    w.Update(true,1,Scene(25),Head(-25),r,.01f,s);   // курс сместился на 25, взгляд догнал его
    CHECK_NEAR(w.shadeLeft(),0,.001);
    CHECK_NEAR(w.shadeRight(),0,.001);
}
TEST(cine_shade_scales_linearly_to_forced_turn_threshold) {
    // 19:14 [03:06]: максимум — ровно на пороге принудительного доворота (maxOffDeg), линейно от рамки.
    CutsceneView v; auto s=Comfort(); VrRef r;   // лимит 30°
    v.Update(true,1,Scene(0),Head(),r,.01f,s);
    for (float fill : {0.f,.25f,.5f,.7f,1.f}) {
        v.Update(true,1,Scene(0),Head(-fill*30),r,.01f,s);   // взгляд UE-вправо от курса на fill*30
        CHECK_NEAR(v.shadeRight(),fill,.001);
        CHECK_NEAR(v.shadeLeft(),0,.001);
        v.Update(true,1,Scene(0),Head(fill*30),r,.01f,s);    // взгляд UE-влево от курса
        CHECK_NEAR(v.shadeLeft(),fill,.001);
        CHECK_NEAR(v.shadeRight(),0,.001);
    }
    v.Update(true,1,Scene(0),Head(-45),r,.01f,s);   // за порогом — насыщение, мир начнёт доворачивать
    CHECK_NEAR(v.shadeRight(),1,.001);
    // Вертикаль: линейно до 30° отклонения от курса по pitch.
    CutsceneView w;
    w.Update(true,1,SceneP(0,0),Head(),r,.01f,s);
    w.Update(true,1,SceneP(0,0),HeadP(-15),r,.01f,s);
    CHECK_NEAR(w.shadeDown(),.5f,.001);
    CHECK_NEAR(w.shadeUp(),0,.001);
    w.Update(true,1,SceneP(0,0),HeadP(10),r,.01f,s);
    CHECK_NEAR(w.shadeUp(),1.f/3,.001);
    CHECK_NEAR(w.shadeDown(),0,.001);
}
TEST(cine_finder_is_nearer_and_wider_than_the_hmd_reference) {
    // 19:14 [01:34][02:00][02:19]: ближе ~30% (0.65->0.455), линия тоньше. 25.11 вечер: «скейл на 20%
    // уменьшить» + «по горизонтали тоже сузить» — явные доли .35/.225 (16:9 больше не правило).
    CHECK_NEAR(CineFinderNearM,.455f,.0001f);
    CHECK(CineFinderHalfW>=.14f);
    CHECK_NEAR(CineFinderHalfW,.35f,.0001f);
    CHECK_NEAR(CineFinderHalfH,.225f,.0001f);
    CHECK(CineFinderThick<.003f);
}
TEST(cine_vignette_window_is_scene_anchored_farther_than_frame) {
    // 19:14 [01:53]: виньетка «прям очень близко к глазу» -> окно на глубине дальше рамки, края = пороги доворота.
    CHECK(CineVignetteFarM>CineFinderNearM);
    const EyeFov fov{-kPi/4,kPi/4,kPi/4,-kPi/4};
    const EyeFrame mid{{0,1,0},{0,0,1},{1,0,0},{}};   // {right,up,fwd,pos}: курс {1,0,0}, глубина 1 м
    auto left=mid,right=mid; left.pos.y=-3.2f; right.pos.y=3.2f;
    const auto el=CineVignetteEdgesForEye({1,0,0},mid,left,fov,100,30*D,30*D);
    const auto er=CineVignetteEdgesForEye({1,0,0},mid,right,fov,100,30*D,30*D);
    // На курсе края окна на ±tan(30°)/1 м: левый глаз видит левый край на ~22.7% ширины кадра.
    CHECK_NEAR(el.xLeft,.2273f,.002f);
    CHECK(el.xLeft<.5f&&el.xRight>.5f&&el.yTop<.5f&&el.yBottom>.5f);
    // Диспарантность одного края окна между глазами = IPD/глубина (измеримая глубина окна).
    CHECK_NEAR(el.xLeft-er.xLeft,.032f,.002f);
    CHECK_NEAR(el.yTop,er.yTop,.0001f);   // горизонтальные края: вертикальной диспарантности нет и не должно быть
    // Взгляд на пороге (30° от курса): край окна доходит до центра взгляда — темнота заходит к центру.
    const float c30=std::cos(30*D), s30=std::sin(30*D);
    const EyeFrame turned{{-s30,c30,0},{0,0,1},{c30,s30,0},{}};
    const auto et=CineVignetteEdgesForEye({1,0,0},mid,turned,fov,100,30*D,30*D);
    CHECK_NEAR(et.xRight,.5f,.01f);
}
TEST(cine_vignette_window_tan_clamped_below_pole) {
    // maxOffDeg может быть 90°: tan у полюса ограничен, края конечны (окно «на бесконечности» — полос нет).
    const EyeFov fov{-kPi/4,kPi/4,kPi/4,-kPi/4};
    const EyeFrame eye{{0,1,0},{0,0,1},{1,0,0},{}};
    const auto e=CineVignetteEdgesForEye({1,0,0},eye,eye,fov,100,kPi/2.f,30*D);
    CHECK(std::isfinite(e.xLeft)&&std::isfinite(e.xRight)&&std::isfinite(e.yTop)&&std::isfinite(e.yBottom));
    CHECK(e.xLeft<0.f&&e.xRight>1.f);   // края за кадром — полосы не рисуются (предел 90 = фактически выкл)
}
TEST(cine_shade_dropout_degenerate_camera_keeps_last_deviation) {
    // Пропадание камеры с нулевым fwd (мерцание детектора): держим последнее корректное отклонение, без NaN.
    CutsceneView v; auto s=Comfort(); VrRef r;
    v.Update(true,1,Scene(0),Head(),r,.01f,s);
    v.Update(false,1,Scene(0),Head(21),r,.01f,s);   // dropout с валидной камерой: отклонение 21°
    CHECK_NEAR(v.shadeLeft(),.7f,.001);
    SceneCam bad{}; bad.fwd={0,0,0}; bad.pos={0,0,0};
    v.Update(false,1,bad,Head(21),r,.01f,s);
    CHECK(std::isfinite(v.shadeLeft())&&std::isfinite(v.shadeRight())&&std::isfinite(v.shadeUp())&&std::isfinite(v.shadeDown()));
    CHECK_NEAR(v.shadeLeft(),.7f,.001);   // последнее корректное отклонение сохранено
    CHECK_NEAR(v.shadeDown(),0,.001);CHECK_NEAR(v.shadeUp(),0,.001);
}
TEST(cine_shade_menu_round_trip) {
    auto m=VrMenu::Default();
    auto* it=m.Find("host.cine_shade");
    CHECK(it!=nullptr); if(!it) return;
    CHECK(it->def==1); CHECK(it->max==1);
    CHECK(m.Find("host.cine_vignette")==nullptr);                      // прежний пункт меню убран
    CHECK(VrMenu::ApplyStoredValue(*it,"0")); CHECK(m.Find("host.cine_shade")->value==0);   // явное «выкл» хранится
    CHECK(VrMenu::ApplyStoredValue(*it,"1")); CHECK(m.Find("host.cine_shade")->value==1);
}
TEST(cine_finder_projects_the_same_near_point_from_both_eyes) {
    const EyeFov fov{-.785398f,.785398f,.785398f,-.785398f};
    const EyeFrame mid{{0,1,0},{0,0,1},{1,0,0},{}};
    auto left=mid, right=mid;
    left.pos.y=-3; right.pos.y=3;
    auto project=[](Vec3 point, const EyeFrame& eye) {return ProjectCineFinder(point,eye,-1,1,2,2);};
    for (Vec3 direction : {Vec3{1,0,0}, Vec3{1,.4f,.3f}, Vec3{-.1f,1,0}}) {
        const auto plane=MakeCineFinderPlane(direction,mid,100,fov);
        const auto c0=project(plane.center,left), c1=project(plane.center,right);
        CHECK_NEAR(c0.x-c1.x,3.f/plane.depth,.001f);
        CHECK_NEAR(c0.y,c1.y,.0001f);
        const auto expected=CineFrameCenter(direction,mid,fov);
        CHECK_NEAR((c0.x+c1.x)*.5f,expected.x,.001f);
        CHECK_NEAR(c0.y,expected.y,.001f);
    }
    // Ориентация планы (питч/рысканье/крен головы) — в тесте
    // cine_finder_plane_follows_the_course_not_the_head (25.11 вечер).
}
TEST(cine_finder_occupies_explicit_fractions_of_mid_span) {
    // 25.11 вечер (замена «spans the view edges» и правила 16:9): рамка занимает 0.35/0.225 ДОЛИ
    // mid-размаха — явные константы. Реальные числа лога hmd-191424 [cine-view]: RT=1232x1360,
    // mid spanH=2.215, spanV=2.394 (FOV асимметричный).
    const float spanH=2.215f, spanV=2.394f, rtW=1232.f, rtH=1360.f;
    CHECK_NEAR(CineFinderHalfW,.35f,.0001f);
    CHECK_NEAR(CineFinderHalfH,.225f,.0001f);
    float locW=0, locH=0;
    CineFinderHalfLocal(spanH,spanV,&locW,&locH);   // общие mid-спаны: один размер планы на пару глаз
    CHECK_NEAR(2.f*locW,.7f*spanH,.001f);    // ширина — 70% mid-размаха
    CHECK_NEAR(2.f*locH,.45f*spanV,.001f);   // высота — 45% mid-размаха
    const EyeFov fov{-1.1f,1.115f,1.25f,-1.144f};            // tan-края: spanH=2.215, spanV=2.394
    const EyeFrame eye{{0,1,0},{0,0,1},{1,0,0},{}};          // {right,up,fwd}: курс {1,0,0}
    const float depth=CineFinderNearM*100.f;
    const Vec3 apex{depth,0,0};                              // центр планы на курсе, базис курса — как MakeCineFinderPlane
    auto project=[&](float lx,float ly) {
        const Vec3 p=apex+Vec3{0,1,0}*(lx*depth)+Vec3{0,0,1}*(ly*depth);
        return ProjectCineFinder(p,eye,fov.left,fov.up,spanH,spanV);
    };
    const auto c0=project(0,0), l=project(-locW,0), rr=project(locW,0);
    CHECK_NEAR(l.x,c0.x-CineFinderHalfW,.001f);   // края симметричны вокруг курса в tan-долях кадра
    CHECK_NEAR(rr.x,c0.x+CineFinderHalfW,.001f);
    const auto t=project(0,locH), b=project(0,-locH);
    CHECK_NEAR(t.y,c0.y-CineFinderHalfH,.001f);
    CHECK_NEAR(b.y,c0.y+CineFinderHalfH,.001f);
    CHECK_NEAR((rr.x-l.x)*rtW,.7f*rtW,.01f);   // в пикселях глаза доля та же (асимметрия FOV не искажает)
    CHECK(CineFinderThick*spanV<2.f*locH*.05f);   // линия остаётся тонкой относительно рамки
}
TEST(cine_finder_plane_follows_the_course_not_the_head) {
    // 25.11 вечер (вижн, прогон 21:49): рамка — МАСКА НА ПРЕДЪЯВЛЯЕМОЙ КАРТИНКЕ: доворачивается со
    // СКРИПТОВЫМ поворотом курса (Rotation сцены), НЕ следует за движениями головы («не должна крутиться,
    // когда я головой кручу»); при взгляде/наклоне головы — объект сцены. Прежний head-follow базис
    // среднего глаза (25.11 20:19) — красный тест. frameHead (cine_frame_head) — гейт стерео-пути рамки.
    const EyeFov fov{-kPi/4,kPi/4,kPi/4,-kPi/4};
    CHECK(ParseCineViewSettings("").frameHead);
    { const auto menu=VrMenu::Default(); auto*m=menu.Find("host.cine_frame_head"); CHECK(m!=nullptr); if(m)CHECK(m->def==1); }
    const float c=std::cos(30*D), s=std::sin(30*D);
    const EyeFrame level{{0,1,0},{0,0,1},{1,0,0},{}};   // голова на курсе {1,0,0}
    // (а) Питч КУРСА +30: плану наклоняет назад вместе с курсом (up = {-s,0,c}), right — «вправо игры».
    const auto p=MakeCineFinderPlane({c,0,s},level,100,fov);
    CHECK_NEAR(eyedetail::Dot(p.right,{0,1,0}),1,.0001f);
    CHECK_NEAR(eyedetail::Dot(p.up,{-s,0,c}),1,.0001f);
    CHECK_NEAR(eyedetail::Dot(Cross3(p.right,p.up),{c,0,s}),1,.0001f);   // нормаль = курс (анфас по курсу)
    // (а) Рысканье КУРСА 90 при голове на +X: рамка следует за курсом, не за головой (head-follow — красный).
    const auto y=MakeCineFinderPlane({0,1,0},level,100,fov);
    CHECK_NEAR(eyedetail::Dot(y.right,{-1,0,0}),1,.0001f);
    CHECK_NEAR(eyedetail::Dot(y.up,{0,0,1}),1,.0001f);
    // (б) Питч ГОЛОВЫ +30 при том же курсе {1,0,0}: ориентация планы НЕ меняется (объект, а не HUD),
    // центр остаётся указателем на курс — в этом взгляде он НЕ в центре кадра.
    const EyeFrame pitchedHead{{0,1,0},{-s,0,c},{c,0,s},{}};
    const auto h=MakeCineFinderPlane({1,0,0},pitchedHead,100,fov);
    CHECK_NEAR(eyedetail::Dot(h.right,{0,1,0}),1,.0001f);
    CHECK_NEAR(eyedetail::Dot(h.up,{0,0,1}),1,.0001f);
    const auto hc=ProjectCineFinder(h.center,pitchedHead,-1,1,2,2);
    CHECK_NEAR(hc.x,.5f,.001f);
    CHECK_NEAR(hc.y,(1.f+s/c)*.5f,.001f);   // курс ниже поднятого взгляда: указатель смещён вниз кадра
    // (б) Крен ГОЛОВЫ 90: рамка по-прежнему на базисе курса, а не взгляда.
    const EyeFrame rolledHead{{0,0,1},{0,-1,0},{1,0,0},{}};
    const auto r=MakeCineFinderPlane({1,0,0},rolledHead,100,fov);
    CHECK_NEAR(eyedetail::Dot(r.right,{0,1,0}),1,.0001f);
    CHECK_NEAR(eyedetail::Dot(r.up,{0,0,1}),1,.0001f);
}
TEST(cine_view_settings_strict_and_reset) {
    auto s = ParseCineViewSettings("host.cine_mode = 2\nhost.cine_free_deg = 25 # test\n");
    CHECK(s.mode == 2); CHECK_NEAR(s.freeDeg,25,0.001); CHECK(s.vignette);
    s = ParseCineViewSettings("host.cine_mode = 3garbage\nhost.cine_free_deg = nan\nhost.cine_radius_m = -4\nhost.cine_speed = 1e999\n");
    CHECK(s.mode == 0); CHECK_NEAR(s.freeDeg,15,0.001); CHECK_NEAR(s.radius,0,0.001); CHECK_NEAR(s.maxSpeed,45,0.001);
    CHECK(ParseCineViewSettings("").mode == 0);
}
TEST(cine_view_all_maps_but_not_menu) {
    CHECK(CineAllowed(false,true,1)); CHECK(CineAllowed(false,true,2)); CHECK(CineAllowed(false,true,3));
    CHECK(!CineAllowed(true,false,1)); CHECK(!CineAllowed(false,true,0)); CHECK(CineAllowed(false,false,0));
}
TEST(cine_view_entry_deadzone_accumulates_and_follows) {
    CutsceneView v; auto s = Comfort(); const auto h = Head(); VrRef r;
    v.Update(true,1,Scene(0),h,r,1.f/72,s); CHECK(v.active());
    for(int i=1;i<=14;++i) v.Update(true,1,Scene(float(i)),h,r,1.f/72,s);
    CHECK_NEAR(v.yaw(),0,0.001);
    // 19:14: курс ушёл на 14 при неподвижной голове — взгляд отклонён от рамки влево, полоса = 14/30.
    CHECK_NEAR(v.shadeLeft(),14.f/30.f,.01);
    CHECK_NEAR(v.shadeRight(),0,.001);
    for(int i=15;i<=180;++i) v.Update(true,1,Scene(float(i)),h,r,1.f/72,s);
    CHECK(v.yaw()>10*D); CHECK(v.yaw()<180*D);
    CHECK(v.shadeLeft()>.5f);   // догон ещё не дошёл: взгляд далеко от рамки, полоса велика
    for(int i=0;i<900;++i) v.Update(true,1,Scene(180),h,r,1.f/72,s);
    CHECK(v.shadeLeft()<.2f); CHECK(v.shadeRight()<.2f);   // догнал до рамки — почти чисто
}
TEST(cine_view_stationary_noise_and_player_look_no_forced_turn) {
    CutsceneView v; auto s = Comfort(); VrRef r;
    v.Update(true,1,Scene(0),Head(),r,.01f,s);
    for(int i=0;i<500;++i) v.Update(true,1,Scene(i%2?1.f:-1.f),Head(),r,.01f,s);
    // Шум ±1° вокруг курса: полоса от отклонения 1° = 1/30 (новая линейность от рамки), не ноль.
    CHECK_NEAR(v.yaw(),0,.001); CHECK_NEAR(v.shadeLeft(),1.f/30.f,.01); CHECK_NEAR(v.shadeRight(),0,.01);
    v.Update(true,1,Scene(60),Head(-60),r,.01f,s);
    CHECK_NEAR(v.yaw(),0,.001); // XR yaw -60 maps to UE +60.
}
TEST(cine_view_head_alone_free_within_limit_walled_beyond) {
    // По умолчанию (предел 30°) взгляд в стороне сильнее предела мир доворачивает: «нельзя развернуться» (21.11).
    CutsceneView v;auto s=Comfort();s.recenterS=0;VrRef r;
    v.Update(true,1,Scene(0),Head(),r,.01f,s);
    for(int i=0;i<200;++i)v.Update(true,1,Scene(0),Head(-20),r,.01f,s);   // внутри предела — свободно
    CHECK_NEAR(v.yaw(),0,.001);
    CutsceneView w;
    w.Update(true,1,Scene(0),Head(),r,.01f,s);
    for(int i=0;i<200;++i)w.Update(true,1,Scene(0),Head(-80),r,.01f,s);   // за пределом — стена
    CHECK(std::fabs(EyeYawOf(w,Scene(0),Head(-80)))<34.f);
    // Со старым инвариантом (предел 90 = фактически выкл) голова мир не вращает.
    s.maxOffDeg=90;CutsceneView u;
    u.Update(true,1,Scene(0),Head(),r,.01f,s);
    for(int i=0;i<200;++i)u.Update(true,1,Scene(0),Head(-80),r,.01f,s);
    CHECK_NEAR(u.yaw(),0,.001);
    EyeFrame e;CHECK(u.Eye(Scene(0),Head(-80),Head(-80),100,&e));CHECK(e.fwd.y>.98f);
}
TEST(cine_view_wall_blocks_excess_turn) {
    CutsceneView v;auto s=Comfort();VrRef r;
    v.Update(true,1,Scene(0),Head(),r,.01f,s);
    for(int i=0;i<40;++i)v.Update(true,1,Scene(90),Head(),r,.01f,s);   // 0.4 с: стена догнала, дальше 30°+запас не уйти
    CHECK(std::fabs(EyeYawOf(v,Scene(90),Head())-90)<34.f);
    for(int i=0;i<300;++i)v.Update(true,1,Scene(90),Head(),r,.01f,s);   // затем мягкий догон до сцены
    CHECK_NEAR(EyeYawOf(v,Scene(90),Head()),90,6);
    CHECK_NEAR(v.shadeLeft(),0,.1);CHECK_NEAR(v.shadeRight(),0,.1);   // остаток догона ~2° честно виден в полосе
}
TEST(cine_view_wrap_shortest_path_and_direction_change) {
    CHECK_NEAR(CineWrap(359*D),-D,.0001);
    CutsceneView v; auto s=Comfort(); VrRef r;
    v.Update(true,1,Scene(179),Head(),r,.01f,s);
    v.Update(true,1,Scene(-179),Head(),r,.01f,s);
    CHECK_NEAR(v.yaw(),179*D,.001);
    for(int i=0;i<400;++i)v.Update(true,1,Scene(100),Head(),r,.01f,s);
    CHECK(CineWrap(v.yaw()-179*D)<-10*D);
    CHECK_NEAR(v.shadeLeft(),0,.1);CHECK_NEAR(v.shadeRight(),0,.1);   // остаток догона ~2° честно виден в полосе
}
TEST(cine_view_fps_invariant_and_speed_bounded) {
    auto run=[](int fps) { CutsceneView v; auto s=Comfort(); VrRef r;   // 2 с при 90°: первая секунда — выдержка, вторая — доворот
        v.Update(true,1,Scene(0),Head(),r,1.f/fps,s);
        for(int i=0;i<2*fps;++i)v.Update(true,1,Scene(90),Head(),r,1.f/fps,s);
        return v.yaw(); };
    CHECK(run(72)>20*D); CHECK_NEAR(run(36),run(144),8*D); CHECK(run(144)<=90.1*D);
}
TEST(cine_view_reset_mode_epoch_tracking_and_exit) {
    CutsceneView v; auto s=Comfort(); VrRef r;
    v.Update(true,1,Scene(10),Head(),r,.01f,s);
    v.Update(true,2,Scene(80),Head(),r,.01f,s); CHECK_NEAR(v.yaw(),80*D,.001);
    v.Update(false,2,Scene(0),Head(),r,.01f,s); CHECK(v.active());   // короткое пропадание держит якорь (dropout-терпимость)
    for(int i=0;i<200;++i)v.Update(false,2,Scene(0),Head(),r,.01f,s);   // долгое — честный сброс
    CHECK(!v.active()); CHECK_NEAR(v.shadeLeft(),0,.001); CHECK_NEAR(v.shadeRight(),0,.001);
    v.Update(true,2,Scene(20),Head(),r,.01f,s); CHECK_NEAR(v.yaw(),20*D,.001);
    s.mode=2; v.Update(true,2,Scene(100),Head(),r,.01f,s); CHECK_NEAR(v.yaw(),100*D,.001);
    Pose bad=Head();bad.q.x=NAN;v.Update(true,2,Scene(100),bad,r,.01f,s);CHECK(!v.active());
}
TEST(cine_view_roomscale_limits_and_ipd_preserved) {
    CutsceneView v; auto s=Comfort(); Pose h=Head(); VrRef r;
    v.Update(true,1,Scene(0),h,r,.01f,s);
    h.p.x=1; Pose l=h,rr=h;l.p.x-=.032f;rr.p.x+=.032f;EyeFrame a,b;
    CHECK(v.Eye(Scene(0),h,l,100,&a));CHECK(v.Eye(Scene(0),h,rr,100,&b));
    CHECK_NEAR((a.pos.y+b.pos.y)/2,15,.001);
    CHECK_NEAR(eyedetail::Len(b.pos-a.pos),6.4,.001);
}
TEST(cine_view_flat_floor_and_head_rotation_not_filtered) {
    CutsceneView v; auto s=Comfort(); Pose h=Head(); VrRef r;
    SceneCam c=Scene(0);c.fwd={.5f,0,.8660254f};c.up={-.8660254f,0,.5f};
    v.Update(true,1,c,h,r,.01f,s);EyeFrame e;
    CHECK(v.Eye(c,h,h,100,&e));CHECK_NEAR(e.up.z,1,.001);CHECK_NEAR(e.fwd.z,0,.001);
    h=Head(-45);CHECK(v.Eye(c,h,h,100,&e));CHECK(e.fwd.y>.7f);
}
TEST(cine_view_free_fixed_and_original_camera_modes) {
    CutsceneView v;auto s=Comfort();s.mode=2;s.recenterS=0;s.vignette=false;s.maxOffDeg=90;VrRef r;Pose h=Head();   // без стены: чистая проверка якоря
    v.Update(true,1,Scene(10),h,r,.01f,s);
    v.Update(true,1,Scene(80),h,r,.01f,s);CHECK_NEAR(v.yaw(),10*D,.001);CHECK_NEAR(v.shadeLeft(),0,.001);CHECK_NEAR(v.shadeRight(),0,.001);
    s.mode=3;v.Update(true,1,Scene(120),h,r,.01f,s);
    EyeFrame e;h=Head(80);h.p={3,2,4};CHECK(v.Eye(Scene(120),h,h,100,&e));
    CHECK_NEAR(e.fwd.x,Scene(120).fwd.x,.001);CHECK_NEAR(eyedetail::Len(e.pos),0,.001);
}
TEST(cine_view_menu_selector_serializes_and_has_rollback) {
    auto m=VrMenu::Default();auto* it=m.Find("host.cine_mode");CHECK(it!=nullptr);
    if(it) {CHECK(it->min==0);CHECK(it->max==2);CHECK(it->value==0);}
    CHECK(m.Find("host.cine_shade")!=nullptr);CHECK(m.Find("host.cine_free_deg")!=nullptr);
    auto* rc=m.Find("host.cine_recenter_s");CHECK(rc!=nullptr);
    if(rc) { CHECK(rc->def==1); CHECK(rc->min==0); CHECK(rc->max>=3); }
    auto* mx=m.Find("host.cine_max_off_deg");CHECK(mx!=nullptr);
    if(mx) { CHECK(mx->def==30); CHECK(mx->min>=5); CHECK(mx->max>=90); }
    auto* fr=m.Find("host.cine_frame");CHECK(fr!=nullptr);
    if(fr) { CHECK(fr->def==1); CHECK(fr->max==1); }
    CHECK(m.Find("host.cine_calib")!=nullptr);
}
TEST(cine_view_settings_include_recenter) {
    auto s=ParseCineViewSettings("host.cine_recenter_s = 2.5 # ok\n");
    CHECK_NEAR(s.recenterS,2.5,.001);
    s=ParseCineViewSettings("host.cine_recenter_s = -1\n");
    CHECK_NEAR(s.recenterS,0,.001);
    s=ParseCineViewSettings("host.cine_recenter_s = 9\n");
    CHECK_NEAR(s.recenterS,5,.001);
    s=ParseCineViewSettings("host.cine_max_off_deg = 45\n");
    CHECK_NEAR(s.maxOffDeg,45,.001);
    s=ParseCineViewSettings("host.cine_max_off_deg = 2\n");
    CHECK_NEAR(s.maxOffDeg,5,.001);
    s=ParseCineViewSettings("host.cine_max_off_deg = 500\n");
    CHECK_NEAR(s.maxOffDeg,90,.001);
    CHECK(s.frame);   // рамка-указатель включена по умолчанию
    s=ParseCineViewSettings("host.cine_frame = 0\n");
    CHECK(!s.frame);
    s=ParseCineViewSettings("host.cine_frame = 1\nhost.cine_mode = 2\n");
    CHECK(s.frame&&s.mode==2);
    s=ParseCineViewSettings("host.cine_calib = 1\n");
    CHECK(s.calib);
    s=ParseCineViewSettings("host.cine_calib = 0\n");
    CHECK(!s.calib);
}
TEST(cine_band_and_vert_alpha_geometry) {
    // Полосы: левый глаз покрывает [0,CineSideBandW], правый [1-W,1]; низ шире верха (фидбек 21.11: низ «еле заметный»).
    float lo0=1,hi0=0,lo1=1,hi1=0;
    for(int i=0;i<16;++i) {
        float a0,b0,a1,b1; CineBandX(0,i,16,CineSideBandW,&a0,&b0); CineBandX(1,i,16,CineSideBandW,&a1,&b1);
        lo0=std::min(lo0,a0);hi0=std::max(hi0,b0);lo1=std::min(lo1,a1);hi1=std::max(hi1,b1);
        CHECK(a0>=-1e-4&&b0<=CineSideBandW+1e-4&&a1>=1-CineSideBandW-1e-4&&b1<=1+1e-4);
    }
    CHECK_NEAR(lo0,0,.001);CHECK_NEAR(hi0,CineSideBandW,.001);CHECK_NEAR(lo1,1-CineSideBandW,.001);CHECK_NEAR(hi1,1,.001);
    CHECK(CineBottomBandH>CineTopBandH);
    CHECK_NEAR(CineVertAlpha(0,0,1),1,.00001);     // верх: тёмный верхний край
    CHECK_NEAR(CineVertAlpha(CineTopBandH+.01f,0,1),0,.00001);
    CHECK_NEAR(CineVertAlpha(1,1,1),1,.00001);     // низ: тёмный нижний край
    CHECK_NEAR(CineVertAlpha(1.f-CineBottomBandH-.01f,1,1),0,.00001);
    CHECK_NEAR(CineVertAlpha(.5f,1,0),0,.00001);
}
TEST(cine_frame_tris_layout_and_colors) {
    // 23.11: рамка прямоугольная, координаты ЛОКАЛЬНЫЕ (центр 0, y вверх, tan-единицы), три слоя: тень + свечение + белое.
    mevr::CineVtx buf[2048];
    const int n=mevr::CineFrameTris(.20f,.12f,.010f,.030f,mevr::CineRgb(255,255,255,255),mevr::CineRgb(90,255,255,255),mevr::CineRgb(110,0,0,0),buf,2048);
    CHECK(n>=900);   // скругления+колпачки плеч+слои, не плоская рамка
    CHECK(n%3==0);CHECK(n<=2048);
    bool white=false,glow=false,shadow=false;
    for(int i=0;i<n;++i) {
        const mevr::CineVtx& v=buf[i];
        CHECK(v.x>-.30f&&v.x<.30f&&v.y>-.22f&&v.y<.22f);   // локальные tan-единицы, прямоугольник с запасом слоёв
        CHECK(v.rhw==1.f);
        const int a=(int)((v.c>>24)&255);
        if(a>200)white=true;
        if(a>0&&a<200)glow=true;
    }
    // тень: тёмные вершины (RGB~0) с заметной альфой
    for(int i=0;i<n;++i) { const mevr::CineVtx& v=buf[i]; const int a=(int)((v.c>>24)&255);
        if(a>60&&(int)((v.c>>16)&255)<40&&(int)((v.c>>8)&255)<40)shadow=true; }
    CHECK(white);CHECK(glow);CHECK(shadow);
}
TEST(cine_view_wall_engages_smoothly) {
    CutsceneView v;auto s=Comfort();VrRef r;
    v.Update(true,1,Scene(0),Head(),r,.01f,s);
    float prev=0,inc[8];
    for(int i=0;i<8;++i) { v.Update(true,1,Scene(90),Head(),r,.01f,s); const float cur=v.yaw(); inc[i]=cur-prev; prev=cur; }
    CHECK(inc[0]<.3f*D);   // первый тик почти не двигает (потолок 3°/тик): разгон вместо рывка
    for(int i=1;i<8;++i)CHECK(inc[i]>inc[i-1]);   // плавный набор скорости
}
TEST(cine_view_vignette_sides_smooth_symmetric_center_clear) {
    // 23.11 фидбек: затемнение шло к носу, а должно по вискам наружу. Левый глаз темнеет к левому краю, правый к правому, нос всегда чист.
    CHECK_NEAR(CineSideAlpha(CineSideBandW+.1f,0,1),0,.00001);   // за пределом полосы чисто
    CHECK_NEAR(CineSideAlpha(0,0,1),1,.00001);      // левый глаз: висок = левый край текстуры
    CHECK_NEAR(CineSideAlpha(1,0,1),0,.00001);      // левый глаз: нос = правый край — чисто
    CHECK_NEAR(CineSideAlpha(1,1,1),1,.00001);      // правый глаз: висок = правый край
    CHECK_NEAR(CineSideAlpha(0,1,1),0,.00001);      // правый глаз: нос чисто
    CHECK_NEAR(CineSideAlpha(.9f,0,1),0,.00001);
    CHECK_NEAR(CineSideAlpha(.1f,1,1),0,.00001);
    for(int i=0;i<=100;++i) {
        const float x=i/100.f;
        CHECK(CineSideAlpha(x,0,.7f)>=0&&CineSideAlpha(x,0,.7f)<=.7f);
        CHECK(CineSideAlpha(x,1,.7f)>=0&&CineSideAlpha(x,1,.7f)<=.7f);
    }
    CHECK(CineSideAlpha(.1f,0,1)>CineSideAlpha(.2f,0,1));
    CHECK(CineSideAlpha(.9f,1,1)>CineSideAlpha(.8f,1,1));
}
TEST(cine_view_dropout_tolerance_keeps_anchor_through_flicker) {
    // 23.11 лог: детектор/камерная матрица мерцают (ВХОД/ВЫХОД 0.4-7 с) и каждое мигание сбрасывало якорь — рамка «летала».
    CutsceneView v;auto s=Comfort();s.recenterS=0;VrRef r;
    v.Update(true,1,Scene(0),Head(),r,.01f,s);
    for(int i=0;i<40;++i)v.Update(true,1,Scene(90),Head(),r,.01f,s);   // стена доводит якорь к цели: yaw уходит от 0
    const float anchored=v.yaw();
    CHECK(anchored>10*D);
    for(int i=0;i<60;++i)v.Update(false,1,Scene(90),Head(),r,.01f,s);   // 0.6 с пропадания: состояние держится
    CHECK(v.active());
    CHECK_NEAR(v.yaw(),anchored,.001);
    v.Update(true,1,Scene(90),Head(),r,.01f,s);   // вернулись — без пере-якоря
    CHECK_NEAR(v.yaw(),anchored,.001);
    for(int i=0;i<200;++i)v.Update(false,1,Scene(90),Head(),r,.01f,s);   // 2 с пропадания: честный сброс
    CHECK(!v.active());
    v.Update(true,1,Scene(80),Head(),r,.01f,s);   // новый вход — новый якорь
    CHECK_NEAR(v.yaw(),80*D,.001);
}
TEST(cine_view_ropeburn_grab_drops_comfort_immediately_and_reanchors) {
    CutsceneView v;
    auto settings = Comfort();
    VrRef ref;
    v.Update(true, 1, Scene(0), Head(), ref, .01f, settings);
    CHECK(v.active());
    settings.mode = 0;
    v.Update(false, 1, Scene(35), Head(), ref, .01f, settings);
    CHECK(!v.active());
    settings.mode = 1;
    v.Update(true, 1, Scene(60), Head(), ref, .01f, settings);
    CHECK(v.active());
    CHECK_NEAR(v.yaw(), 60 * D, .001);
}
TEST(cine_view_screen_gap_without_head) {
    // Рамка стоит на цели относительно экрана: поворот головы не двигает её (ревью 23.11).
    CutsceneView v;auto s=Comfort();s.maxOffDeg=90;s.recenterS=0;s.vignette=false;VrRef r;
    v.Update(true,1,Scene(0),Head(),r,.01f,s);
    v.Update(true,1,Scene(60),Head(),r,.01f,s);
    const float sg=v.screenGap();
    v.Update(true,1,Scene(60),Head(-40),r,.01f,s);   // голова повернулась — screenGap не меняется, gap меняется
    CHECK_NEAR(v.screenGap(),sg,.001);
    CHECK(v.gap()!=sg);
}
TEST(cine_view_vignette_is_directional_one_side_only) {
    // 25.11 19:14: сторона = сторона отклонения взгляда от ТЕКУЩЕГО курса рамки; знак XR настоящий
    // (XR-влево +  -> взгляд UE-влево  -> курс справа от взгляда  -> растёт левая полоса).
    CutsceneView v;auto s=Comfort();s.maxOffDeg=90;s.recenterS=0;VrRef r;
    v.Update(true,1,Scene(0),Head(),r,.01f,s);
    v.Update(true,1,Scene(90),Head(),r,.01f,s);   // камера ушла на 90 вправо, голова на месте: взгляд левее курса
    CHECK_NEAR(v.shadeLeft(),1,.001);
    CHECK_NEAR(v.shadeRight(),0,.001);
    v.Update(true,1,Scene(90),Head(-60),r,.01f,s);   // голова к курсу: отклонение 30 -> левая полоса слабее
    CHECK_NEAR(v.shadeLeft(),1.f/3,.001);
    CHECK_NEAR(v.shadeRight(),0,.001);
    v.Update(true,1,Scene(-90),Head(60),r,.01f,s);
    CHECK_NEAR(v.shadeRight(),1.f/3,.001);
    CHECK_NEAR(v.shadeLeft(),0,.001);
}
TEST(cine_view_vignette_toggle_is_immediate_in_comfort_and_free_modes) {
    auto s=Comfort();s.maxOffDeg=90;s.recenterS=0;CutsceneView v;VrRef r;
    v.Update(true,1,Scene(0),Head(),r,.01f,s);
    v.Update(true,1,Scene(0),Head(-70),r,.01f,s);   // взгляд на 70 правее курса
    CHECK(v.shadeRight()>.5f);
    s.vignette=false;v.Update(true,1,Scene(0),Head(-70),r,.01f,s);CHECK_NEAR(v.shadeRight(),0,.0001);
    s.vignette=true;s.mode=2;CutsceneView w;   // свободный режим тоже затемняет по отклонению от курса
    w.Update(true,1,Scene(0),Head(),r,.01f,s);
    w.Update(true,1,Scene(0),Head(-70),r,.01f,s);
    CHECK(w.shadeRight()>.5f);
    s.vignette=false;w.Update(true,1,Scene(0),Head(-70),r,.01f,s);CHECK_NEAR(w.shadeRight(),0,.0001);
}
TEST(cine_view_sustained_offset_recenters_world) {
    CutsceneView v;auto s=Comfort();VrRef r;   // recenterS=1 по умолчанию; офсет 25° внутри стены, но за допуском
    v.Update(true,1,Scene(0),Head(),r,.01f,s);
    for(int i=0;i<80;++i)v.Update(true,1,Scene(25),Head(),r,.01f,s);   // 0.8 с: ещё не доворачивает
    CHECK_NEAR(v.yaw(),0,.001);
    CHECK_NEAR(v.shadeLeft(),25.f/30.f,.01);   // 19:14: камера ушла на 25 — взгляд отклонён от рамки влево, полоса растёт линейно
    for(int i=0;i<300;++i)v.Update(true,1,Scene(25),Head(),r,.01f,s);   // дальше — плавный догон
    CHECK_NEAR(EyeYawOf(v,Scene(25),Head()),25,6);
    CHECK_NEAR(v.shadeLeft(),0,.1);   // остаток догона ~2° честно виден в полосе
}
TEST(cine_view_recenter_disabled_or_short_look_never_spins) {
    auto s=Comfort();s.maxOffDeg=90;s.recenterS=0;CutsceneView v;VrRef r;   // стека нет, доворота нет
    v.Update(true,1,Scene(0),Head(),r,.01f,s);
    for(int i=0;i<300;++i)v.Update(true,1,Scene(25),Head(),r,.01f,s);
    CHECK_NEAR(v.yaw(),0,.001);   // 0 = выключено целиком
    s.recenterS=1;CutsceneView w;
    w.Update(true,1,Scene(0),Head(),r,.01f,s);
    for(int i=0;i<80;++i)w.Update(true,1,Scene(25),Head(),r,.01f,s);
    CHECK_NEAR(w.yaw(),0,.001);   // короткий осмотр не дёргает мир
}
TEST(cine_view_vertical_shade_below_and_above) {
    CutsceneView v;auto s=Comfort();VrRef r;
    v.Update(true,1,SceneP(0,0),Head(),r,.01f,s);
    for(int i=0;i<40;++i)v.Update(true,1,SceneP(0,-15),HeadP(-45),r,.01f,s);   // смотрим на 30° ниже камеры сцены: низ
    CHECK(v.shadeDown()>.3f); CHECK_NEAR(v.shadeUp(),0,.001);
    CutsceneView w;
    w.Update(true,1,SceneP(0,0),Head(),r,.01f,s);
    for(int i=0;i<40;++i)w.Update(true,1,SceneP(0,15),HeadP(45),r,.01f,s);   // выше: верх
    CHECK(w.shadeUp()>.3f); CHECK_NEAR(w.shadeDown(),0,.001);
}
TEST(cine_view_vertical_within_band_clean) {
    CutsceneView v;auto s=Comfort();VrRef r;
    v.Update(true,1,SceneP(0,-15),HeadP(-10),r,.01f,s);   // якорь по курсу сцены, не по входной позе
    for(int i=0;i<40;++i)v.Update(true,1,SceneP(0,-15),HeadP(-10),r,.01f,s);
    // 19:14 [02:54] «очень быстро появляется» -> теперь линейно от курса: отклонение 5° по pitch = 5/30,
    // горизонталь чиста (HeadP не меняет yaw).
    CHECK_NEAR(v.shadeUp(),1.f/6,.001);CHECK_NEAR(v.shadeDown(),0,.001);
    CHECK_NEAR(v.shadeLeft(),0,.001);CHECK_NEAR(v.shadeRight(),0,.001);
}
TEST(cine_view_free_zone_vertical_and_calibration_reset) {
    auto s=Comfort();s.mode=2;s.freeRadius=1;CutsceneView v;VrRef r;Pose h=Head();
    v.Update(true,1,Scene(0),h,r,.01f,s);
    h.p={3,-.8f,4};EyeFrame e;CHECK(v.Eye(Scene(0),h,h,100,&e));
    CHECK_NEAR(std::hypot(e.pos.x,e.pos.y),100,.001);CHECK_NEAR(e.pos.z,-80,.001);
    r.pos.x=2;v.Update(true,1,Scene(75),h,r,.01f,s);CHECK_NEAR(v.yaw(),75*D,.001);
    CHECK(v.Eye(Scene(75),h,h,100,&e));CHECK_NEAR(eyedetail::Len(e.pos),0,.001);
}
TEST(cine_view_menu_change_events_and_host_only_storage) {
    auto m=VrMenu::Default();
    for(int t=0;t<(int)m.tabs.size();++t)for(int i=0;i<(int)m.tabs[t].items.size();++i)
        if(m.tabs[t].items[i].key=="host.cine_mode") {
            m.active=t;MenuHit h;h.tab=t;h.item=i;h.part=2;
            CHECK(m.Click(h).kind==MenuEvent::Changed);CHECK(m.Find("host.cine_mode")->value==1);
            CHECK(m.SerializeParams().find("cine")==std::string::npos);
            CHECK(VrMenu::ApplyStoredValue(*m.Find("host.cine_mode"),"3"));CHECK(m.Find("host.cine_mode")->value==2);
            h.part=1;CHECK(m.Click(h).kind==MenuEvent::Changed);CHECK(m.Find("host.cine_mode")->value==1);
            return;
        }
    CHECK(false);
}

// HMD 26.11 (видео 10:21-10:31, кадры ~622-626 с; лог mevr2 384.2 Health 100->0, [cine-view] ВХОД 384.234 .. ВЫХОД 388.547):
// при смерти игра в чёрном, а рамка катсцены рисовалась поверх. В тёмном экране оверлей катсцены не нужен.
TEST(cine_overlay_hidden_while_screen_dark) {
    CHECK(CineScreenDark(0, true, 0.f, false));        // пешка мертва (Health<=0)
    CHECK(!CineScreenDark(100, true, 0.f, true));      // живой, затемнения нет
    CHECK(CineScreenDark(100, true, .95f, true));      // штатное затемнение камеры почти полное
    CHECK(!CineScreenDark(100, true, .5f, true));      // частичное затемнение — рамку оставляем
    CHECK(!CineScreenDark(0, false, 1.f, false));      // ничего не прочитано — не прячем
    CHECK(CineOverlayFresh(1000, 1500));               // признак свежий
    CHECK(!CineOverlayFresh(1000, 2600));              // признак не обновлялся >1 с — не доверяем (тик остановился)
}
