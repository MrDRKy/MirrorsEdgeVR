#include "harness.hpp"
#include "../core/vr_menu.hpp"
#include "../core/drive_core.hpp"
#include "../core/vr_loco.hpp"
namespace {
using namespace mevr;
float cx(const MenuRect& r) { return r.x + r.w * 0.5f; }
float cy(const MenuRect& r) { return r.y + r.h * 0.5f; }
bool GetParam(const trav::Params& p, const std::string& k, double* out) {
#define X(t, n, d, doc) if (k == #n) { *out = (double)p.n; return true; }
    TRAV_PARAMS(X)
#undef X
    return false;
}
}
TEST(menu_default_params_exist_and_match_me_profile) {
    VrMenu m = VrMenu::Default();
    const trav::Params me = DriveCore::MeParams();
    int checked = 0;
    for (const MenuTab& t : m.tabs) for (const MenuItem& it : t.items) {
        if (it.key.compare(0, 5, "loco.") == 0) {   // локомоция: умолчание меню = LocoParams
            const LocoParams lp; const std::string k = it.key.substr(5);
            const double d = k == "turnMax" ? lp.turnMax : k == "turnScale" ? lp.turnScale : k == "turnFloor" ? lp.turnFloor : k == "blockPress" ? lp.blockPress : k == "frictionPull" ? lp.frictionPull : k == "accelUp" ? lp.accelUp : k == "runSmoothTau" ? lp.runSmoothTau : k == "strongSwing" ? lp.strongSwing : k == "strongGain" ? lp.strongGain : k == "memWindow" ? lp.memWindow : k == "memAccel" ? lp.memAccel : k == "stickExpo" ? lp.stickExpo : k == "gateIn" ? lp.gateIn : k == "gateOut" ? lp.gateOut : k == "magExpo" ? lp.magExpo : k == "targetSlew" ? lp.targetSlew : k == "alignRate" ? lp.alignRate : k == "turnNear" ? lp.turnNear : k == "turnFar" ? lp.turnFar : k == "turnRefTop" ? lp.turnRefTop : k == "turnRefLow" ? lp.turnRefLow : k == "sideDamp" ? lp.sideDamp : k == "turnCurvePow" ? lp.turnCurvePow : k == "headPush" ? lp.headPush : k == "headPushR" ? lp.headPushR : k == "headReturn" ? lp.headReturn : k == "headLeanDepth" ? lp.headLeanDepth : -1e9;
            CHECK_NEAR(d, it.def, 1e-6); ++checked; continue; }
        if (!it.IsTravParam() || it.key.rfind("turn.",0)==0 || it.key.rfind("roll.",0)==0 || it.key.rfind("body.",0)==0 || it.key.rfind("input.",0)==0 || it.key.rfind("arms.",0)==0 || it.key.rfind("weapon.",0)==0 || it.key.rfind("grip.",0)==0 || it.key.rfind("hands.",0)==0 || it.key.rfind("handL.",0)==0 || it.key.rfind("handR.",0)==0 || it.key == "bodyBack_cm" || it.key == "meshBack_cm" || it.key == "armRoll_deg" || it.key == "armPin_cm" || it.key == "dmgFlash" || it.key == "slideFx" || it.key == "armSlack" || it.key == "hangBody" || it.key == "dmgFx" || it.key.rfind("handOff", 0) == 0 || it.key == "handScale_pct" || it.key == "armLag_x10") continue;
        double v = -1e9; CHECK(GetParam(me, it.key, &v)); CHECK_NEAR(v, it.def, 1e-9);   // умолчание меню = профиль ME, ключ существует
        CHECK(it.min <= it.def && it.def <= it.max); ++checked;
    }
    CHECK(checked >= 6);
}
TEST(menu_wallrun_profile_height_and_tuning_are_exposed) {
    VrMenu m=VrMenu::Default();auto* height=m.Find("wallRunMeHeight");auto* grav=m.Find("wallRunMeGrav");auto* rise=m.Find("wallRunRise");
    CHECK(height && grav && rise);if(!height||!grav||!rise)return;
    CHECK(height->min==0 && height->max>=1.7);CHECK(!height->hint.empty());CHECK(!grav->hint.empty());CHECK(!rise->hint.empty());
    height->value=0;trav::Params p;std::vector<std::string> errors;
    CHECK(trav::applyProfile(p,m.SerializeParams(),&errors));CHECK_NEAR(p.wallRunMeHeight,0,1e-9);CHECK_NEAR(p.wallRunRise,3.5,1e-9);
    height->value=2.1;CHECK(trav::applyProfile(p,m.SerializeParams(),&errors));CHECK_NEAR(p.wallRunMeHeight,2.1,1e-9);
}
TEST(menu_serialize_only_changed_params_and_valid_for_traversal) {
    VrMenu m = VrMenu::Default();
    CHECK(m.SerializeParams().empty());
    m.Find("wallKickCling")->value = 1.2; m.Find("gripMemory")->value = 0.3;
    const std::string s = m.SerializeParams();
    trav::Params p = DriveCore::MeParams(); std::vector<std::string> errs;
    CHECK(trav::applyProfile(p, s, &errs)); CHECK(errs.empty());
    CHECK_NEAR(p.wallKickCling, 1.2, 1e-9); CHECK_NEAR(p.gripMemory, 0.3, 1e-9);
    CHECK(s.find("wallKickMinSpeed") == std::string::npos);
}
TEST(menu_hit_tabs_rows_and_stepper_parts) {
    VrMenu m = VrMenu::Default(); m.active = 1;
    MenuHit h = m.HitTest(cx(m.TabRect(2)), cy(m.TabRect(2))); CHECK(h.tab == 2 && h.item < 0);
    h = m.HitTest(cx(m.RowRect(0)), cy(m.RowRect(0))); CHECK(h.item < 0);   // заголовок не интерактивен
    h = m.HitTest(cx(m.MinusRect(1)), cy(m.MinusRect(1))); CHECK(h.tab == 1 && h.item == 1 && h.part == 1);
    h = m.HitTest(cx(m.PlusRect(1)), cy(m.PlusRect(1))); CHECK(h.item == 1 && h.part == 2);
    h = m.HitTest(m.RowRect(1).x + 20, cy(m.RowRect(1))); CHECK(h.item == 1 && h.part == 0); CHECK(m.Click(h).kind == MenuEvent::None); // текст показывает подсказку, но не меняет значение
    h = m.HitTest(5, 700); CHECK(h.tab < 0);
}
TEST(menu_twelve_tabs_are_readable_and_hit_without_overlapping_rows) {
    VrMenu m = VrMenu::Default(); MenuTab give; give.name = u8"Выдать"; m.tabs.push_back(give);
    CHECK(m.tabs.size() == 12);
    for (int i=0; i<12; ++i) {
        const auto r=m.TabRect(i);
        CHECK(r.w >= 145.f && r.h >= 38.f && r.y + r.h <= VrMenu::kRow0);
        CHECK(m.HitTest(cx(r),cy(r)).tab==i);
        for(int j=0;j<i;++j){const auto s=m.TabRect(j);CHECK(r.x+r.w<=s.x||s.x+s.w<=r.x||r.y+r.h<=s.y||s.y+s.h<=r.y);}
    }
    CHECK(m.TabRect(6).y > m.TabRect(0).y);
}
TEST(menu_page_buttons_scroll_without_changing_parameters) {
    VrMenu m=VrMenu::Default(); m.active=1;
    const auto before=m.SerializeParams();
    const auto down=m.HitTest(cx(m.PageDownRect()),cy(m.PageDownRect()));
    CHECK(m.Click(down).kind==MenuEvent::Scrolled); CHECK(m.Scroll()>0);
    CHECK(m.SerializeParams()==before);
    const auto up=m.HitTest(cx(m.PageUpRect()),cy(m.PageUpRect()));
    CHECK(m.Click(up).kind==MenuEvent::Scrolled); CHECK(m.Scroll()==0);
    CHECK(m.Click(up).kind==MenuEvent::None); CHECK(m.SerializeParams()==before);
}
TEST(menu_weapon_groups_keep_keys_values_and_headers_noninteractive) {
    VrMenu m=VrMenu::Default();
    auto* weight=m.Find("weapon.weight.strength"); auto* off=m.Find("weapon.offhand.posF");
    CHECK(weight && off); if(!weight||!off)return;
    weight->value=1.4;off->value=2;
    const auto saved=m.SerializeParams();
    CHECK(saved.find("weapon.weight.strength = 1.4")!=std::string::npos);
    CHECK(saved.find("weapon.offhand.posF = 2")!=std::string::npos);
    for(const auto& tab:m.tabs)for(const auto& item:tab.items)if(item.kind==MenuKind::Label)CHECK(item.key.empty()&&!item.enabled);
}
TEST(menu_click_stepper_clamps_and_snaps) {
    VrMenu m = VrMenu::Default(); m.active = 1;
    MenuItem& it = *m.Find("wallKickCling");
    MenuHit plus; plus.tab = 1; plus.item = (int)(&it - m.tabs[1].items.data()); plus.part = 2; MenuHit minus = plus; minus.part = 1;
    CHECK(m.Click(plus).kind == MenuEvent::Changed); CHECK_NEAR(it.value, 0.8, 1e-9);
    for (int i = 0; i < 20; ++i) m.Click(plus);
    CHECK_NEAR(it.value, 1.5, 1e-9); CHECK(m.Click(plus).kind == MenuEvent::None);   // упёрлись в максимум
    for (int i = 0; i < 40; ++i) m.Click(minus);
    CHECK_NEAR(it.value, 0.0, 1e-9);
}
TEST(menu_click_toggle_button_tab_and_disabled) {
    VrMenu m = VrMenu::Default();
    MenuHit b; b.tab = 0; b.item = 0;
    MenuEvent e = m.Click(b); CHECK(e.kind == MenuEvent::Action && e.action == "resume");
    b.item = 1; CHECK(m.Click(b).kind == MenuEvent::None);   // рестарт пока отключён
    const int vt = (int)m.tabs.size() - 1; m.active = vt; MenuHit t; t.tab = vt; t.item = 0; CHECK(m.Click(t).kind == MenuEvent::Changed); CHECK(m.tabs[vt].items[0].value > 0.5);
    CHECK(m.Click(t).kind == MenuEvent::Changed); CHECK(m.tabs[vt].items[0].value < 0.5);
    MenuHit tab; tab.tab = 2; CHECK(m.Click(tab).kind == MenuEvent::TabChanged && m.active == 2);
    CHECK(m.Click(tab).kind == MenuEvent::None);
}
TEST(menu_ray_to_panel_center_corners_and_misses) {
    MenuPanel p; p.c = {0, 1.5f, -1.2f}; p.width = 1.0f; float x, y;
    CHECK(RayToPanel(p, {0, 1.5f, 0}, {0, 0, -1}, &x, &y)); CHECK_NEAR(x, 512, 0.5); CHECK_NEAR(y, 384, 0.5);
    CHECK(RayToPanel(p, {0.5f, 1.5f, 0}, {0, 0, -1}, &x, &y)); CHECK_NEAR(x, 1023.9, 1.0);
    CHECK(RayToPanel(p, {0, 1.5f + p.Height() * 0.25f, 0}, {0, 0, -1}, &x, &y)); CHECK_NEAR(y, 192, 0.5);   // выше центра — меньше y
    CHECK(!RayToPanel(p, {0.6f, 1.5f, 0}, {0, 0, -1}, &x, &y));   // мимо справа
    CHECK(!RayToPanel(p, {0, 1.5f, 0}, {0, 0, 1}, &x, &y));       // от панели
    CHECK(!RayToPanel(p, {0, 1.5f, 0}, {1, 0, 0}, &x, &y));       // параллельно
    CHECK(RayToPanel(p, {0, 0.5f, 0.3f}, {0, 0.6f, -0.9f}, &x, &y));   // наклонный луч попадает
}

