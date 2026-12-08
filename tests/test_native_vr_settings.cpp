// Нативный прототип VR Settings (T-829798AE): сцена TdUIScene_ControlsSettings остаётся родной,
// VR-строка — виджет, скрытый при открытии (нет в OptionObjects => нативный Accept его не пишет),
// значение применяется через существующий ключ полной модели turn.smooth (VrMenu::Default()).
// Red/green: сначала пишется этот файл, core/native_vr_settings.hpp добавляется после красного прогона.
#include "harness.hpp"
#include <filesystem>
#include "../core/native_vr_settings.hpp"
#include "../core/drive_core.hpp"
#include "../core/vr_menu.hpp"
using namespace mevr;

TEST(native_vr_settings_enabled_by_user_decision_and_uses_real_model_key) {
    CHECK(NativeVrSettingsEnabled());                          // 25.11 поздний вечер: включён по решению пользователя («другая менюшка должна быть», прогон 21:49); Blocked-страховка уходит в прежний путь
    VrMenu menu = VrMenu::Default();
    CHECK(menu.Find(NativeVrRow::kVrKey) != nullptr);         // ключ существует в полной модели
    trav::World world; trav::BoxWorld query{&world}; DriveCore core{&query};
    core.ApplyTurnProfile(menu.SerializeParams());
    CHECK(core.turner.config().mode == turn::Mode::Snap);     // исходное состояние читаемо
}

TEST(native_vr_settings_panel_from_scene_property_and_english_caption) {
    CHECK(std::string(NativeVrRow::kPanelProp) == "SettingsPanel");   // var UIPanel SettingsPanel, OptionMenu.uc:6
    CHECK(std::wstring(NativeVrRow::kCaption) == L"Smooth Turning");   // контракт: английские подписи
    for (const wchar_t* c = NativeVrRow::kCaption; *c; ++c) CHECK(*c < 0x80);
}

TEST(native_vr_settings_row_pick_only_hidden_option_button) {
    // Видимые строки (их сохранит штатный Accept) и слайдеры не берём никогда
    CHECK(PickNativeVrRow({}) == -1);
    CHECK(PickNativeVrRow({{"ControllerConfOption", true, false}, {"InvertAxisOption", true, false},
                           {"SensitivitySlider", false, true}}) == -1);
    CHECK(PickNativeVrRow({{"ControllerConfOption", true, false}, {"SensitivitySlider", false, true},
                           {"VibrationOption", true, true}, {"Other", true, true}}) == 2);
    CHECK(NativeVrRowInventory({{"A", true, false}, {"S", false, true}}) == "A:ov S:sh ");
}

