#pragma once
// Контактное разбитие стекла рукой — «сфера удара вокруг origin» (22.11, третья итерация).
// История: точка-origin (проекция отрицательная — origin выше зоны удара) → плоскость ряда
// (шаг 512 > поиска соседа, поверхность смещена от плоскости через origin, пик скорости
// в 40–50 см перед стеклом). По данным диагностики замах реально направлен в панель и
// попадает в сферу 120 вокруг origin (тень сработала 89 раз на реальных ударах).
// Обычный удар требует входа в сферу. Для короткого удара вблизи панели кисть
// должна быть заметно ближе тела к панели. Один взмах даёт не более одного удара.
// Спека: docs/specs/ME_GLASS_CONTACT_BREAK_2026_11_21.md (обновление 22.11, вечер)
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <vector>

namespace mevr {

struct GlassBreakParams {
    double contactR = 120;   // см: 3D-дистанция кисть→origin = сфера удара панели
    double punch = 200;      // см/с: скорость кисти отн. тела (выше teleport — глитч)
    double txyMin = 120;     // см/с: горизонтальная проекция скорости «кисть→origin»
    double txyFrac = 0.5;  // и не меньше этой доли |vxy| (замах направлен В панель)
    double extFrac = 0.6;   // кисть ближе к origin, чем extFrac·(тело→origin) = «вытянута»
    double extNear = 60;    // см: поблажка ext у тела и дальность короткого удара при строгом ext
    double enteredWin = 0.25;// с: кисть была вне всех сфер не раньше этого = «вход извне»
    double ram = 350;       // см/с: скорость тела к панели = врезание
    double ramHold = 0.25; // с: память скорости тела для рама (тело тормозит о стену раньше кисти)
    double handStill = 120; // см/с: кисть «статична» отн. тела (условие рама)
    double walk = 150;      // см/с: тело быстрее = «в движении» (1 удар, не 2)
    double cooldown = 0.4; // с между ударными событиями панели (рам не гасится)
    double holdReset = 2.0; // с без контакта до сброса счётчика панели
    double teleport = 1500; // см/с: скачок кисти отн. тела больше — глитч трекинга, тик мимо
    double holdHits = 1;    // ударов рукой стоя до разбития (26.11: 1 — «пусть лучше ломается»; было 2)
};

struct GlassPaneIn { uint32_t id = 0; double p[3] = {}; };

// Контракт порядка (T-16F6A5F3, 24.11): контакт торса с зарегистрированной разбиваемой
// панелью решается ДО единственного шага ядра движения, штатное повреждение применяется
// там же, после чего коллизия объёма тела перепроверяется трассой. Вердикт описывает,
// что осталось, и запрещает самодельные правки: WallStands — нативная коллизия
// сохраняется, скорость не восстанавливаем произвольно, позицию не пишем, стену
// не игнорируем; PathOpen — панель открыта штатным уроном, тело идёт нативно.
enum class GlassTorsoVerdict : uint8_t { NotBlocked, PathOpen, WallStands };

struct GlassTorsoRecheck {
    bool blockedBefore = false;   // до шага ядра объём торса упёрся в панель
    bool blockedAfter = false;    // после штатного повреждения трасса объёма перекрыта
    bool paneGone = false;        // панель скрыта/уничтожена штатным уроном (свидетельство)
};

inline GlassTorsoVerdict GlassTorsoVerdictAfterDamage(const GlassTorsoRecheck& r) {
    if (!r.blockedBefore) return GlassTorsoVerdict::NotBlocked;
    // открытие подтверждено только панелью, скрытой штатным уроном, при свободной трассе;
    // свободная трасса при живой панели — открытие не подтверждено (нативное состояние
    // коллизии не разрешено) — консервативно WallStands: ничего не пишем и не игнорируем
    return r.paneGone && !r.blockedAfter ? GlassTorsoVerdict::PathOpen : GlassTorsoVerdict::WallStands;
}

// Синхронное освобождение коллизии в тот же тик (T-16F6A5F3, ревью 25.11): нативный факт
// native-glass-02 — урон принят, панель осталась первым блокером (post=1/та же, hidden=0),
// скрытие пришло только через 47 мс. Наличие SeqEvent_TakeDamage разрушением НЕ доказано:
// дамп цепочки в том прогоне относился к ДРУГОМУ актёру (3BEAED80, меш
// S_OfficeGlassWallPlane_Broken_01), цепочка тараненной 3BEA5A00 не читалась. Решение
// поэтому консервативно: урон принят; панель всё ещё первый блокер; на ней есть живое
// событие урона (необходимое условие, НЕ доказательство); панель ещё не скрыта; и главное —
// модель (меш) панели в этом сеансе доказана нативным разрушением (наш урон -> штатное
// скрытие ДО fallback-страховки; runtime-факт, не угаданный whitelist). Недоказанная модель
// => modelProven=false => освобождение выключено по умолчанию до нативного зонда.
// Скорость не восстанавливаем, позицию не пишем: коллизию выключает штатный вызов,
// движение делает единственный шаг ядра.
struct GlassReleaseCheck {
    bool damageAccepted = false;    // штатный TakeDamage прошёл
    bool stillFirstBlocker = false; // после урона трасса объёма упёрлась в ту же панель
    bool chainWired = false;        // живое SeqEvent_TakeDamage на панели (необходимо, НЕ доказательство)
    bool paneGone = false;          // панель уже скрыта/уничтожена уроном
    bool modelProven = false;       // модель доказана: нативным скрытием в этом сеансе или статически (native-learned-glass-01)
};

inline bool GlassReleaseConfirmedOnImpact(const GlassReleaseCheck& c) {
    return c.damageAccepted && c.stillFirstBlocker && c.chainWired && !c.paneGone && c.modelProven;
}

// Источник доказательства модели (этап 25.11, native-learned-glass-01): модель, изученная
// нативным скрытием в этом сеансе, — прежнее консервативное поведение, связи повторно не
// проверяются. Статически доказанная модель (точный меш из нативного прогона) — ТОЛЬКО при
// живых прямых связях SeqEvent_TakeDamage -> ToggleHidden и ActorFactory у самого актёра:
// тогда первая панель подтверждается без ожидания второго контакта. Неизвестная модель
// без нативного факта — освобождения нет (живых связей недостаточно).
inline bool GlassModelProvenForRelease(bool learned, bool staticModel, bool directChainLive) {
    return learned || (staticModel && directChainLive);
}

// Классификация битого осколка — тот же префикс, что у pending-страховки (fragmentOpened).
inline bool IsBrokenGlassFragmentMesh(const char* mesh) {
    return mesh && std::strncmp(mesh, "S_OfficeGlassWallPlane_Broken_", 30) == 0;
}

// Связанный живой осколок успешного удара (эпизод hmd-093306: 71.609 СВОБОДНА -> 71.625
// скорость 6.6->0 -> 71.640 fragmentOpened; 74.640->74.656; 110.937; 94.328; 106.328):
// штатная цепь скрыла панель и породила осколок S_*_Broken_*, осколок становился первым
// блокером уже ПОСЛЕ освобождения панели (может появиться следующим тиком), release=0,
// а очистка шла в BargeTick после core->step — скорость гасилась. Подтверждение связи:
// строгий меш семейства Broken_ доказанного стекла; наш свежий успешный удар (урон принят,
// модель панели доказана нативным скрытием в этом сеансе); осколок стоит на месте удара —
// плоскость контакта ПОДТВЕРЖДАЕТСЯ поточной трассой с footprint (стена одна плоскость,
// соседний несвязанный осколок только по offset не отличить); у самого осколка живая цепь
// урона. Освобождение — SetCollision ПЛЮС ОДИН штатный TakeDamage в тик освобождения
// (завершение эффекта ниже); повторный TakeDamage по осколку не шлётся, видимость и
// очистка — субъект штатной Kismet-цепи осколка.
struct GlassLinkedFragmentCheck {
    bool brokenGlassMesh = false;
    bool fromProvenHit = false;
    bool onHitPlane = false;
    bool ownChainWired = false;
};

inline bool GlassLinkedFragmentReleaseConfirmed(const GlassLinkedFragmentCheck& c) {
    return c.brokenGlassMesh && c.fromProvenHit && c.onHitPlane && c.ownChainWired;
}

// Завершение жизненного цикла строго связанного осколка (T-16F6A5F3, hmd-102924):
// собственная цепь SeqEvent_TakeDamage осколка (дамп 29.719, Broken_01: TdPlaySound,
// ToggleHidden ×2, ActorFactory, Destroy) закрывает эффект только по принятому штатному
// урону — три нативных факта сеанса: 57.938 рука -> 58.844 hiddenAfter=1; 57.531 ->
// 58.453; 80.406 торс -> 81.313, все fallback=0 (осколкам наша страховка скрытие не
// ставит). Значит в тик освобождения шлётся ОДИН штатный TakeDamage — иначе связанный
// остаток остаётся стоящей треснувшей панелью позади игрока, пока его случайно не заденет
// рука. Уже завершённый (наш урон в этом сеансе) и уже скрытый нативом осколок урона не
// получают; чужой (связь не подтверждена) — тем более.
inline bool GlassLinkedFragmentFinishDamage(const GlassLinkedFragmentCheck& c,
                                            bool alreadyFinished, bool alreadyHidden) {
    return GlassLinkedFragmentReleaseConfirmed(c) && !alreadyFinished && !alreadyHidden;
}

// Ограниченный повтор пробы связанного осколка при позднем нативном скрытии панели
// (T-16F6A5F3, hmd-191424): урон 173.328 принят, скрытие пришло к самому 900-мс пределу,
// 174.250 result blocker=00000000 fragmentOpened=0 — проба осколка не нашла цель, остаток
// остался стоять с коллизией. Повтор разрешён только при всех положительных фактах ТОЙ ЖЕ
// записи pending: наш принятый урон, запись жива, панель скрыта штатной цепью (положительный
// факт), модель доказана, на панели живое SeqEvent_TakeDamage (живой Kismet), запись о ЦЕЛОЙ
// панели (осколки идут своим путём), ничего не открыто, лимит промахов не исчерпан. Повтор
// НЕ скрывает панель и НЕ меняет силу: только повторный поиск осколка той же пробой на той
// же плоскости контакта; завершение — прежний путь (доказанная связь + живая цепь осколка).
// Панели без нативного скрытия (класс 46A02D00: цепь урона ведёт только в ActorFactory)
// не затрагиваются вовсе — hiddenNatively=false запрещает повтор.
struct GlassLateFinishReprobe {
    bool damageAccepted = false;   // урон принят в тик удара (запись pending существует)
    bool alive = false;
    bool hiddenNatively = false;   // панель скрыта штатной цепью
    bool modelProven = false;      // модель/актёр доказаны (поле записи pending)
    bool chainWired = false;       // живое SeqEvent_TakeDamage на панели
    bool entryIsFragment = false;  // запись сама об осколке — тот путь не меняем
    bool opened = false, fragmentOpened = false;
    int missStreak = 0;            // проб подряд без найденного блокера
};
inline bool GlassFragmentReprobeOnLateHide(const GlassLateFinishReprobe& s, int maxMiss = 4) {
    return s.damageAccepted && s.alive && s.hiddenNatively && s.modelProven && s.chainWired &&
           !s.entryIsFragment && !s.opened && !s.fragmentOpened && s.missStreak < maxMiss;
}

// Свежесть связи осколка с записью pending (ревью T-16F6A5F3): обычное окно 500 мс; для той
// же записи, вошедшей в ограниченный поздний повтор (probeMiss>0, sourceProven, доказанное
// нативное скрытие, живая цепь панели — фиксируются в записи при выдаче повтора), окно
// продлено до предела повтора 900+4×25 мс с запасом тика пробы (1100 мс). НЕ глобальное
// окно: без квалификации записи действует прежние 500 мс. Геометрическая проверка
// first blocker/plane в LinkedFragmentConfirmed не меняется.
inline bool GlassFragmentLinkAgeOk(int ageMs, bool boundedLateRetry) {
    return boundedLateRetry ? ageMs <= 1100 : ageMs <= 500;
}

struct GlassSurface {
    uint32_t id = 0;
    double center[3] = {}, half[3] = {};
};

struct GlassSurfaceHit {
    uint32_t pane = 0;
    int axis = -1;
    double sign = 0, fraction = 1, point[3] = {};
    double inward[3] = {};
};

inline GlassSurfaceHit GlassWallTraceContact(uint32_t pane, const double point[3],
                                             const double outward[3], const double speed[3],
                                             double minToward) {
    GlassSurfaceHit hit;
    if (!pane || std::abs(outward[2]) >= 0.9) return hit;
    const double toward = -(outward[0] * speed[0] + outward[1] * speed[1] + outward[2] * speed[2]);
    if (!(toward >= minToward)) return hit;
    hit.pane = pane;
    for (int k = 0; k < 3; ++k) {
        hit.point[k] = point[k];
        hit.inward[k] = -outward[k];
    }
    return hit;
}

// Узкий fallback торса (T-16F6A5F3, вечер 25.11): узкий chest sweep/trace цели не нашёл,
// но трасса объёма тела упёрлась первым блокером в ЗАРЕГИСТРИРОВАННОЕ живое стекло.
// Контакт подтверждается только фактом блокера + боковой нормалью + скоростью внутрь
// (та же GlassWallTraceContact): рама/косяк раньше стекла (незарегистрированный блокер),
// пол/потолок (вертикальная нормаль) и движение вдоль (нет составляющей внутрь) событие
// НЕ дают; область разрушения не расширяется — цель только сам первый блокер.
inline GlassSurfaceHit GlassTorsoBlockerFallback(uint32_t blocker, bool registeredLiveGlass,
                                                 const double point[3], const double outward[3],
                                                 const double speed[3], double minToward) {
    if (!blocker || !registeredLiveGlass) return {};
    return GlassWallTraceContact(blocker, point, outward, speed, minToward);
}

// Незарегистрированная стеклоподобная панель на пути трассы объёма тела (25.11, hmd-201949
// 80.219: панель 455ADC00 меша S_OfficeGlassWallPlane_01 жива, видима, стоит перед игроком,
// но списка целей не содержит — список это снимок радиуса 900 на момент пересканирования,
// панель может выпасть между пересканированиями; в 57.906 она ещё была целью из списка).
// Правило минимального фикса: живая цепочка SeqEvent_TakeDamage на самой панели ->
// регистрируем панель как цель (удар/таран применяются как к остальным); цепочки нет ->
// только явный лог-факт «нативный факт: цепочки нет», видимость не трогаем. Общего
// принудительного скрытия не добавляем.
struct GlassUntrackedPaneCheck {
    bool glassMesh = false;    // меш стеклоподобный
    bool chainWired = false;   // живое SeqEvent_TakeDamage на самой панели
    bool alive = false;        // актёр жив
    bool visible = false;      // панель не скрыта
    bool registered = false;   // уже в списке целей
};

inline bool GlassUntrackedPaneRegister(const GlassUntrackedPaneCheck& c) {
    return !c.registered && c.glassMesh && c.alive && c.visible && c.chainWired;
}

inline GlassSurfaceHit SweepGlassSurface(const GlassSurface* panels, int count,
                                        const double from[3], const double to[3], const double extent[3]) {
    GlassSurfaceHit best;
    for (int i = 0; i < count; ++i) {
        const auto& panel = panels[i];
        int axis = 0;
        for (int k = 1; k < 3; ++k)
            if (panel.half[k] < panel.half[axis]) axis = k;
        if (axis == 2) continue;
        const int u = (axis + 1) % 3, v = (axis + 2) % 3;
        if (!(panel.half[axis] >= 0 && panel.half[axis] * 4 < panel.half[u] &&
              panel.half[axis] * 4 < panel.half[v])) continue;
        const double motion = to[axis] - from[axis];
        if (std::abs(motion) < 1e-6) continue;
        const double sign = motion > 0 ? 1 : -1;
        const double fraction = (panel.center[axis] - sign * extent[axis] - from[axis]) / motion;
        if (!(fraction >= 0 && fraction <= best.fraction) || (best.pane && fraction == best.fraction)) continue;
        const double x = from[u] + (to[u] - from[u]) * fraction;
        const double y = from[v] + (to[v] - from[v]) * fraction;
        if (std::abs(x - panel.center[u]) > panel.half[u] + extent[u] ||
            std::abs(y - panel.center[v]) > panel.half[v] + extent[v]) continue;
        best.pane = panel.id;
        best.axis = axis;
        best.sign = sign;
        best.fraction = fraction;
        std::memset(best.inward, 0, sizeof best.inward);
        best.inward[axis] = sign;
        best.point[axis] = panel.center[axis];
        best.point[u] = std::fmax(panel.center[u] - panel.half[u], std::fmin(x, panel.center[u] + panel.half[u]));
        best.point[v] = std::fmax(panel.center[v] - panel.half[v], std::fmin(y, panel.center[v] + panel.half[v]));
    }
    return best;
}

// Тонкая вертикальная панель: индекс узкой горизонтальной оси AABB или -1 (как в SweepGlassSurface).
inline int GlassThinAxis(const GlassSurface& s) {
    int axis = 0;
    for (int k = 1; k < 3; ++k) if (s.half[k] < s.half[axis]) axis = k;
    if (axis == 2) return -1;
    const int u = (axis + 1) % 3, v = (axis + 2) % 3;
    return s.half[axis] >= 0 && s.half[axis] * 4 < s.half[u] && s.half[axis] * 4 < s.half[v] ? axis : -1;
}

// Контакт ОБЪЁМА ТЕЛА со стеклом (T-16F6A5F3, фидбек 26.11: «стопает при беге», «Climb делаю»,
// «пусть лучше ломается, когда я не собирался»). Щедрое правило, только по контакту: капсула
// тела (center — середина, radius/halfHeight) перекрывает панель по высоте и ширине, движется
// В панель не медленнее minToward, и зазор до плоскости не больше margin + toward·lead
// (упреждение: панель бьётся и её коллизия снимается ДО того, как шаг ядра упрётся в неё —
// тогда нет ни стопа, ни воллклаймба/хвата по стеклу). Не зависит от узкого chest-свипа,
// нативной трассы и порога ram. Ближайшая подходящая панель; горизонтальные — мимо.
inline GlassSurfaceHit GlassBodyContact(const GlassSurface* panels, int count, const double center[3],
                                        double radius, double halfHeight, const double vel[3],
                                        double minToward, double lead, double margin) {
    GlassSurfaceHit best;
    double bestGap = 1e18;
    for (int i = 0; i < count; ++i) {
        const auto& s = panels[i];
        const int axis = GlassThinAxis(s);
        if (axis < 0 || !s.id) continue;
        const int lat = axis == 0 ? 1 : 0;
        if (std::abs(center[2] - s.center[2]) > s.half[2] + halfHeight) continue;
        if (std::abs(center[lat] - s.center[lat]) > s.half[lat] + radius) continue;
        const double d = s.center[axis] - center[axis];
        const double sign = d >= 0 ? 1 : -1;
        const double toward = vel[axis] * sign;
        if (!(toward >= minToward)) continue;
        const double gap = std::abs(d) - s.half[axis] - radius;
        if (gap > margin + toward * lead || gap >= bestGap) continue;
        bestGap = gap;
        best = {};
        best.pane = s.id;
        best.axis = axis;
        best.sign = sign;
        best.fraction = 0;
        best.inward[axis] = sign;
        best.point[axis] = s.center[axis];
        best.point[lat] = std::fmax(s.center[lat] - s.half[lat], std::fmin(center[lat], s.center[lat] + s.half[lat]));
        best.point[2] = std::fmax(s.center[2] - s.half[2], std::fmin(center[2], s.center[2] + s.half[2]));
    }
    return best;
}

// Живое стекло рядом с телом (по поверхности AABB, без учёта взгляда): гейт отпрыга вверх
// (воллклаймба) у стекла. Прежняя отсечка мерила до origin панели и требовала взгляд cos>=0.5 —
// мигала (лог 26.11: 70.0–71.2 «выключен/возвращён» каждые 0.1–0.2 с) и пропускала стекло.
// extraZ (28.11): фасад из панелей друг над другом — игрок лез по панели выше/ниже зарегистрированной в списке (лог 14:59, 645.8 с); запас по высоте.
inline bool GlassNearBody(const GlassSurface* panels, int count, const double center[3],
                          double halfHeight, double range, double extraZ = 0.0) {
    for (int i = 0; i < count; ++i) {
        const auto& s = panels[i];
        if (GlassThinAxis(s) < 0) continue;
        if (std::abs(center[2] - s.center[2]) > s.half[2] + halfHeight + extraZ) continue;
        const double dx = std::fmax(0.0, std::abs(center[0] - s.center[0]) - s.half[0]);
        const double dy = std::fmax(0.0, std::abs(center[1] - s.center[1]) - s.half[1]);
        if (std::hypot(dx, dy) <= range) return true;
    }
    return false;
}

// Пересканирование списка стекла НЕЗАВИСИМО от двери (лог 26.11: скан 63.547 у двери в 9 м
// больше не повторялся, панели 491D2D00/491D1900 на 10 м выше в список не попали и жили
// «незарегистрированными»: стоп торса, воллклаймб 57.172/72.359, «не ломается»).
inline bool GlassRescanDue(double sinceMs, double movedCm) {
    return sinceMs >= 4000 || (sinceMs >= 1000 && movedCm >= 250);
}

struct GlassTickIn {
    GlassTickIn(const GlassPaneIn* panes, int paneN) : panes(panes), paneN(paneN) {}

