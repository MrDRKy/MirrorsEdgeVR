#pragma once
// Модель VR-меню (пауза + меню разработчика): вкладки, строки, попадание указкой, события. Без отрисовки и без ввода-вывода —
// хост рисует панель (menu_overlay.hpp) и исполняет события (запись params_live.txt, флаг-файлы, команды игре).
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <utility>
#include <vector>
#include "mevr_math.hpp"
#include "hand_calibration.hpp"
namespace mevr {

enum class MenuKind { Button, Toggle, Stepper, Label };
struct MenuItem {
    MenuKind kind = MenuKind::Label;
    std::string label;
    std::string hint;      // короткая пользовательская подсказка второй строкой
    std::string key;       // параметр Traversal (params_live.txt), "bodyBack_cm", "host.*" (решает хост) или пусто
    std::string file;      // флаг-файл в %LOCALAPPDATA%\MeVR (для Toggle без key)
    std::string action;    // для Button
    double def = 0, min = 0, max = 1, step = 1, value = 0;
    bool enabled = true;
    bool dev = false;      // разработческий пункт: скрыт в копии «только настройки» (открытие из родного меню)
    bool IsTravParam() const { return !key.empty() && key.compare(0, 5, "host.") != 0; }
};
struct MenuTab { std::string name; std::vector<MenuItem> items; };
struct MenuHit { int tab = -1, item = -1, part = 0; };   // part: 0 строка/вкладка, 1 «−», 2 «+»
struct MenuEvent { enum Kind { None, Changed, Action, TabChanged, Scrolled } kind = None; int item = -1; std::string action; };
struct MenuRect { float x = 0, y = 0, w = 0, h = 0; bool Contains(float px, float py) const { return px >= x && px < x + w && py >= y && py < y + h; } };

class VrMenu {
public:
    static bool ApplyStoredValue(MenuItem& it, const std::string& val) {
        if(it.kind!=MenuKind::Stepper && it.kind!=MenuKind::Toggle) return false;
        std::string text=val.substr(0,val.find('#'));
        const auto first=text.find_first_not_of(" \t\r\n");
        if(first==std::string::npos) return false;
        text=text.substr(first,text.find_last_not_of(" \t\r\n")-first+1);
        double d;
        if(text=="true") d=1;
        else if(text=="false") d=0;
        else {
            char* end=nullptr;d=std::strtod(text.c_str(),&end);
            if(end==text.c_str() || end!=text.c_str()+text.size() || !std::isfinite(d)) return false;
        }
        it.value = it.kind == MenuKind::Stepper ? Snap(it, std::clamp(d,it.min,it.max)) : (d > 0.5 ? 1 : 0);
        return true;
    }
    static constexpr float kW = 1024.f, kH = 768.f;       // размер панели в пикселях текстуры
    static constexpr float kTabH = 52.f, kRowH = 64.f, kRow0 = 120.f, kBtnW = 76.f, kPad = 24.f;
    std::vector<MenuTab> tabs;
    int active = 0;
    bool open = false;
    static constexpr int kRowsVisible = 8;   // место под полную подсказку выбранной строки
    int scroll[16] = {0};                     // первая видимая строка каждой вкладки
    int Scroll() const { return active >= 0 && active < 16 ? scroll[active] : 0; }
    int MaxScroll() const { return active >= 0 && active < (int)tabs.size() ? std::max(0, (int)tabs[active].items.size() - kRowsVisible) : 0; }
    bool ScrollBy(int rows) { if (active < 0 || active >= 16) return false; const int n = std::min(MaxScroll(), std::max(0, scroll[active] + rows)); const bool ch = n != scroll[active]; scroll[active] = n; return ch; }
    // Навигация стиком/кнопками (без указки): focus -2 — не активна, -1 — панель вкладок, >=0 — строка текущей вкладки.
    int focus = -2;
    int Rows() const { return active >= 0 && active < (int)tabs.size() ? (int)tabs[active].items.size() : 0; }
    void EnsureFocusVisible() { if (focus >= 0 && !RowVisible(focus)) { if (focus < Scroll()) ScrollBy(focus - Scroll()); else ScrollBy(focus - Scroll() - kRowsVisible + 1); } }
    void NavDown() { if (focus == -2) focus = -1; else {int next=focus+1;while(next<Rows()&&tabs[active].items[next].kind==MenuKind::Label)++next;if(next<Rows())focus=next;} EnsureFocusVisible(); }
    void NavUp() { if (focus == -2) focus = -1; else {int next=focus-1;while(next>=0&&tabs[active].items[next].kind==MenuKind::Label)--next;focus=std::max(-1,next);} EnsureFocusVisible(); }
    // Влево/вправо: на панели вкладок — смена вкладки, на строке — «−»/«+» шагового, переключение тумблера.
    MenuEvent NavAdjust(int dir) {
        MenuEvent e;
        if (focus == -2) { focus = -1; return e; }
        if (focus == -1) { const int n = std::max(0, std::min((int)tabs.size() - 1, active + dir)); if (n != active) { active = n; e.kind = MenuEvent::TabChanged; } return e; }
        if (focus >= Rows()) return e;
        const MenuItem& it = tabs[active].items[focus];
        MenuHit h; h.tab = active; h.item = focus; h.part = dir < 0 ? 1 : 2;
        if (it.kind == MenuKind::Stepper || it.kind == MenuKind::Toggle) return Click(h);
        return e;
    }
    // «Нажать» (кнопка A): кнопка — действие, тумблер — переключить; на вкладке — ничего.
    MenuEvent NavActivate() {
        MenuEvent e;
        if (focus < 0 || focus >= Rows()) return e;
        const MenuItem& it = tabs[active].items[focus];
        if (it.kind == MenuKind::Stepper) return e;
        MenuHit h; h.tab = active; h.item = focus; h.part = 0;
        return Click(h);
    }
    bool RowVisible(int i) const { const int v = i - Scroll(); return v >= 0 && v < kRowsVisible; }

    MenuRect TabRect(int i) const { const float w = (kW - 2 * kPad) / 6.f; return {kPad + w * (i % 6), 8.f + kTabH * (i / 6), w - 8, kTabH - 8}; }
    MenuRect PageUpRect() const { return {kPad, 712, 112, 40}; }
    MenuRect PageDownRect() const { return {kW - kPad - 112, 712, 112, 40}; }
    MenuRect RowRect(int i) const { return {kPad, kRow0 + kRowH * (i - Scroll()), kW - 2 * kPad, kRowH - 6}; }
    MenuRect PlusRect(int i) const { const MenuRect r = RowRect(i); return {r.x + r.w - kBtnW - 4, r.y + 4, kBtnW, r.h - 8}; }
    MenuRect ValueRect(int i) const { const MenuRect p = PlusRect(i); return {p.x - 190 - 4, p.y, 190, p.h}; }   // между «−» и «+» (рисуется значение)
    MenuRect MinusRect(int i) const { const MenuRect v = ValueRect(i); return {v.x - kBtnW - 4, v.y, kBtnW, v.h}; }

