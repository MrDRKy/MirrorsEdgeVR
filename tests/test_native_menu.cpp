#include <string>
#include "harness.hpp"
#include "../core/native_menu.hpp"
using namespace mevr;
TEST(native_menu_background_tutorial_is_not_a_pause_scene) {
    CHECK(ClassifyNativeScene("TdUIScene_TutorialHUDMessage")==NativeScene::Background);
    CHECK(NativeCloseFunction(ClassifyNativeScene("TdUIScene_TutorialHUDMessage"))==nullptr);
    CHECK(ClassifyNativeScene("TdUIScene_Start")==NativeScene::Protected);
}
TEST(native_menu_uses_scene_owned_zero_argument_close_actions) {
    CHECK(std::string_view(NativeCloseFunction(ClassifyNativeScene("TdUIScene_AnyPause",true)))=="OnResumeGame");
    for(const char* cls:{"TdUIScene_ChallengeObjectives","TdUIScene_SplashHint"})CHECK(std::string_view(NativeCloseFunction(ClassifyNativeScene(cls)))=="OnCloseScene");
}
TEST(native_menu_unknown_top_dialog_blocks_closing_underlying_pause) {
    NativeMenuChoice c;c.See(1,NativeScene::Pause);c.See(2,ClassifyNativeScene("TdUIScene_MessageBox"));
    CHECK(c.scene==0&&c.blocked);c.See(3,NativeScene::Background);CHECK(c.scene==0&&c.blocked);
    c.See(4,NativeScene::Hint);CHECK(c.scene==4&&!c.blocked);
}
TEST(native_menu_live_game_objectives_uses_objectives_owner) {
    CHECK(ClassifyNativeScene("TdUIScene_GameObjectives")==NativeScene::Objectives);
}

TEST(native_menu_rig_latch_requires_fresh_source_and_expires_after_close) {
    NativeMenuRigLatch l;
    CHECK(l.Update(true, false, true, false, 100) == NativeMenuRigAction::Fallback);
    CHECK(l.Update(true, true, true, false, 110) == NativeMenuRigAction::Capture);
    CHECK(l.Update(true, false, true, false, 5000) == NativeMenuRigAction::Hold);
    CHECK(l.Update(false, false, true, false, 5010) == NativeMenuRigAction::Hold);
    CHECK(l.Update(false, false, true, false, 5511) == NativeMenuRigAction::Fallback);
    CHECK(l.Update(true, false, true, false, 5520) == NativeMenuRigAction::Fallback);
}
TEST(native_menu_rig_latch_cancels_on_release_or_script_and_uses_live_after_close) {
    NativeMenuRigLatch l;
    CHECK(l.Update(true, true, true, false, 100) == NativeMenuRigAction::Capture);
    CHECK(l.Update(true, false, false, false, 120) == NativeMenuRigAction::Fallback);
    CHECK(l.Update(true, false, true, false, 140) == NativeMenuRigAction::Fallback);
    CHECK(l.Update(true, true, true, false, 160) == NativeMenuRigAction::Capture);
    CHECK(l.Update(true, false, true, true, 180) == NativeMenuRigAction::Fallback);
    CHECK(l.Update(true, false, true, false, 200) == NativeMenuRigAction::Fallback);
    CHECK(l.Update(true, true, true, false, 220) == NativeMenuRigAction::Capture);
    CHECK(l.Update(false, true, true, false, 240) == NativeMenuRigAction::Live);
    CHECK(l.Update(false, false, true, false, 260) == NativeMenuRigAction::Fallback);
}
TEST(native_menu_rig_latch_bounds_close_and_resets_on_clock_rewind) {
    NativeMenuRigLatch l;
    CHECK(l.Update(true, true, true, false, 1000) == NativeMenuRigAction::Capture);
    CHECK(l.Update(false, false, true, false, 1010) == NativeMenuRigAction::Hold);
    CHECK(l.Update(false, false, true, false, 1510) == NativeMenuRigAction::Hold);
    CHECK(l.Update(false, false, true, false, 1511) == NativeMenuRigAction::Fallback);
    CHECK(l.Update(true, true, true, false, 1600) == NativeMenuRigAction::Capture);
    CHECK(l.Update(true, false, true, false, 1500) == NativeMenuRigAction::Fallback);
}