TEST(native_vr_screen_rows_map_live_inventory_and_model_keys) {
    // Живой инвентарь 20:46: VibrationOption:o ControllerConfOption:o InvertAxisOption:o SensitivitySlider:s
    CHECK(FindNativeVrRowSpec("VibrationOption") == 0);
    CHECK(FindNativeVrRowSpec("InvertAxisOption") == 1);
    CHECK(FindNativeVrRowSpec("SensitivitySlider") == 2);
    CHECK(FindNativeVrRowSpec("ControllerConfOption") == 3);
    CHECK(FindNativeVrRowSpec("DescriptionLabel") == -1);
    CHECK(kNativeVrRows[0].kind == NativeVrRowKind::Choice);   // Smooth Turning: OFF/ON
    CHECK(kNativeVrRows[1].kind == NativeVrRowKind::Choice);   // Roll Camera Spin: OFF/ON
    CHECK(kNativeVrRows[3].kind == NativeVrRowKind::Choice);   // ControllerConf стал углом снапа (список подменяется)
    CHECK(kNativeVrRows[2].kind == NativeVrRowKind::Slider);
    const VrMenu menu = VrMenu::Default();
    for (int i = 0; i < kNativeVrValueCount; ++i) {
        const auto& s = kNativeVrRows[i];
        const MenuItem* it = menu.Find(s.key);
        CHECK(it != nullptr);                                 // ключ существует в полной модели
        if (!it) continue;
        CHECK(it->def == s.def);                              // умолчание совпадает с моделью
        if (s.kind == NativeVrRowKind::Slider) CHECK(it->min == s.minV && it->max == s.maxV && it->step == s.step);
        if (s.kind == NativeVrRowKind::Choice) {
            CHECK(s.choiceCount >= 2 && s.choiceCount <= kNativeVrMaxChoices && s.listTag && *s.listTag);
            for (int c = 0; c < s.choiceCount; ++c) {
                CHECK(s.choiceValue[c] >= it->min && s.choiceValue[c] <= it->max);   // каждый пункт допустим для модели
                CHECK(s.choiceText[c] && *s.choiceText[c]);
                for (const wchar_t* w = s.choiceText[c]; *w; ++w) CHECK(*w < 0x80);
            }
            const double dflt = NativeVrFromChoiceIndex(s, NativeVrChoiceIndexOf(s, s.def));
            CHECK(dflt == s.def);                                                      // умолчание модели есть среди пунктов
        }
        for (const wchar_t* c = s.caption; *c; ++c) CHECK(*c < 0x80);   // английские подписи
        for (const wchar_t* c = s.hint; *c; ++c) CHECK(*c < 0x80);
    }
    CHECK(std::wstring(kNativeVrTitle) == L"VR Settings");
}

TEST(native_vr_screen_choice_rows_turning_roll_snap_angle) {
    const auto& turning = kNativeVrRows[0]; const auto& roll = kNativeVrRows[1]; const auto& angle = kNativeVrRows[3];
    // 07.12: Smooth Turning — OFF/ON на готовом списке VSync (Antialiasing занят строкой Category)
    CHECK(NativeVrFromChoiceIndex(turning, 0) == 0 && NativeVrFromChoiceIndex(turning, 1) == 1);
    CHECK(std::wstring(turning.choiceText[0]) == L"Snap" && std::wstring(turning.choiceText[1]) == L"Smooth");   // 07.12: «тип поворота стрелочками»
    CHECK(std::string(turning.listTag) == "VSync" && !turning.fillList);
    CHECK(std::string(kNativeVrCategorySpec.listTag) == "Antialiasing" && kNativeVrCategorySpec.fillList);   // Video-экран заполняет его заново
    CHECK(std::string(roll.listTag) == "VSync" && !roll.fillList);               // готовый статический OFF/ON
    CHECK(std::string(angle.listTag) == "ScreenResolution" && angle.fillList);   // тоже заполняется Video-экраном заново
    // Угол снапа: ровно запрошенные пользователем 30/45/60/90/180
    CHECK(angle.choiceCount == 5);
    const double want[5] = {30, 45, 60, 90, 180};
    for (int i = 0; i < 5; ++i) { CHECK(NativeVrFromChoiceIndex(angle, i) == want[i]); CHECK(NativeVrChoiceIndexOf(angle, want[i]) == i); }
    CHECK(std::wstring(angle.choiceText[4]) == L"180 deg");
    // зажим индекса и ближайший пункт для значений из params_live вне списка
    CHECK(NativeVrFromChoiceIndex(angle, -3) == 30 && NativeVrFromChoiceIndex(angle, 99) == 180);
    CHECK(NativeVrChoiceIndexOf(angle, 15) == 0 && NativeVrChoiceIndexOf(angle, 80) == 3 && NativeVrChoiceIndexOf(angle, 140) == 4);
    CHECK(NativeVrSnap(angle, 50) == 45 && NativeVrSnap(angle, std::nan("")) == 30);
    // зависимость строк: скорость только при Smooth, угол только при Snap; остальные всегда включены
    CHECK(NativeVrRowEnabled(2, 1) && !NativeVrRowEnabled(2, 0));
    CHECK(!NativeVrRowEnabled(3, 1) && NativeVrRowEnabled(3, 0));
    CHECK(NativeVrRowEnabled(0, 0) && NativeVrRowEnabled(0, 1) && NativeVrRowEnabled(1, 0) && NativeVrRowEnabled(1, 1));
}