    double dt = 0;
    bool airborne = false;
    GlassBreakParams par;
    double pawn[3] = {}, bodyVel[3] = {};
    bool handOk[2] = {false, false};
    double hand[2][3] = {};
    const GlassPaneIn* const panes;
    const int paneN;
};

enum class GlassEv : uint8_t { None, Punch, Ram };

struct GlassEventOut {
    GlassEv type = GlassEv::None;
    uint32_t pane = 0;
    int hand = -1;           // рука события (хаптика)
    bool breakNow = false;   // слать разбивающий TakeDamage
    bool firstHold = false;  // 1-й удар стоя: хаптика/лог, без разбития
    int hits = 0;            // счётчик панели после события
    double contactDist = 0;  // d3 кисть→origin (калибровка contactR)
    double contact[3] = {};
    // Диагностика приёмки (22.11): кисть в сфере панели, но события нет — почему.
    // deny: 0 вне сферы; 1 slow; 2 txy; 3 ext; 4 notEntered; 5 cooldown; 6 ram-not-still; 7 stroke
    uint8_t deny = 0;
    double dS = 0, dTxy = 0, dH = 0, dB = 0, dVz = 0;   // s, txy, dxyH, dxyB, vz кисти
};

class GlassBreak {
public:
    void SetParams(const GlassBreakParams& p) { par_ = p; }
    // Торс-флаг ПО ПАНЕЛИ (26.11, «а сейчас я остановился»): общий флаг гасил вторую панель
    // на том же забеге — скорость не падала ниже walk, вторая панель не билась и стопала.
    void ObserveTorsoSpeed(double speed) { if (speed < par_.walk) for (auto& s : state_) s.torsoSpent = false; }
    GlassEventOut RegisterSurface(const GlassSurfaceHit& contact, int hand, bool immediate, double now) {
        if (!contact.pane) return {};
        PaneState& pane = State(contact.pane);
        if (hand < 0 && pane.torsoSpent) return {};
        if (hand >= 0 && now - pane.lastEvent < par_.cooldown) return {};
        if (now - pane.lastEvent > par_.holdReset) pane.hits = 0;
        pane.lastEvent = now;
        if (hand < 0) pane.torsoSpent = true;
        GlassEventOut event;
        event.pane = contact.pane;
        event.hand = hand;
        event.type = hand < 0 ? GlassEv::Ram : GlassEv::Punch;
        event.hits = ++pane.hits;
        event.breakNow = immediate || hand < 0 || event.hits >= par_.holdHits;
        event.firstHold = !event.breakNow;
        for (int k = 0; k < 3; ++k) event.contact[k] = contact.point[k];
        return event;
    }
    GlassEventOut Step(const GlassTickIn& in) {
        GlassEventOut out;
        if (!std::isfinite(in.dt) || in.dt <= 0 || in.dt > 0.1 || in.paneN <= 0 || !in.panes) { ResetHands(); return out; }
        t_ += in.dt;
        for (auto& st : state_)
            if (st.hits && t_ - st.lastContact > in.par.holdReset) st.hits = 0;   // пауза без контакта — счётчик зря
        // Память рама: скорость тела к каждой панели (тело тормозит о стену раньше, чем кисть дойдёт)
        for (int i = 0; i < in.paneN; ++i) {
            PaneState& st = State(in.panes[i].id);
            const double ox = in.panes[i].p[0] - in.pawn[0], oy = in.panes[i].p[1] - in.pawn[1];
            const double L = std::hypot(ox, oy);
            const double bw = L > 1e-6 ? (in.bodyVel[0] * ox + in.bodyVel[1] * oy) / L : 0.0;
            if (bw > st.ramPeak) { st.ramPeak = bw; st.ramT = t_; }
        }
        int bestRank = 0, bestPane = -1, bestHand = -1; double bestTxy = 0, bestD3 = 0;
        GlassEventOut diag;   // кисть в сфере без события: причина отказа для диагностики приёмки
        double diagD3 = 1e18;
        for (int h = 0; h < 2; ++h) {
            if (!in.handOk[h]) { have_[h] = false; quietTime_[h] = 0; continue; }
            if (!have_[h]) { for (int k = 0; k < 3; ++k) prev_[h][k] = in.hand[h][k]; have_[h] = true; continue; }   // priming
            const double from[3] = {prev_[h][0], prev_[h][1], prev_[h][2]};
            double vel[3];
            for (int k = 0; k < 3; ++k) vel[k] = (in.hand[h][k] - prev_[h][k]) / in.dt - in.bodyVel[k];   // кисть отн. тела
            for (int k = 0; k < 3; ++k) prev_[h][k] = in.hand[h][k];
            const double s = std::sqrt(vel[0] * vel[0] + vel[1] * vel[1] + vel[2] * vel[2]);
            if (s > in.par.teleport) { lastOut_[h] = t_; quietTime_[h] = 0; continue; }
            const bool still = s <= in.par.handStill;
            if (punchLatched_[h]) {
                quietTime_[h] = still ? quietTime_[h] + in.dt : 0;
                if (quietTime_[h] >= 0.045) punchLatched_[h] = false;
            }
            // ближайшая панель в сфере удара
            int pi = -1; double bd3 = 0;
            double contact[3] = {};
            const double dx = in.hand[h][0] - from[0], dy = in.hand[h][1] - from[1];
            const double dz = in.hand[h][2] - from[2], step2 = dx*dx + dy*dy + dz*dz;
            for (int i = 0; i < in.paneN; ++i) {
                const auto& p = in.panes[i].p;
                const double u = step2 > 1e-6 ? std::fmax(0., std::fmin(1.,
                    ((p[0]-from[0])*dx + (p[1]-from[1])*dy + (p[2]-from[2])*dz) / step2)) : 1.;
                const double x = from[0]+u*dx, y = from[1]+u*dy, z = from[2]+u*dz;
                const double d = std::hypot(p[0]-x, p[1]-y, p[2]-z);
                if (d <= in.par.contactR && (pi < 0 || d < bd3)) {
                    bd3 = d; pi = i; contact[0] = x; contact[1] = y; contact[2] = z;
                }
            }
            if (pi < 0) { lastOut_[h] = t_; continue; }   // вне всех сфер: пометили «вход извне» возможен
            PaneState& st = State(in.panes[pi].id);
            st.lastContact = t_;
            const double vxy = std::sqrt(vel[0] * vel[0] + vel[1] * vel[1]);
            double txy = 0;
            { const double ox = in.panes[pi].p[0] - in.hand[h][0], oy = in.panes[pi].p[1] - in.hand[h][1];
              const double L = std::hypot(ox, oy);
              if (L > 1e-6) txy = (vel[0] * ox + vel[1] * oy) / L;
              if (txy < in.par.txyMin) {
                  const double px = ox + dx, py = oy + dy, prevLength = std::hypot(px, py);
                  if (prevLength > 1e-6 && px*ox + py*oy <= 0)
                      txy = (vel[0]*px + vel[1]*py) / prevLength;
              } }
            const double dxyH = std::hypot(in.panes[pi].p[0] - contact[0], in.panes[pi].p[1] - contact[1]);
            const double dxyB = std::hypot(in.panes[pi].p[0] - in.pawn[0], in.panes[pi].p[1] - in.pawn[1]);
            const bool extended = dxyH <= in.par.extFrac * dxyB;
            const bool ext = dxyB < in.par.extNear || extended;
            const bool entered = t_ - lastOut_[h] <= in.par.enteredWin;
            const bool closeStrike = bd3 <= in.par.extNear && extended;
            const double bw = [&] { const double ox = in.panes[pi].p[0] - in.pawn[0], oy = in.panes[pi].p[1] - in.pawn[1];
                const double L = std::hypot(ox, oy); return L > 1e-6 ? (in.bodyVel[0] * ox + in.bodyVel[1] * oy) / L : 0.0; }();
            const bool ramNow = bw >= in.par.ram || (t_ - st.ramT <= in.par.ramHold && st.ramPeak >= in.par.ram);
            const bool txyOk = txy >= in.par.txyMin && txy >= in.par.txyFrac * vxy;
            const bool cooled = t_ - st.lastEvent >= in.par.cooldown;
            const bool punchOk = (entered || closeStrike) && ext && s >= in.par.punch && txyOk && cooled && !punchLatched_[h];
            const double currentDxy = std::hypot(in.panes[pi].p[0] - in.hand[h][0], in.panes[pi].p[1] - in.hand[h][1]);
            const double currentD3 = std::hypot(currentDxy, in.panes[pi].p[2] - in.hand[h][2]);
            const bool ramOk = ramNow && still && currentD3 <= in.par.contactR &&
                (dxyB < in.par.extNear || currentDxy <= in.par.extFrac * dxyB);
            GlassEv ev = GlassEv::None;
            if (ramOk) ev = GlassEv::Ram;                     // рам кулдаун не гасит
            else if (punchOk) ev = GlassEv::Punch;
            // диагностика отказа (порядок проверки = порядок причин в логе приёмки)
            if (ev == GlassEv::None && bd3 < diagD3) {
                diagD3 = bd3;
                diag.deny = !entered && !closeStrike ? 4 : !ext ? 3 : s < in.par.punch ? 1 : !txyOk ? 2 :
                    !cooled ? 5 : punchLatched_[h] ? 7 : 6;
                diag.pane = in.panes[pi].id; diag.hand = h;
                diag.contactDist = bd3; diag.dS = s; diag.dTxy = txy; diag.dH = dxyH; diag.dB = dxyB; diag.dVz = vel[2];
            }
            const int rank = ev == GlassEv::Ram ? 2 : ev == GlassEv::Punch ? 1 : 0;
            if (rank > bestRank || (rank == bestRank && rank > 0 && txy > bestTxy)) {
                bestRank = rank; bestPane = pi; bestHand = h; bestTxy = txy; bestD3 = bd3;
                for (int k = 0; k < 3; ++k)
                    out.contact[k] = ev == GlassEv::Punch ? contact[k] : in.hand[h][k];
            }
        }
        if (bestRank <= 0) return diag;   // события нет: отдаём диагностику отказа (пустую, если и в сфере не были)
        PaneState& st = State(in.panes[bestPane].id);
        const double bs = std::sqrt(in.bodyVel[0] * in.bodyVel[0] + in.bodyVel[1] * in.bodyVel[1] + in.bodyVel[2] * in.bodyVel[2]);
        const int required = in.airborne || bs >= in.par.walk ? 1 : 2;
        st.hits += 1; st.lastEvent = t_;
        out.type = bestRank == 2 ? GlassEv::Ram : GlassEv::Punch;
        if (out.type == GlassEv::Punch) { punchLatched_[bestHand] = true; quietTime_[bestHand] = 0; }
        out.pane = in.panes[bestPane].id;
        out.hand = bestHand;
        out.contactDist = bestD3;
        out.hits = st.hits;
        out.breakNow = bestRank == 2 || st.hits >= required;
        out.firstHold = bestRank == 1 && !out.breakNow;
        return out;
    }
    void ResetAll() {
        state_.clear(); ResetHands();
        punchLatched_[0] = punchLatched_[1] = false;
        lastOut_[0] = lastOut_[1] = -1e9; t_ = 0;
    }
private:
    struct PaneState { uint32_t id = 0; int hits = 0; double lastContact = -1e9, lastEvent = -1e9, ramPeak = 0, ramT = -1e9; bool torsoSpent = false; };
    PaneState& State(uint32_t id) {
        for (auto& s : state_) if (s.id == id) return s;
        if (state_.size() > 256) state_.clear();   // смена мира без ResetAll: начинаем счёт заново
        state_.push_back({id, 0, -1e9, -1e9, 0, -1e9, false});
        return state_.back();
    }
    void ResetHands() { have_[0] = have_[1] = false; quietTime_[0] = quietTime_[1] = 0; }
    std::vector<PaneState> state_;
    double prev_[2][3] = {};
    bool have_[2] = {false, false};
    bool punchLatched_[2] = {false, false};
    double quietTime_[2] = {};
    double lastOut_[2] = {-1e9, -1e9};   // когда кисть последний раз была вне всех сфер
    double t_ = 0;
    GlassBreakParams par_;
};

// %LOCALAPPDATA%\MeVR\glass.ini: строки key=value; ключи contactR,punch,txyMin,txyFrac,extFrac,
// extNear,enteredWin,ram,ramHold,handStill,walk,cooldown,holdReset,teleport. Возвращает число
// применённых ключей; пустые/мусорные строки, неизвестные ключи и значения ≤0 — мимо.
inline int ParseGlassIni(const char* text, GlassBreakParams& p) {
    if (!text) return 0;
    int n = 0;
    const char* s = text;
    while (*s) {
        const char* e = std::strchr(s, '\n');
        const size_t len = e ? (size_t)(e - s) : std::strlen(s);
        const char* eq = nullptr;
        for (size_t i = 0; i < len; ++i) if (s[i] == '=') { eq = s + i; break; }
        if (eq) {
            const size_t kl = (size_t)(eq - s);
            const double v = std::atof(eq + 1);
            auto key = [&](const char* k) { return kl == std::strlen(k) && std::strncmp(s, k, kl) == 0; };
            if (v > 0) {
                if (key("contactR")) { p.contactR = v; ++n; }
                else if (key("punch")) { p.punch = v; ++n; }
                else if (key("txyMin")) { p.txyMin = v; ++n; }
                else if (key("txyFrac")) { p.txyFrac = v; ++n; }
                else if (key("extFrac")) { p.extFrac = v; ++n; }
                else if (key("extNear")) { p.extNear = v; ++n; }
                else if (key("enteredWin")) { p.enteredWin = v; ++n; }
                else if (key("ram")) { p.ram = v; ++n; }
                else if (key("ramHold")) { p.ramHold = v; ++n; }
                else if (key("handStill")) { p.handStill = v; ++n; }
                else if (key("walk")) { p.walk = v; ++n; }
                else if (key("cooldown")) { p.cooldown = v; ++n; }
                else if (key("holdReset")) { p.holdReset = v; ++n; }
                else if (key("teleport")) { p.teleport = v; ++n; }
                else if (key("holdHits")) { p.holdHits = v; ++n; }
            }
        }
        if (!e) break;
        s = e + 1;
    }
    return n;
}

} // namespace mevr