TEST(native_menu_pause_fov_script_does_not_block_rig_hold) {
    CHECK(!NativeMenuRigBlocked(true, false, true, true));    // пауза помечена «скриптом» — холд держится
    CHECK(NativeMenuRigBlocked(true, false, true, false));    // скрипт без меню — блок (реальная катсцена)
    CHECK(NativeMenuRigBlocked(true, true, false, true));     // главное меню (мировая плашка) — блок
    CHECK(!NativeMenuRigBlocked(true, false, false, true));   // пауза без скрипта — холд работает
    CHECK(NativeMenuRigBlocked(true, true, true, false));     // главное меню: блок и со скриптом
    CHECK(NativeMenuRigBlocked(false, false, false, true));   // выключатель MEVR_MENU_RIG_HOLD=0
}
TEST(native_menu_pause_fov_script_suppressed_only_shortly_after_close) {
    CHECK(NativeMenuFovScriptedSuppressed(true, 0));
    CHECK(NativeMenuFovScriptedSuppressed(true, 999));
    CHECK(!NativeMenuFovScriptedSuppressed(true, 1000));
    CHECK(!NativeMenuFovScriptedSuppressed(false, 0));
}
TEST(native_button_bar_restore_fires_on_scene_change_then_settles_with_delays) {
    // 08.12, P3 «красные подложки пропадают в шлеме»: игра ставит SetOpacity(0) кнопкам панели при подключённом vpad
    // (TdUIButtonBar.uc:53,61) в PostInitialize и в делегате смены контроллера — возвращаем сразу и с задержками.
    NativeButtonBarRestore r;
    CHECK(r.Step("TdUIScene_MainMenu ", 1000));     // новая сцена — сразу
    CHECK(!r.Step("TdUIScene_MainMenu ", 1050));    // без изменений стека не дёргаем SetOpacity каждый тик
    CHECK(r.Step("TdUIScene_MainMenu ", 1100));
    CHECK(!r.Step("TdUIScene_MainMenu ", 1250));
    CHECK(r.Step("TdUIScene_MainMenu ", 1300));
    CHECK(!r.Step("TdUIScene_MainMenu ", 1650));
    CHECK(r.Step("TdUIScene_MainMenu ", 1700));
    CHECK(!r.Step("TdUIScene_MainMenu ", 9000));    // четыре прохода сделаны — дальше тишина
    CHECK(r.Step("TdUIScene_MainMenu TdUIScene_VideoSettingsPC ", 9100));   // открылась вложенная сцена — заново
    CHECK(!r.Step("TdUIScene_MainMenu TdUIScene_VideoSettingsPC ", 9150));
}
TEST(native_button_bar_restore_restarts_when_scenes_close_and_ignores_clock_rewind) {
    NativeButtonBarRestore r;
    CHECK(r.Step("TdUIScene_SPPause ", 2000));      // открылась пауза — сразу
    CHECK(r.Step("", 2010));                        // сцены закрылись: пустой стек — тоже новая сигнатура
    CHECK(!r.Step("", 2005));                       // часы ушли назад: без пересчёта задержки и без underflow
    CHECK(!r.Step("", 2109));                       // смена стека в 2010: повтор только через 100 мс
    CHECK(r.Step("", 2110));
    CHECK(!r.Step("", 2150));
    CHECK(r.Step("", 2310));                        // третий проход: +300 мс от смены
}

TEST(native_menu_pause_overlay_captures_only_the_backbuffer_quad) {
    const auto capture = [](uint32_t owner, bool pauseQuad, bool bb, bool depth, bool full) {
        return MenuSceneOverlayCapture(true, false, true, owner, pauseQuad, bb, depth, true, 3840, 3840, true, full);
    };
    CHECK(capture(99, true, true, false, true));
    CHECK(!capture(99, false, true, false, true));
    CHECK(!capture(99, true, false, false, true));
    CHECK(!capture(99, true, true, true, true));
    CHECK(!capture(99, true, true, false, false));
    CHECK(!capture(0, true, true, false, true));
    CHECK(capture(1, false, false, true, true));
}
TEST(native_settings_scopes_pc_input_buttons_to_the_two_options_panels) {
    auto target = NativeSettingsFocusTarget;
    // T-829798AE: PC-only скрыты по одному (клавиатура/контролы), геймпад занят пунктом «Настройки VR»
    CHECK(target("TdUIScene_MainMenu", "OptionsPanel", "ControlsButton") == std::string_view("VideoButton"));
    CHECK(target("TdUIScene_PauseOptions", "ContentPanel", "ControlsSettingsButton") == std::string_view("VideoSettingsButton"));
    CHECK(!target("TdUIScene_MainMenu", "OptionsPanel", "GamepadButton"));
    CHECK(!target("TdUIScene_PauseOptions", "ContentPanel", "GamepadSettingsButton"));
    for (const char* keep : {"AudioButton", "VideoButton", "GameSettingsButton"})
        CHECK(!target("TdUIScene_MainMenu", "OptionsPanel", keep));
    for (const char* keep : {"AudioSettingsButton", "VideoSettingsButton", "GameSettingsButton"})
        CHECK(!target("TdUIScene_PauseOptions", "ContentPanel", keep));
    CHECK(!target("TdUIScene_MainMenu", "StoryPanel", "ControlsButton"));
    CHECK(!target("TdUIScene_SPPause", "ContentPanel", "ControlsSettingsButton"));
}