TEST(native_vr_screen_value_mapping_toggle_and_slider) {
    CHECK(NativeVrFromToggleIndex(0) == 0 && NativeVrFromToggleIndex(1) == 1 && NativeVrFromToggleIndex(3) == 1);
    const auto& sp = kNativeVrRows[2];   // 30..360 шаг 30
    CHECK(NativeVrFromSlider(sp, 0, 0, 10) == 30);
    CHECK(NativeVrFromSlider(sp, 10, 0, 10) == 360);
    CHECK(NativeVrFromSlider(sp, 5, 0, 10) == 180 || NativeVrFromSlider(sp, 5, 0, 10) == 210);   // 195 -> снап
    CHECK(NativeVrFromSlider(sp, -4, 0, 10) == 30);       // вне диапазона — зажим
    CHECK(NativeVrFromSlider(sp, 1, 1, 1) == 120);         // вырожденный диапазон — умолчание
    for (double v : {30.0, 120.0, 240.0, 360.0})          // туда-обратно без дрейфа на любом штатном диапазоне
        CHECK(NativeVrFromSlider(sp, NativeVrToSlider(sp, v, 0.5, 2.0), 0.5, 2.0) == v);
}

TEST(native_vr_screen_live_values_from_params_text) {
    CHECK(NativeVrLiveValue("", kNativeVrRows[0]) == 0);        // нет строки — умолчание модели
    CHECK(NativeVrLiveValue("", kNativeVrRows[2]) == 120);
    const std::string live = "rollSpin = true\nturn.smooth = false\nturn.smoothSpeedDeg = 200\nturn.smooth = 1\n";
    CHECK(NativeVrLiveValue(live, kNativeVrRows[0]) == 1);      // последняя строка выигрывает
    CHECK(NativeVrLiveValue(live, kNativeVrRows[1]) == 1);
    CHECK(NativeVrLiveValue(live, kNativeVrRows[2]) == 210);    // снап к шагу 30
    CHECK(NativeVrLiveValue("turn.smoothX = 1\n", kNativeVrRows[0]) == 0);   // префикс другого ключа не считается
}

TEST(native_vr_screen_signal_roundtrip_and_rejects_garbage) {
    const double v[kNativeVrValueCount] = {1, 0, 240, 45, 1, 1, 1};
    const std::string sig = NativeVrSignal(v);
    CHECK(sig == "turn.smooth = 1\nrollSpin = 0\nturn.smoothSpeedDeg = 240\nturn.snapAngleDeg = 45\nroll.mode = 1\ninput.swapSticks = 1\nbody.mode = 1\n");
    std::vector<NativeVrSignalItem> items;
    CHECK(ParseNativeVrSignal(sig, items) && items.size() == 7 && items[2].value == 240 && items[3].value == 45);
    CHECK(items[4].key == "roll.mode" && items[4].value == 1 && items[5].key == "input.swapSticks" && items[6].key == "body.mode");
    CHECK(ParseNativeVrSignal("roll.mode = 2\n", items) && !ParseNativeVrSignal("roll.mode = 3\n", items) && !ParseNativeVrSignal("roll.mode = 1.5\n", items));
    CHECK(!ParseNativeVrSignal("body.mode = 2\n", items) && ParseNativeVrSignal("input.swapSticks = 1\n", items));
    CHECK(ParseNativeVrSignal("turn.smooth = 1\r\n", items) && items.size() == 1);
    CHECK(!ParseNativeVrSignal("", items));
    CHECK(!ParseNativeVrSignal("turn.smooth = 2\n", items));               // переключатель — только 0/1
    CHECK(!ParseNativeVrSignal("turn.smoothSpeedDeg = 999\n", items));     // вне диапазона
    CHECK(ParseNativeVrSignal("turn.snapAngleDeg = 180\n", items) && items[0].value == 180);
    CHECK(!ParseNativeVrSignal("turn.snapAngleDeg = 50\n", items));       // угол — только из списка 30/45/60/90/180
    CHECK(!ParseNativeVrSignal("turn.snapAngleDeg = 181\n", items));
    CHECK(!ParseNativeVrSignal("handik.calib = 1\n", items));              // чужой ключ (калибровки) — отказ
    CHECK(!ParseNativeVrSignal("turn.smooth = 1\nmusor\n", items) && items.empty());   // мусор — отказ целиком
    // игра применяет turn.* немедленно: строки сигнала понятны модели поворота
    trav::World world; trav::BoxWorld query{&world}; DriveCore core{&query};
    core.ApplyTurnProfile(std::string("turn.smooth = false\n") + sig);
    CHECK(core.turner.config().mode == turn::Mode::Smooth);
    CHECK(core.turner.config().smoothSpeedDeg == 240);
    CHECK(core.turner.config().snapAngleDeg == 45);
    core.ApplyTurnProfile("turn.snapAngleDeg = 180\n");
    CHECK(core.turner.config().snapAngleDeg == 180);          // 180° — предел модели
}

