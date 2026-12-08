#pragma once
#include <string_view>
#include <string>
#include <vector>
#include <functional>
#include <cstdint>
namespace mevr {
enum class NativeMenuRigAction { Live, Capture, Hold, Fallback };
struct NativeMenuRigLatch {
    NativeMenuRigAction Update(bool menu, bool fresh, bool sourceActive, bool blocked, uint64_t now) {
        if (blocked || !sourceActive || (seenTime_ && now < lastNow_)) {
            captured_ = wasMenu_ = closing_ = false; seenTime_ = true; lastNow_ = now;
            return NativeMenuRigAction::Fallback;
        }
        seenTime_ = true; lastNow_ = now;
        if (menu) {
            wasMenu_ = true; closing_ = false;
            if (fresh) { captured_ = true; return NativeMenuRigAction::Capture; }
            return captured_ ? NativeMenuRigAction::Hold : NativeMenuRigAction::Fallback;
        }
        if (fresh) { captured_ = wasMenu_ = closing_ = false; return NativeMenuRigAction::Live; }
        if (wasMenu_) { closing_ = true; closeAt_ = now; wasMenu_ = false; }
        if (closing_ && captured_ && now - closeAt_ <= 500) return NativeMenuRigAction::Hold;
        captured_ = closing_ = false;
        return NativeMenuRigAction::Fallback;
    }
private:
    bool captured_ = false, wasMenu_ = false, closing_ = false, seenTime_ = false;
    uint64_t closeAt_ = 0, lastNow_ = 0;
};
struct NativeSettingsLayout {
    const char* panel;
    const char* video;
    const char* keyboard;
    const char* gamepad;
};
inline const NativeSettingsLayout* NativeSettingsForScene(std::string_view scene) {
    static constexpr NativeSettingsLayout main{"OptionsPanel", "VideoButton", "ControlsButton", "GamepadButton"};
    static constexpr NativeSettingsLayout pause{"ContentPanel", "VideoSettingsButton", "ControlsSettingsButton", "GamepadSettingsButton"};
    if (scene == "TdUIScene_MainMenu") return &main;
    if (scene == "TdUIScene_PauseOptions") return &pause;
    return nullptr;
}
inline const char* NativeSettingsFocusTarget(std::string_view scene, std::string_view panel, std::string_view widget) {
    const auto* layout = NativeSettingsForScene(scene);
    // T-829798AE: PC-only скрыты по одному — «клавиатура/контролы»; геймпад-кнопка занята пунктом «Настройки VR»
    // (NativeSettingsRole), поэтому не участвует в переносе фокуса.
    return layout && panel == layout->panel && widget == layout->keyboard ? layout->video : nullptr;
}
// T-829798AE: роль родной кнопки в панелях настроек. PC-only «клавиатура» скрывается (как раньше, по одной),
// геймпад-кнопка обеих панелей (на ПК не нужна: UpdateGamepadSettingVis прячет её) становится пунктом
// «Настройки VR» — видимой, включённой, со своей надписью. Остальные кнопки (звук/видео/игра) не трогаем.
enum class NativeVrEntryRole { Keep, Hide, VrEntry };
// Единый источник подписи VR-пункта в панелях (spec 19:14: «на английском»). Латиница — безопасна
// для SetDataStoreBinding без конвертации кодовых страниц.
inline constexpr wchar_t kVrEntryCaption[] = L"VR Settings";
// Видимость VR-пункта в панелях НЕ зависит от SetDataStoreBinding (предложение пользователя
// «одну не убирать, а у неё текст поменять», 20:19 00:34): без применившейся подписи кнопка остаётся
// видимой с прежним текстом «Gamepad Setup» — отсутствие VR-пункта (лог 20:19) хуже. Подпись ретраится, клик неизменен.
inline bool NativeVrEntryVisible(bool captionOk) { (void)captionOk; return true; }
// 26.11 (лог feedback-20261126: «SetDataStoreBinding недоступен» на каждом входе в Main, подпись осталась
// «Gamepad Setup»): параметр UE3 UIDataStoreSubscriber::SetDataStoreBinding называется MarkupText
// (research/me-uc/TdGame/UITdOptionButton.uc:37, TdUIWidgetList.uc:431). Прежнее имя "DataStoreMarkup"
// не находилось среди параметров функции => CallNamedWide возвращал false до вызова. Единый источник имени.
inline constexpr const char kDataStoreBindingParam[] = "MarkupText";
// Поиск панели по имени в дереве UIObject (аналог FindChild(Name, true)). 26.11: прежний обход спускался
// только в UIPanel, а корневые контейнеры сцен — UISafeRegionPanel (TdUIScene_MainMenu.uc:41-42,
// TdUIScene_Pause.uc:8-9), наследник UIContainer, НЕ UIPanel => OptionsPanel/ContentPanel не находились
// («панель=НЕ НАЙДЕНА», лог feedback-20261126). Спускаемся в любой UIScreenObject; бюджет — за каждый
// посещённый объект. Обобщённо по доступу к дереву, чтобы проверять без игры.
struct NativeTreeAccess {
    std::function<std::vector<uint32_t>(uint32_t)> children;
    std::function<std::string(uint32_t)> name;
    std::function<bool(uint32_t)> isPanel;          // IsA UIPanel
    std::function<bool(uint32_t)> isScreenObject;   // IsA UIScreenObject (контейнер, в который можно спускаться)
};
inline uint32_t FindNativePanelInTree(const NativeTreeAccess& t, uint32_t owner, std::string_view wanted,
                                      unsigned depth, unsigned& budget) {
    for (const uint32_t child : t.children(owner)) {
        if (!budget) return 0;
        --budget;
        if (t.isPanel(child) && t.name(child) == wanted) return child;
        if (depth && t.isScreenObject(child))
            if (const uint32_t found = FindNativePanelInTree(t, child, wanted, depth - 1, budget)) return found;
    }
    return 0;
}
inline NativeVrEntryRole NativeSettingsRole(std::string_view scene, std::string_view widget) {
    const auto* layout = NativeSettingsForScene(scene);
    if (!layout) return NativeVrEntryRole::Keep;
    if (widget == layout->keyboard) return NativeVrEntryRole::Hide;
    if (widget == layout->gamepad) return NativeVrEntryRole::VrEntry;
    return NativeVrEntryRole::Keep;
}
// Сцена, которую открывает геймпад-путь ОБЕИХ панелей (TdUIScene_MainMenu.OnGamepadSettings и
// TdUIScene_PauseOptions.OnOpenGamepadSettings -> TdControlsSettings) — реальный клик по «Настройки VR».
// rfSceneName() в production возвращает ClassName сцены, а класс из UC называется ровно
// TdUIScene_ControlsSettings (research/me-uc/TdGame/TdUIScene_ControlsSettings.uc) — сравниваем classname,
// а не архетип 'TdControlsSettings' и не варианты PC/PS3. Контекст: среди активных сцен должна остаться
// исходная панель Main/Pause options — иначе это не клик из неё.
inline bool IsNativeVrEntryScene(std::string_view classname) {
    return classname == "TdUIScene_ControlsSettings";
}
inline bool NativeVrOptionsPanelActive(const std::vector<std::string_view>& classnames) {
    for (const std::string_view n : classnames)
        if (n == "TdUIScene_MainMenu" || n == "TdUIScene_PauseOptions" || n == "TdUIScene_OptionMenu") return true;
    return false;
}
// Один клик = один запрос. Пока сцена TdControlsSettings не закрылась (закрытие делает игровая сторона),
// запрос повторяется не чаще раза в секунду; после закрытия сцены состояние сбрасывается — новое открытие
// этой же сцены считается новым кликом.
struct NativeVrEntryRequest {
    enum class Act { None, Request };
    uint32_t scene = 0;
    uint64_t requestedAt = 0;
    Act Step(bool sceneActive, uint32_t sceneId, uint64_t now) {
        if (!sceneActive) { scene = 0; return Act::None; }
        if (scene == sceneId && now - requestedAt < 1000) return Act::None;
        scene = sceneId; requestedAt = now;
        return Act::Request;
    }
};
enum class NativeScene { Background, Protected, Pause, Objectives, Hint, Unknown };
inline NativeScene ClassifyNativeScene(std::string_view name,bool pauseDerived=false) {
    if(pauseDerived||name=="TdUIScene_Pause")return NativeScene::Pause;
    if(name=="TdUIScene_ChallengeObjectives"||name=="TdUIScene_GameObjectives"||name=="TdUIScene_ObjectivesScene")return NativeScene::Objectives;
    if(name=="TdUIScene_SplashHint")return NativeScene::Hint;
    if(name.find("MainMenu")!=name.npos||name.find("Loading")!=name.npos||name.find("Start")!=name.npos)return NativeScene::Protected;
    if(name=="TdUIScene_TutorialHUDMessage"||name=="TdUIScene_LoadIndicator")return NativeScene::Background;
    return NativeScene::Unknown;
}
inline const char* NativeCloseFunction(NativeScene kind) {
    return kind==NativeScene::Pause?"OnResumeGame":kind==NativeScene::Objectives||kind==NativeScene::Hint?"OnCloseScene":nullptr;
}
// Политика холда рига при родном модальном меню (25.11, feedback hmd-093306): пауза ставит свой FOV
// (fx=1.000) и FOV-детектор помечает её «скриптом» ([gp] скрипт(fx)=1 в паузе); без исключения холд
// сбрасывается прямо в паузе и источник глаз мерцает между ригом и камерой игры. Активное модальное
// меню (пауза/цели) не блокируется scripted-признаком; главное меню (menuMap) и скрипт без меню — блок.
inline bool NativeMenuRigBlocked(bool enabled, bool menuMap, bool scripted, bool modalMenu) {
    return !enabled || menuMap || (scripted && !modalMenu);
}
// FOV-признак паузы держится ~1 с после закрытия; в этом окне он не считается катсценой — иначе сразу
// после закрытия паузы включается вид катсцены ([cine-view] ВХОД 174.672 → ВЫХОД 176.312, флипы [gp]).
// Настоящий детектор катсцен (cineanchor, g_cineNow) не подавляется.
inline bool NativeMenuFovScriptedSuppressed(bool fovScripted, uint64_t sinceMenuSeenMs) {
    return fovScripted && sinceMenuSeenMs < 1000;
}
// Красные подложки кнопок родных меню (08.12, P3: «в шлеме подложек нет, в sim-дампах есть»). TdUIButtonBar.uc:48-67:
// при подключённом к слоту 0 геймпаде игра ставит BackgroundImageComponent.SetOpacity(0) всем кнопкам панели (QUIT GAME /
// FRIENDS, DEFAULTS / SAVE SETTINGS / CANCEL), без геймпада — 1. Хост в шлеме всегда подключает vpad, в sim (me_ctl) хост
// без --vpad — потому и различие. Игра ставит 0 в PostInitialize панели и в делегате смены контроллера (TdUIScene.uc:165),
// поэтому подложки возвращаем сразу после смены стека активных сцен и с задержками (анимация открытия 0,25 с, поздние колбэки),
// а не каждый тик: SetOpacity без нужды не дёргаем.
struct NativeButtonBarRestore {
    std::string seen;
    uint64_t changedAt = 0;
    unsigned pass = 0;
    bool Step(const std::string& sceneSignature, uint64_t now) {
        if (sceneSignature != seen) { seen = sceneSignature; changedAt = now; pass = 0; }
        static const uint64_t kDelayMs[] = {0, 100, 300, 700};
        if (pass >= 4 || now < changedAt || now - changedAt < kDelayMs[pass]) return false;
        ++pass;
        return true;
    }
};
// Захват экранных накладок родного меню в текстуру мировой плашки (25.11, feedback hmd-093306).
// uiOwner==1 (карта главного меню): прежний путь Main — vsScene+blend, без требования backbuffer
// (измерено: класс DIP vs=1 bl=1 z=1 bb=0 — «красные полосы» — Main'у нужен).
// Модалка (пауза/цели, uiOwner= id): только точный класс подложки DPUP vs=1 bl=1 z=0 bb=1 полный
// viewport (mevr.log 47.390 Main: 1156 draws — захвачен; 117.281 пауза: 516 draws того же класса —
// падал в Dup на каждый глаз, бело-голубая подложка «вращалась с головой»). Исключения:
// bb=0 (postFX/рендер-в-текстуру: DPUP/DIPUP vs=1 bl=1 z=1 bb=0 и z=0 bb=0), z=1, vs=0 (UI-шейдер
// идёт через UiDup), не-полный viewport (иначе MenuOverlay молча уронит draw), геймплей (owner=0).
inline bool MenuSceneOverlayCapture(bool enabled, bool inDup, bool vsScene, uint32_t uiOwner, bool pauseQuad,
                                    bool backbuffer, bool depthEnabled, bool blend,
                                    uint32_t rtW, uint32_t sceneW, bool curValid, bool vpFull) {
    if (!enabled || inDup || !vsScene || !blend || !curValid || !sceneW || rtW != sceneW) return false;
    if (uiOwner == 1) return true;               // Main: прежнее поведение, bb=0/z=1 входят
    return uiOwner != 0 && pauseQuad && backbuffer && !depthEnabled && vpFull;
}
struct NativeMenuChoice {
    uint32_t scene=0;bool blocked=false;
    void See(uint32_t id,NativeScene kind){
        if(kind==NativeScene::Background)return;
        scene=NativeCloseFunction(kind)?id:0;blocked=!scene;
    }
};
}