TEST(native_settings_role_gives_gamepad_to_vr_entry_and_hides_pc_input) {
    // T-829798AE: геймпад-кнопка обеих панелей становится пунктом «Настройки VR», остальные PC-only скрываются
    CHECK(NativeSettingsRole("TdUIScene_MainMenu", "GamepadButton") == NativeVrEntryRole::VrEntry);
    CHECK(NativeSettingsRole("TdUIScene_PauseOptions", "GamepadSettingsButton") == NativeVrEntryRole::VrEntry);
    CHECK(NativeSettingsRole("TdUIScene_MainMenu", "ControlsButton") == NativeVrEntryRole::Hide);
    CHECK(NativeSettingsRole("TdUIScene_PauseOptions", "ControlsSettingsButton") == NativeVrEntryRole::Hide);
    for (const char* keep : {"AudioButton", "VideoButton", "GameSettingsButton", "DownloadsButton"})
        CHECK(NativeSettingsRole("TdUIScene_MainMenu", keep) == NativeVrEntryRole::Keep);
    for (const char* keep : {"AudioSettingsButton", "VideoSettingsButton", "GameSettingsButton"})
        CHECK(NativeSettingsRole("TdUIScene_PauseOptions", keep) == NativeVrEntryRole::Keep);
    CHECK(NativeSettingsRole("TdUIScene_SPPause", "GamepadSettingsButton") == NativeVrEntryRole::Keep);
    CHECK(NativeSettingsRole("TdUIScene_MainMenu", "StoryButton") == NativeVrEntryRole::Keep);
}

TEST(native_vr_entry_scene_is_the_controls_settings_opened_by_both_gamepad_paths) {
    // UC: клик по перепрофилированной гейпад-кнопке («Gamepad Setup» -> VR Settings) ведёт в TdControlsSettings
    // (MainMenu.OnGamepadSettings / PauseOptions.OnOpenGamepadSettings; живой лог 19:01 — [vr-entry] click).
    // production rfSceneName() = ClassName сцены, класс называется ровно TdUIScene_ControlsSettings.
    // ControlsButton на ПК открывает TdKeyMappings (MainMenu.uc:679, не-консольная ветка) — триггером не должен:
    // если игрок кликнет неперепрофилированную Controls-кнопку, VR-путь не запустится.
    CHECK(IsNativeVrEntryScene("TdUIScene_ControlsSettings"));
    CHECK(!IsNativeVrEntryScene("TdControlsSettings"));           // имя архетипа — не classname
    CHECK(!IsNativeVrEntryScene("TdUIScene_ControlsSettingsPC")); // другой класс, не живой classname
    CHECK(!IsNativeVrEntryScene("TdUIScene_ControlsSettingsPS3"));
    CHECK(!IsNativeVrEntryScene("TdKeyMappings"));
    CHECK(!IsNativeVrEntryScene("TdUIScene_PauseOptions"));
    CHECK(!IsNativeVrEntryScene("TdUIScene_MainMenu"));
    CHECK(!IsNativeVrEntryScene("TdVideoSettingsPC"));
}

TEST(native_vr_entry_caption_single_source_and_visibility_ignores_binding) {
    // Единый источник подписи (spec 19:14: «на английском») и видимость не зависит от SetDataStoreBinding
    CHECK(std::wstring(kVrEntryCaption) == L"VR Settings");
    CHECK(NativeVrEntryVisible(false));   // лог 20:19: без подписи пункт пропал — пользователь не увидел VR
    CHECK(NativeVrEntryVisible(true));
}

TEST(native_vr_entry_caption_uses_real_ue3_binding_param_name) {
    // Лог feedback-20261126: «SetDataStoreBinding недоступен» на каждом входе — имя параметра было
    // "DataStoreMarkup"; в UE3/TdGame параметр MarkupText (UITdOptionButton.uc:37, TdUIWidgetList.uc:431).
    CHECK(std::string_view(kDataStoreBindingParam) == "MarkupText");
}

