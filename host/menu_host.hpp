#pragma once
// Контроллер VR-меню на стороне хоста: тройное Y, указка контроллером (aim-луч), клик триггером, исполнение событий
// (params_live.txt для игровой стороны, флаг-файлы, настройки хоста) и «глушение» ввода игры, пока меню открыто.
#define NOMINMAX
#include <windows.h>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>
#include "../core/shm_protocol.hpp"
#include "../core/vr_menu.hpp"
#include "../core/native_vr_settings.hpp"
#include "menu_overlay.hpp"
#include "diagnostic_snapshot.hpp"

namespace mevr {
class MenuController {
    friend struct MenuControllerHandTestAccess;
public:
    VrMenu menu = VrMenu::Default();
    MenuPanel panel;
    std::vector<uint32_t> px;
    bool dirty = true, hostChanged = false;
    MenuHit hover;

    bool open() const { return menu.open; }
    // Каталог состояния (%LOCALAPPDATA%\MeVR) и восстановление значений: params_live.txt, флаг-файлы, menu_host.txt.
    void Init() {
        wchar_t p[MAX_PATH]; if (!GetEnvironmentVariableW(L"LOCALAPPDATA", p, MAX_PATH)) return;
        dir_ = std::wstring(p) + L"\\MeVR\\"; CreateDirectoryW(dir_.c_str(), nullptr);
        DeleteFileW((dir_ + L"vrmenu.open").c_str());   // устаревший запрос из прошлого прогона меню не открывает
        LoadKeyValues(dir_ + L"params_live.txt");
        LoadKeyValues(dir_ + L"menu_host.txt");
        for (MenuTab& t : menu.tabs) for (MenuItem& it : t.items)
            if (it.kind == MenuKind::Toggle && !it.file.empty()) it.value = GetFileAttributesW((dir_ + Utf8ToWide(it.file)).c_str()) != INVALID_FILE_ATTRIBUTES ? 1 : 0;
    }
    bool openFlag_ = !false;   // стартуем «открытым», чтобы первый Update стёр устаревший menu.open
    double HostValue(const char* key, double fallback) { const MenuItem* it = menu.Find(key); return it ? it->value : fallback; }
    // Вызывается на каждый кадр после чтения контроллеров. Y обрабатывается здесь целиком.
    void Update(ViewsPayload& v, bool nativeModal=false) {
        RefreshGiveTab();
        PollDiagnostics();
        {   // T-829798AE: запрос от игры — клик по «Настройки VR» в родной панели Main/Pause options.
            // Открываем settings-only копию (обычные VR-настройки без разработческих пунктов); тройное Y — полное меню.
            const ULONGLONG now = GetTickCount64();
            if (!dir_.empty() && now - reqChk_ >= 250) {
                reqChk_ = now;
                const std::wstring rq = dir_ + L"vrmenu.open";
                if (GetFileAttributesW(rq.c_str()) != INVALID_FILE_ATTRIBUTES) {
                    DeleteFileW(rq.c_str());
                    if (!menu.open) OpenSettingsOnly(v);
                }
                // Нативный VR-экран (TdUIScene_ControlsSettings, core/native_vr_settings.hpp): игра применила ключ
                // немедленно в память и просит каноническую модель сохранить его штатно. Хост — единственный
                // владелец записи params_live.txt: без этого шага первый же WriteParams (любое изменение в меню)
                // затёр бы выбор, а модель осталась бы устаревшей. Игра файл params_live.txt не пишет — только сигнал.
                // Сигнал валиден ТОЛЬКО как ровно «turn.smooth = 0|1» (хвост/мусор отклоняются): LoadHandProfile для
                // частичного текста не годится — он сбросил бы отсутствующие калибровки рук к умолчаниям. Применяем
                // один MenuItem и сохраняем канонично.
                const std::wstring vrSet = dir_ + L"nativevr.set";
                if (!menu.open && GetFileAttributesW(vrSet.c_str()) != INVALID_FILE_ATTRIBUTES) {
                    std::string text;
                    {   // закрыть поток ДО DeleteFileW: открытый ifstream-хэндл без FILE_SHARE_DELETE блокирует
                        // удаление (sharing violation) — сигнал применялся бы, но «не потреблялся» вечно
                        std::ifstream f(vrSet, std::ios::binary);
                        text.assign((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
                    }
                    DeleteFileW(vrSet.c_str());
                    // 26.11: экран на 4 штатных строках шлёт все значения (turn.smooth, rollSpin, turn.smoothSpeedDeg);
                    // ParseNativeVrSignal пропускает только ключи таблицы kNativeVrRows в их диапазонах, иначе — отказ целиком.
                    std::vector<mevr::NativeVrSignalItem> items;
                    if (mevr::ParseNativeVrSignal(text, items)) {
                        for (const auto& it : items) {
                            if (MenuItem* item = menu.Find(it.key)) item->value = it.value;
                            if (settingsOnly_) if (MenuItem* item = backup_.Find(it.key)) item->value = it.value;
                        }
                        WriteParams();   // каноническое сохранение: SerializeParams -> params_live.txt (атомарно)
                        hostChanged = true;
                    }
                }
                // Обезвреживание Reset: игра выставляет owns-флаг, пока прототип владеет сценой
                ownsX_ = GetFileAttributesW((dir_ + L"nativevr.owns").c_str()) != INVALID_FILE_ATTRIBUTES;
            }
        }
        if (menu.open != openFlag_) { openFlag_ = menu.open; if (openFlag_) std::ofstream(dir_ + L"menu.open", std::ios::binary | std::ios::trunc) << "1"; else DeleteFileW((dir_ + L"menu.open").c_str()); }   // игре: меню открыто — триггер не стреляет (game/weapon_probe.hpp)
        const bool y = (v.buttons & 8u) != 0;
        constexpr uint64_t kYWindowMs = 450;
        if (yPresses_ && v.host_time_ms - firstYMs_ >= kYWindowMs) {
            if (!menu.open) std::ofstream(dir_ + L"native_pause.toggle", std::ios::binary | std::ios::trunc) << "1";
            yPresses_ = 0;
        }
        if (y && !prevY_) {
            if (yPresses_ == 0) firstYMs_ = v.host_time_ms;
            if (++yPresses_ == 3) {
                if (!nativeModal) Toggle(v);
                yPresses_ = 0;
            }
        }
        prevY_ = y;
        {   // 27.11 (пользователь, видео 22:42): зажатие кнопки меню (левый контроллер, бит 2048) >= 0.8 с открывает/закрывает наше VR-меню; короткое нажатие остаётся системе/игре
            constexpr uint64_t kMenuHoldMs = 800;
            const bool mb = (v.buttons & 2048u) != 0;
            if (mb && !prevMenuBtn_) { menuHoldMs_ = v.host_time_ms; menuHoldFired_ = false; }
            if (mb && !menuHoldFired_ && v.host_time_ms - menuHoldMs_ >= kMenuHoldMs) { menuHoldFired_ = true; if (!nativeModal) Toggle(v); }
            prevMenuBtn_ = mb; v.buttons &= ~2048u;
        }
        { const bool x = (v.buttons & 4u) != 0; if (x && !prevX_ && !menu.open) std::ofstream(dir_ + L"pause.toggle", std::ios::binary | std::ios::trunc) << "1"; prevX_ = x; }   // X: пауза/задачи миссии (игра сама решает: открыть или закрыть); Use с X снят 07.12 (core/input_map.hpp)
        if(nativeModal)v.buttons&=~4u; // Native UI owns X while its panel is active.
        if (ownsX_) v.buttons &= ~4u;   // нативный VR-экран (nativevr.owns): X (Reset) не доходит до игры/vpad
        v.buttons &= ~8u;
        if (!menu.open) {
            if (returnGuard_ && !(v.buttons & 2u) && v.trigger[0] <= .5f && v.trigger[1] <= .5f)
                returnGuard_ = false;
            for (int h = 0; h < 2; ++h) prevTrig_[h] = v.trigger[h] > .5f;
            Mask(v);
            return;
        }
        float cx = -1, cy = -1; int hit = -1; MenuHit hv;
        for (int h = 1; h >= 0 && hit < 0; --h) {   // правая рука в приоритете
            if (!((v.aim_valid >> h) & 1u)) continue;
            float x, yy;
            if (RayToPanel(panel, v.hand[h].p, v.aim_dir[h], &x, &yy)) { hit = h; cx = x; cy = yy; hv = menu.HitTest(x, yy); }
        }
        if (hv.tab != hover.tab || hv.item != hover.item || hv.part != hover.part || (int)cx != (int)curX_ || (int)cy != (int)curY_) dirty = true;
        hover = hv;
        {   // стик: вверх/вниз — прокрутка списка; влево/вправо — значение пункта под указкой (повтор при удержании). Навигации фокусом нет: только наведение и курок
            const float sx = std::fabs(v.stick[0]) > std::fabs(v.stick[2]) ? v.stick[0] : v.stick[2];
            const float sy = std::fabs(v.stick[1]) > std::fabs(v.stick[3]) ? v.stick[1] : v.stick[3];
            if (std::fabs(sy) > 0.5f && std::fabs(sy) >= std::fabs(sx)) scrollAcc_ += (sy > 0 ? -1.f : 1.f) * 7.f / 72.f;   // ~7 строк/с (кадры хоста ~72 Гц)
            else scrollAcc_ = 0.f;
            if (std::fabs(scrollAcc_) >= 1.f) { if (menu.ScrollBy((int)scrollAcc_)) dirty = true; scrollAcc_ -= (float)(int)scrollAcc_; }
            const int dx = (std::fabs(sx) > 0.6f && std::fabs(sx) > std::fabs(sy)) ? (sx > 0 ? 1 : -1) : 0;
            bool fire = false;
            if (dx == 0) { repT_ = 0; held_ = false; rep2_ = false; }
            else if (!held_ || dx != lastDx_) { fire = true; held_ = true; rep2_ = false; repT_ = 0; }
            else if (++repT_ > (rep2_ ? 9 : 26)) { fire = true; rep2_ = true; repT_ = 0; }   // повтор через ~0.35 с, затем ~0.12 с
            if (fire) {
                lastDx_ = dx;
                if (hv.tab >= 0 && hv.item >= 0) { MenuHit h2 = hv; h2.part = dx < 0 ? 1 : 2; Apply(menu.Click(h2)); dirty = true; }
            }
            const bool b = (v.buttons & 2u) != 0;
            if (b && !prevB_) { Close(); dirty = true; }
            prevB_ = b;
        }
        if (!menu.open) { Mask(v); return; }
        {   // листание: хват + тяга указкой по панели
            for (int h = 0; h < 2; ++h) {
                const bool g = v.grip[h] > 0.6f;
                if (g && hit == h) {
                    if (dragH_ == h) { dragAcc_ += (cy - dragY_) / VrMenu::kRowH; if (std::fabs(dragAcc_) >= 1.f) { if (menu.ScrollBy(-(int)dragAcc_)) dirty = true; dragAcc_ -= (float)(int)dragAcc_; } }
                    dragH_ = h; dragY_ = cy;
                } else if (!g && dragH_ == h) { dragH_ = -1; dragAcc_ = 0; }
            }
        }
        curX_ = cx; curY_ = cy;
        for (int h = 0; h < 2; ++h) {
            const bool t = v.trigger[h] > 0.5f;
            if (t && !prevTrig_[h] && hit == h) Apply(menu.Click(hover));
            prevTrig_[h] = t;
        }
        Mask(v);
    }
    // Пока меню открыто, игра не должна видеть стики/кнопки/хваты (прыжок, хук, движение).
    void Mask(ViewsPayload& v) const {
        if (!menu.open && !returnGuard_) return;
        for (int i = 0; i < 4; ++i) v.stick[i] = 0;
        for (int h = 0; h < 2; ++h) v.trigger[h] = v.grip[h] = 0;
        v.buttons = 0; v.run_intensity = 0; v.flags |= 8u;
    }
    void Redraw() { if (dirty) { RenderMenuBitmap(menu, hover, curX_, curY_, &px); dirty = false; uploaded_ = false; } }
    bool NeedUpload() const { return !uploaded_; }
    void MarkUploaded() { uploaded_ = true; }
    float curX() const { return curX_; }
    float curY() const { return curY_; }

private:
    void DiagnosticStatus(const char* label,const std::string& hint,bool enabled) {
        for(auto& tab:menu.tabs) for(auto& item:tab.items) if(item.action=="save_diagnostics") {
            item.label=label; item.hint=hint; item.enabled=enabled;
        }
        dirty=true;
    }
    void RequestDiagnostics() {
        if(dir_.empty() || diagnostics_.Busy()) return;
        SYSTEMTIME time{}; GetLocalTime(&time); char name[80];
        std::snprintf(name,sizeof name,"run_%04u%02u%02u_%02u%02u%02u_%03u_%lu_%u",
                      time.wYear,time.wMonth,time.wDay,time.wHour,time.wMinute,time.wSecond,time.wMilliseconds,
                      static_cast<unsigned long>(GetCurrentProcessId()),++diagnosticSeq_);
        if(diagnostics_.Request(std::filesystem::path(dir_),name))
            DiagnosticStatus(u8"Сохранение диагностики...",u8"Можно продолжать игру",false);
        else DiagnosticStatus(u8"Не удалось сохранить диагностику",u8"Попробуйте ещё раз",true);
    }
    void PollDiagnostics() {
        DiagnosticResult result;
        if(!diagnostics_.Poll(&result)) return;
        if(result.saved) DiagnosticStatus(result.partial ? u8"Диагностика сохранена частично" : u8"Диагностика сохранена",
                std::string(u8"MeVR/diagnostics/")+result.directory.filename().u8string(),true);
        else DiagnosticStatus(u8"Не удалось сохранить диагностику",u8"Проверьте доступ к каталогу MeVR",true);
    }
    void Toggle(const ViewsPayload& v) {
        if (menu.open) { Close(); return; }
        menu.open = true;
        PlacePanel(v);
        dirty = true;
    }
    // Закрытие возвращает полную модель, если меню было открыто из родного пункта (settings-only копия)
    void Close() {
        menu.open = false;
        menu.focus = -2;
        if (settingsOnly_) {
            menu = std::move(backup_);
            settingsOnly_ = false;
            returnGuard_ = true;
        }
        dirty = true;
    }
    // T-829798AE: открытие из родного пункта «Настройки VR» — копия «только настройки». Каноническая
    // полная модель хранится в backup_: Write* и значения видят её, возврат не сбрасывает изменения.
    void OpenSettingsOnly(const ViewsPayload& v) {
        if (menu.open) return;
        backup_ = menu;
        menu = menu.SettingsOnlyCopy();
        settingsOnly_ = true;
        menu.open = true;
        PlacePanel(v);
        dirty = true;
    }
    void PlacePanel(const ViewsPayload& v) {   // панель перед лицом, на уровне глаз, поворот по курсу головы
        menu.focus = -2;
        const Vec3 f = Rotate(v.head.q, Vec3{0, 0, -1}); const float l = std::sqrt(f.x * f.x + f.z * f.z);
        const float fx = l > 1e-4f ? f.x / l : 0.f, fz = l > 1e-4f ? f.z / l : -1.f;
        panel.right = {-fz, 0, fx}; panel.up = {0, 1, 0}; panel.width = 1.1f;
        panel.c = {v.head.p.x + fx * 1.15f, v.head.p.y - 0.05f, v.head.p.z + fz * 1.15f};
        prevTrig_[0] = prevTrig_[1] = true;   // триггер, зажатый при открытии, кликом не считается
    }
    // Вкладка «Выдать»: кнопка на каждый класс оружия из weapons.list (его пишет игра, game/weapon_probe.hpp::PublishWeapons)
    void RefreshGiveTab() {
        if (settingsOnly_) return;   // settings-only: выдачу оружия не добавляем и копию не мутируем
        const ULONGLONG now = GetTickCount64(); if (dir_.empty() || now - giveChk_ < 1500) return; giveChk_ = now;
        std::ifstream f(dir_ + L"weapons.list", std::ios::binary); std::string text;
        if (f) text.assign((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
        if (giveTab_ >= 0 && text == giveText_) return;
        if (giveTab_ < 0) { MenuTab t; t.name = u8"Выдать"; menu.tabs.push_back(t); giveTab_ = (int)menu.tabs.size() - 1; }
        giveText_ = text; MenuTab& t = menu.tabs[giveTab_]; t.items.clear();
        std::istringstream in(text); std::string ln; int n = 0;
        while (std::getline(in, ln)) { while (!ln.empty() && (ln.back() == '\r' || ln.back() == ' ')) ln.pop_back(); if (ln.empty()) continue;
            t.items.push_back(VrMenu::Button(ln.c_str(), ("give:" + ln).c_str())); ++n; }
        if (!n) { MenuItem l; l.kind = MenuKind::Label; l.label = u8"Список оружия появится, когда игра загрузит уровень с оружием"; t.items.push_back(l); }
        dirty = true;
    }
    ULONGLONG giveChk_ = 0; int giveTab_ = -1; std::string giveText_;
    bool settingsOnly_ = false;   // меню открыто из родного пункта: работает settings-only копия, канон — backup_
    bool returnGuard_ = false;   // отпускание «Назад» или курка перед возвратом ввода родному меню
    VrMenu backup_;
    ULONGLONG reqChk_ = 0;
    bool ownsX_ = false;   // \MeVR\nativevr.owns: нативный VR-экран владеет сценой — X (Reset) не идёт в игру
    // Изменённые значения settings-only копии переносятся в каноническую (полную) модель по ключу:
    // Write* сериализуют канон, скрытые значения не теряются, возврат в полное меню ничего не сбрасывает.
    void SyncChangedToCanonical() {
        if (!settingsOnly_) return;
        for (const MenuTab& t : menu.tabs) for (const MenuItem& it : t.items) {
            if (it.kind != MenuKind::Stepper && it.kind != MenuKind::Toggle) continue;
            if (MenuItem* c = backup_.Find(it.key)) c->value = it.value;
        }
    }
    // Каноническая модель для записи настроек: в settings-only — полная, иначе текущая.
    const VrMenu& Canonical() const { return settingsOnly_ ? backup_ : menu; }
    void Apply(const MenuEvent& e) {
        if (e.kind == MenuEvent::None) return;
        dirty = true;
        if (e.kind == MenuEvent::Action) {
            if (settingsOnly_ && e.action != "resume") return;   // settings-only: только возврат; будущие кнопки по умолчанию запрещены
            if (e.action.rfind("give:", 0) == 0) { { const std::wstring gf = dir_ + L"weapon.give", gt = gf + L".pending"; { std::ofstream o(gt, std::ios::binary | std::ios::trunc); o << e.action.substr(5); if (!o) DeleteFileW(gt.c_str()); } if (!MoveFileExW(gt.c_str(), gf.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) DeleteFileW(gt.c_str()); } Close(); } else if (e.action == "save_diagnostics") RequestDiagnostics(); else if (e.action == "resume") Close(); else if (e.action == "tut_objectives") { std::ofstream(dir_ + L"tut.obj", std::ios::binary | std::ios::trunc) << "1"; Close(); } else if (e.action == "give_pistol") { std::ofstream(dir_ + L"weapon.give", std::ios::binary | std::ios::trunc) << "TdWeapon_Pistol_Colt1911"; Close(); } else if (e.action == "refit_weapon") { std::ofstream(dir_ + L"weapon.refit", std::ios::binary | std::ios::trunc) << "1"; Close(); } else if (e.action == "drop_weapon") { std::ofstream(dir_ + L"weapon.drop", std::ios::binary | std::ios::trunc) << "1"; Close(); } else if (e.action == "main_menu") { std::ofstream(dir_ + L"mainmenu.req", std::ios::binary | std::ios::trunc) << "1"; Close(); } else if (e.action == "quit") { std::ofstream(dir_ + L"quit.req", std::ios::binary | std::ios::trunc) << "1"; Close(); } return; }
        if (e.kind != MenuEvent::Changed) return;
        SyncChangedToCanonical();
        WriteParams(); WriteFlags(); WriteHostSettings(); hostChanged = true;
    }
    void WriteParams() {
        if (dir_.empty()) return;
        const std::string s = Canonical().SerializeParams(); const std::wstring f = dir_ + L"params_live.txt";
        if (s.empty()) { DeleteFileW(f.c_str()); return; }
        const std::wstring tmp=f+L".pending";
        {std::ofstream o(tmp,std::ios::binary|std::ios::trunc);o<<s;if(!o)return;}
        if(!MoveFileExW(tmp.c_str(),f.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH))DeleteFileW(tmp.c_str());
    }
    DiagnosticWorker diagnostics_;
    unsigned diagnosticSeq_=0;
    void WriteFlags() {
        for (const MenuTab& t : Canonical().tabs) for (const MenuItem& it : t.items) {
            if (it.kind != MenuKind::Toggle || it.file.empty()) continue;
            const std::wstring f = dir_ + Utf8ToWide(it.file);
            if (it.value > 0.5) { std::ofstream(f, std::ios::binary | std::ios::trunc) << "1"; } else DeleteFileW(f.c_str());
        }
    }
    void WriteHostSettings() {
        std::string s;
        for (const MenuTab& t : Canonical().tabs) for (const MenuItem& it : t.items) {
            if (it.key.compare(0, 5, "host.") != 0) continue;
            char b[96]; std::snprintf(b, sizeof b, "%s = %g\n", it.key.c_str(), it.value); s += b;
        }
        const std::wstring f=dir_+L"menu_host.txt", tmp=f+L".pending";
        { std::ofstream o(tmp,std::ios::binary|std::ios::trunc);o<<s;if(!o)return; }
        if(!MoveFileExW(tmp.c_str(),f.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH))DeleteFileW(tmp.c_str());
    }
    void LoadKeyValues(const std::wstring& path) {
        std::ifstream f(path, std::ios::binary); if (!f) return;
        const std::string text((std::istreambuf_iterator<char>(f)),std::istreambuf_iterator<char>());
        if(path.size()>=15 && path.substr(path.size()-15)==L"params_live.txt")menu.LoadHandProfile(text);
        std::istringstream values(text);
        std::string line;
        while (std::getline(values, line)) {
            const size_t eq = line.find('='); if (eq == std::string::npos) continue;
            auto trim = [](std::string s) { while (!s.empty() && (s.back() == ' ' || s.back() == '\r' || s.back() == '\t')) s.pop_back(); size_t i = 0; while (i < s.size() && (s[i] == ' ' || s[i] == '\t')) ++i; return s.substr(i); };
            const std::string k = trim(line.substr(0, eq)), val = trim(line.substr(eq + 1));
            MenuItem* it = menu.Find(k); if (!it) continue;
            if(!VrMenu::ApplyStoredValue(*it,val)) std::fprintf(stderr,"[menu] invalid stored value for %s; previous value kept\n",k.c_str());
        }
    }
    std::wstring dir_;
    float dragAcc_ = 0, dragY_ = 0; int dragH_ = -1, repT_ = 0, lastDx_ = 0, lastDy_ = 0; float scrollAcc_ = 0; bool held_ = false, rep2_ = false, prevA_ = false, prevB_ = false;
    uint64_t firstYMs_ = 0;
    int yPresses_ = 0; bool prevMenuBtn_ = false, menuHoldFired_ = false; uint64_t menuHoldMs_ = 0;
    bool prevY_ = false, prevX_ = false, prevTrig_[2] = {false, false}, uploaded_ = false;
    float curX_ = -1, curY_ = -1;
};
}  // namespace mevr
