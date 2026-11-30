#include "harness.hpp"
#include "../core/zip_line.hpp"
using namespace mevr;
// Z3 (ночь 02-03.11): фиксирует ТЕКУЩИЕ параметры зиплайна, на которых тутор признан нормальным (hang 1.25 м), и геометрию тросов тутора из лога (Z0: другие тросы не наблюдались).
// Любая правка hang (Z4) должна оставить эти значения для тутора или осознанно менять тест.
// 17.11: grab 0.35→0.60 осознанно (Stormdrain_p, [zip-отказ] кисть 0.44 м от линии при допуске 0.35; разрыв нарисованная-кисть/кисть-ядра ~0.3-0.6 м) — туториал становится только щедрее, ухудшения нет.
// 17.11 (2): visUp 0.35→0.0 осознанно (Stormdrain_p: «снап к невидимому зиплайну над ним» — видимый трос стоит по нативному сплайну, глобальный +0.35 калиброван по Escape_p). Туториал до 15.11 был принят на visUp=0; смещения видимого меша теперь per-map (ZipVisUp).
TEST(zip_tutorial_params_pinned) {
    ZipParams p; CHECK(std::fabs(p.hang - 1.25) < 1e-9); CHECK(std::fabs(p.grab - 1.40) < 1e-9); CHECK(std::fabs(p.minSpeed - 3.0) < 1e-9); CHECK(std::fabs(p.visUp - 0.0) < 1e-9);
}
TEST(zip_tutorial_ropes_geometry) {
    ZipLine a; a.Set({{-27.58, 80.55, -114.21}, {-33.63, 61.64, -70.00}});   // трос 49.3 м (в логе - ломаная; здесь концы)
    ZipLine b; b.Set({{-53.28, 65.26, 90.66}, {-20.47, 50.05, 0.54}});       // трос 97.1 м
    CHECK(a.set() && b.set()); CHECK(a.length() > 45 && a.length() < 52); CHECK(b.length() > 90 && b.length() < 100);
    double d = 1; a.Nearest(-27.58, 80.55, -114.21, &d); CHECK(d < 1e-9);
    const ZipPoint m = b.At(b.length() * 0.5); double d2 = 1; b.Nearest(m.x, m.y, m.z, &d2); CHECK(d2 < 1e-6);
    // хват тутора (лог 88.25 с): рука y=79.20 в пределах допуска от троса 1 на его высоте - точка на тросе рядом с началом
    double dg = 1; a.Nearest(-27.6, 79.20, -113.7, &dg); CHECK(dg < 2.0);
}
// T-ABA0C438 (24.11): контракт регистрации ZipScan. Дефект: объём запоминался ДО валидации линии —
// невалидная первая выборка при стриминге теряла трос навсегда (в свежем логе Tutorial_p нет троса 49.3 м).
// Контракт: валидность линии до запоминания ID; повтор того же ID после битой выборки; без дублей после успеха.
TEST(zip_scan_registry_invalid_first_sample_retries_same_id) {
    ZipScanRegistry reg;
    ZipLine bad; bad.Set({{0, 0, 0}, {0, 0, 0}, {0, 0, 0}});   // обнуленная стримингом выборка: точки сливаются
    CHECK(!bad.set());
    CHECK(!reg.Register(0x0B, bad));   // битая выборка не регистрирует
    CHECK(!reg.Known(0x0B));           // и НЕ запоминает объём — иначе повтор скана его пропустит навсегда
    ZipLine a; a.Set({{-27.58, 80.55, -114.21}, {-33.63, 61.64, -70.00}});   // тот же ID, стриминг дошёл: трос 49.3 м
    CHECK(a.set());
    CHECK(reg.Register(0x0B, a));      // повтор регистрирует трос
    CHECK(reg.Known(0x0B));
    CHECK(reg.size() == 1);
}
TEST(zip_scan_registry_no_duplicate_after_success_and_nan_sample_rejected) {
    ZipScanRegistry reg;
    ZipLine nan; nan.Set({{NAN, 1, 2}, {3, 4, 5}});   // нечисловая выборка: Set отбрасывает NaN -> вырождена
    CHECK(!nan.set());
    CHECK(!reg.Register(0x0C, nan));
    ZipLine b; b.Set({{-53.28, 65.26, 90.66}, {-20.47, 50.05, 0.54}});   // трос 97.1 м
    CHECK(reg.Register(0x0C, b));
    CHECK(!reg.Register(0x0C, b));     // повторный скан того же ID — дубля нет
    CHECK(!reg.Register(0x0C, nan));   // и битая выборка не вытесняет зарегистрированную
    CHECK(reg.size() == 1);
}
TEST(zip_scan_registry_wiring_matches_zipscan_flow_both_tutorial_ropes) {
    // Обвязка как в ZipScan: Known -> Set -> Register -> push линии. Оба троса тутора выживают стриминг.
    ZipScanRegistry reg; std::vector<ZipLine> lines;
    const std::vector<std::vector<ZipPoint>> samplesA = {{{-27.58, 80.55, -114.21}, {-33.63, 61.64, -70.00}}};   // трос 49.3 м
    const std::vector<std::vector<ZipPoint>> samplesB = {{{0, 0, 0}, {0, 0, 0}}, {{-53.28, 65.26, 90.66}, {-20.47, 50.05, 0.54}}};   // 1-й скан - нули (стриминг), 2-й - валидные точки (97.1 м)
    auto scan = [&](uint32_t id, const std::vector<ZipPoint>& raw) {
        if (reg.Known(id)) return;
        ZipLine zl; zl.Set(raw);
        if (!reg.Register(id, zl)) return;   // валидность до запоминания
        lines.push_back(zl);
    };
    scan(0x0A, samplesA[0]);            // трос A: валиден с первого скана
    scan(0x0B, samplesB[0]);            // трос B: битая первая выборка
    CHECK(lines.size() == 1);           // зарегистрирован только A (было: и B как «known» без линии — потерян навсегда)
    CHECK(!reg.Known(0x0B));
    scan(0x0B, samplesB[1]);            // повтор: стриминг дошёл
    CHECK(lines.size() == 2);           // теперь оба троса
    CHECK(reg.Known(0x0B) && reg.Known(0x0A));
    scan(0x0A, samplesA[0]); scan(0x0B, samplesB[1]);   // последующие сканы без дублей
    CHECK(lines.size() == 2 && reg.size() == 2);
    CHECK(lines[0].length() > 45 && lines[0].length() < 52);    // пин-границы обоих тросов тутора
    CHECK(lines[1].length() > 90 && lines[1].length() < 100);
    reg.clear(); CHECK(reg.empty() && !reg.Known(0x0A));   // смена pawn чистит реестр (zpVols_.clear() сохранён)
}

