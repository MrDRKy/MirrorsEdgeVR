#define NOMINMAX
#include <filesystem>
#include "harness.hpp"
#include "../host/menu_host.hpp"
namespace mevr {
struct MenuControllerHandTestAccess {
    static void SetDirectory(MenuController& menu,const std::wstring& dir){menu.dir_=dir;}
    static void Load(MenuController& menu,const std::wstring& path){menu.LoadKeyValues(path);}
    static void Save(MenuController& menu){menu.WriteParams();}
    static void HoldX(MenuController& menu){menu.prevX_=true;}
    static void Apply(MenuController& menu,const MenuEvent& event){menu.Apply(event);}
    static void SetReqChk(MenuController& menu,ULONGLONG t){menu.reqChk_=t;}   // изоляция 250 мс-гейта опроса сигналов
};
}
TEST(host_test_hands_default_off_and_explicit_choice_persists) {
    using namespace mevr;
    wchar_t temp[MAX_PATH]{}, unique[MAX_PATH]{};
    CHECK(GetTempPathW(MAX_PATH,temp)>0); CHECK(GetTempFileNameW(temp,L"hdf",0,unique)!=0);
    CHECK(DeleteFileW(unique)); CHECK(CreateDirectoryW(unique,nullptr));
    const std::wstring dir=std::wstring(unique)+L"\\\\", path=dir+L"menu_host.txt";
    MenuController first; MenuControllerHandTestAccess::SetDirectory(first,dir);
    MenuControllerHandTestAccess::Load(first,path);
    CHECK_NEAR(first.HostValue("host.hands",0),0,1e-6);
    first.menu.Find("host.hands")->value=1;
    MenuControllerHandTestAccess::Apply(first,{MenuEvent::Changed});
    MenuController second; MenuControllerHandTestAccess::Load(second,path);
    CHECK_NEAR(second.HostValue("host.hands",0),1,1e-6);
    std::error_code cleanup; std::filesystem::remove_all(std::filesystem::path(unique),cleanup); CHECK(!cleanup);
}
TEST(hand_menu_actual_host_load_migrates_legacy_and_save_keeps_reset) {
    using namespace mevr;
    wchar_t temp[MAX_PATH]{},unique[MAX_PATH]{};CHECK(GetTempPathW(MAX_PATH,temp)>0);CHECK(GetTempFileNameW(temp,L"mha",0,unique)!=0);
    CHECK(DeleteFileW(unique));CHECK(CreateDirectoryW(unique,nullptr));const std::wstring dir=std::wstring(unique)+L"\\",path=dir+L"params_live.txt";
    {std::ofstream out(path,std::ios::binary);out<<"meshBack_cm=26\nhandOffF_cm=3\narmRoll_deg=30\nhandL.offF_cm=0\nhandR.scale_pct=125\n";}
    MenuController first;MenuControllerHandTestAccess::SetDirectory(first,dir);MenuControllerHandTestAccess::Load(first,path);
    CHECK_NEAR(first.menu.Find("hands.offF_cm")->value,0,1e-6);
    CHECK_NEAR(first.menu.Find("hands.scale_pct")->value,100,1e-6);CHECK_NEAR(first.menu.Find("hands.roll_deg")->value,30,1e-6);
    for(auto& tab:first.menu.tabs)for(auto& item:tab.items)if(item.key.rfind("hands.",0)==0)item.value=item.def;
    MenuControllerHandTestAccess::Save(first);
    MenuController second;MenuControllerHandTestAccess::Load(second,path);
    CHECK_NEAR(second.menu.Find("hands.roll_deg")->value,0,1e-6);
    CHECK_NEAR(second.menu.Find("hands.scale_pct")->value,100,1e-6);
    CHECK_NEAR(second.menu.Find("meshBack_cm")->value,26,1e-6);
    std::ifstream input(path,std::ios::binary);const std::string saved((std::istreambuf_iterator<char>(input)),std::istreambuf_iterator<char>());input.close();
    const auto game=ParseHandCalibration(saved);CHECK_NEAR(game.hand[0].value[5],0,1e-6);CHECK_NEAR(game.hand[1].value[0],0,1e-6);
    CHECK(GetFileAttributesW((path+L".pending").c_str())==INVALID_FILE_ATTRIBUTES);CHECK(DeleteFileW(path.c_str()));CHECK(RemoveDirectoryW(unique));
}
TEST(native_pause_y_distinguishes_single_from_triple_press) {
    using namespace mevr;
    wchar_t temp[MAX_PATH]{}, unique[MAX_PATH]{};
    CHECK(GetTempPathW(MAX_PATH,temp)>0); CHECK(GetTempFileNameW(temp,L"ymn",0,unique)!=0);
    CHECK(DeleteFileW(unique)); CHECK(CreateDirectoryW(unique,nullptr));
    const std::wstring dir=std::wstring(unique)+L"\\", request=dir+L"native_pause.toggle";
    MenuController host; MenuControllerHandTestAccess::SetDirectory(host,dir);
    auto frame = [&](uint64_t t, bool y, bool modal = false) {
        ViewsPayload v{}; v.host_time_ms=t; v.buttons=y?8u:0u; host.Update(v,modal);
        CHECK(!(v.buttons&8u));
    };
    frame(100,true); frame(140,false); frame(500,false);
    CHECK(!host.open());
    CHECK(GetFileAttributesW(request.c_str())==INVALID_FILE_ATTRIBUTES);
    frame(551,false);
    CHECK(DeleteFileW(request.c_str()));
    frame(1000,true); frame(1040,false); frame(1110,true); frame(1150,false); frame(1240,true);
    CHECK(host.open());
    frame(1500,false);
    CHECK(GetFileAttributesW(request.c_str())==INVALID_FILE_ATTRIBUTES);
    DeleteFileW((dir+L"menu.open").c_str());
    CHECK(RemoveDirectoryW(unique));
}
TEST(native_menu_x_is_consumed_during_panel_and_keeps_other_buttons) {
    using namespace mevr;MenuController menu;ViewsPayload v{};v.buttons=4u|1u;
    // Suppress a rising edge so this only tests ownership, without creating a request file.
    MenuControllerHandTestAccess::HoldX(menu);menu.Update(v,true);
    CHECK((v.buttons&4u)==0);CHECK((v.buttons&1u)!=0);
}
TEST(native_vr_settings_request_applies_values_and_consumes_back_until_release) {
    using namespace mevr;
    wchar_t temp[MAX_PATH]{}, unique[MAX_PATH]{};
    CHECK(GetTempPathW(MAX_PATH,temp)>0); CHECK(GetTempFileNameW(temp,L"vrs",0,unique)!=0);
    CHECK(DeleteFileW(unique)); CHECK(CreateDirectoryW(unique,nullptr));
    const std::wstring dir=std::wstring(unique)+L"\\", request=dir+L"vrmenu.open";
    MenuController host;
    MenuControllerHandTestAccess::SetDirectory(host,dir);
    host.menu.Find("host.cine_calib")->value=1;
    {std::ofstream signal(request); signal<<"1";}
    ViewsPayload v{};
    host.Update(v,true);
    CHECK(host.open());
    CHECK(GetFileAttributesW(request.c_str())==INVALID_FILE_ATTRIBUTES);
    auto* speed=host.menu.Find("turn.smoothSpeedDeg");
    CHECK(speed!=nullptr);
    if (speed) speed->value=150;
    MenuControllerHandTestAccess::Apply(host,{MenuEvent::Changed});
    MenuController reload;
    MenuControllerHandTestAccess::Load(reload,dir+L"params_live.txt");
    MenuControllerHandTestAccess::Load(reload,dir+L"menu_host.txt");
    CHECK_NEAR(reload.menu.Find("turn.smoothSpeedDeg")->value,150,1e-6);
    CHECK_NEAR(reload.menu.Find("host.cine_calib")->value,1,1e-6);
    v={}; v.buttons=2;
    host.Update(v,true);
    CHECK(!host.open()); CHECK((v.buttons&2u)==0);
    v={}; v.buttons=2;
    host.Update(v,true);
    CHECK((v.buttons&2u)==0);
    v={}; host.Update(v,true);
    v={}; v.buttons=2;
    host.Update(v,true);
    CHECK((v.buttons&2u)!=0);
    CHECK_NEAR(host.menu.Find("turn.smoothSpeedDeg")->value,150,1e-6);
    std::error_code cleanup;
    std::filesystem::remove_all(std::filesystem::path(unique),cleanup);
    CHECK(!cleanup);
}
TEST(native_vr_settings_signal_saves_turn_key_through_canonical_host_writer) {
    using namespace mevr;
    wchar_t temp[MAX_PATH]{}, unique[MAX_PATH]{};
    CHECK(GetTempPathW(MAX_PATH,temp)>0); CHECK(GetTempFileNameW(temp,L"nvs2",0,unique)!=0);
    CHECK(DeleteFileW(unique)); CHECK(CreateDirectoryW(unique,nullptr));
    const std::wstring dir=std::wstring(unique)+L"\\", signal=dir+L"nativevr.set", params=dir+L"params_live.txt";
    MenuController host; MenuControllerHandTestAccess::SetDirectory(host,dir);
    host.menu.Find("turn.smoothSpeedDeg")->value=150;   // живая настройка, не должна потеряться
    MenuControllerHandTestAccess::Apply(host,{MenuEvent::Changed});   // хост уже сохранял канонически
    {std::ofstream s(signal,std::ios::binary); s<<"turn.smooth = 1\n";}   // сигнал от нативного VR-экрана
    ViewsPayload v{};
    host.Update(v,false);   // меню закрыто, опрос сигнала в гейте reqChk_
    CHECK(GetFileAttributesW(signal.c_str())==INVALID_FILE_ATTRIBUTES);           // сигнал потреблён
    CHECK_NEAR(host.menu.Find("turn.smooth")->value,1,1e-6);                      // каноническая модель обновлена
    CHECK_NEAR(host.menu.Find("turn.smoothSpeedDeg")->value,150,1e-6);           // прочие ключи не тронуты
    MenuController reload; MenuControllerHandTestAccess::Load(reload,params);    // персистенция через единственного владельца
    CHECK_NEAR(reload.menu.Find("turn.smooth")->value,1,1e-6);
    CHECK_NEAR(reload.menu.Find("turn.smoothSpeedDeg")->value,150,1e-6);
    {   // повторный сигнал с откатом: файл записан и ЗАКРЫТ до Update; throttle изолирован через reqChk_
        {std::ofstream s(signal,std::ios::binary); s<<"turn.smooth = 0\n";}
        MenuControllerHandTestAccess::SetReqChk(host,0);
        host.Update(v,false);
        CHECK(GetFileAttributesW(signal.c_str())==INVALID_FILE_ATTRIBUTES);
        CHECK_NEAR(host.menu.Find("turn.smooth")->value,0,1e-6);
    }
    {   // посторонний/многострочный сигнал отклоняется целиком: ни turn.smooth, ни протекающего ключа
        {std::ofstream s(signal,std::ios::binary); s<<"turn.smooth = 1\nturn.snapAngleDeg = 50\n";}
        MenuControllerHandTestAccess::SetReqChk(host,0);
        host.Update(v,false);
        CHECK(GetFileAttributesW(signal.c_str())==INVALID_FILE_ATTRIBUTES);
        CHECK_NEAR(host.menu.Find("turn.smooth")->value,0,1e-6);
        auto* angle = host.menu.Find("turn.snapAngleDeg");
        CHECK(angle && angle->value != 50);   // 50 вне пунктов 30/45/60/90/180
    }
    {   // 26.11: экран на 4 штатных строках — полный сигнал из трёх ключей сохраняется канонически
        {std::ofstream s(signal,std::ios::binary); s<<"turn.smooth = 1\nrollSpin = 1\nturn.smoothSpeedDeg = 240\n";}
        MenuControllerHandTestAccess::SetReqChk(host,0);
        host.Update(v,false);
        CHECK(GetFileAttributesW(signal.c_str())==INVALID_FILE_ATTRIBUTES);
        CHECK_NEAR(host.menu.Find("turn.smooth")->value,1,1e-6);
        CHECK_NEAR(host.menu.Find("rollSpin")->value,1,1e-6);
        CHECK_NEAR(host.menu.Find("turn.smoothSpeedDeg")->value,240,1e-6);
        MenuController reload2; MenuControllerHandTestAccess::Load(reload2,params);
        CHECK_NEAR(reload2.menu.Find("rollSpin")->value,1,1e-6);
        CHECK_NEAR(reload2.menu.Find("turn.smoothSpeedDeg")->value,240,1e-6);
    }
    {   // 27.11: четвёртая строка (угол снапа, пункты 30/45/60/90/180) сохраняется тем же каноническим путём
        {std::ofstream s(signal,std::ios::binary); s<<"turn.smooth = 0\nrollSpin = 0\nturn.smoothSpeedDeg = 240\nturn.snapAngleDeg = 45\n";}
        MenuControllerHandTestAccess::SetReqChk(host,0);
        host.Update(v,false);
        CHECK(GetFileAttributesW(signal.c_str())==INVALID_FILE_ATTRIBUTES);
        CHECK_NEAR(host.menu.Find("turn.snapAngleDeg")->value,45,1e-6);
        MenuController reload3; MenuControllerHandTestAccess::Load(reload3,params);
        CHECK_NEAR(reload3.menu.Find("turn.snapAngleDeg")->value,45,1e-6);
    }
    std::error_code cleanup; std::filesystem::remove_all(std::filesystem::path(unique),cleanup); CHECK(!cleanup);
}
TEST(native_vr_scene_owns_flag_neutralizes_x_until_removed) {
    using namespace mevr;
    wchar_t temp[MAX_PATH]{}, unique[MAX_PATH]{};
    CHECK(GetTempPathW(MAX_PATH,temp)>0); CHECK(GetTempFileNameW(temp,L"now",0,unique)!=0);
    CHECK(DeleteFileW(unique)); CHECK(CreateDirectoryW(unique,nullptr));
    const std::wstring dir=std::wstring(unique)+L"\\", owns=dir+L"nativevr.owns";
    MenuController host; MenuControllerHandTestAccess::SetDirectory(host,dir);
    {std::ofstream o(owns,std::ios::binary); o<<"1";}   // игра выставляет owns-флаг на время прототипа
    ViewsPayload v{}; v.buttons=4u|1u;
    host.Update(v,false);
    CHECK((v.buttons&4u)==0); CHECK((v.buttons&1u)!=0);   // X (Reset) не доходит до игры, A проходит
    CHECK(DeleteFileW(owns.c_str()));                     // сцена закрылась: owns снят игрой
    MenuControllerHandTestAccess::SetReqChk(host,0);
    v={}; v.buttons=4u|1u;
    host.Update(v,false);
    CHECK((v.buttons&4u)!=0);                             // путь прежний: X проходит
    std::error_code cleanup; std::filesystem::remove_all(std::filesystem::path(unique),cleanup); CHECK(!cleanup);
}
TEST(debug_menu_page_navigation_does_not_rewrite_profile) {
    using namespace mevr;
    wchar_t temp[MAX_PATH]{},unique[MAX_PATH]{}; CHECK(GetTempPathW(MAX_PATH,temp)>0); CHECK(GetTempFileNameW(temp,L"mnu",0,unique)!=0);
    CHECK(DeleteFileW(unique)); CHECK(CreateDirectoryW(unique,nullptr)); const std::wstring dir=std::wstring(unique)+L"\\", path=dir+L"params_live.txt";
    {std::ofstream out(path,std::ios::binary);out<<"meshBack_cm=26\n";}
    MenuController host; MenuControllerHandTestAccess::SetDirectory(host,dir); host.menu.active=1; host.dirty=false;
    const auto rect=host.menu.PageDownRect(); const auto hit=host.menu.HitTest(rect.x+2,rect.y+2); const auto event=host.menu.Click(hit);
    CHECK(event.kind==MenuEvent::Scrolled); MenuControllerHandTestAccess::Apply(host,event);
    CHECK(host.dirty && !host.hostChanged && host.menu.Scroll()>0);
    std::ifstream in(path,std::ios::binary);const std::string saved((std::istreambuf_iterator<char>(in)),std::istreambuf_iterator<char>());in.close();
    CHECK(saved=="meshBack_cm=26\n"); CHECK(DeleteFileW(path.c_str())); CHECK(RemoveDirectoryW(unique));
}

