#pragma once
// Зиплайн ME (EMC_ZipLine, D58): трос — ломаная точек (SplineLocations объёма TdZiplineVolume), мир Traversal (x,z горизонталь, y вверх, м).
// Тело висит под тросом на смещении HangOffset (нативно 90 uu), едет вдоль ломаной с ускорением ≥4 м/с² (MinZipAcceleration) от скорости ≥3 м/с (MinZipVelocity).
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>
#include <string>
#include <vector>
namespace mevr {
struct ZipPoint { double x = 0, y = 0, z = 0; };
struct ZipLine {
    std::vector<ZipPoint> p; std::vector<double> cum;   // cum[i] — длина до точки i
    void Set(const std::vector<ZipPoint>& pts) {
        p.clear(); cum.clear(); for (const auto& q : pts) { if (!std::isfinite(q.x + q.y + q.z)) continue; if (!p.empty() && std::hypot(q.x - p.back().x, std::hypot(q.y - p.back().y, q.z - p.back().z)) < 1e-4) continue; p.push_back(q); }
        cum.assign(p.size(), 0.0); for (size_t i = 1; i < p.size(); ++i) cum[i] = cum[i - 1] + std::hypot(p[i].x - p[i - 1].x, std::hypot(p[i].y - p[i - 1].y, p[i].z - p[i - 1].z));
        if (p.size() < 2 || cum.back() < 1.0) { p.clear(); cum.clear(); }
    }
    bool set() const { return p.size() >= 2; }
    double length() const { return set() ? cum.back() : 0.0; }
    // точка на тросе по длине дуги s
    ZipPoint At(double s) const {
        if (!set()) return {}; s = std::clamp(s, 0.0, cum.back()); size_t i = 1; while (i + 1 < p.size() && cum[i] < s) ++i;
        const double l = cum[i] - cum[i - 1], t = l > 1e-9 ? (s - cum[i - 1]) / l : 0.0;
        return {p[i - 1].x + (p[i].x - p[i - 1].x) * t, p[i - 1].y + (p[i].y - p[i - 1].y) * t, p[i - 1].z + (p[i].z - p[i - 1].z) * t};
    }
    // единичное направление движения на длине s
    ZipPoint Dir(double s) const {
        if (!set()) return {}; s = std::clamp(s, 0.0, cum.back()); size_t i = 1; while (i + 1 < p.size() && cum[i] < s) ++i;
        const double dx = p[i].x - p[i - 1].x, dy = p[i].y - p[i - 1].y, dz = p[i].z - p[i - 1].z, l = std::sqrt(dx * dx + dy * dy + dz * dz);
        return l > 1e-9 ? ZipPoint{dx / l, dy / l, dz / l} : ZipPoint{};
    }
    // высота троса над точкой (x,z); yGuess - примерная высота (выбор участка)
    double HeightAbove(double x, double yGuess, double z) const { double y = yGuess; for (int i = 0; i < 4; ++i) y = At(Nearest(x, y, z, nullptr)).y; return y; }
    // ближайшая к точке (x,y,z) точка троса: длина дуги и расстояние
    double Nearest(double x, double y, double z, double* dist) const {
        double bestS = 0, bestD = 1e30;
        for (size_t i = 1; i < p.size(); ++i) {
            const double ax = p[i - 1].x, ay = p[i - 1].y, az = p[i - 1].z, bx = p[i].x - ax, by = p[i].y - ay, bz = p[i].z - az, l2 = bx * bx + by * by + bz * bz;
            double t = l2 > 1e-12 ? ((x - ax) * bx + (y - ay) * by + (z - az) * bz) / l2 : 0.0; t = std::clamp(t, 0.0, 1.0);
            const double d = std::sqrt((x - ax - bx * t) * (x - ax - bx * t) + (y - ay - by * t) * (y - ay - by * t) + (z - az - bz * t) * (z - az - bz * t));
            if (d < bestD) { bestD = d; bestS = cum[i - 1] + std::sqrt(l2) * t; } }
        if (dist) *dist = bestD; return bestS;
    }
};
struct ZipParams { double visUp = 0.0 /* м: НА СКОЛЬКО ВИДИМЫЙ ТРОС ВЫШЕ линии SplineLocations. 17.11 Stormdrain_p: видимый трос стоит по нативному сплайну (GetLocationOnSpline = сырой сплайн), глобальный сдвиг +0.35 (калибровка 15.11 по Escape_p, где меш действительно выше) поднимал линию хвата над видимым тросом -> «снап к невидимому зиплайну над ним». По умолчанию 0 = нативный сплайн; смещения видимого меша индивидуальны per-level -> ZipVisUp() и params_live zip.visup.<карта> */, hang = 1.25, eyeBelow = 0.15 /* м: глаза под тросом при езде (26.11: 0.45 НАД тросом — «выше, чем надо», по кисти ≈0.4 под — «ниже»); hang остался для запасного случая */, grab = 1.40 /* 17.11 Stormdrain_p: [zip-отказ] кисть ядра 0.44 м от линии при прыжке v=4.2, нарисованная кисть ~0.7 м ниже сплайна; нарисованная кисть расходится с кистью ядра на ~0.3-0.6 м — допуск покрывает промах «визуально схватил» */, minSpeed = 3.0, accel = 4.0, maxSpeed = 12.0, landing = 5.0, endSpeed = 4.0, swayOm = 2.4, swayZeta = 0.35, swayGain = 0.35, swayMax = 0.02, latOm = 2.0, latAmp = 0.05, gripGrace = 0.35; };   // gripGrace, с: сколько трос держится без грипа, «липкая езда» — срыв посреди трассы только по явному отпусканию. Провалы грипа в ноль 0.2–0.45 с срывали с троса при 0.1; 0.3→0.5→0.35 по жалобе на «заносит» (0.5 — затяжной выбег после отпускания). 25.11: было 0.1 — шумовые провалы дольше 0.1 с сбрасывали едущего (Edge_p 523.875 «причина=грип потерян» за 3 м до посадки)
// Разрешение высоты видимого троса над сплайном для карты: params_live per-map (zip.visup.<карта>) > глобальный zip.visup > таблица калибровок > 0 (нативный сплайн = истина, как в самой игре). liveDef — NaN, если глобальной записи нет.
inline double ZipVisUp(const std::string& mapName, const std::map<std::string, double>& live, double liveDef) {
    const auto it = live.find(mapName); if (it != live.end()) return it->second;
    if (std::isfinite(liveDef)) return liveDef;
    static const std::map<std::string, double> cal = { {"Escape_p", 0.0} };   // 26.11 HMD (09:26 «этот зиплайн выше, чем надо», Edge_p на 0.0 «всё хорошо»): 0.35 снято, нативный сплайн. Было 15.11: игрок держал руку на видимом тросе в +0.38..+0.49 м над сырым сплайном (замер handWorldRaw на Escape_p)
    const auto c = cal.find(mapName); if (c != cal.end()) return c->second;
    return 0.0;
}
// Реестр скана тросов (T-ABA0C438, 24.11): ID объёма помнится ТОЛЬКО после успешной регистрации линии.
// Невалидная первая выборка (стриминг: страница не прочитана / нули / NaN -> Set() вырождает линию)
// НЕ запоминает объём — следующий скан повторит его; после успеха тот же ID больше не регистрируется (без дублей).
// Прецедент дефекта: трос 49.3 м Tutorial_p терялся навсегда, если первый скан приходился на стриминг.
struct ZipScanRegistry {
    std::vector<uint32_t> vols;
    bool Known(uint32_t id) const { for (uint32_t k : vols) if (k == id) return true; return false; }
    bool empty() const { return vols.empty(); }
    size_t size() const { return vols.size(); }
    void clear() { vols.clear(); }
    bool Register(uint32_t id, const ZipLine& line) {   // true — линия валидна и принята, ID запомнен
        if (Known(id) || !line.set()) return false;
        vols.push_back(id);
        return true;
    }
};
// Свидетель события хвата троса (T-ABA0C438/T-ED8D7B94, 25.11, только чтение): на фронте сырого грипа различает
// (а) трос не зарегистрирован (линий=0), (б) трос далеко/рука низко (числа ядра zipRej*), (в) жест не дошёл до выбора
// (трекинг, фильтр оружия, качели/балка, zip.off, кулдаун). СЕЛ печатается только по фактическому результату петли
// (o.zipEntered этого тика или уже едущий трос o.zipActive); «сел бы» ядерной причины 0 без выбора — это В, не СЕЛ.
// Длины зарегистрированных линий помогают узнать нужный трос.
enum class ZipGrabVerdict { Selected, NotRegistered, TooFarOrLow, GestureBlocked };
struct ZipGrabWitness {
    int hand = -1; const char* mapName = "";
    bool handOk = false, gripRaw = false, gripCore = false;   // сырой грип хоста / что увидело ядро (после фильтров оружия)
    bool zipEntered = false, ridingZip = false, otherHold = false, zipOff = false;   // фактический результат петли этого тика / состояние
    int rejHand = -1, rejWhy = 0;   // ядро: чья рука записана в zipRej* и её причина (1 далеко, 2 рука низко, 3 посадочная зона, 4 лицом против хода)
    double rejDist = 1e9, rejZs = 0, rejDy = 0;   // ядро: до троса, вдоль, рука над центром тела
    double grab = 0.60;
    const std::vector<ZipLine>* list = nullptr;
    ZipGrabVerdict verdict = ZipGrabVerdict::GestureBlocked; std::string detail;
    void Run() {
        const int lines = list ? (int)list->size() : 0;
        char b[520];
        std::snprintf(b, sizeof b, "[zip-схват] рука=%d карта='%s' линий=%d грип: сырой=%d ядро=%d handOk=%d состояние: трос=%d качели/балка=%d off=%d",
            hand, mapName, lines, gripRaw ? 1 : 0, gripCore ? 1 : 0, handOk ? 1 : 0, ridingZip ? 1 : 0, otherHold ? 1 : 0, zipOff ? 1 : 0);
        detail = b;
        std::string diag;
        for (int i = 0; i < std::min(lines, 14); ++i) {
            char line[48];
            std::snprintf(line, sizeof line, " #%d %.1fм", i, (*list)[i].length());
            diag += line;
        }
        std::string tail;
        if (zipEntered) { verdict = ZipGrabVerdict::Selected; tail = " вывод: СЕЛ (выбор петли этого тика)"; }
        else if (ridingZip) { verdict = ZipGrabVerdict::Selected; tail = " вывод: СЕЛ (уже на тросе)"; }
        else if (!handOk) { verdict = ZipGrabVerdict::GestureBlocked; tail = " вывод: В(жест не дошёл до выбора: нет трекинга руки)"; }
        else if (!gripCore) { verdict = ZipGrabVerdict::GestureBlocked; tail = " вывод: В(жест не дошёл до выбора: грип снят фильтром оружия/подбора до ядра)"; }
        else if (otherHold) { verdict = ZipGrabVerdict::GestureBlocked; tail = " вывод: В(жест не дошёл до выбора: занято качели/балка)"; }
        else if (zipOff) { verdict = ZipGrabVerdict::GestureBlocked; tail = " вывод: В(жест не дошёл до выбора: zip.off)"; }
        else if (lines == 0) { verdict = ZipGrabVerdict::NotRegistered; tail = " вывод: А(трос не зарегистрирован: линий=0, петле выбора нечего перебирать)"; }
        else if (rejHand == hand) {
            if (rejWhy >= 1 && rejWhy <= 4) {
                verdict = ZipGrabVerdict::TooFarOrLow;
                char x[400]; std::snprintf(x, sizeof x, " вывод: Б(трос далеко/рука низко: до троса %.2f (граница %.2f) над_центром=%.2f вдоль=%.1f причина=%d (1 далеко, 2 рука низко, 3 посадочная зона, 4 лицом против хода))",
                    rejDist, grab, rejDy, rejZs, rejWhy);
                tail = x;
            } else {   // причина 0 «сел бы» — но фактического выбора петли этого тика нет: СЕЛ не печатаем
                verdict = ZipGrabVerdict::GestureBlocked; tail = " вывод: В(условия выполнены (сел бы), но выбор петли не зафиксирован)";
            }
        } else {
            verdict = ZipGrabVerdict::GestureBlocked;
            tail = " вывод: В(жест не дошёл до выбора этой руки: петля не зафиксировала хват или числа записаны для руки " + std::to_string(rejHand) + ")";
        }
        detail += tail;
        if (!diag.empty()) detail += " диагностика: линии" + diag;
    }
};
// Гейт свидетеля по карте: зонд привязан к Tutorial_p/Stormdrain_p (жалобы обеих карточек), другие карты пробы не тратят.
inline bool ZipGrabTraceMap(const std::string& map) {
    return map == "Tutorial_p" || map == "Stormdrain_p";
}
// скорость вдоль троса после тика; true — доехали до посадочной полосы (конец троса минус landing)
inline bool ZipAdvance(const ZipLine& z, const ZipParams& pr, double dt, double* s, double* v) {
    if (!z.set() || !(dt > 0)) return false;
    *v = std::clamp(std::max(*v, pr.minSpeed) + pr.accel * dt, pr.minSpeed, pr.maxSpeed); *s += *v * dt;
    return *s >= z.length() - std::min(pr.landing, z.length() * 0.5);
}
}  // namespace mevr