// Свидетель события хвата (T-ABA0C438/T-ED8D7B94, 25.11, только чтение): на фронте сырого грипа различает
// (а) трос не зарегистрирован, (б) трос далеко/рука низко (числа ядра zipRej*), (в) жест не дошёл до выбора.
// СЕЛ — только по фактическому zipEntered (или уже едущему тросу); ближайшая линия — подписанная диагностика.
// Числа — из реального лога Tutorial_p 24.11: линия 97.1 м (зарегистрирована), 49.3 м (пин-тест, в живом прогоне нет),
// хват тутора (лог 88.25 с) рука=(-27.6,79.20,-113.7).
TEST(zip_grab_witness_no_registered_lines_reports_not_registered) {
    std::vector<ZipLine> none; ZipParams p;
    ZipGrabWitness w; w.hand = 1; w.mapName = "Tutorial_p"; w.handOk = true; w.gripRaw = true; w.gripCore = true;
    w.list = &none; w.grab = p.grab;
    w.Run();
    CHECK(w.verdict == ZipGrabVerdict::NotRegistered);
    CHECK(w.detail.find("линий=0") != std::string::npos);
    CHECK(w.detail.find("А(") != std::string::npos);
}
TEST(zip_grab_witness_hand_far_from_registered_cable_reports_too_far_with_core_numbers) {
    std::vector<ZipLine> lines; ZipLine a; a.Set({{-27.58, 80.55, -114.21}, {-33.63, 61.64, -70.00}}); lines.push_back(a); ZipParams p;
    ZipGrabWitness w; w.hand = 0; w.handOk = true; w.gripRaw = true; w.gripCore = true; w.rejHand = 0; w.rejWhy = 1;
    w.rejDist = 8.32; w.rejZs = 0.4; w.rejDy = 2.2;
    w.list = &lines; w.grab = p.grab;
    w.Run();
    CHECK(w.verdict == ZipGrabVerdict::TooFarOrLow);
    CHECK(w.detail.find("Б(") != std::string::npos);
    CHECK(w.detail.find("до троса 8.32") != std::string::npos);
    CHECK(w.detail.find("диагностика: линии #0 48.5м") != std::string::npos);   // подписанное диагностическое число (у 2-точечной линии 49.3 м концы дают 48.5)
}
TEST(zip_grab_witness_missing_tutorial_cable_distinguishable_by_count_and_diag) {
    // Живой прогон 24.11: зарегистрирована только линия 97.1 м, хват рядом с началом линии 49.3 м.
    // линий=1 в Tutorial_p + диагностическая ближайшая 97.1 отличают «нужный трос не зарегистрирован» от «далеко».
    std::vector<ZipLine> lines; ZipLine b; b.Set({{-53.28, 65.26, 90.66}, {-20.47, 50.05, 0.54}}); lines.push_back(b); ZipParams p;
    ZipGrabWitness w; w.hand = 0; w.handOk = true; w.gripRaw = true; w.gripCore = true; w.rejHand = 0; w.rejWhy = 1;
    w.rejDist = 12.2; w.rejZs = 30.0; w.rejDy = 1.5;
    w.list = &lines; w.grab = p.grab;
    w.Run();
    CHECK(w.verdict == ZipGrabVerdict::TooFarOrLow);
    CHECK(w.detail.find("линий=1") != std::string::npos);
    CHECK(w.detail.find("#0 97.1м") != std::string::npos);   // ближайшая зарегистрированная — не та линия 49.3 м
}
TEST(zip_grab_witness_hand_below_center_reports_low_reason) {
    std::vector<ZipLine> lines; ZipLine a; a.Set({{-27.58, 80.55, -114.21}, {-33.63, 61.64, -70.00}}); lines.push_back(a); ZipParams p;
    ZipGrabWitness w; w.hand = 0; w.handOk = true; w.gripRaw = true; w.gripCore = true; w.rejHand = 0; w.rejWhy = 2;
    w.rejDist = 0.4; w.rejZs = 1.0; w.rejDy = -0.80;   // рука 79.20 при центре 80.0: ниже центра+0.3
    w.list = &lines; w.grab = p.grab;
    w.Run();
    CHECK(w.verdict == ZipGrabVerdict::TooFarOrLow);
    CHECK(w.detail.find("рука низко") != std::string::npos);
    CHECK(w.detail.find("над_центром=-0.80") != std::string::npos);
}
TEST(zip_grab_witness_actual_loop_entry_is_the_only_selected) {
    std::vector<ZipLine> lines; ZipLine a; a.Set({{-27.58, 80.55, -114.21}, {-33.63, 61.64, -70.00}}); lines.push_back(a); ZipParams p;
    ZipGrabWitness w; w.hand = 0; w.handOk = true; w.gripRaw = true; w.gripCore = true; w.rejHand = 0; w.rejWhy = 0;   // «сел бы» без факта
    w.rejDist = 0.4; w.rejZs = 1.0; w.rejDy = 2.2;
    w.list = &lines; w.grab = p.grab;
    w.Run();
    CHECK(w.verdict != ZipGrabVerdict::Selected);   // ревью 25.11: СЕЛ без фактического o.zipEntered не печатается
    CHECK(w.detail.find("выбор петли не зафиксирован") != std::string::npos);
    ZipGrabWitness w2 = w; w2.zipEntered = true;    // фактический выбор петли этого тика
    w2.Run();
    CHECK(w2.verdict == ZipGrabVerdict::Selected);
    CHECK(w2.detail.find("СЕЛ") != std::string::npos);
}
TEST(zip_grab_witness_grip_filtered_before_core_reports_blocked) {
    std::vector<ZipLine> lines; ZipLine a; a.Set({{-27.58, 80.55, -114.21}, {-33.63, 61.64, -70.00}}); lines.push_back(a); ZipParams p;
    ZipGrabWitness w; w.handOk = true; w.gripRaw = true; w.gripCore = false;   // грип подальше фильтром оружия/подбора
    w.list = &lines; w.grab = p.grab;
    w.Run();
    CHECK(w.verdict == ZipGrabVerdict::GestureBlocked);
    CHECK(w.detail.find("В(") != std::string::npos);
    CHECK(w.detail.find("фильтр") != std::string::npos);
}
TEST(zip_grab_witness_no_hand_tracking_reports_blocked) {
    ZipGrabWitness w; w.handOk = false; w.gripRaw = true; w.gripCore = false;
    w.Run();
    CHECK(w.verdict == ZipGrabVerdict::GestureBlocked);
    CHECK(w.detail.find("трекинг") != std::string::npos);
}
TEST(zip_grab_witness_occupied_by_swing_balance_zipoff_reports_blocked) {
    std::vector<ZipLine> lines; ZipLine a; a.Set({{-27.58, 80.55, -114.21}, {-33.63, 61.64, -70.00}}); lines.push_back(a); ZipParams p;
    ZipGrabWitness w1; w1.handOk = true; w1.gripRaw = true; w1.gripCore = true; w1.otherHold = true; w1.list = &lines; w1.grab = p.grab;
    w1.Run();
    CHECK(w1.verdict == ZipGrabVerdict::GestureBlocked);
    CHECK(w1.detail.find("качели/балка") != std::string::npos);
    ZipGrabWitness w2 = w1; w2.otherHold = false; w2.zipOff = true;
    w2.Run();
    CHECK(w2.verdict == ZipGrabVerdict::GestureBlocked);
    CHECK(w2.detail.find("zip.off") != std::string::npos);
}
TEST(zip_grab_witness_loop_never_recorded_this_hand_reports_blocked) {
    // Линии есть, грип дошёл до ядра, но zipRej* не записан для этой руки (кулдаун/гонка): В, не Б и не СЕЛ.
    std::vector<ZipLine> lines; ZipLine a; a.Set({{-27.58, 80.55, -114.21}, {-33.63, 61.64, -70.00}}); lines.push_back(a); ZipParams p;
    ZipGrabWitness w; w.hand = 1; w.handOk = true; w.gripRaw = true; w.gripCore = true; w.list = &lines; w.grab = p.grab;
    w.Run();
    CHECK(w.verdict == ZipGrabVerdict::GestureBlocked);
    CHECK(w.detail.find("петля не зафиксировала") != std::string::npos);
}
TEST(zip_grab_witness_riding_zip_reports_selected) {
    ZipGrabWitness w; w.handOk = true; w.gripRaw = true; w.gripCore = true; w.ridingZip = true;
    w.Run();
    CHECK(w.verdict == ZipGrabVerdict::Selected);
    CHECK(w.detail.find("уже на тросе") != std::string::npos);
}
TEST(zip_grab_witness_numbers_of_other_hand_labeled_via_diag_only) {
    // Обе руки с грипом: zipRej* принадлежит ближайшей руке 0; у руки 1 своих чисел нет — только подписанная диагностика.
    std::vector<ZipLine> lines; ZipLine a; a.Set({{-27.58, 80.55, -114.21}, {-33.63, 61.64, -70.00}}); lines.push_back(a); ZipParams p;
    ZipGrabWitness w; w.hand = 1; w.handOk = true; w.gripRaw = true; w.gripCore = true; w.rejHand = 0; w.rejWhy = 1;
    w.rejDist = 0.5; w.rejZs = 1.0; w.rejDy = 2.0;
    w.list = &lines; w.grab = p.grab;
    w.Run();
    CHECK(w.verdict == ZipGrabVerdict::GestureBlocked);   // своих чисел нет — СЕЛ/Б не печатаем
    CHECK(w.detail.find("руки 0") != std::string::npos);
    CHECK(w.detail.find("диагностика") != std::string::npos);
}
TEST(zip_grab_witness_trace_map_gate_tutorial_and_stormdrain_only) {
    CHECK(ZipGrabTraceMap("Tutorial_p"));
    CHECK(ZipGrabTraceMap("Stormdrain_p"));
    CHECK(!ZipGrabTraceMap("Edge_p"));
    CHECK(!ZipGrabTraceMap(""));
}