// 27.11: зажатие кнопки меню (бит 2048) >= 0.8 с открывает VR-меню; короткое нажатие — нет; бит наружу не уходит.
TEST(menu_button_hold_opens_vr_menu_short_press_does_not) {
    using namespace mevr;
    wchar_t temp[MAX_PATH]{}, unique[MAX_PATH]{};
    CHECK(GetTempPathW(MAX_PATH,temp)>0); CHECK(GetTempFileNameW(temp,L"mhd",0,unique)!=0);
    CHECK(DeleteFileW(unique)); CHECK(CreateDirectoryW(unique,nullptr));
    const std::wstring dir=std::wstring(unique)+L"\\";
    MenuController host; MenuControllerHandTestAccess::SetDirectory(host,dir);
    auto frame=[&](uint64_t t,bool m){ ViewsPayload v{}; v.host_time_ms=t; v.buttons=m?2048u:0u; host.Update(v,false); CHECK(!(v.buttons&2048u)); };
    frame(100,true); frame(400,true); frame(500,false); CHECK(!host.open());
    frame(1000,true); frame(1500,true); CHECK(!host.open()); frame(1850,true); CHECK(host.open());
    frame(1900,false);
    DeleteFileW((dir+L"menu.open").c_str()); DeleteFileW((dir+L"native_pause.toggle").c_str()); RemoveDirectoryW(unique);
}