TEST(menu_scroll_long_tab) {
    VrMenu m = VrMenu::Default(); m.active = 1;
    for (int i = 0; i < 8; ++i) m.tabs[1].items.push_back(VrMenu::Stepper(u8"x", "wallKickCling", 0.7, 0, 1.5, 0.1));
    const int n = (int)m.tabs[1].items.size(); CHECK(n > VrMenu::kRowsVisible); CHECK(m.MaxScroll() == n - VrMenu::kRowsVisible);
    CHECK(m.RowVisible(0) && !m.RowVisible(n - 1));
    CHECK(!m.ScrollBy(-1));   // выше начала нельзя
    CHECK(m.ScrollBy(3) && m.Scroll() == 3 && !m.RowVisible(0) && m.RowVisible(std::min(n - 1, 3 + VrMenu::kRowsVisible - 1)));
    CHECK(m.ScrollBy(100) && m.Scroll() == m.MaxScroll());
    MenuHit h = m.HitTest(m.MinusRect(m.Scroll()).x + 5, m.MinusRect(m.Scroll()).y + 5); CHECK(h.item == m.Scroll() && h.part == 1);   // верхняя видимая строка
    CHECK(m.RowRect(m.Scroll()).y == VrMenu::kRow0);
}

TEST(menu_stick_navigation) {
    VrMenu m = VrMenu::Default(); m.active = 1;
    CHECK(m.focus == -2);
    m.NavDown(); CHECK(m.focus == -1);            // первое нажатие — на панель вкладок
    MenuEvent e = m.NavAdjust(+1); CHECK(e.kind == MenuEvent::TabChanged && m.active == 2);
    e = m.NavAdjust(-1); CHECK(e.kind == MenuEvent::TabChanged && m.active == 1);
    m.NavDown(); CHECK(m.focus == 1);             // заголовок пропущен, первый параметр
    const int first=m.focus;const double v0 = m.tabs[1].items[first].value;
    e = m.NavAdjust(+1); CHECK(e.kind == MenuEvent::Changed && m.tabs[1].items[first].value > v0);
    e = m.NavAdjust(-1); CHECK(e.kind == MenuEvent::Changed && std::fabs(m.tabs[1].items[first].value - v0) < 1e-9);
    for (int i = 0; i < 40; ++i) m.NavDown(); CHECK(m.focus == m.Rows() - 1);   // дальше последней не уходит
    CHECK(m.RowVisible(m.focus));                 // прокрутка следует за фокусом
    for (int i = 0; i < 40; ++i) m.NavUp(); CHECK(m.focus == -1);               // вверх до вкладок
    m.active = 0; m.focus = 0; e = m.NavActivate(); CHECK(e.kind == MenuEvent::Action && e.action == "resume");
    m.active = (int)m.tabs.size() - 1; m.focus = 0; const double h0 = m.tabs[m.active].items[0].value; e = m.NavActivate(); CHECK(e.kind == MenuEvent::Changed && m.tabs[m.active].items[0].value != h0);
}
TEST(menu_wall_sections_are_labels_and_do_not_capture_input){
    VrMenu m=VrMenu::Default();m.active=1;int headers=0;
    for(int i=0;i<m.Rows();++i){const auto& it=m.tabs[1].items[i];CHECK(it.label.find(u8"ДЕТЕКТ")==std::string::npos);
        if(it.kind!=MenuKind::Label)continue;++headers;CHECK(it.key.empty());CHECK(it.label==u8"Воллран"||it.label==u8"Клаймб по стене"||it.label==u8"Хват и лазание");
        m.focus=i;CHECK(m.NavAdjust(1).kind==MenuEvent::None);MenuHit h;h.tab=1;h.item=i;CHECK(m.Click(h).kind==MenuEvent::None);
    }CHECK(headers==3);
    m.focus=-1;for(int i=0;i<m.Rows()+2;++i){m.NavDown();if(m.focus>=0)CHECK(m.tabs[1].items[m.focus].kind!=MenuKind::Label);}
    CHECK(m.SerializeParams().find(u8"Воллран")==std::string::npos);
}

TEST(menu_exposes_independent_long_gun_hand_adjustments) {
    VrMenu m=VrMenu::Default(); const char* keys[]={"offX_cm","offY_cm","offZ_cm","pitch_deg","yaw_deg","roll_deg"};
    for(auto k:keys) { auto* it=m.Find(std::string("weapon.LongGunAdjustment.")+k); CHECK(it!=nullptr); if(it) CHECK(it->def==0); }
    auto* yaw=m.Find("weapon.LongGunAdjustment.yaw_deg"); if(yaw){yaw->value=5; CHECK(m.SerializeParams().find("weapon.LongGunAdjustment.yaw_deg = 5")!=std::string::npos);}
}

TEST(menu_exposes_separate_weapon_rotation_inertia) {
    VrMenu m=VrMenu::Default(); auto* item=m.Find("weapon.weight.rotation"); CHECK(item); if(item){CHECK_NEAR(item->def,0.25,1e-9);item->value=1;CHECK(m.SerializeParams().find("weapon.weight.rotation = 1")!=std::string::npos);}
}