TEST(native_vr_screen_proto_setup_mirror_cancel_blocked) {
    NativeVrScreenProto p;
    CHECK(p.Step({true, false, false, {0, 0, 120}}) == NativeVrScreenProto::Act::Blocked);   // нет строк/нейтрализации
    CHECK(p.OwnsScene());
    CHECK(p.Step({true, false, false, {0, 0, 120}}) == NativeVrScreenProto::Act::None);
    CHECK(p.Step({false, false, false, {}}) == NativeVrScreenProto::Act::None);
    CHECK(p.Step({true, false, true, {0, 1, 120}}) == NativeVrScreenProto::Act::Setup);      // стартовые = модель
    CHECK(p.Step({true, false, true, {0, 1, 120}}) == NativeVrScreenProto::Act::None);
    CHECK(p.Step({true, false, true, {1, 1, 120}}) == NativeVrScreenProto::Act::Mirror);
    CHECK(p.Values()[0] == 1);
    CHECK(p.Step({true, false, true, {1, 1, 180}}) == NativeVrScreenProto::Act::Mirror);     // слайдер
    CHECK(p.Step({true, true, true, {1, 1, 180}}) == NativeVrScreenProto::Act::None);        // WillNotSave
    CHECK(p.Step({false, false, false, {}}) == NativeVrScreenProto::Act::Revert);            // отмена
    CHECK(p.Values()[0] == 0 && p.Values()[1] == 1 && p.Values()[2] == 120);                 // откат к открытию
    CHECK(!p.OwnsScene());
    CHECK(p.Step({true, false, true, {0, 1, 120}}) == NativeVrScreenProto::Act::Setup);
    CHECK(p.Step({true, false, true, {0, 0, 120}}) == NativeVrScreenProto::Act::Mirror);
    CHECK(p.Step({false, false, false, {}}) == NativeVrScreenProto::Act::Finished);          // Accept: остаётся
    CHECK(p.Values()[1] == 0);
}

TEST(native_vr_screen_neutralize_gate_and_stock_check) {
    CHECK(NativeVrNeutralizedEnough(kNativeVrNeutralizeAll));
    CHECK(NativeVrNeutralizedEnough(1 | 2 | 8));             // Reset-кнопку дополнительно гасит хост (X)
    CHECK(!NativeVrNeutralizedEnough(1 | 2 | 4));            // 21:38: без отвязки от datastore профиль портился
    CHECK(!NativeVrNeutralizedEnough(1 | 4 | 8));            // делегат ControllerConf пишет профиль сразу
    CHECK(!NativeVrNeutralizedEnough(2 | 4 | 8));            // OptionObjects -> SaveWidgetValues/Accept
    NativeVrStockSnapshot a{true, 1, 0, 0, 0.5}, b = a;
    CHECK(NativeVrStockUnchanged(a, b));
    b.invert = 1; CHECK(!NativeVrStockUnchanged(a, b));
    b = a; b.sensitivity = 0.6; CHECK(!NativeVrStockUnchanged(a, b));
    CHECK(!NativeVrStockUnchanged(NativeVrStockSnapshot{}, a));
}