    // Попадание в точку панели (пиксели). Вне панели/на пустом месте — tab = -1.
    MenuHit HitTest(float px, float py) const {
        MenuHit h;
        for (size_t i = 0; i < tabs.size(); ++i) if (TabRect((int)i).Contains(px, py)) { h.tab = (int)i; return h; }
        if (active < 0 || active >= (int)tabs.size()) return h;
        if (MaxScroll() > 0 && PageUpRect().Contains(px, py)) { h.tab = active; h.item = -2; return h; }
        if (MaxScroll() > 0 && PageDownRect().Contains(px, py)) { h.tab = active; h.item = -3; return h; }
        const auto& its = tabs[active].items;
        for (size_t i = 0; i < its.size(); ++i) {
            if (its[i].kind == MenuKind::Label) continue;
            if (!RowVisible((int)i) || !RowRect((int)i).Contains(px, py)) continue;
            h.tab = active; h.item = (int)i; h.part = 0;
            if (its[i].kind == MenuKind::Stepper) {
                if (MinusRect((int)i).Contains(px, py)) h.part = 1;
                else if (PlusRect((int)i).Contains(px, py)) h.part = 2;
                // Середина строки показывает подсказку, не меняя значение.
            }
            return h;
        }
        return h;
    }
    MenuEvent Click(const MenuHit& h) {
        MenuEvent e;
        if (h.tab < 0 || h.tab >= (int)tabs.size()) return e;
        if (h.item == -2 || h.item == -3) {
            if (h.tab == active && ScrollBy(h.item == -2 ? -kRowsVisible : kRowsVisible)) e.kind = MenuEvent::Scrolled;
            return e;
        }
        if (h.item < 0) { if (h.tab != active) { active = h.tab; e.kind = MenuEvent::TabChanged; } return e; }
        MenuItem& it = tabs[h.tab].items[h.item];
        if (!it.enabled) return e;
        e.item = h.item;
        switch (it.kind) {
            case MenuKind::Button:
                if(it.action=="reset_hands") {
                    for(int f=0;f<7;++f)if(auto* value=Find(SharedHandCalibrationKey(f)))value->value=value->def;
                    e.kind=MenuEvent::Changed;
                } else {e.kind = MenuEvent::Action; e.action = it.action;} break;
            case MenuKind::Toggle: it.value = it.value > 0.5 ? 0 : 1; e.kind = MenuEvent::Changed; break;
            case MenuKind::Stepper: {
                if (h.part != 1 && h.part != 2) return e;
                const double nv = Snap(it, it.value + (h.part == 1 ? -it.step : it.step));
                if (nv != it.value) { it.value = nv; e.kind = MenuEvent::Changed; }
                break;
            }
            case MenuKind::Label: break;
        }
        return e;
    }
    static double Snap(const MenuItem& it, double v) {   // кратно шагу от минимума, в пределах [min,max], без накопления ошибки double
        const double n = std::floor((v - it.min) / it.step + 0.5);
        return std::min(it.max, std::max(it.min, std::floor((it.min + n * it.step) * 1e6 + 0.5) / 1e6));
    }
    // Строки params_live.txt: параметры Traversal, отличающиеся от умолчаний (bodyBack_cm — особый ключ игровой стороны).
    std::string SerializeParams() const {
        std::string s;
        for (const MenuTab& t : tabs) for (const MenuItem& it : t.items) {
            if (!it.IsTravParam() || (it.kind != MenuKind::Stepper && it.kind != MenuKind::Toggle)) continue;
            if (std::fabs(it.value - it.def) < 1e-9) continue;
            char b[160];
            if (it.kind == MenuKind::Toggle) std::snprintf(b, sizeof b, "%s = %s\n", it.key.c_str(), it.value > 0.5 ? "true" : "false");
            else std::snprintf(b, sizeof b, "%s = %g\n", it.key.c_str(), it.value);
            s += b;
        }
        return s;
    }
    MenuItem* Find(const std::string& key) {
        for (MenuTab& t : tabs) for (MenuItem& it : t.items) if (it.key == key) return &it;
        return nullptr;
    }
    const MenuItem* Find(const std::string& key) const {
        for (const MenuTab& t : tabs) for (const MenuItem& it : t.items) if (it.key == key) return &it;
        return nullptr;
    }
    void LoadHandProfile(const std::string& text) {
        const auto p=ParseHandCalibration(text);
        for(int f=0;f<7;++f)if(auto* it=Find(SharedHandCalibrationKey(f)))it->value=p.hand[0].value[f];
        if(auto* it=Find("arms.length_pct"))it->value=p.armLengthScale*100.;
        if(auto* it=Find("arms.shoulderHeight_cm"))it->value=p.shoulderHeightCm;
        if(auto* it=Find("arms.neckBack_cm"))it->value=p.neckBackCm;
        if(auto* it=Find("arms.neckDown_cm"))it->value=p.neckDownCm;
        if(auto* it=Find("arms.ikSpeed_pct"))it->value=p.ikSpeedScale*100.;
        if(auto* it=Find("arms.yawFree_deg"))it->value=p.yawFreeDeg;
        if(auto* it=Find("arms.raise_cm"))it->value=p.raiseCm;
        if(auto* it=Find("arms.recenter_s"))it->value=p.recenterSec;
        if(auto* it=Find("arms.reachSoft_pct"))it->value=p.softReachPct;
        if(auto* it=Find("arms.elbowFollow_pct"))it->value=p.elbowFollow*100.;
        if(auto* it=Find("arms.bend_pct"))it->value=p.bendPct;
        if(auto* it=Find("arms.bendLag_pct"))it->value=p.bendLag*100.;
        if(auto* it=Find("armPin_cm"))it->value=p.armPinCm;
    }
    void ResetDefaults() { for (MenuTab& t : tabs) for (MenuItem& it : t.items) if (it.kind == MenuKind::Stepper || it.kind == MenuKind::Toggle) it.value = it.def; }