namespace {
// Дерево TdUIScene_MainMenu по живому probe 26.11 (порядок обхода: ScreenRegionPanel ... SafeRegionPanel,
// StoryPanel, ..., OptionsPanel -> GameSettingsButton ...). ScreenRegionPanel/SafeRegionPanel —
// UISafeRegionPanel (UIContainer, НЕ UIPanel; TdUIScene_MainMenu.uc:41-42).
struct FakeNode { std::string name; bool panel; std::vector<uint32_t> kids; };
std::vector<FakeNode> MainMenuTree() {
    return {
        {"TdUIScene_MainMenu", false, {1}},              // 0 сцена
        {"ScreenRegionPanel", false, {2, 3}},            // 1 UISafeRegionPanel
        {"OptionsPanelBGImage", false, {}},              // 2 UIImage
        {"SafeRegionPanel", false, {4, 6}},              // 3 UISafeRegionPanel
        {"StoryPanel", true, {5}},                       // 4 UIPanel
        {"TrainingButton", false, {}},                   // 5
        {"OptionsPanel", true, {7, 8, 9, 10, 11}},       // 6 UIPanel
        {"GameSettingsButton", false, {}}, {"VideoButton", false, {}}, {"ControlsButton", false, {}},
        {"AudioButton", false, {}}, {"GamepadButton", false, {}},
    };
}
NativeTreeAccess Access(const std::vector<FakeNode>& t, bool descendOnlyIntoPanels) {
    NativeTreeAccess a;
    a.children = [&t](uint32_t i) { return t[i].kids; };
    a.name = [&t](uint32_t i) { return t[i].name; };
    a.isPanel = [&t](uint32_t i) { return t[i].panel; };
    a.isScreenObject = [&t, descendOnlyIntoPanels](uint32_t i) { return descendOnlyIntoPanels ? t[i].panel : true; };
    return a;
}
}
TEST(native_settings_panel_found_through_safe_region_containers) {
    const auto tree = MainMenuTree();
    unsigned budget = 256;
    // Старое правило (спуск только в UIPanel) — воспроизводит «панель=НЕ НАЙДЕНА» из лога
    CHECK(FindNativePanelInTree(Access(tree, true), 0, "OptionsPanel", 4, budget) == 0);
    budget = 256;
    CHECK(FindNativePanelInTree(Access(tree, false), 0, "OptionsPanel", 4, budget) == 6);
    budget = 256;
    CHECK(FindNativePanelInTree(Access(tree, false), 0, "GamepadButton", 4, budget) == 0);  // не панель
    budget = 3;                                                                           // бюджет ограничивает обход
    CHECK(FindNativePanelInTree(Access(tree, false), 0, "OptionsPanel", 4, budget) == 0);
}

TEST(native_vr_entry_requires_the_source_options_panel_still_active) {
    // Контекст клика: среди активных сцен остаётся исходная Main/Pause options
    CHECK(NativeVrOptionsPanelActive({"TdUIScene_PauseOptions", "TdUIScene_ControlsSettings"}));
    CHECK(NativeVrOptionsPanelActive({"TdUIScene_Start", "TdUIScene_MainMenu", "TdUIScene_ControlsSettings"}));
    CHECK(NativeVrOptionsPanelActive({"TdUIScene_OptionMenu", "TdUIScene_ControlsSettings"})); // оборонительно: базовый класс настроечных сцен
    CHECK(!NativeVrOptionsPanelActive({"TdUIScene_ControlsSettings"}));
    CHECK(!NativeVrOptionsPanelActive({"TdUIScene_SPPause", "TdUIScene_ControlsSettings"}));
}

TEST(native_vr_entry_request_fires_once_per_scene_and_resets_on_close) {
    NativeVrEntryRequest r;
    CHECK(r.Step(true, 0x1234, 1000) == NativeVrEntryRequest::Act::Request);
    CHECK(r.Step(true, 0x1234, 1100) == NativeVrEntryRequest::Act::None);    // троттлинг: сцена ещё не закрылась
    CHECK(r.Step(true, 0x1234, 2600) == NativeVrEntryRequest::Act::Request); // >1 с: закрытие не удалось, повтор
    CHECK(r.Step(false, 0x1234, 3000) == NativeVrEntryRequest::Act::None);
    CHECK(r.Step(true, 0x1234, 3100) == NativeVrEntryRequest::Act::Request); // закрылась и открылась снова — новый клик
    CHECK(r.Step(true, 0x5678, 3200) == NativeVrEntryRequest::Act::Request); // другой объект сцены
}