TEST(native_vr_stock_reference_restore_decision_and_file_format) {
    const auto ref = NativeVrStockBuiltinReference();   // 21:38, первое открытие до нашей записи
    CHECK(ref.valid && ref.vibration == 1 && ref.invert == 0 && ref.conf == 0 && ref.sensitivity == 5.0);
    const NativeVrStockSnapshot spoiled{true, 0, 0, 1, 3.0};   // «стало V=0 I=1 C=0 S=3» из лога
    CHECK(NativeVrStockNeedsRestore(ref, spoiled));
    CHECK(!NativeVrStockNeedsRestore(ref, ref));               // совпадает — никаких записей/SaveProfileData
    CHECK(!NativeVrStockNeedsRestore(ref, NativeVrStockSnapshot{}));   // нечитаемый снимок — не трогаем
    NativeVrStockSnapshot back;
    CHECK(ParseNativeVrStockRef(NativeVrStockRefText(ref), back) && NativeVrStockUnchanged(ref, back));
    CHECK(ParseNativeVrStockRef("vibration = 1\r\ninvert = 0\r\nconf = 2\r\nsensitivity = 7.5\r\n", back) && back.conf == 2 && back.sensitivity == 7.5);
    CHECK(!ParseNativeVrStockRef("vibration = 1\ninvert = 0\n", back));          // неполный — отказ
    CHECK(!ParseNativeVrStockRef("vibration = x\ninvert = 0\nconf = 0\nsensitivity = 5\n", back));
    CHECK(!ParseNativeVrStockRef("vibration = 1\ninvert = 0\nconf = 0\nsensitivity = 5\nevil = 1\n", back));
}

TEST(native_vr_slider_set_point_aligned_to_stock_grid) {
    const auto& sp = kNativeVrRows[2];   // 30..360, шаг 30
    // лог 21:38: speed=120 на штатном слайдере с целым шагом — прежняя проверка ждала 3.45, слайдер дал 3.0
    const double p = NativeVrSliderSetPoint(sp, 120, 0, 10, 1);
    CHECK(p == std::floor(p));                              // точка на сетке слайдера — readback совпадёт
    CHECK(p >= 0 && p <= 10);
    CHECK(NativeVrSliderSetPoint(sp, 360, 0, 10, 1) == 10);
    CHECK(NativeVrSliderSetPoint(sp, 30, 0, 10, 1) == 0);
    CHECK(NativeVrSliderSetPoint(sp, 120, 0, 10, 0) == NativeVrToSlider(sp, 120, 0, 10));   // без шага — как есть
    // квантованная точка обратно даёт значение нашей сетки (Mirror запишет допустимое значение)
    const double v = NativeVrFromSlider(sp, p, 0, 10);
    CHECK(v >= 30 && v <= 360 && std::fmod(v - 30, 30) == 0);
}

TEST(native_vr_settings_turn_line_is_model_syntax) {
    CHECK(TurnSmoothLine(1) == "turn.smooth = 1\n");
    CHECK(TurnSmoothLine(0) == "turn.smooth = 0\n");
    trav::World world; trav::BoxWorld query{&world}; DriveCore core{&query};
    core.ApplyTurnProfile("turn.smooth = false\n");          // базовый профиль хоста мог уже задать ключ
    core.ApplyTurnProfile(std::string("turn.smooth = false\n") + TurnSmoothLine(1));   // наша строка последняя — выигрывает
    CHECK(core.turner.config().mode == turn::Mode::Smooth);
}