    static MenuItem Button(const char* label, const char* action, bool enabled = true) { MenuItem i; i.kind = MenuKind::Button; i.label = label; i.action = action; i.enabled = enabled; return i; }
    static MenuItem Stepper(const char* label, const char* key, double def, double mn, double mx, double st) {
        MenuItem i; i.kind = MenuKind::Stepper; i.label = label; i.key = key; i.def = i.value = def; i.min = mn; i.max = mx; i.step = st; return i;
    }
    static MenuItem Toggle(const char* label, const char* key, const char* file, bool def) {
        MenuItem i; i.kind = MenuKind::Toggle; i.label = label; i.key = key; i.file = file; i.def = i.value = def ? 1 : 0; return i;
    }
    static MenuItem WithHint(MenuItem item, const char* hint) { item.hint=hint; return item; }
    // Разработческий пункт (T-829798AE): не показывается в копии «только настройки».
    static MenuItem Dev(MenuItem item) { item.dev = true; return item; }
    // Состав меню итерации 0. Умолчания шаговых параметров должны совпадать с trav::Params / профилем ME (проверяет тест).
    static VrMenu Default() {
        VrMenu m;
        MenuTab pause; pause.name = u8"Пауза";
        pause.items = {Button(u8"Продолжить", "resume"), Dev(Button(u8"Рестарт с контрольной точки", "restart_checkpoint", false)), Dev(WithHint(Button(u8"Показать задачи миссии (обучение)", "tut_objectives"), u8"Только в обучении: открывает экран задач миссии, как кнопка X на левом контроллере")),
                       Dev(Button(u8"В главное меню", "main_menu")), Dev(WithHint(Button(u8"Выдать пистолет (Colt1911)", "give_pistol"), u8"Проба оружия: выдаёт игроку пистолет ME в правую руку, меню закрывается")), Dev(Button(u8"Выйти из игры", "quit"))};
        MenuTab wall; wall.name = u8"Стена";
        wall.items = {WithHint(Stepper(u8"Дальность до стены для отпрыга вверх, м", "wallKickDist", 1.0, 0.4, 2.0, 0.1), u8"Дистанция до стены, с которой возможен отпрыг вверх"),
                      WithHint(Stepper(u8"Отпрыг вверх: мин. скорость к стене, м/с", "wallKickMinSpeed", 1.5, 0, 6, 0.5), u8"Минимальная скорость в сторону стены для отпрыга"),
                      WithHint(Stepper(u8"Отпрыг вверх: насколько прямо смотреть на стену", "wallKickFaceCos", 0.80, 0.3, 0.95, 0.01), u8"Взгляд на стену: косинус угла к нормали стены (ME: 33°). Меньше — можно смотреть под большим углом"),
                      WithHint(Stepper(u8"Отпрыг вверх: мин. высота стены, м", "wallKickMinWall", 2.2, 0.5, 3, 0.1), u8"Стена должна быть не ниже этого над ногами"),
                      WithHint(Stepper(u8"Отпрыг вверх: время после прыжка, с", "wallKickAirWindow", 0.9, 0, 2, 0.1), u8"Сколько секунд после прыжка работает автоотпрыг от стены"),
                      WithHint(Stepper(u8"Отпрыг вверх: время подъёма, с", "wallKickCling", 0.7, 0, 1.5, 0.1), u8"Длительность подъёма вдоль стены. 0 — обычный отпрыг с отлётом"),
                      WithHint(Stepper(u8"Отпрыг вверх: высота с места, м", "wallKickRiseMin", 1.2, 0.5, 3, 0.1), u8"Высота подъёма отпрыга на малой скорости"),
                      WithHint(Stepper(u8"Отпрыг вверх: высота с разбега, м", "wallKickRiseMax", 2.4, 1, 4, 0.1), u8"Высота подъёма на быстром разбеге (на высокой скорости разбега и выше)"),
                      WithHint(Stepper(u8"Отпрыг вверх: скорость подъёма, ×", "wallKickRiseSpeed", 1, 0.5, 2, 0.1), u8"Множитель скорости подъёма вдоль стены: 1 — как рассчитано под высоту, больше — быстрее и выше"),
                      WithHint(Stepper(u8"Отпрыг вверх: притяжение при подъёме, ×", "wallKickClingGrav", 0.35, 0.1, 1, 0.05), u8"Множитель гравитации во время подъёма вдоль стены"),
                      WithHint(Stepper(u8"Прыжок куда смотришь: время после отпрыга, с", "wallKickTurnWindow", 1, 0, 2, 0.1), u8"После отпрыга вверх: сколько секунд новый прыжок уходит туда, куда смотришь"),
                      WithHint(Stepper(u8"Прыжок куда смотришь: скорость, м/с", "wallKickTurnSpeed", 5, 1, 9, 0.5), u8"Скорость этого прыжка по взгляду"),
                      WithHint(Stepper(u8"Бег по стене: наклон камеры, °", "wallRunTiltDeg", 9, 0, 20, 1), u8"Крен камеры от стены на беге по стене, градусы. 0 — без крена")};
        wall.items.insert(wall.items.begin()+1, {
            WithHint(Stepper(u8"Бег по стене: высота, м", "wallRunMeHeight", 1.7, 0, 3, .1), u8"Профиль: больше 0 — как в ME; 0 — старый"),
            WithHint(Stepper(u8"Бег по стене: ускорение, м/с²", "wallRunMeGrav", 8.2, 1, 20, .5), u8"При высоте больше 0. Больше — быстрее подъём и спуск"),
            WithHint(Stepper(u8"Бег по стене (старый): скорость вверх, м/с", "wallRunRise", 3.5, 0, 8, .5), u8"Действует только при высоте воллрана 0")});
        MenuTab jmp; jmp.name = u8"Прыжки";
        jmp.items = {WithHint(Stepper(u8"Трамплин: время после ступени, с", "bounceWindow", 0.45, 0, 0.6, 0.05), u8"Сколько секунд после пролёта над ступенью спрингборд ещё засчитывается"),
                     WithHint(Stepper(u8"Трамплин: сила прыжка, ×", "springSpeedMul", 1.5, 0.5, 2.5, 0.1), u8"Множитель силы прыжка спрингборда"),
                     WithHint(Stepper(u8"Трамплин: мин. скорость вперёд, м/с", "bounceXYMin", 4, 0, 8, 0.5), u8"Минимальная скорость вперёд, при которой спрингборд срабатывает"),
                     WithHint(Stepper(u8"Прыжок после схода с края, с", "coyoteTime", 0.2, 0, 0.6, 0.05), u8"Взмах прыжка срабатывает столько секунд после схода с опоры без прыжка (0.2 — по умолчанию; референс Burst 0.45). 0 — только с земли"),
                     WithHint(Stepper(u8"Прыжок: сила слабого взмаха, м/с", "jumpForceMin", -1, -1, 7, 0.1), u8"Скорость прыжка при слабом взмахе рук. -1 — сила прыжка не зависит от взмаха (как раньше)"),
                     WithHint(Stepper(u8"Прыжок: сила полного взмаха, м/с", "jumpForceMax", -1, -1, 7, 0.1), u8"Скорость прыжка при полном взмахе; работает вместе с предыдущей (обе > -1)"),
                     WithHint(Stepper(u8"Хват: запас времени до сжатия кулака, с", "gripMemory", 0.2, 0, 0.6, 0.05), u8"Хват засчитывается, если кромка была в досягаемости не позже стольких секунд до сжатия кулака. 0 — выкл."),
                     WithHint(Stepper(u8"Хват: радиус поиска опоры, м", "gripSweepR", 0.12, 0.03, 0.3, 0.01), u8"Радиус сферы поиска точки хвата вокруг кисти. Действует при «Проходов радиуса» = 0"),
                     WithHint(Stepper(u8"Хват: большой радиус поиска, м", "gripRHi", 0.18, 0.03, 0.3, 0.01), u8"Лестница радиуса: первый (самый большой) — ловит небрежный замах"),
                     WithHint(Stepper(u8"Хват: малый радиус поиска, м", "gripRLo", 0.10, 0.03, 0.3, 0.01), u8"Лестница радиуса: последний (самый малый) — берёт тонкую кромку"),
                     WithHint(Stepper(u8"Хват: число шагов уменьшения радиуса", "gripRSteps", 0, 0, 6, 1), u8"Сколько убывающих проходов поиска хвата. 0 — один проход с фиксированным радиусом (как раньше)"),
                     WithHint(Stepper(u8"Хват: вытолкнуть руку из стены, м", "gripEscape", 0, 0, 0.6, 0.05), u8"Если рука внутри геометрии — проба назад на столько метров и повтор поиска от поверхности. 0 — выкл")};
        // Разделители не имеют ключа и не участвуют в сериализации параметров.
        auto section=[](const char* label){MenuItem i;i.kind=MenuKind::Label;i.label=label;i.enabled=false;return i;};
        const auto oldWall=wall.items;wall.items.clear();wall.items.push_back(section(u8"Воллран"));
        for(const auto& it:oldWall)if(it.key.rfind("wallRun",0)==0)wall.items.push_back(it);
        wall.items.push_back(section(u8"Клаймб по стене"));
        for(const auto& it:oldWall)if(it.key.rfind("wallRun",0)!=0)wall.items.push_back(it);
        wall.items.push_back(section(u8"Хват и лазание"));
        for(const auto& it:jmp.items)if(it.key.rfind("grip",0)==0)wall.items.push_back(it);
        jmp.items.erase(std::remove_if(jmp.items.begin(),jmp.items.end(),[](const MenuItem& it){return it.key.rfind("grip",0)==0;}),jmp.items.end());
        MenuTab mv; mv.name = u8"Бег";
        mv.items = {WithHint(Stepper(u8"Бег: макс. скорость поворота, рад/с", "loco.turnMax", 3.5, 0.5, 8, 0.5), u8"Потолок скорости, с которой вектор бега доворачивает к курсу стика. Меньше — широкая дуга"),
                    WithHint(Stepper(u8"Бег: резкость поворота на малой скорости", "loco.turnScale", 4.5, 1, 8, 0.5), u8"Во сколько раз доворот быстрее угла между скоростью и курсом; с ростом скорости бега падает (сильнее — меньше)"),
                    WithHint(Stepper(u8"Мин. скорость доворота курса, рад/с", "loco.turnFloor", 1.2, 0, 4, 0.1), u8"Малые коррекции курса не медленнее этой скорости — иначе они гаснут и бег кажется «инертным». 0 — выкл."),
                    WithHint(Stepper(u8"Стик: мёртвая зона (0…1)", "loco.gateIn", 0.2, 0, 0.9, 0.05), u8"Ниже этого отклонения стика цель движения 0: убирает резкий старт у нейтрали"),
                    WithHint(Stepper(u8"Стик: где скорость становится полной", "loco.gateOut", 0.2, 0.05, 1, 0.05), u8"Выше этого отклонения стик даёт полную цель; между порогами вход идёт по smoothstep. Равные пороги — прежний жёсткий"),
                    WithHint(Stepper(u8"Стик: плавность малых отклонений (0…1)", "loco.magExpo", 0, 0, 1, 0.1), u8"0 — линейно; 1 — малое отклонение стика даёт ещё меньшую скорость (ease-in)"),
                    WithHint(Stepper(u8"Сглаживание цели скорости, м/с² (0 — мгновенно)", "loco.targetSlew", 0, 0, 30, 1), u8"Насколько быстро цель скорости догоняет стик: скачки от дрейфа/маха сглаживаются. 0 — прежняя мгновенная цель"),
                    WithHint(Stepper(u8"Доворот на малой скорости, рад/с (0 — мгновенно)", "loco.alignRate", 0, 0, 20, 1), u8"Скорость доворота направления при скорости ниже 1.5 м/с: без резких разворотов от шума стика"),
                    WithHint(Stepper(u8"Отзывчивость разворота у нуля скорости", "loco.turnNear", 4.5, 1, 8, 0.5), u8"Множитель доворота на малой скорости (по умолчанию 4.5). Откат: равна отзывчивости на полной скорости"),
                    WithHint(Stepper(u8"Отзывчивость разворота на полной скорости", "loco.turnFar", 3.15, 0.5, 8, 0.05), u8"Множитель доворота у скорости полного спада (по умолчанию 3.15)"),
                    WithHint(Stepper(u8"Скорость полного спада разворота, м/с", "loco.turnRefTop", 7.0, 3, 12, 0.2), u8"С этой скорости отзывчивость разворота минимальна; 7 — по умолчанию"),
                    WithHint(Stepper(u8"Скорость начала спада разворота, м/с", "loco.turnRefLow", 3.0, 0, 6, 0.5), u8"До этой скорости отзывчивость максимальна; 3 — по умолчанию, 0 — плавная кривая"),
                    WithHint(Stepper(u8"Бег: игнорировать лёгкий увод стика вбок", "loco.sideDamp", 0, 0, 1, 0.1), u8"Малое боковое отклонение стика при беге вперёд почти не уводит вбок. 0 — выкл."),
                    WithHint(Stepper(u8"Кривая спада разворота (1 линейно)", "loco.turnCurvePow", 1, 0.2, 3, 0.1), u8"Степень перехода отзывчивости от нуля к полной скорости"),
                    WithHint(Stepper(u8"Упор в стену: прижим, м/с", "loco.blockPress", 1.5, 0, 5, 0.25), u8"При упоре в стену на бегу в неё остаётся не больше такой скорости: не долбится, но угол/обход продолжает пробовать. 0 — чистое скольжение вдоль стены"),
                    WithHint(Stepper(u8"Бег: насколько быстро скорость следует за стиком", "loco.frictionPull", 1, 0, 4, 0.5), u8"Как быстро скорость выравнивается на курс стика при беге быстрее 1.5 м/с. 0 — скользит по инерции"),
                    WithHint(Stepper(u8"Бег: разгон, м/с²", "loco.accelUp", 5, 2, 12, 1), u8"Набор скорости до цели от стика, м/с². Больше — резче старт"),
                    WithHint(Stepper(u8"Стик: плавность поворота курса (0…1)", "loco.stickExpo", 0.7, 0, 1, 0.1), u8"0 — линейно; 1 — малое отклонение стика по оси почти не меняет курс"),
                    WithHint(Stepper(u8"Бег: сглаживание взмахов рук, с", "loco.runSmoothTau", 0.12, 0, 0.6, 0.05), u8"Постоянная времени сглаживания интенсивности маха: больше — плавнее, но с запаздыванием"),
                    WithHint(Stepper(u8"Сильный мах ускоряет бег (0 — выкл., 1 — вкл.)", "loco.strongSwing", 0, 0, 1, 1), u8"Эксперимент: мах заметно сильнее полного слегка поднимает скорость и разгон, с убывающей отдачей. Обычный бег не меняется"),
                    WithHint(Stepper(u8"Сильный мах: максимальная добавка (доля)", "loco.strongGain", 0.1, 0.05, 0.3, 0.05), u8"Потолок добавки скорости при самом сильном махе, например 0.1 = +10%"),
                    WithHint(Stepper(u8"Память скорости: окно после помехи, с (0 — выкл.)", "loco.memWindow", 1.5, 0, 3, 0.5), u8"После помехи (препятствие, воздух) помним скорость бега это время и разгоняем до неё быстрее. 0 — выкл."),
                    WithHint(Stepper(u8"Память скорости: разгон до неё, м/с²", "loco.memAccel", 12, 5, 30, 1), u8"Разгон до запомненной скорости в окне памяти, м/с²"),
                    WithHint(Stepper(u8"Подъём на уступ на бегу, м (ниже 0.4 — выкл.)", "runStepHeight", 0.8, 0.4, 1.4, 0.1), u8"Уступ, который берётся на бегу без потери скорости. Ниже 0.4 — выкл."),
                    WithHint(Stepper(u8"Подъём на уступ: с какой скорости, м/с", "runStepMinSpeed", 3.5, 1, 7, 0.5), u8"С какой скорости бега работает подъём на уступ без потери скорости"),
                    WithHint(Stepper(u8"Спуск по лестнице и склону: прилипание к полу, м", "stepDown", 0.35, 0, 0.6, 0.05), u8"На сколько вниз держим пол на ходу (склон, лестница вниз). 0 — выкл.")};
        MenuTab land; land.name = u8"Посадка";
        land.items = {section(u8"Кувырок при падении"),
                      WithHint(Stepper(u8"Кувырок: можно присесть после касания, с", "rollWindow", 0.35, 0, 0.6, 0.05), u8"ME: присед за 0.2 с до касания. Больше — прощает позднее нажатие"),
                      WithHint(Stepper(u8"Кувырок: присед в воздухе не раньше, с до земли", "rollAirBuffer", 0.5, 0.1, 2, 0.1), u8"Нажатый раньше этого времени кувырок не включает"),
                      WithHint(Stepper(u8"Мягкая посадка: присесть за … с до земли", "softWindow", 0.45, 0.1, 1.5, 0.05), u8"Гасит урон от падения"),
                      WithHint(Toggle(u8"Звук и частицы подката", "slideFx", "", true), u8"Штатный звук скольжения ME при подкате"),
                      section(u8"Присед и подкат"),
                      WithHint(Toggle(u8"Присед и подкат правым стиком", "turn.stickCrouch", "", false), u8"Правый стик вниз — присесть, на бегу — подкат. Отпустите стик в центр, чтобы встать. Пока включено, вниз зарезервирован для приседа; влево и вправо поворачивают как обычно."),
                      WithHint(Stepper(u8"Подкат: минимальная скорость входа, м/с", "slideMinSpeed", 3.5, 1, 8, 0.5), u8"Медленнее — подката нет"),
                      WithHint(Stepper(u8"Подкат: ускорение на входе, м/с", "slideBoost", 2.5, 0, 6, 0.5), u8"Затухает с ростом скорости"),
                      WithHint(Stepper(u8"Подкат: сколько скользит без торможения, с", "slideCoast", 0.78, 0, 2, 0.1), u8"Потом идёт торможение"),
                      WithHint(Stepper(u8"Подкат: предельная скорость, м/с", "slideMaxSpeed", 16, 6, 24, 2), u8"Не быстрее этого на склоне"),
                      WithHint(Stepper(u8"Подкат: перерыв до следующего, с", "slideCooldown", 0.3, 0, 1, 0.05), u8"Защита от непрошеного повторного подката"),
                      section(u8"Вращение"),
                      WithHint(Stepper(u8"Кувырок: режим (0 — по приседу, 1 — авто, 2 — выкл.)", "roll.mode", 0, 0, 2, 1), u8"0 — штатно: кувырок по приседу/жесту на посадке. 1 — авто: кувырок сам при высокой посадке. 2 — выкл.: кувырка нет, урон по прежним правилам приседа"),
                      WithHint(Toggle(u8"Кувырок: вращать камеру", "rollSpin", "", false), u8"Выкл. — комфортная мягкая посадка без вращения"),
                      WithHint(Stepper(u8"Кувырок: минимальная высота падения, м", "rollMinFall", 2, 0.5, 6, 0.25), u8"Ниже — вместо кувырка обычный подкат. ME: 2 м"),
                      WithHint(Stepper(u8"Кувырок: максимальная высота падения, м", "rollMaxFall", 10, 0, 15, 1), u8"Выше — кувырка нет (смертельное падение)"),
                      WithHint(Toggle(u8"Кувырок: в сторону взгляда", "rollByGaze", "", true), u8"Выкл. — по направлению скорости (может уходить по диагонали)"),
                      WithHint(Toggle(u8"Кувырок: не терять скорость", "rollKeepMomentum", "", true), u8"Выкл. — прежнее торможение кувырка до 4 м/с"),
                      WithHint(Stepper(u8"Кувырок: длительность вращения камеры, с", "rollSpinTime", 0.6, 0.3, 1.5, 0.1), u8"Сколько секунд длится оборот камеры в кувырке; действует при включённом «крутить камеру вперёд по взгляду»")};
        MenuTab body; body.name = u8"Тело";
        body.items = {WithHint(Stepper(u8"Ваш рост: высота глаз стоя, см (100 — авто)", "arms.eyeCm", 100, 100, 220, 1), u8"100 — авто: рост берётся по максимуму стоя. Иначе — фиксированная высота глаз стоя (подгонка тела и рук под ваш рост); смена значения пересчитывает рост заново — это же «перекалибровка»."),
                      WithHint(Stepper(u8"Тело: сдвинуть вид назад, см", "meshBack_cm", 10, 0, 40, 2), u8"Сдвигает только видимое тело назад от камеры; капсула коллизии остаётся на месте"),
                      WithHint(Stepper(u8"Тело: сдвинуть вместе со столкновениями назад, см", "bodyBack_cm", 0, 0, 40, 2), u8"Сдвигает тело вместе с капсулой назад от камеры, поэтому смещается и коллизия"),
                      WithHint(Stepper(u8"Не давать голове лезть в стену (0 — выкл., 1 — вкл.)", "loco.headPush", 0, 0, 1, 1), u8"Голова упирается в стену — тело отодвигается, смещение плавно возвращается. 0 — выкл."),
                      WithHint(Stepper(u8"Голова: размер зоны у стены, м", "loco.headPushR", 0.15, 0.05, 0.3, 0.01), u8"Сфера головы для проверки стены; больше — отодвигает раньше"),
                      WithHint(Stepper(u8"Голова: скорость возврата на место, м/с", "loco.headReturn", 2, 0.5, 6, 0.5), u8"Как быстро накопленное смещение отдаётся назад, когда голова освободилась. 0 — мгновенно"),
                      WithHint(Stepper(u8"Голова: можно наклониться над препятствием, м", "loco.headLeanDepth", 0.25, 0, 0.5, 0.05), u8"Короткое проникновение при свободном верхе не толкает: можно наклониться над низким препятствием"),
                      WithHint(Toggle(u8"Руки тянутся к контроллерам (выкл. — отключить привязку)", "", "handik.off", false), u8"Штатный ИК игры тянет кисти в точки контроллеров; по умолчанию включён, выкл. — кисти без этой привязки"),
                      WithHint(Stepper(u8"Рука: насколько может растянуться, %", "armSlack", 102, 100, 140, 2), u8"Если кисть не достаёт до контроллера: рука тянется до этого предела, скин растягивается"),
                      WithHint(Stepper(u8"Режим тела (0 — всё тело, 1 — только руки с IK)", "body.mode", 0, 0, 1, 1), u8"1 — ноги и нижняя часть тела не рисуются, руки остаются с IK; движение и тень не меняются"),
                      WithHint(Toggle(u8"Вернуть руки игры (выкл. наше управление руками)", "", "arm.off", false), u8"Если руки ведут себя странно — вернуть анимацию игры"),
                      WithHint(Toggle(u8"На хвате тело висит на руках", "hangBody", "", true), u8"Выкл. — ноги пристёгнуты к низу капсулы (старое поведение)"),
                      WithHint(Stepper(u8"Эффект урона: 0 нет, 1 красная рамка, 2 как в игре, 3 оба", "dmgFx", 2, 0, 3, 1), u8"2 — штатная виньетка игры (экранный эффект); 1 — наша красная рамка по краям"),
                      Dev(WithHint(Toggle(u8"Геймплей=0 (тест отдачи тела)", "", "gpoff.on", false), u8"Диагностика: признак геймплея всегда 0. В обычной игре держать выключенным"))};
        MenuTab vr; vr.name = "VR";
        vr.items = {WithHint(Toggle(u8"Показывать кисти", "host.hands", "", false), u8"Рисует модель кистей поверх картинки глаз на стороне хоста (только в игровом режиме)"),
                    WithHint(Toggle(u8"Вибрация контроллеров", "host.haptics", "", true), u8"Вибрация контроллеров от событий игры (бег не вибрирует)"), WithHint(Stepper(u8"Вибрация: сила, %", "host.haptic_amp", 150, 0, 250, 10), u8"Множитель силы вибрации, %. По умолчанию 150"),
                    WithHint(Toggle(u8"Вид для зрителей на мониторе (после перезапуска)", "", "spectator.on", false), u8"Окно на мониторе показывает вид из центра головы, прикреплённый к голове. Третий проход рендера: нагрузка на видеокарту выше"),
                    WithHint(Stepper(u8"Вид на мониторе: плавность (меньше число — плавнее)", "host.spec_every", 4, 2, 12, 1), u8"Каждый N-й кадр игры уходит на вид спектатора вместо глаз. Меньше N — плавнее окно на мониторе, но чаще повторяется кадр в шлеме. Работает на лету."),
                    section(u8"Катсцены: тест для всех сцен"),
                    WithHint(Stepper(u8"Катсцены: режим (0 по сцене, 1 комфорт, 2 свободный)", "host.cine_mode", 0, 0, 2, 1), u8"Установлено: режим из списка сцен. Комфорт и Свободный применяют выбранный режим ко всем сценам"),
                    WithHint(Toggle(u8"Катсцены: затемнение по краям", "host.cine_shade", "", true), u8"Только режим 1: на границе допуска и при догоне камеры. Не затемняет обычный бег."),
                    WithHint(Stepper(u8"Катсцены: пропуск удержанием курка, с (0 выкл)", "host.cine_skip_s", .8, 0, 3, .1), u8"Удержание любого курка в катсцене пропускает её, как кнопка пропуска в игре. Сцены, которые игра пропускать не даёт, не пропускаются"),
                    WithHint(Stepper(u8"Катсцены: горизонтальный допуск, °", "host.cine_free_deg", 15, 0, 60, 5), u8"Мелкие повороты сцены внутри допуска не вращают мир; голова отслеживается сразу"),
                    WithHint(Stepper(u8"Катсцены: запаздывание догона, с", "host.cine_tau", .6, .1, 3, .1), u8"Больше — камера догоняет поворот сцены мягче и медленнее"),
                    WithHint(Stepper(u8"Катсцены: предел догона, °/с", "host.cine_speed", 45, 5, 120, 5), u8"Максимальная скорость навязанного горизонтального поворота; не ограничивает голову"),
                    Dev(WithHint(Toggle(u8"Катсцены: автокалибровка 8 с", "host.cine_debug_calib", "", false), u8"Диагностика: при явном включении цветные полосы видны первые 8 с катсцены")),
                    Dev(WithHint(Toggle(u8"Катсцены: калибровка оверлея", "host.cine_calib", "", false), u8"Диагностика: полосы видны всё время катсцены")),
                    Dev(WithHint(Toggle(u8"Катсцены: стереорамка", "host.cine_frame_head", "", true), u8"Диагностика: переключатель проекции рамки в обоих глазах")),
                    WithHint(Toggle(u8"Катсцены: рамка, куда смотрит камера", "host.cine_frame", "", true), u8"Белые уголки с свечением показывают, куда смотрит камера сцены; двигаются вместе с ней"),
                    WithHint(Stepper(u8"Катсцены: малая свобода позиции, м", "host.cine_radius_m", .15, 0, .5, .05), u8"Режим 1: смещение от точки входа; лишний сдвиг компенсируется миром"),
                    WithHint(Stepper(u8"Катсцены: свободная зона, м", "host.cine_free_radius_m", 2, 0, 5, .25), u8"Режим 2: room-scale, не стик. Тело и события остаются у игры; окончательные зоны выберем по сценам"),
                    WithHint(Stepper(u8"Катсцены: предел разворота, °", "host.cine_max_off_deg", 30, 5, 90, 5), u8"Дальше этого угла от камеры сцены взгляд не уходит: мир доворачивает с виньеткой. Внутри предела голова свободна"),
                    WithHint(Stepper(u8"Катсцены: возврат взгляда, с (0 выкл)", "host.cine_recenter_s", 1, 0, 5, .25), u8"Если взгляд дольше этого времени в стороне (внутри предела) — мир плавно возвращает действие в поле зрения (в обоих режимах 1 и 2)"),
                    section(u8"Дополнительно: поправка трекинга"), WithHint(Stepper(u8"Кисти на экране: сдвиг вбок, см", "host.hand_px", 0, -15, 15, 1), u8"Поправка нарисованной кисти относительно контроллера, см; только хост-оверлей, кисти игры — вкладка «Руки»"), WithHint(Stepper(u8"Кисти на экране: сдвиг вверх, см", "host.hand_py", 0, -15, 15, 1), u8"Поправка нарисованной кисти относительно контроллера, см; только хост-оверлей"), WithHint(Stepper(u8"Кисти на экране: сдвиг назад, см", "host.hand_pz", 0, -15, 15, 1), u8"Поправка нарисованной кисти относительно контроллера, см; только хост-оверлей"),
                    WithHint(Stepper(u8"Кисти на экране: наклон, °", "host.hand_rx", 0, -180, 180, 5), u8"Поворот нарисованной кисти относительно контроллера, градусы; только хост-оверлей"), WithHint(Stepper(u8"Кисти на экране: поворот, °", "host.hand_ry", 0, -180, 180, 5), u8"Поворот нарисованной кисти относительно контроллера, градусы; только хост-оверлей"), WithHint(Stepper(u8"Кисти на экране: крен, °", "host.hand_rz", 0, -180, 180, 5), u8"Поворот нарисованной кисти относительно контроллера, градусы; только хост-оверлей")};
        vr.items.insert(vr.items.begin() + 1, {
            section(u8"Сборка хоста: " __DATE__ " " __TIME__),
            WithHint(Toggle(u8"Плавный поворот стиком", "turn.smooth", "", false), u8"Выкл — поворот шагами; вкл — плавный поворот"),
            WithHint(Stepper(u8"Угол поворота шагом, °", "turn.snapAngleDeg", 30, 15, 180, 15), u8"Угол одного поворота правым стиком"),
            WithHint(Toggle(u8"Левша: поменять стики местами", "input.swapSticks", "", false), u8"Ход — правым стиком, поворот и присед — левым. Оружие без подбора рукой (выдача, отбор) берёт левая"),
            WithHint(Stepper(u8"Скорость плавного поворота, °/с", "turn.smoothSpeedDeg", 120, 30, 360, 30), u8"Максимальная скорость поворота правым стиком")
        });
        MenuTab hands;hands.name=u8"Руки";
        {
            hands.items.push_back(section(u8"Размер рук"));
            hands.items.push_back(WithHint(Stepper(u8"Длина всей руки, %","arms.length_pct",100,100,140,5),u8"Плечо и предплечье вместе. Сначала подберите длину с вытянутыми руками"));
            hands.items.push_back(WithHint(Stepper(u8"Запас выдвижения плеча, см","armPin_cm",15,0,40,5),u8"Позволяет плечу двигаться к далекой кисти. Для неподвижных плеч уменьшите запас"));
            hands.items.push_back(section(u8"Плечи и локти"));
            hands.items.push_back(WithHint(Stepper(u8"Высота плеч, см","arms.shoulderHeight_cm",0,-15,15,1),u8"Базовая посадка плеч. Не меняет высоту камеры"));
            hands.items.push_back(WithHint(Stepper(u8"Мягкий предел руки, %","arms.reachSoft_pct",6,0,12,1),u8"У предела рука чуть растягивается, а плечо подается позже и плавнее. 0 возвращает прежний резкий предел"));
            hands.items.push_back(WithHint(Stepper(u8"Локоть следует за кистью, %","arms.elbowFollow_pct",100,0,200,25),u8"0: локоть держится в обычной позе корпуса. 100: подстраивается под поворот контроллера. Больше: сильнее и шире"));
            hands.items.push_back(WithHint(Stepper(u8"Изгиб руки при быстром движении, %","arms.bend_pct",5,0,15,1),u8"При быстром горизонтальном движении кисти рука получает небольшой запас длины и слегка сгибается. Неподвижная рука остается прямой. 0 отключает"));
            hands.items.push_back(WithHint(Stepper(u8"Отставание локтя, %","arms.bendLag_pct",100,-300,300,25),u8"При быстром движении локоть отходит назад по движению кисти: рука ведет, предплечье отстает. 0 отключает, минус меняет сторону"));
            hands.items.push_back(WithHint(Stepper(u8"Подъем плеч с руками, см","arms.raise_cm",8,0,15,1),u8"Максимальный плавный подъем при руках над головой. 0 отключает подъем"));
            hands.items.push_back(WithHint(Stepper(u8"Возврат плеч к голове, с","arms.recenter_s",4,0,20,1),u8"За сколько секунд плечи возвращаются в центр после поворота головы внутри свободной зоны. Меньше: быстрее. 0 отключает возврат"));
            hands.items.push_back(WithHint(Stepper(u8"Свободный поворот головы, °","arms.yawFree_deg",15,0,60,5),u8"Внутри этого угла плечи держатся, дальше следуют за головой"));
            hands.items.push_back(WithHint(Stepper(u8"Скорость реакции локтя, %","arms.ikSpeed_pct",100,25,300,25),u8"Больше: быстрее следует за кистью. Меньше: плавнее"));
            hands.items.push_back(section(u8"Посадка обеих кистей"));
            const char* labels[7]={u8"Сдвиг вдоль пальцев, см",u8"Сдвиг к ладони / от ладони, см",u8"Сдвиг вбок, см",u8"Наклон кисти, °",u8"Поворот кисти вбок, °",u8"Крен кисти, °",u8"Размер только кисти, %"};
            for(int f=0;f<7;++f)hands.items.push_back(WithHint(Stepper(labels[f],SharedHandCalibrationKey(f),f==6?100:0,f==6?70:f<3?-20:-180,f==6?200:f<3?20:180,f<3?.5:5),u8"Общая зеркальная посадка обеих кистей. Сохраняется автоматически"));
            hands.items.push_back(Button(u8"Сбросить только посадку кистей","reset_hands"));
            hands.items.push_back(section(u8"Дополнительно: опора шеи"));
            hands.items.push_back(WithHint(Stepper(u8"Шея: назад от шлема, см","arms.neckBack_cm",10,0,20,1),u8"Компенсация смещения шлема при наклоне головы"));
            hands.items.push_back(WithHint(Stepper(u8"Шея: ниже шлема, см","arms.neckDown_cm",10,0,20,1),u8"Расстояние до опоры головы. Влияет на плечи при наклонах"));
        }
        MenuTab mech; mech.name = u8"Механики";
        mech.items = {WithHint(Toggle(u8"Перекладина: вернуть управление игре", "", "swing.off", false), u8"Вернуть нативный ход игры"),
                      WithHint(Toggle(u8"Трос (зиплайн): вернуть управление игре", "", "zip.off", false), u8"Вернуть нативный зиплайн"),
                      WithHint(Toggle(u8"Балка: вернуть управление игре", "", "balance.off", false), u8"Вернуть нативную балку"),
                      WithHint(Toggle(u8"Колючая проволока: поджимать ноги самому", "", "tuck.manual", false), u8"Выкл. — ноги над проволокой поджимаются сами, подсказка не показывается. Вкл. — нужно присесть в воздухе (только над проволокой)"),
                      WithHint(Toggle(u8"Хождение по уступу: как в оригинале", "", "ledge.native", false), u8"Вкл. — игра ведёт тело по уступу сама (лицом к стене)"),
                      WithHint(Stepper(u8"Хват уступа: когда выпрямлять кисть, см", "grip.shift_cm", 0, -20, 20, 1), u8"0 — кисть выпрямляется, пока точка хвата в пределах 20 см над плечом. Больше — выпрямляется раньше (выше), меньше — позже (когда плечо уже у кромки)"),
                      WithHint(Toggle(u8"Удары кулаком и ногой: вернуть управление игре", "", "fist.off", false), u8"Удары кистью и пинки в прыжке/подкате по врагам не засчитываются")};
        MenuTab weap; weap.name = u8"Оружие";
        weap.items = {WithHint(Toggle(u8"Вес оружия (инерция руки)", "weapon.weight.on", "", false), u8"Рука с оружием следует за контроллером с инерцией по классу оружия (пистолет лёгкий, тяжёлое медленнее). Выкл. — как раньше"),
                      WithHint(Stepper(u8"Вес оружия: выраженность", "weapon.weight.strength", 1, 0, 2, 0.1), u8"Общий множитель времени сглаживания положения и поворота. 0 — без сглаживания"),
                      WithHint(Stepper(u8"Вес оружия: инерция поворота", "weapon.weight.rotation", 0.25, 0, 2, 0.05), u8"Отдельный множитель задержки поворота. 0 — без задержки, 0.25 — быстрее, 1 — прежний отклик"),
                      WithHint(Toggle(u8"Вторая рука на оружии", "weapon.support.on", "", false), u8"Грип рядом с оружием: пистолет поддерживается, автомат направляется двумя руками. Выкл. — прежний хват"),
                      WithHint(Toggle(u8"Отдача оружия", "weapon.recoil.on", "", false), u8"Выстрел подбрасывает ствол и откатывает кисть назад, затем возврат пружиной. Выкл. — как раньше"),
                      WithHint(Stepper(u8"Отдача: сила", "weapon.recoil.scale", 1, 0, 3, 0.1), u8"Множитель подброса ствола и отката"),
                      WithHint(Stepper(u8"Отдача: случайный разброс", "weapon.recoil.random", 1, 0, 3, 0.1), u8"Каждый выстрел подбрасывает ствол немного по-разному: случайно вбок (влево/вправо) и выше/ниже. 0 — всегда одинаково"),
                      WithHint(Stepper(u8"Отдача: слабее при хвате двумя руками", "weapon.recoil.support", 0.5, 0, 1.5, 0.05), u8"Во сколько раз отдача слабее, когда вторая рука держит оружие. 1 — без разницы, 0 — отдачи нет"),
                      WithHint(Stepper(u8"Подбор оружия с пола: дальность (0 — выкл.)", "weapon.pickupRadius", 45, 0, 150, 5), u8"Пустая кисть у оружия и грип (можно зажать заранее) подбирают его; уже держащуюся за опору руку подбор не срывает"),
                      WithHint(Stepper(u8"Подбор: запас по горизонтали, ×", "weapon.pickup.wide", 1.5, 1, 3, 0.1), u8"Зона кисти вокруг оружия вытянута по полу: оружие длинное и лежит плоско. 1 — как по высоте"),
                      WithHint(Stepper(u8"Подбор в приседе и подкате: шире, ×", "weapon.pickup.low", 1.5, 1, 3, 0.1), u8"На корточках и в подкате кисть проносится выше и мимо оружия — зона больше. 1 — как стоя"),
                      WithHint(Stepper(u8"Подбор на бегу и в подкате: запас, с", "weapon.pickup.lag", 0.12, 0, 0.3, 0.02), u8"На скорости кисть в игре не совпадает с настоящей: зона по полу растёт на «скорость × это число», по высоте вдвое меньше. 0 — не растёт"),
                      WithHint(Stepper(u8"Подбор: окно памяти, с", "weapon.pickup.memory", 0.2, 0, 0.6, 0.05), u8"Сжать грип можно раньше или позже момента, когда кисть прошла у оружия, на это время. 0 — только в тот же кадр"),
                      WithHint(Toggle(u8"Подбор: грип можно зажать заранее", "weapon.pickup.hold", "", true), u8"Зажатый заранее грип берёт оружие, как только кисть дошла до него. Выкл. — только новое нажатие у оружия"),
                      WithHint(Toggle(u8"Затвор: двигается при выстреле", "weapon.slide.on", "", true), u8"Затвор отходит на выстрел и встаёт на задержку, когда патронов нет. Выкл. — как в оригинальной анимации"),
                      Stepper(u8"Затвор: длина хода назад", "weapon.slide.travel", 3.2, 0, 10, 0.2),
WithHint(Dev(Button(u8"Выдать пистолет (Colt1911)", "give_pistol")), u8"Проба: выдаёт игроку пистолет ME в правую руку, меню закрывается"),
                      WithHint(Dev(Button(u8"Бросить оружие", "drop_weapon")), u8"То же, что отпустить грип: штатный сброс оружия игры"),
                      WithHint(Toggle(u8"Бросать оружие, отпустив грип", "weapon.dropOnRelease", "", true), u8"Оружие держится, пока грип зажат; отпустил — бросил. Выкл. — оружие остаётся в руке"),
                      WithHint(Stepper(u8"Снайперский прицел: расстояние глаза от дула", "weapon.scope.back", 86, 20, 200, 2), u8"Где у снайперки окуляр: больше — глаз дальше от дула, прицел включается позже"),
                      WithHint(Stepper(u8"Снайперский прицел: высота линзы", "weapon.scope.up", 12, -20, 40, 1), u8"Высота центра линзы относительно оси ствола"),
                      WithHint(Stepper(u8"Снайперский прицел: приближение (меньше — ближе)", "weapon.scope.fov", 4, 0.5, 15, 0.5), u8"Полуугол кадра линзы: 4° — по умолчанию, 2° — вдвое сильнее приближение"),
                      WithHint(Toggle(u8"Стрелять из ствола, а не по взгляду", "weapon.aimBarrel", "", true), u8"Выстрел идёт по направлению ствола в руке; выкл. — штатно, туда, куда смотрит камера"),
                      WithHint(Toggle(u8"Автоподгонка ствола под контроллер", "weapon.autoFit", "", false), u8"При взятии оружия ствол совмещается с лучом контроллера (ноль), ваши настройки ниже накладываются сверху. Выкл. — как есть, без подгонки"),
                      WithHint(Button(u8"Подогнать ствол заново", "refit_weapon"), u8"Подержите контроллер ровно около секунды: замер ствола относительно луча контроллера повторится"),
                      WithHint(Stepper(u8"Направление ствола в руке (-1 — авто)", "weapon.barrelAxis", -1, -1, 5, 1), u8"-1 — определить автоматически; 0=+X 1=-X 2=+Y 3=-Y 4=+Z 5=-Z. Меняйте, если ствол после подгонки смотрит не туда")};
        {
            const char* wk = "weapon.TdWeapon_Pistol_Colt1911.";
            static const char* names[6] = {"offX_cm", "offY_cm", "offZ_cm", "pitch_deg", "yaw_deg", "roll_deg"};
            static const double defs[6] = {0.5, 0.25, 1, 16, 8, -4};
            static const char* labels[6] = {u8"Рука с пистолетом: вперёд (по пальцам), см", u8"Рука с пистолетом: от ладони, см", u8"Рука с пистолетом: вбок, см", u8"Рука с пистолетом: наклон (наклон), °", u8"Рука с пистолетом: поворот (поворот), °", u8"Рука с пистолетом: крен (крен), °"};
            static std::string keys[6];
            for (int i = 0; i < 6; ++i) { keys[i] = std::string(wk) + names[i];
                weap.items.push_back(WithHint(Stepper(labels[i], keys[i].c_str(), defs[i], i < 3 ? -20 : -180, i < 3 ? 20 : 180, i < 3 ? 0.25 : 1), u8"Двигает руку вместе с оружием (дельта к калибровке правой руки, только пока оружие в руке). Ноль — подгонка ствола под контроллер без поправок")); }
        }
        {
            const char* wk = "weapon.LongGunAdjustment.";
            static const char* names[6] = {"offX_cm", "offY_cm", "offZ_cm", "pitch_deg", "yaw_deg", "roll_deg"};
            static const char* labels[6] = {u8"Автомат: рука вперёд, см", u8"Автомат: рука от ладони, см", u8"Автомат: рука вбок, см", u8"Автомат: наклон руки, °", u8"Автомат: поворот руки, °", u8"Автомат: крен руки, °"};
            static std::string keys[6];
            weap.items.push_back(section(u8"Рука с длинным оружием"));
            for (int i = 0; i < 6; ++i) { keys[i] = std::string(wk) + names[i];
                weap.items.push_back(WithHint(Stepper(labels[i], keys[i].c_str(), 0, i < 3 ? -20 : -180, i < 3 ? 20 : 180, i < 3 ? 0.25 : 1), u8"Дополнительная поправка к базе руки от Colt; действует на автоматы, пулемёты, ружья и снайперские винтовки")); }
        }
        MenuTab grip; grip.name = u8"Хват оружия";
        {
            const char* wk = "weapon.TdWeapon_Pistol_Colt1911.";
            static const char* names[6] = {"mOffX_cm", "mOffY_cm", "mOffZ_cm", "mPitch_deg", "mYaw_deg", "mRoll_deg"};
            static const double defs[6] = {0.75, -0.25, 0.25, 0, -3, 0};
            static const char* labels[6] = {u8"Пистолет в кисти: вперёд, см", u8"Пистолет в кисти: вверх, см", u8"Пистолет в кисти: вбок, см", u8"Пистолет в кисти: наклон (наклон), °", u8"Пистолет в кисти: поворот (поворот), °", u8"Пистолет в кисти: крен (крен), °"};
            static std::string keys[6];
            for (int i = 0; i < 6; ++i) { keys[i] = std::string(wk) + names[i];
                grip.items.push_back(WithHint(Stepper(labels[i], keys[i].c_str(), defs[i], i < 3 ? -20 : -180, i < 3 ? 20 : 180, i < 3 ? 0.25 : 1), u8"Как лежит пистолет относительно кисти (кисть не двигается). Положение руки вместе с пистолетом — во вкладке «Оружие»")); }
        }
        grip.items.push_back(WithHint(Stepper(u8"Пальцы на оружии: 0 как в игре, 1 наша поза", "weapon.fingerMode", 0, 0, 1, 1), u8"0 — пальцы так, как их держит анимация игры с пистолетом (грип пальцы не сжимает). 1 — наша поза, кулак по грипу"));
        grip.items.push_back(WithHint(Stepper(u8"Указательный палец: сгиб на спуске", "weapon.indexCurl", 0.35, 0, 1, 0.05), u8"Насколько сгибается указательный при нажатии триггера (плавно от оригинальной позы). 0 — не сгибается"));
        grip.items.push_back(WithHint(Stepper(u8"Указательный палец: сгиб у основания", "weapon.indexBase", 0.4, 0, 1, 0.1), u8"0 — палец гнётся только в среднем суставе и кончиком, 1 — всем пальцем одинаково"));
        grip.items.push_back(WithHint(Stepper(u8"Бросок: сила взмаха руки", "weapon.throwScale", 1, 0, 3, 0.25), u8"Бросок летит со скоростью взмаха руки, умноженной на это число. 0 — всегда штатный бросок игры. Без взмаха бросок штатный"));
        grip.items.push_back(WithHint(Stepper(u8"Бросок: вращение от руки", "weapon.spinScale", 0.5, 0, 2, 0.1), u8"Брошенное оружие крутится так, как вы вращали кистью при отпускании грипа, умноженное на это число. 0 — не крутится от руки"));
        grip.items.push_back(WithHint(Stepper(u8"Палец на спуске: 1 — точный, 0 — простой сгиб", "weapon.indexIk.on", 1, 0, 1, 1), u8"Палец без касания триггера выпрямлен на скобе; при касании кончик встаёт на спуск, при нажатии идёт назад вдоль пистолета"));
        grip.items.push_back(WithHint(Stepper(u8"Спуск: вперёд по пальцу", "weapon.indexIk.fwd", 0, -6, 6, 0.1), u8"Сдвиг точки спуска вдоль выпрямленного пальца (ед. кости). Плюс — дальше от ладони"));
        grip.items.push_back(WithHint(Stepper(u8"Спуск: к ладони", "weapon.indexIk.palm", -2.4, -6, 6, 0.1), u8"Сдвиг точки спуска в сторону сгиба пальца. Плюс — глубже к ладони"));
        grip.items.push_back(WithHint(Stepper(u8"Спуск: вбок", "weapon.indexIk.side", 1.6, -6, 6, 0.1), u8"Сдвиг точки спуска поперёк пальца"));
        grip.items.push_back(WithHint(Stepper(u8"Спуск: ход, ед.", "weapon.indexIk.travel", 2, 0, 4, 0.1), u8"Насколько кончик пальца идёт назад вдоль оружия от касания до полного нажатия"));
        grip.items.push_back(WithHint(Stepper(u8"Спуск: наклон хода, °", "weapon.indexIk.tilt", 15, -60, 60, 5), u8"Поворот направления хода пальца относительно прямого пальца: так подгоняют ход под ось пистолета"));
        grip.items.push_back(WithHint(Stepper(u8"Вторая рука: вперёд, см", "weapon.offhand.posF", 1, -15, 15, 0.25), u8"Сдвиг опорной кисти на пистолете вдоль её пальцев (в осях самой кисти)"));
        grip.items.push_back(WithHint(Stepper(u8"Вторая рука: к ладони, см", "weapon.offhand.posN", 0.75, -15, 15, 0.25), u8"Сдвиг опорной кисти в сторону её ладони"));
        grip.items.push_back(WithHint(Stepper(u8"Вторая рука: вбок, см", "weapon.offhand.posS", 0, -15, 15, 0.25), u8"Сдвиг опорной кисти поперёк пальцев"));
        grip.items.push_back(WithHint(Stepper(u8"Вторая рука: наклон (наклон), °", "weapon.offhand.pitch", 5, -180, 180, 2.5), u8"Поворот опорной кисти вокруг оси «вбок»"));
        grip.items.push_back(WithHint(Stepper(u8"Вторая рука: поворот (поворот), °", "weapon.offhand.yaw", 5, -180, 180, 2.5), u8"Поворот опорной кисти вокруг оси ладони"));
        grip.items.push_back(WithHint(Stepper(u8"Вторая рука: крен (крен), °", "weapon.offhand.roll", 0, -180, 180, 2.5), u8"Поворот опорной кисти вокруг оси пальцев"));
        grip.items.push_back(WithHint(Stepper(u8"Вторая рука: сжатие пальцев", "weapon.offhand.curl", 0.6, 0, 1, 0.05), u8"Насколько сжаты пальцы опорной кисти, когда она держит пистолет (0 — открыта, 1 — кулак)"));
        grip.items.push_back(WithHint(Stepper(u8"Автомат, вторая рука: всегда одно место (0/1)", "weapon.offhand.lgFixed", 1, 0, 1, 1), u8"1 — левая кисть при хвате ложится в одно и то же место под стволом; 0 — как раньше, остаётся там, где взяли"));
        grip.items.push_back(WithHint(Stepper(u8"Длинное оружие, вторая рука: вдоль ствола", "weapon.offhand.lgAlong", 0.45, 0, 1, 0.05), u8"Где под стволом лежит кисть: 0 — у ведущей руки, 1 — у дула"));
        grip.items.push_back(WithHint(Stepper(u8"Длинное оружие, вторая рука: вниз, см", "weapon.offhand.lgDown", 1.5, -15, 15, 0.5), u8"Сдвиг кисти вниз от линии ствола"));
        grip.items.push_back(WithHint(Stepper(u8"Длинное оружие, вторая рука: вбок, см", "weapon.offhand.lgSide", 0, -15, 15, 0.5), u8"Сдвиг кисти вбок от ствола"));
        grip.items.push_back(WithHint(Stepper(u8"Длинное оружие, вторая рука: наклон (наклон), °", "weapon.offhand.lgPitch", 0, -180, 180, 5), u8"Поворот кисти вокруг оси «вбок»: пальцы вверх или вниз"));
        grip.items.push_back(WithHint(Stepper(u8"Длинное оружие, вторая рука: поворот (поворот), °", "weapon.offhand.lgYaw", 0, -180, 180, 5), u8"Поворот кисти вокруг оси ладони: пальцы влево или вправо"));
        grip.items.push_back(WithHint(Stepper(u8"Длинное оружие, вторая рука: крен (крен), °", "weapon.offhand.lgRoll", 0, -180, 180, 5), u8"Поворот кисти вокруг пальцев: ладонь на ствол или набок"));
        grip.items.push_back(WithHint(Stepper(u8"Большой палец: сгиб (меньше 0 — как в игре)", "weapon.thumbCurl", -0.05, -0.05, 1, 0.05), u8"Свой сгиб большого пальца, чтобы он не мешал. Меньше нуля — как в оригинальной анимации"));
        // Заголовки не имеют ключей и не меняют сохранённые настройки.
        auto group = [&](MenuTab& tab, const char* first, const std::vector<std::pair<std::string,const char*>>& starts) {
            const auto items = tab.items; tab.items.clear(); tab.items.push_back(section(first));
            for (const auto& item : items) {
                for (const auto& start : starts) if (item.key == start.first) tab.items.push_back(section(start.second));
                tab.items.push_back(item);
            }
        };
        group(weap, u8"Вес и поддержка", {{"weapon.recoil.on", u8"Отдача"}, {"weapon.pickupRadius", u8"Подбор и затвор"}, {"weapon.dropOnRelease", u8"Бросок и прицел"}});
        group(grip, u8"Положение пистолета", {{"weapon.fingerMode", u8"Пальцы ведущей руки"}, {"weapon.throwScale", u8"Бросок"}, {"weapon.indexIk.on", u8"Указательный палец и спуск"}, {"weapon.offhand.posF", u8"Вторая рука на пистолете"}});
        m.tabs = {pause, wall, jmp, land, mv, mech, weap, grip, body, hands, vr};
        m.tabs.back().items.push_back(Dev(WithHint(Button(u8"Сохранить диагностику", "save_diagnostics"),
                                               u8"Копия логов, настроек и последней записи сессии")));
        return m;
    }
    // T-829798AE: копия меню «только настройки» для открытия из родного пункта «Настройки VR»:
    // без выдачи оружия, выхода в главное меню и диагностических команд. Хранилище значений общее —
    // ключи пунктов не меняются, Apply хоста пишет те же params_live.txt/флаги/menu_host.txt.
    VrMenu SettingsOnlyCopy() const {
        VrMenu m = *this;
        std::vector<MenuTab> out;
        m.active = 0;
        for (const MenuTab& t : tabs) {
            MenuTab c; c.name = t.name;
            for (const MenuItem& it : t.items) {
                if (it.dev) continue;
                const bool keepBtn = it.action == "resume" || it.action == "refit_weapon" || it.action == "reset_hands";
                if (it.kind == MenuKind::Button && !keepBtn) continue;
                c.items.push_back(it);
                if (it.kind == MenuKind::Button && it.action == "resume") c.items.back().label = u8"Назад";
            }
            if (c.items.empty()) continue;
            if (c.name == "VR") m.active = (int)out.size();
            out.push_back(std::move(c));
        }
        m.tabs = std::move(out);
        m.open = false; m.focus = -2;
        for (int i = 0; i < 16; ++i) m.scroll[i] = 0;
        return m;
    }
};

// Панель в мире: центр, оси «вправо»/«вверх» (единичные), ширина в метрах (высота — по пропорции текстуры).
struct MenuPanel {
    Vec3 c{0, 1.5f, -1.2f}, right{1, 0, 0}, up{0, 1, 0};
    float width = 1.0f;
    float Height() const { return width * VrMenu::kH / VrMenu::kW; }
};
inline Vec3 PCross(const Vec3& a, const Vec3& b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
inline float PDot(const Vec3& a, const Vec3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
// Луч указки (o, d) -> пиксель панели. false, если луч параллелен/смотрит от панели или мимо неё.
inline bool RayToPanel(const MenuPanel& p, const Vec3& o, const Vec3& d, float* px, float* py) {
    const Vec3 n = PCross(p.right, p.up);   // нормаль к зрителю
    const float dn = PDot(d, n);
    if (std::fabs(dn) < 1e-5f) return false;
    const float t = PDot(Vec3{p.c.x - o.x, p.c.y - o.y, p.c.z - o.z}, n) / dn;
    if (t <= 0) return false;
    const Vec3 hit{o.x + d.x * t - p.c.x, o.y + d.y * t - p.c.y, o.z + d.z * t - p.c.z};
    const float x = PDot(hit, p.right), y = PDot(hit, p.up), H = p.Height();
    if (std::fabs(x) > p.width * 0.5f || std::fabs(y) > H * 0.5f) return false;
    *px = (x / p.width + 0.5f) * VrMenu::kW;
    *py = (0.5f - y / H) * VrMenu::kH;
    return true;
}
}  // namespace mevr
