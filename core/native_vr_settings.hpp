#pragma once
#include <string>
#include <string_view>
#include <vector>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#ifndef NOMINMAX
#define NOMINMAX   // windows.h не должен подменять std::min/max — core-заголовки ниже используют ::max()
#endif
#include <windows.h>
namespace mevr {

// Нативный прототип VR Settings (T-829798AE, docs/specs/ME_VR_FEEDBACK_2026_11_25_191424.md п.2).
// Экран — родная сцена TdUIScene_ControlsSettings, открытая кнопкой «Настройки VR» из панелей
// Main/Pause options (core/native_menu.hpp); сцена НЕ закрывается и НЕ открывает хост-оверлей:
// навигация, фокус, Accept/Cancel и возврат остаются игровым UIScene.
//
// Защита профиля геймпада (требование: НЕ менять профиль ради VR), механизм из декомпила:
// TdUIScene_OptionMenu.InitWidgets (research/me-uc/TdGame/TdUIScene_OptionMenu.uc:27-53) собирает
// OptionObjects ТОЛЬКО из видимых в момент открытия строк; штатный OnAccept -> SaveWidgetValues
// (там же, 224-242/403-420) пишет только OptionObjects. VR-строка — виджет, скрытый при открытии
// (не попал в OptionObjects): нативный Accept/Cancel её значение НЕ сохраняют вовсе. Значения
// остальных (видимых) строк прототип не меняет => нативный Accept/Cancel сохраняют прежние
// игровые значения как есть, перехват ввода не нужен. Известный остаток: штатный Reset (X /
// ResetToDefaults) сбрасывает контроллерные значения штатным путём — до живой проверки кнопку
// Reset в сцене надо обезвредить (скрыть/задизейблить), задокументировано как ограничение.
//
// Применение значения: немедленное в память (ключ полной модели turn.smooth, core/drive_core.hpp:121,
// VrMenu::Default()); отмена (WillNotSave MessageBox -> закрытие) откатывает к значению на открытии.
// Персистенция: явный сигнал \MeVR\nativevr.set, запись АТОМАРНАЯ (WriteSignalFileAtomic: .pending +
// MoveFileExW) — читатель видит цельный файл; остаток .pending возможен только при неудачном Move и
// перезаписывается следующей попыткой. Игра файл params_live.txt НЕ пишет; единственный владелец записи —
// хост (host/menu_host.hpp): сигнал валидируется как ровно turn.smooth=0/1, применяется в один MenuItem
// канонической модели и сохраняется штатным WriteParams (атомарно). Без сигнала первый же WriteParams
// затёр бы выбор устаревшей моделью.
//
// ВКЛЮЧЁН 25.11 вечером по решению пользователя («другая менюшка должна быть», прогон 21:49).
// 26.11 вечер: тестовую плашку пользователь отверг — при Blocked сцена закрывается штатным OnCloseScene,
// хост-оверлей НЕ открывается (лог BLOCKED с инвентарём остаётся). Экран — NativeVrScreenProto ниже.
inline bool NativeVrSettingsEnabled() { return true; }

// Временный перечень: один ключ полной модели до согласования общего перечня VR-параметров.
struct NativeVrRow {
    static constexpr const char* kVrKey = "turn.smooth";       // VrMenu::Default() (tests/test_beta_turn.cpp)
    // TdUIScene_OptionMenu.uc:6 — `var transient UIPanel SettingsPanel`: это СВОЙСТВО сцены (ссылка на
    // объект), а не обязательно имя объекта. 26.11 (лог feedback-20261126 36.781: BLOCKED, «видимые
    // строки=[]» — пусто даже для видимых строк => панель не найдена вовсе) — сначала читаем свойство
    // сцены, имя в дереве — только запасной путь.
    static constexpr const char* kPanelProp = "SettingsPanel";
    static constexpr const char* kPanel = "SettingsPanel";
    // Подпись строки — SetDataStoreBinding(MarkupText) с FString. 26.11: латиница — по контракту
    // («английская подпись») и потому, что шрифт английской ME может не иметь кириллицы.
    static constexpr wchar_t kCaption[] = L"Smooth Turning";
};

// Выбор строки для VR-пункта в SettingsPanel. Безопасна только строка UITdOptionButton, скрытая при
// открытии сцены: её нет в OptionObjects (InitWidgets берёт лишь видимые), штатный Accept её не пишет.
// Видимую строку не берём никогда (её сохранит Accept в стоковый профиль; ControllerConfOption ещё и
// пишет профиль сразу в OnOptionValueChanged, TdUIScene_ControlsSettings.uc:153-155).
struct NativeVrRowInfo { std::string name; bool optionButton; bool hidden; };
inline int PickNativeVrRow(const std::vector<NativeVrRowInfo>& rows) {
    for (size_t i = 0; i < rows.size(); ++i)
        if (rows[i].optionButton && rows[i].hidden) return (int)i;
    return -1;
}
// Инвентарь панели для лога Blocked/Setup: имя + o/s (option/slider) + h/v (скрыта/видна).
inline std::string NativeVrRowInventory(const std::vector<NativeVrRowInfo>& rows) {
    std::string s;
    for (const auto& r : rows) { s += r.name; s += r.optionButton ? ":o" : ":s"; s += r.hidden ? "h " : "v "; }
    return s;
}

// ---- 26.11 вечер (плейтест 20:46, решение пользователя): VR-экран на 4 штатных строках Gamepad Settings ----
// Живой инвентарь SettingsPanel (feedback-20261126b/mevr.log 29.453, 296.875): VibrationOption, ControllerConfOption,
// InvertAxisOption — UITdOptionButton; SensitivitySlider — UISlider. Скрытых строк нет => прежний путь «скрытая строка»
// невозможен. Строки переиспользуются под наши ключи:
//  - подпись строки — дочерний TdUIFocusLabel строки (TdUIScene_SubMenu.uc:13-37/50-80: подпись строки — ребёнок-
//    TdUIFocusLabel; класс extends UILabel => SetDataStoreBinding(MarkupText) — тот же путь, что дал «VR Settings»);
//  - ДО 27.11 SetDataStoreBinding у UITdOptionButton не трогали (привязка коллекции значений, DataSource,
//    UITdOptionButton.uc:31/180) и считали значения неизменяемыми. С 27.11 строки-переключатели перевешиваются на
//    свои списки UIDataStore_TdStringList (см. NativeVrRowKind::Choice ниже); при неудаче — прежний режим:
//    двухпунктовые строки остаются на штатном Off/On (индекс 0/1), угол снапа скрывается.
// 27.11 (решение пользователя: «взять и переписать/скопировать видео-меню»): значения строк-переключателей
// больше НЕ штатные. UITdOptionButton.SetDataStoreBinding("<TdStringList:Поле>") перевешивает кнопку на любой
// строковый список UIDataStore_TdStringList (так её и строят экраны видео: ScreenResolution/Antialiasing игра
// заполняет сама через Empty+AddStr, TdUIScene_VideoSettingsPC.uc:50-83). Строки получают свои тексты:
//   Turning: Snap / Smooth (список Antialiasing), Snap Turn Angle: 30/45/60/90/180 (ScreenResolution),
//   Roll Camera Spin: OFF / ON (готовый статический список VSync, без правки).
// Оба заполняемых списка Video-экран переписывает при каждом открытии — наша подмена ему не мешает.
// Choice: индекс строки -> значение ключа по таблице items/values (а не «индекс = значение»).
enum class NativeVrRowKind { Toggle, Slider, Hide, Choice };
inline constexpr int kNativeVrMaxChoices = 6;
struct NativeVrRowSpec {
    const char* stock;        // имя штатной строки в SettingsPanel
    NativeVrRowKind kind;
    const char* key;          // ключ полной модели (VrMenu::Default), nullptr для Hide
    const wchar_t* caption;   // английская подпись (латиница: шрифт ME может не иметь кириллицы)
    const wchar_t* hint;      // текст DescriptionLabel при фокусе
    double minV, maxV, step, def;
    // Choice: строковый список значений (nullptr — свой список не нужен) и таблица «пункт -> значение ключа»
    const char* listTag = nullptr;              // поле UIDataStore_TdStringList
    bool fillList = false;                      // true — список перезаписываем (Empty+AddStr); false — готовый статический
    int choiceCount = 0;
    const wchar_t* choiceText[kNativeVrMaxChoices] = {};
    double choiceValue[kNativeVrMaxChoices] = {};
};
// 07.12 (пользователь: «более правильные расширенные настройки»; авто/выкл. переката, левша, режим тела) — страницы-категории.
// kNativeVrRows — ПУНКТЫ (ключи полной модели), а не строки: экран показывает одну страницу, физических строк 4.
// Индексы 0..3 сохранены (turn.smooth, rollSpin, скорость, угол) — сигнал/тесты/лог совместимы; 4..6 — новые ключи.
// Список значений пункта задаёт его физическую строку (одно хранилище UIDataStore_TdStringList на все строки):
//   "VSync" (готовый статический OFF/ON, НЕ заполняем) -> строка-переключатель VibrationOption;
//   "ScreenResolution" (заполняем Empty+AddStr; Video-экран сам перезаполняет при открытии) -> ControllerConfOption;
//   Slider -> SensitivitySlider; верхняя строка InvertAxisOption — «Category» на списке "Antialiasing" (тоже перезаполняет Video).
// Отсюда правило страницы: не больше одного пункта на каждый список и одного слайдера (тест native_vr_pages_fit_rows).
inline constexpr NativeVrRowSpec kNativeVrRows[] = {
    {nullptr, NativeVrRowKind::Choice, "turn.smooth", L"Turn Type",
     L"Snap: the right stick turns you in fixed steps. Smooth: the right stick turns you continuously.", 0, 1, 1, 0,
     "VSync", false, 2, {L"Snap", L"Smooth"}, {0, 1}},
    {nullptr, NativeVrRowKind::Choice, "rollSpin", L"Roll Camera Spin",
     L"ON: the view spins forward during a roll. OFF: comfortable soft landing.", 0, 1, 1, 0,
     "VSync", false, 2, {L"OFF", L"ON"}, {0, 1}},
    {nullptr, NativeVrRowKind::Slider, "turn.smoothSpeedDeg", L"Smooth Turn Speed",
     L"Maximum smooth turning speed with the right stick (Smooth turning only).", 30, 360, 30, 120},
    {nullptr, NativeVrRowKind::Choice, "turn.snapAngleDeg", L"Snap Turn Angle",
     L"Angle of one step with the right stick (Snap turning only).", 30, 180, 15, 30,
     "ScreenResolution", true, 5, {L"30 deg", L"45 deg", L"60 deg", L"90 deg", L"180 deg"}, {30, 45, 60, 90, 180}},
    {nullptr, NativeVrRowKind::Choice, "roll.mode", L"Landing Roll",
     L"Normal: roll when you crouch on a high landing. Auto: always roll on a high landing. Off: never roll.", 0, 2, 1, 0,
     "ScreenResolution", true, 3, {L"Normal", L"Auto", L"Off"}, {0, 1, 2}},
    {nullptr, NativeVrRowKind::Choice, "input.swapSticks", L"Left-Handed Sticks",
     L"ON: move with the right stick, turn and crouch with the left. Weapons you are given take the left hand.", 0, 1, 1, 0,
     "VSync", false, 2, {L"OFF", L"ON"}, {0, 1}},
    {nullptr, NativeVrRowKind::Choice, "body.mode", L"Body",
     L"Full Body: see your legs and body. Arms Only: legs are hidden, arms keep IK; movement is unchanged.", 0, 1, 1, 0,
     "ScreenResolution", true, 2, {L"Full Body", L"Arms Only"}, {0, 1}},
};
inline constexpr int kNativeVrRowCount = 4, kNativeVrValueCount = 7;   // 4 физические строки, 7 пунктов
// 08.12 (пользователь): кнопка Defaults на VR-экране сбрасывает к его умолчаниям — поворот шагом 60°, кувырок при приземлении
// всегда (Auto), всё тело, правша. Не названное (кручение камеры, скорость плавного поворота) — как в начальном профиле установщика.
// Порядок — kNativeVrRows: turn.smooth, rollSpin, turn.smoothSpeedDeg, turn.snapAngleDeg, roll.mode, input.swapSticks, body.mode.
inline constexpr double kNativeVrUserDefaults[kNativeVrValueCount] = {0, 1, 180, 60, 1, 0, 0};
inline constexpr wchar_t kNativeVrBackMarkup[] = L"<Strings:TdGameUI.TdButtonCallouts.Back>";   // вместо Cancel (штатная строка, как в ObjectivesScene)
// Физические строки SettingsPanel (живой инвентарь 26.11) и их роль.
enum NativeVrSlot : int { kNativeVrSlotToggle = 0, kNativeVrSlotCategory = 1, kNativeVrSlotSlider = 2, kNativeVrSlotChoice = 3 };
inline constexpr const char* kNativeVrStockRows[kNativeVrRowCount] = {"VibrationOption", "InvertAxisOption", "SensitivitySlider", "ControllerConfOption"};
// Страницы: пункты сверху вниз (после «Category»), -1 — пусто. Порядок любой: Y-места строк раздаются по видимому порядку.
struct NativeVrPage { const wchar_t* name; int items[3]; };
inline constexpr NativeVrPage kNativeVrPages[] = {
    {L"Comfort", {0, 3, 2}},        // Smooth Turning, Snap Turn Angle, Smooth Turn Speed
    {L"Movement", {4, 1, -1}},      // Landing Roll, Roll Camera Spin
    {L"Body & Input", {6, 5, -1}},  // Body, Left-Handed Sticks
};
inline constexpr int kNativeVrPageCount = 3;
inline constexpr NativeVrRowSpec kNativeVrCategorySpec = {
    "InvertAxisOption", NativeVrRowKind::Choice, nullptr, L"Category",
    L"Choose a settings page. The rows below change with the page.", 0, 2, 1, 0,
    "Antialiasing", true, 3, {L"Comfort", L"Movement", L"Body & Input"}, {0, 1, 2}};
// Физическая строка пункта по его списку/виду; -1 — пункт не помещается ни в одну строку.
inline int NativeVrItemSlot(int item) {
    if (item < 0 || item >= kNativeVrValueCount) return -1;
    const NativeVrRowSpec& s = kNativeVrRows[item];
    if (s.kind == NativeVrRowKind::Slider) return kNativeVrSlotSlider;
    if (s.kind != NativeVrRowKind::Choice || !s.listTag) return -1;
    const std::string_view t = s.listTag;
    return t == "VSync" ? kNativeVrSlotToggle : t == "ScreenResolution" ? kNativeVrSlotChoice : -1;
}
inline int NativeVrClampPage(int page) { return page < 0 ? 0 : page >= kNativeVrPageCount ? kNativeVrPageCount - 1 : page; }
// Пункт страницы в физической строке slot (-1 — строка на этой странице скрыта; для Category всегда -1).
inline int NativeVrPageItem(int page, int slot) {
    const NativeVrPage& p = kNativeVrPages[NativeVrClampPage(page)];
    for (int k = 0; k < 3; ++k) if (p.items[k] >= 0 && NativeVrItemSlot(p.items[k]) == slot) return p.items[k];
    return -1;
}
// Видимый порядок физических строк сверху вниз: Category, затем пункты страницы. Возвращает число строк.
inline int NativeVrVisibleOrder(int page, int out[kNativeVrRowCount]) {
    int n = 0; out[n++] = kNativeVrSlotCategory;
    const NativeVrPage& p = kNativeVrPages[NativeVrClampPage(page)];
    for (int k = 0; k < 3; ++k) { const int sl = NativeVrItemSlot(p.items[k]); if (p.items[k] >= 0 && sl >= 0) out[n++] = sl; }
    return n;
}
// Навигация (фокус = видимому порядку): сосед сверху/снизу физической строки slot, по кругу; -1 — строка не видна.
inline int NativeVrNavNeighbor(int page, int slot, bool down) {
    int order[kNativeVrRowCount]; const int n = NativeVrVisibleOrder(page, order);
    for (int k = 0; k < n; ++k) if (order[k] == slot) return order[(k + (down ? 1 : n - 1)) % n];
    return -1;
}
// Текст значений всех пунктов для лога: «turn.smooth=1 rollSpin=0 ...».
inline std::string NativeVrValuesText(const double (&v)[kNativeVrValueCount]) {
    std::string s; char b[64];
    for (int i = 0; i < kNativeVrValueCount; ++i) { std::snprintf(b, sizeof b, "%s%s=%g", i ? " " : "", kNativeVrRows[i].key, v[i]); s += b; }
    return s;
}
// Пункт Choice -> значение ключа (индекс вне таблицы зажимается), значение -> ближайший пункт.
inline double NativeVrFromChoiceIndex(const NativeVrRowSpec& s, int index) {
    if (s.choiceCount <= 0) return s.def;
    const int i = index < 0 ? 0 : index >= s.choiceCount ? s.choiceCount - 1 : index;
    return s.choiceValue[i];
}
inline int NativeVrChoiceIndexOf(const NativeVrRowSpec& s, double value) {
    int best = 0; double bd = 1e300;
    for (int i = 0; i < s.choiceCount; ++i) { const double d = std::fabs(s.choiceValue[i] - value); if (d < bd) { bd = d; best = i; } }
    return best;
}
// Зависимость пунктов от типа поворота: скорость нужна только при Smooth, угол — только при Snap (индексы пунктов).
inline bool NativeVrRowEnabled(int row, double turnSmooth) {
    if (row == 2) return turnSmooth > 0.5;
    if (row == 3) return turnSmooth <= 0.5;
    return true;
}
inline constexpr wchar_t kNativeVrTitle[] = L"VR Settings";
// Физическая строка по имени штатного виджета (индекс kNativeVrStockRows), -1 — не наша.
inline int FindNativeVrRowSpec(std::string_view stock) {
    for (int i = 0; i < kNativeVrRowCount; ++i) if (stock == kNativeVrStockRows[i]) return i;
    return -1;
}
inline double NativeVrSnap(const NativeVrRowSpec& s, double v) {
    if (!(v == v)) v = s.def;
    if (s.kind == NativeVrRowKind::Choice) return NativeVrFromChoiceIndex(s, NativeVrChoiceIndexOf(s, v));
    const double n = s.step > 0 ? std::floor((v - s.minV) / s.step + 0.5) : 0;
    const double r = s.minV + n * s.step;
    return r < s.minV ? s.minV : r > s.maxV ? s.maxV : r;
}
// Toggle: индекс строки -> 0/1 (всё, что не 0, — 1). Slider: штатный диапазон [lo,hi] -> наш диапазон со снапом.
inline double NativeVrFromToggleIndex(int index) { return index > 0 ? 1 : 0; }
inline double NativeVrFromSlider(const NativeVrRowSpec& s, double cur, double lo, double hi) {
    if (!(hi > lo)) return s.def;
    double u = (cur - lo) / (hi - lo); u = u < 0 ? 0 : u > 1 ? 1 : u;
    return NativeVrSnap(s, s.minV + u * (s.maxV - s.minV));
}
inline double NativeVrToSlider(const NativeVrRowSpec& s, double v, double lo, double hi) {
    const double u = (NativeVrSnap(s, v) - s.minV) / (s.maxV - s.minV);
    return lo + u * (hi - lo);
}
// Текущее значение ключа из текста params_live.txt (последняя строка выигрывает; true/false/число);
// нет строки — умолчание полной модели (SerializeParams пишет только отличия от умолчаний).
inline double NativeVrLiveValue(const std::string& live, const NativeVrRowSpec& s) {
    double v = s.def;
    const std::string key = s.key ? s.key : "";
    size_t pos = 0;
    while (!key.empty() && pos < live.size()) {
        size_t end = live.find('\n', pos); if (end == std::string::npos) end = live.size();
        std::string ln = live.substr(pos, end - pos); pos = end + 1;
        const size_t b = ln.find_first_not_of(" \t");
        if (b == std::string::npos || ln.compare(b, key.size(), key) != 0) continue;
        size_t q = ln.find_first_not_of(" \t", b + key.size());
        if (q == std::string::npos || ln[q] != '=') continue;
        std::string val = ln.substr(q + 1);
        val.erase(0, val.find_first_not_of(" \t"));
        while (!val.empty() && (val.back() == '\r' || val.back() == ' ' || val.back() == '\t')) val.pop_back();
        if (val == "true") v = 1; else if (val == "false") v = 0;
        else { char* e = nullptr; const double d = std::strtod(val.c_str(), &e); if (e && e != val.c_str() && *e == 0) v = d; }
    }
    return NativeVrSnap(s, v);
}
// Сигнал хосту: все значения экрана строками «ключ = число» (игра пишет \MeVR\nativevr.set атомарно).
inline std::string NativeVrSignal(const double (&v)[kNativeVrValueCount]) {
    std::string s; char b[96];
    for (int i = 0; i < kNativeVrValueCount; ++i) {
        std::snprintf(b, sizeof b, "%s = %g\n", kNativeVrRows[i].key, NativeVrSnap(kNativeVrRows[i], v[i]));
        s += b;
    }
    return s;
}
// Разбор сигнала хостом: валиден, только если КАЖДАЯ непустая строка — «ключ = число» с ключом из таблицы и
// числом в диапазоне ключа (переключатель — ровно 0/1); иначе отвергается целиком (мусор не трогает модель).
struct NativeVrSignalItem { std::string key; double value; };
inline bool ParseNativeVrSignal(const std::string& text, std::vector<NativeVrSignalItem>& out) {
    out.clear();
    size_t pos = 0;
    while (pos < text.size()) {
        size_t end = text.find('\n', pos); if (end == std::string::npos) end = text.size();
        std::string ln = text.substr(pos, end - pos); pos = end + 1;
        while (!ln.empty() && (ln.back() == '\r' || ln.back() == ' ' || ln.back() == '\t')) ln.pop_back();
        const size_t b = ln.find_first_not_of(" \t");
        if (b == std::string::npos) continue;
        const size_t eq = ln.find('=', b);
        if (eq == std::string::npos) { out.clear(); return false; }
        std::string key = ln.substr(b, eq - b);
        while (!key.empty() && (key.back() == ' ' || key.back() == '\t')) key.pop_back();
        std::string val = ln.substr(eq + 1); val.erase(0, val.find_first_not_of(" \t"));
        int idx = -1;
        for (int i = 0; i < kNativeVrValueCount; ++i) if (key == kNativeVrRows[i].key) idx = i;
        char* e = nullptr; const double d = val.empty() ? 0 : std::strtod(val.c_str(), &e);
        if (idx < 0 || val.empty() || !e || *e != 0 || !(d == d)) { out.clear(); return false; }
        const NativeVrRowSpec& s = kNativeVrRows[idx];
        if (d < s.minV || d > s.maxV || (s.kind == NativeVrRowKind::Toggle && d != 0 && d != 1)) { out.clear(); return false; }
        if (s.kind == NativeVrRowKind::Choice && NativeVrFromChoiceIndex(s, NativeVrChoiceIndexOf(s, d)) != d) { out.clear(); return false; }   // только значения из таблицы пунктов
        out.push_back({key, d});
    }
    return !out.empty();
}

// Конечный автомат экрана на 3 значениях: тот же контракт, что NativeVrSettingsProto (Setup/Mirror/Revert/Blocked/
// Finished), но значения — модельные (переключатель 0/1, слайдер — градусы), один Step на такт опроса (250 мс).
// До Setup поле values = текущие значения модели (их выставят строкам); после — прочитанные со строк.
struct NativeVrScreenProto {
    enum class Act { None, Setup, Mirror, Revert, Blocked, Finished };
    struct Tick { bool sceneActive; bool msgBoxActive; bool rowsReady; double values[kNativeVrValueCount]; };
    Act Step(const Tick& t) {
        if (!t.sceneActive) {
            const bool wasOpened = opened_, cancel = opened_ && sawBox_;
            opened_ = blocked_ = sawBox_ = false;
            if (cancel) { for (int i = 0; i < kNativeVrValueCount; ++i) last_[i] = open_[i]; return Act::Revert; }
            return wasOpened ? Act::Finished : Act::None;
        }
        if (!opened_) {
            if (!t.rowsReady) { if (blocked_) return Act::None; blocked_ = true; return Act::Blocked; }
            blocked_ = false; opened_ = true; sawBox_ = false;
            for (int i = 0; i < kNativeVrValueCount; ++i) open_[i] = last_[i] = t.values[i];
            return Act::Setup;
        }
        if (t.msgBoxActive) sawBox_ = true;
        bool changed = false;
        for (int i = 0; i < kNativeVrValueCount; ++i)
            if (t.values[i] != last_[i]) { last_[i] = t.values[i]; changed = true; }
        if (changed) { sawBox_ = false; return Act::Mirror; }
        return Act::None;
    }
    const double (&OpenValues() const)[kNativeVrValueCount] { return open_; }
    const double (&Values() const)[kNativeVrValueCount] { return last_; }
    bool OwnsScene() const { return opened_ || blocked_; }
private:
    bool opened_ = false, blocked_ = false, sawBox_ = false;
    double open_[kNativeVrValueCount] = {}, last_[kNativeVrValueCount] = {};
};

// ---- 07.12 днём: VR Settings на сцене видео-настроек (TdUIScene_VideoSettingsPC) ----
// Пользователь 07.12 (снимки Video и нашего экрана): «сделай настройки VR по подобию Video» — подложка, строки как у Video,
// все пункты на одном экране. Сцена Video: 2 UISlider (Brightness, Contrast) + 6 UITdOptionButton. Все 7 пунктов — на одной
// странице без Category: 1 слайдер (Smooth Turn Speed) + 6 переключателей; лишний слайдер скрыт.
// Списки значений — существующие поля UIDataStore_TdStringList (DefaultGame.ini StringData; новые имена поля не проверены).
// ScreenResolution и Fullscreen НЕ берём: их ApplyVideoSettings разбирает в режим экрана. Остальные поля Accept тоже читает,
// поэтому на нашей сцене bChanged держится false (Accept и Save заперты — OptionMenu.uc:357, OnChange не зовём), Save и Defaults
// выключены, а списки перед подменой снимаются и после закрытия возвращаются (статические списки Video сам не перезаполняет).
inline constexpr int kNativeVrVideoOrder[kNativeVrValueCount] = {0, 2, 3, 5, 6, 4, 1};   // сверху вниз: поворот (тип, скорость, угол), стики, тело, кувырок (07.12: «логичный порядок»)
inline constexpr const char* kNativeVrVideoLists[kNativeVrValueCount] = {
    "VSync", "Antialiasing", nullptr, "TextureDetail", "GraphicsQuality", "PhysXSupport", "TTCompareData"};
inline bool NativeVrVideoListForbidden(std::string_view t) { return t == "ScreenResolution" || t == "Fullscreen"; }
inline const char* NativeVrVideoList(int item) {
    if (item < 0 || item >= kNativeVrValueCount || kNativeVrRows[item].kind != NativeVrRowKind::Choice) return nullptr;
    const char* t = kNativeVrVideoLists[item];
    return t && !NativeVrVideoListForbidden(t) ? t : nullptr;
}
inline constexpr wchar_t kNativeVrVideoSaveHint[] = L"Changes apply immediately and are saved. Press Back to return.";

// Отсечение записи в стоковый профиль (доказательство по UC, research/me-uc/TdGame/TdUIScene_OptionMenu.uc):
//  - все пути записи значений строк идут через OptionObjects: SaveWidgetValues (403-420) зовут OnOptionValueChanged
//    (335-339), OnAccept (224-242) и OnCancelChanges (216-221); ResetWidgetValues (89-115) тоже по OptionObjects;
//    InitWidgets/BackupWidgetValues (27-60) заполняют его один раз при открытии => обнуляем OptionObjects.Num;
//  - ControlsSettings.OnOptionValueChanged (ControlsSettings.uc:147-160) пишет ControllerConfOption в профиль
//    напрямую (SaveSubscriberValue) — вызывается делегатом строки (OptionMenu.uc:44) => обнуляем
//    __OnValueChanged__Delegate у всех 4 строк (bChanged ставит наш OnChange при Mirror);
//  - Reset: DoReset -> ControlsSettings.ResetSettingsToDefault (ControlsSettings.uc:103-125) пишет профиль
//    (ResetIdsToDefault) мимо OptionObjects => кнопка Reset (ButtonBar индекс 2, OptionMenu.uc:120-130) выключается
//    DisableButton(2,true), X гасит хост (nativevr.owns);
//  - Accept остаётся: SaveProfileData пишет профиль с НЕизменёнными значениями, InitializeSettings переустанавливает
//    раскладку из неизменённого ControllerConfig.
// Порядок Setup важен: снимок стоковых значений и нейтрализация — ДО любой смены значений строк.
// 26.11 плейтест 21:38 (feedback-20261126c/mevr.log 27.500→28.500): при OptionObjects=0 и обнулённых делегатах
// стоковый профиль всё равно стал V=0 I=1 S=3 — ровно наши значения, выставленные в строки. Скриптовых путей
// записи больше нет => запись идёт из native: строка остаётся подписчиком datastore-привязки (DataSource,
// UITdOptionButton.uc:31; SaveSubscriberValue :55 — native) и публикует значение при смене/закрытии сцены
// (UE3 UIScene сохраняет значения подписчиков при деактивации). Устранение: ClearBoundDataStores() у всех 4 строк
// (UITdOptionButton.uc:52; UISlider — тот же интерфейс подписчика) ДО установки наших значений: без
// ResolvedDataStore публикация некуда. Без отвязки экран не открывается.
enum class NativeVrNeutralize : unsigned { OptionObjects = 1, Delegates = 2, ResetButton = 4, Unbound = 8 };
inline constexpr unsigned kNativeVrNeutralizeAll = 1 | 2 | 4 | 8;
// Без OptionObjects, делегатов и отвязки от datastore менять строки нельзя (запись в профиль) — экран не открываем.
inline bool NativeVrNeutralizedEnough(unsigned mask) { return (mask & 11u) == 11u; }
// Проверка стокового профиля между открытиями: строки при открытии читаются из профиля (InitWidgets ->
// RefreshSubscriberValue), значит снимок следующего открытия = текущий профиль. Сравнение с первым снимком.
struct NativeVrStockSnapshot { bool valid = false; int vibration = -1, conf = -1, invert = -1; double sensitivity = 0; };
inline bool NativeVrStockUnchanged(const NativeVrStockSnapshot& a, const NativeVrStockSnapshot& b) {
    return a.valid && b.valid && a.vibration == b.vibration && a.conf == b.conf && a.invert == b.invert &&
           std::fabs(a.sensitivity - b.sensitivity) < 1e-4;
}
// Эталон стокового профиля (значения строк Gamepad Settings): первое открытие 21:38 ДО нашей записи
// (feedback-20261126c/mevr.log 27.500: Vibration=1 Invert=0 Conf=0 Sensitivity=5.0). Хранится в
// %LOCALAPPDATA%\MeVR\stock_gamepad_ref.txt (единственный писатель — игра; params_live.txt не трогается).
// Снимок более позднего открытия эталоном НЕ становится: в профиле уже могут быть испорченные значения.
inline NativeVrStockSnapshot NativeVrStockBuiltinReference() { return {true, 1, 0, 0, 5.0}; }
// Восстанавливать — только если оба валидны и отличаются (иначе никаких записей и SaveProfileData).
inline bool NativeVrStockNeedsRestore(const NativeVrStockSnapshot& ref, const NativeVrStockSnapshot& cur) {
    return ref.valid && cur.valid && !NativeVrStockUnchanged(ref, cur);
}
inline std::string NativeVrStockRefText(const NativeVrStockSnapshot& s) {
    char b[160];
    std::snprintf(b, sizeof b, "vibration = %d\ninvert = %d\nconf = %d\nsensitivity = %.4f\n", s.vibration, s.invert, s.conf, s.sensitivity);
    return b;
}
inline bool ParseNativeVrStockRef(const std::string& text, NativeVrStockSnapshot& out) {
    NativeVrStockSnapshot s; int got = 0;
    size_t pos = 0;
    while (pos < text.size()) {
        size_t end = text.find('\n', pos); if (end == std::string::npos) end = text.size();
        const std::string ln = text.substr(pos, end - pos); pos = end + 1;
        const size_t eq = ln.find('=');
        if (eq == std::string::npos) continue;
        std::string k = ln.substr(0, eq), v = ln.substr(eq + 1);
        k.erase(0, k.find_first_not_of(" \t")); while (!k.empty() && (k.back() == ' ' || k.back() == '\t')) k.pop_back();
        char* e = nullptr; const double d = std::strtod(v.c_str(), &e);
        if (!e || e == v.c_str() || !(d == d)) return false;
        while (*e == ' ' || *e == '\t' || *e == '\r') ++e;
        if (*e) return false;
        if (k == "vibration") { s.vibration = (int)d; got |= 1; }
        else if (k == "invert") { s.invert = (int)d; got |= 2; }
        else if (k == "conf") { s.conf = (int)d; got |= 4; }
        else if (k == "sensitivity") { s.sensitivity = d; got |= 8; }
        else return false;
    }
    if (got != 15 || s.vibration < 0 || s.invert < 0 || s.conf < 0) return false;
    s.valid = true; out = s;
    return true;
}
// Точка установки штатного слайдера: наше значение -> доля -> штатный диапазон, выровненный по шагу слайдера
// (nudge). Лог 21:38: «значения=2/3» — SetValue сработал, но слайдер с целым шагом дал 3.0 при запрошенных 3.45,
// а проверка ждала точного совпадения. Теперь ставим уже выровненную точку и сверяем с ней.
inline double NativeVrSliderSetPoint(const NativeVrRowSpec& s, double v, double lo, double hi, double nudge) {
    double p = NativeVrToSlider(s, v, lo, hi);
    if (nudge > 0 && hi > lo) {
        p = lo + std::floor((p - lo) / nudge + 0.5) * nudge;
        if (p > hi) p = hi; if (p < lo) p = lo;
    }
    return p;
}

// Строка профиля поворота в синтаксисе полной модели (drive_core.hpp:121): последняя строка выигрывает.
inline std::string TurnSmoothLine(int on) { return std::string(NativeVrRow::kVrKey) + (on ? " = 1\n" : " = 0\n"); }

// Атомарная запись сигнала нативного VR-экрана: во временный <target>.pending, затем MoveFileExW
// (REPLACE_EXISTING|WRITE_THROUGH) — читатель видит либо старый файл целиком, либо новый, без полу-состояний.
// При успешном Move .pending исчезает сам (переименован); при неудаче Move .pending остаётся до следующей
// попытки — допустимый остаток (запись перезапишет его trunc'ом). Возвращает true, если Move удался.
inline bool WriteSignalFileAtomic(const std::wstring& target, const std::string& content) {
    const std::wstring pending = target + L".pending";
    { std::ofstream o(pending, std::ios::binary | std::ios::trunc); if (!o) return false; o << content; if (!o) return false; }
    return MoveFileExW(pending.c_str(), target.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
}

// Конечный автомат прототипа, один Step на такт опроса сцен (250 мс, как FilterNativeSettings).
// Tick: sceneActive — активна VR-сцена (classname TdUIScene_ControlsSettings при активной панели);
// msgBoxActive — в списке сцен есть TdUIScene_MessageBox (WillNotSave: B при изменённом состоянии);
// rowReady — найдена безопасная строка (скрытая при открытии); rowIndex — GetCurrentIndex строки.
struct NativeVrSettingsProto {
    enum class Act { None, Setup, Mirror, Revert, Blocked, Finished };
    struct Tick { bool sceneActive; bool msgBoxActive; bool rowReady; int rowIndex; };
    Act Step(const Tick& t) {
        if (!t.sceneActive) {
            const bool wasOpened = opened_, cancel = opened_ && sawBox_;
            opened_ = blocked_ = sawBox_ = false;           // новый заход после закрытия сцены
            if (cancel) return Act::Revert;                 // отмена: откатить значение на открытое
            return wasOpened ? Act::Finished : Act::None;   // Accept/чистый выход: применённое остаётся
        }
        if (!opened_) {
            if (!t.rowReady) {                              // безопасной строки нет: один Blocked за открытие
                if (blocked_) return Act::None;
                blocked_ = true;
                return Act::Blocked;                        // подключение: прежний путь, пустой экран не выдаём
            }
            blocked_ = false;
            opened_ = true; openValue_ = last_ = t.rowIndex; sawBox_ = false;
            return Act::Setup;                              // показать/подписать/сфокусировать строку
        }
        if (t.msgBoxActive) sawBox_ = true;                 // WillNotSave виден
        if (t.rowReady && t.rowIndex >= 0 && t.rowIndex != last_) {
            last_ = t.rowIndex;
            sawBox_ = false;                                // изменение после «остаться» — прежний бокс не в счёт
            return Act::Mirror;                             // применить значение немедленно + OnChange
        }
        return Act::None;
    }
    int OpenValue() const { return openValue_; }            // значение на открытии (для Revert)
    int StagedValue() const { return last_; }
    // Прототип владеет сценой (и вводом X): с Setup и до закрытия, включая Blocked — пока
    // сцена не закрылась штатным OnCloseScene. После Revert/Finished сцена уже ушла.
    bool OwnsScene() const { return opened_ || blocked_; }
private:
    bool opened_ = false, blocked_ = false, sawBox_ = false;
    int openValue_ = -1, last_ = -1;
};

}  // namespace mevr