TEST(native_vr_settings_setup_mirror_then_accept_keeps_value) {
    NativeVrSettingsProto p;
    CHECK(p.Step({true, false, true, 1}) == NativeVrSettingsProto::Act::Setup);   // открытие, живое значение 1
    CHECK(p.OpenValue() == 1);
    CHECK(p.Step({true, false, true, 1}) == NativeVrSettingsProto::Act::None);
    CHECK(p.Step({true, false, true, 0}) == NativeVrSettingsProto::Act::Mirror); // выключили плавность
    CHECK(p.StagedValue() == 0);
    CHECK(p.Step({true, false, true, 0}) == NativeVrSettingsProto::Act::None);
    CHECK(p.Step({false, false, false, -1}) == NativeVrSettingsProto::Act::Finished);  // закрытие без MessageBox = Accept/чистый выход
    CHECK(p.OpenValue() == 1);                                                     // значение остаётся применённым
    CHECK(p.Step({false, false, false, -1}) == NativeVrSettingsProto::Act::None);  // одноразовое
}

TEST(native_vr_settings_cancel_after_willnotsave_reverts) {
    NativeVrSettingsProto p;
    CHECK(p.Step({true, false, true, 0}) == NativeVrSettingsProto::Act::Setup);
    CHECK(p.Step({true, false, true, 1}) == NativeVrSettingsProto::Act::Mirror);
    CHECK(p.Step({true, true, true, 1}) == NativeVrSettingsProto::Act::None);    // WillNotSave MessageBox виден
    CHECK(p.Step({false, false, false, -1}) == NativeVrSettingsProto::Act::Revert);   // сцена ушла после бокса = отмена
    CHECK(p.OpenValue() == 0);                                                    // откат к значению на открытии
}

TEST(native_vr_settings_new_change_after_stay_clears_cancel_flag) {
    NativeVrSettingsProto p;
    p.Step({true, false, true, 0});
    p.Step({true, false, true, 1});                 // изменение
    p.Step({true, true, true, 1});                 // бокс (B при изменённом состоянии)
    p.Step({true, false, true, 1});                // пользователь выбрал «остаться»
    CHECK(p.Step({true, false, true, 0}) == NativeVrSettingsProto::Act::Mirror);  // новое изменение
    CHECK(p.Step({false, false, false, -1}) == NativeVrSettingsProto::Act::Finished);  // закрытие по A — не отмена
    CHECK(p.StagedValue() == 0);
}

TEST(native_vr_settings_blocked_without_safe_row_once_per_open) {
    NativeVrSettingsProto p;
    CHECK(p.Step({true, false, false, -1}) == NativeVrSettingsProto::Act::Blocked);   // нет скрытой строки — пустой экран не показываем
    CHECK(p.Step({true, false, false, -1}) == NativeVrSettingsProto::Act::None);      // одноразово за открытие
    CHECK(p.Step({false, false, false, -1}) == NativeVrSettingsProto::Act::None);
    CHECK(p.Step({true, false, true, 1}) == NativeVrSettingsProto::Act::Setup);       // новый заход после повторного открытия
}

TEST(native_vr_settings_atomic_signal_readable_and_no_pending) {
    wchar_t temp[MAX_PATH]{}, unique[MAX_PATH]{};
    CHECK(GetTempPathW(MAX_PATH, temp) > 0); CHECK(GetTempFileNameW(temp, L"nva", 0, unique) != 0);
    CHECK(DeleteFileW(unique)); CHECK(CreateDirectoryW(unique, nullptr));
    const std::wstring target = std::wstring(unique) + L"\\nativevr.set";
    CHECK(mevr::WriteSignalFileAtomic(target, mevr::TurnSmoothLine(1)));
    std::ifstream f(target, std::ios::binary);
    const std::string text((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>()); f.close();
    CHECK(text == "turn.smooth = 1\n");                                               // валидный сигнал читается целиком
    CHECK(GetFileAttributesW((target + L".pending").c_str()) == INVALID_FILE_ATTRIBUTES);   // после успешного Move остатка нет
    std::error_code cleanup; std::filesystem::remove_all(std::filesystem::path(unique), cleanup); CHECK(!cleanup);
}

TEST(native_vr_settings_owns_scene_spans_setup_blocked_to_close) {
    NativeVrSettingsProto p;   // обычный заход: владение с Setup до закрытия (Finished)
    CHECK(!p.OwnsScene());
    CHECK(p.Step({true, false, true, 1}) == NativeVrSettingsProto::Act::Setup);
    CHECK(p.OwnsScene());
    CHECK(p.Step({true, false, true, 0}) == NativeVrSettingsProto::Act::Mirror);
    CHECK(p.OwnsScene());
    CHECK(p.Step({false, false, false, -1}) == NativeVrSettingsProto::Act::Finished);
    CHECK(!p.OwnsScene());               // сцена ушла — X снова идёт в игру
    NativeVrSettingsProto q;     // Blocked: сцена ещё открыта (закрывается легаси) — тоже владение
    CHECK(q.Step({true, false, false, -1}) == NativeVrSettingsProto::Act::Blocked);
    CHECK(q.OwnsScene());
    CHECK(q.Step({false, false, false, -1}) == NativeVrSettingsProto::Act::None);
    CHECK(!q.OwnsScene());
}

// 07.12 страницы-категории: каждый пункт ровно на одной странице, страница помещается в 4 физические строки
// (один пункт на список VSync, один на ScreenResolution, один слайдер), порядок фокуса = видимому.
TEST(native_vr_pages_fit_rows_and_cover_every_item) {
    int seen[kNativeVrValueCount] = {};
    for (int pg = 0; pg < kNativeVrPageCount; ++pg) {
        int perSlot[kNativeVrRowCount] = {};
        for (int k = 0; k < 3; ++k) {
            const int it = kNativeVrPages[pg].items[k];
            if (it < 0) continue;
            CHECK(it < kNativeVrValueCount); if (it >= kNativeVrValueCount) continue;
            ++seen[it];
            const int sl = NativeVrItemSlot(it);
            CHECK(sl >= 0 && sl != kNativeVrSlotCategory); if (sl < 0) continue;
            ++perSlot[sl];
            CHECK(NativeVrPageItem(pg, sl) == it);
        }
        for (int sl = 0; sl < kNativeVrRowCount; ++sl) CHECK(perSlot[sl] <= 1);
        CHECK(NativeVrPageItem(pg, kNativeVrSlotCategory) == -1);
        for (const wchar_t* c = kNativeVrPages[pg].name; *c; ++c) CHECK(*c < 0x80);
        CHECK(std::wstring(kNativeVrPages[pg].name) == kNativeVrCategorySpec.choiceText[pg]);   // список Category = страницы
    }
    for (int i = 0; i < kNativeVrValueCount; ++i) CHECK(seen[i] == 1);
    CHECK(kNativeVrCategorySpec.choiceCount == kNativeVrPageCount);
    CHECK(std::string(kNativeVrStockRows[kNativeVrSlotCategory]) == "InvertAxisOption");
    CHECK(std::string(kNativeVrStockRows[kNativeVrSlotSlider]) == "SensitivitySlider");
}
TEST(native_vr_pages_visible_order_and_navigation) {
    int o[kNativeVrRowCount];
    CHECK(NativeVrVisibleOrder(0, o) == 4);   // Comfort: Category, Smooth Turning, Snap Turn Angle, Speed
    CHECK(o[0] == kNativeVrSlotCategory && o[1] == kNativeVrSlotToggle && o[2] == kNativeVrSlotChoice && o[3] == kNativeVrSlotSlider);
    CHECK(NativeVrVisibleOrder(1, o) == 3);   // Movement: Category, Landing Roll, Roll Camera Spin (слайдер скрыт)
    CHECK(o[1] == kNativeVrSlotChoice && o[2] == kNativeVrSlotToggle);
    CHECK(NativeVrPageItem(1, kNativeVrSlotChoice) == 4 && NativeVrPageItem(2, kNativeVrSlotChoice) == 6 && NativeVrPageItem(2, kNativeVrSlotToggle) == 5);
    // вниз/вверх по кругу, скрытая строка — без соседей
    CHECK(NativeVrNavNeighbor(1, kNativeVrSlotCategory, true) == kNativeVrSlotChoice);
    CHECK(NativeVrNavNeighbor(1, kNativeVrSlotToggle, true) == kNativeVrSlotCategory);
    CHECK(NativeVrNavNeighbor(1, kNativeVrSlotCategory, false) == kNativeVrSlotToggle);
    CHECK(NativeVrNavNeighbor(1, kNativeVrSlotSlider, true) == -1);
    CHECK(NativeVrNavNeighbor(0, kNativeVrSlotChoice, true) == kNativeVrSlotSlider);
    CHECK(NativeVrClampPage(-1) == 0 && NativeVrClampPage(9) == kNativeVrPageCount - 1);
    // новые пункты всегда включены; лог содержит все ключи
    CHECK(NativeVrRowEnabled(4, 0) && NativeVrRowEnabled(5, 1) && NativeVrRowEnabled(6, 0));
    const double v[kNativeVrValueCount] = {0, 1, 120, 30, 2, 0, 1};
    const std::string t = NativeVrValuesText(v);
    CHECK(t.find("roll.mode=2") != std::string::npos && t.find("body.mode=1") != std::string::npos && t.find("turn.smooth=0") == 0);
}
TEST(native_vr_video_layout_covers_items_with_safe_unique_lists) {   // 07.12: VR Settings на сцене Video
    bool seen[mevr::kNativeVrValueCount] = {}; int sliders = 0;
    for (int k = 0; k < mevr::kNativeVrValueCount; ++k) { const int it = mevr::kNativeVrVideoOrder[k]; CHECK(it >= 0 && it < mevr::kNativeVrValueCount); CHECK(!seen[it]); seen[it] = true; }
    for (int i = 0; i < mevr::kNativeVrValueCount; ++i) {
        const auto& s = mevr::kNativeVrRows[i];
        if (s.kind == mevr::NativeVrRowKind::Slider) { ++sliders; CHECK(mevr::NativeVrVideoList(i) == nullptr); continue; }
        const char* t = mevr::NativeVrVideoList(i);
        CHECK(t != nullptr); if (!t) continue;
        CHECK(!mevr::NativeVrVideoListForbidden(t));
        for (int j = 0; j < i; ++j) { const char* u = mevr::NativeVrVideoList(j); CHECK(!u || std::string_view(u) != t); }
        for (int c = 0; c < s.choiceCount; ++c) CHECK(std::wstring_view(s.choiceText[c]).find(L'x') == std::wstring_view::npos);   // разбор «WxH» в Apply
    }
    CHECK(sliders <= 2);   // у сцены Video два слайдера
    CHECK(mevr::NativeVrVideoListForbidden("ScreenResolution") && mevr::NativeVrVideoListForbidden("Fullscreen"));
}
TEST(native_vr_user_defaults_are_valid_and_match_user_choice) {   // 08.12: Defaults — Snap 60°, кувырок Auto, всё тело, правша
    double v[kNativeVrValueCount]; for (int i = 0; i < kNativeVrValueCount; ++i) v[i] = kNativeVrUserDefaults[i];
    std::vector<NativeVrSignalItem> items;
    CHECK(ParseNativeVrSignal(NativeVrSignal(v), items) && (int)items.size() == kNativeVrValueCount);
    auto val = [&](const char* k) { for (const auto& it : items) if (it.key == k) return it.value; return -1.0; };
    CHECK(val("turn.smooth") == 0 && val("turn.snapAngleDeg") == 60 && val("roll.mode") == 1);
    CHECK(val("input.swapSticks") == 0 && val("body.mode") == 0);
}
