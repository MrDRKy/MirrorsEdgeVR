#pragma once
// Адаптер TraceIf поверх TdMove.MovementTrace (метод и раскладка проверены TraceProbe 2026-10-15).
// Вызывать ТОЛЬКО из игрового потока (хук GameTick). Координаты Traversal (м, Y вверх) <-> UE (см, Z вверх) через coord::Map.
#include <windows.h>
#include <cstdint>
#include <cstring>
#include "engine.hpp"
#include "../core/trace_world.hpp"
#include "../core/ue_to_trav.hpp"
void MevrGameLog(const char* fmt, ...);
namespace mevr_game {
class UeTrace : public mevr::TraceIf {
public:
    bool ready() const { return ready_; }
    // Вызывать сразу после Trace с попаданием, пока другой свип не сменил результат.
    uint32_t LastHitActor(EngineLink& eng) const {
        if (!ready_) return 0;
        auto& r = eng.refl();
        const uint32_t fn = r.FindFunction(r.ClassOf(move_), "GetLastMovementTraceInfoStatic");
        uint32_t field = 0, actorOffset = sizeof(buf_);
        if (!fn || !r.U32(fn + 0x4C, &field)) return 0;
        for (int n = 0; field && n < 8; ++n) {
            const auto cls = r.ClassName(field);
            if (cls.find("Property") == std::string::npos) break;
            uint32_t offset = 0, size = 0;
            if (!r.U32(field + 0x64, &offset) || !r.U32(field + 0x48, &size) ||
                offset > sizeof(buf_) || size > sizeof(buf_) - offset) return 0;
            if (cls == "ObjectProperty" && size == 4 && r.ObjName(field) == "HitActor") actorOffset = offset;
            if (!r.U32(field + 0x40, &field)) return 0;
        }
        if (actorOffset >= sizeof(buf_)) return 0;
        std::memset(buf_, 0, sizeof(buf_));
        if (!Call(fn)) return 0;
        uint32_t actor = 0;
        std::memcpy(&actor, buf_ + actorOffset, 4);
        return actor;
    }
    // Экземпляр TdMove ещё жив (смена уровня освобождает объекты): GObjects[Index] указывает на него и функция на месте.
    // Смена уровня без меню (Escape_p -> Stormdrain_p, 15.11): старый TdMove ещё не собран GC и проходит проверку выше, но трассы через него
    // не попадают ни во что — тело «без опоры» и отдаётся игре по кругу. Поэтому TdMove должен принадлежать текущей пешке.
    bool Alive(EngineLink& eng, uint32_t pawn = 0) {
        if (!ready_) return false;
        auto& r = eng.refl();
        uint32_t i0 = 0; if (!r.U32(move_ + 4, &i0) || r.Obj(i0) != move_) r.Refresh();   // 08.12: GObjects мог переехать внутри тика (загрузка сцены меню) — не считать TdMove потерянным по старому адресу
        uint32_t idx = 0, vt = 0, pe = 0;
        if (!r.U32(move_ + 4, &idx) || r.Obj(idx) != move_ || !r.U32(move_, &vt) || !r.U32(vt + 61 * 4, &pe) || pe != 0x0114AB80u) { ready_ = false; return false; }
        if (pawn && ownerOk_) { uint32_t ow = 0; if (!r.U32(move_ + oOwner_, &ow) || ow != pawn) { ready_ = false; return false; } }
        return true;
    }
    mutable unsigned long long calls = 0, fails = 0;
    mutable int logN = 0;   // диагностика: сколько ближайших вызовов записать в лог
    // Находит TdMove, MovementTrace и раскладку параметров; проверяет vtbl[61].
    bool Init(EngineLink& eng, uint32_t pawn = 0) {
        auto& r = eng.refl();
        slopeEngine_ = &eng;
        slopePawn_ = pawn;
        slope_ = {};
        slopeRetry_ = 0;
        slopeLogMask_ = 0;
        slopeRecentMaterial_ = 0;
        const uint32_t cls = r.FindClass("TdMove");
        move_ = 0; ownerOk_ = false;
        oOwner_ = cls ? r.PropOffset(cls, "PawnOwner") : -1;
        if (cls && pawn && oOwner_ >= 0) {   // TdMove текущей пешки; старые экземпляры прошлого уровня пропускаем
            for (uint32_t i = 0, n = r.NumObjects(); i < n && !move_; ++i) {
                const uint32_t p = r.Obj(i); uint32_t ow = 0;
                if (!p || !r.IsA(r.ClassOf(p), cls) || r.ObjName(p).rfind("Default__", 0) == 0) continue;
                if (r.U32(p + oOwner_, &ow) && ow == pawn) { move_ = p; ownerOk_ = true; }
            }
        }
        if (!move_) move_ = cls ? r.FindInstanceDerived(cls) : 0;   // прежнее поведение, если владельца не нашли
        if (move_) MevrGameLog("[puppet] UeTrace: TdMove %08x владелец=%s", move_, ownerOk_ ? "текущая пешка" : "не проверен");
        fn_ = cls ? r.FindFunction(cls, "MovementTrace") : 0;
        if (!move_ || !fn_) return false;
        uint32_t vt = 0; r.U32(move_, &vt); r.U32(vt + 61 * 4, &pe_);
        if (pe_ != 0x0114AB80u) return false;
        uint32_t head = 0; r.U32(fn_ + 0x4C, &head);
        int total = 0;
        for (uint32_t c = head, n = 0; c && n < 32; ++n) {
            const std::string nm = r.ObjName(c);
            uint32_t off = 0, es = 0; r.U32(c + 0x64, &off); r.U32(c + 0x48, &es);
            if (r.ClassName(c).find("Property") == std::string::npos) break;
            if (nm == "HitLocation") oHL_ = (int)off; else if (nm == "HitNormal") oHN_ = (int)off;
            else if (nm == "End") oEnd_ = (int)off; else if (nm == "Start") oSt_ = (int)off;
            else if (nm == "Extent") oEx_ = (int)off; else if (nm == "ReturnValue") oRet_ = (int)off;
            total = (int)(off + es) > total ? (int)(off + es) : total;
            uint32_t nx = 0; if (!r.U32(c + 0x40, &nx)) break; c = nx;
        }
        ready_ = oHL_ >= 0 && oHN_ >= 0 && oEnd_ >= 0 && oSt_ >= 0 && oEx_ >= 0 && oRet_ >= 0 && total > 0 && total <= (int)sizeof buf_;
        return ready_;
    }
    mevr::TraceHit Trace(const trav::V3& s, const trav::V3& e, const trav::V3& h) const override {
        using namespace mevr::coord;
        mevr::TraceHit out;
        if (!ready_) return out;
        Vec us, ue, ux;
        if (!m_.TravPoint({s.x, s.y, s.z}, us) || !m_.TravPoint({e.x, e.y, e.z}, ue) || !m_.TravExtent({h.x, h.y, h.z}, ux)) return out;
        std::memset(buf_, 0xCD, sizeof buf_);
        const float fs[3] = {(float)us.x, (float)us.y, (float)us.z}, fe[3] = {(float)ue.x, (float)ue.y, (float)ue.z}, fx[3] = {(float)ux.x, (float)ux.y, (float)ux.z};
        std::memcpy(buf_ + oSt_, fs, 12); std::memcpy(buf_ + oEnd_, fe, 12); std::memcpy(buf_ + oEx_, fx, 12);
        ++calls;
        if (!Call(fn_)) { ++fails; return out; }
        uint32_t hl0 = 0, rv = 0; std::memcpy(&hl0, buf_ + oHL_, 4); std::memcpy(&rv, buf_ + oRet_, 4);
        if (logN > 0) { --logN; float hl_[3], hn_[3]; std::memcpy(hl_, buf_ + oHL_, 12); std::memcpy(hn_, buf_ + oHN_, 12);
            MevrGameLog("[uetrace] s=(%.1f,%.1f,%.1f) e=(%.1f,%.1f,%.1f) ext=(%.1f,%.1f,%.1f) ret=%08x hl=(%.2f,%.2f,%.2f) hn=(%.3f,%.3f,%.3f)", fs[0], fs[1], fs[2], fe[0], fe[1], fe[2], fx[0], fx[1], fx[2], rv, hl_[0], hl_[1], hl_[2], hn_[0], hn_[1], hn_[2]); }
        if (hl0 == 0xCDCDCDCDu || !(rv & 1u)) return out;   // функция ничего не записала / попадания нет
        float hl[3], hn[3]; std::memcpy(hl, buf_ + oHL_, 12); std::memcpy(hn, buf_ + oHN_, 12);
        Vec tl, tn;
        if (!m_.UePoint({hl[0], hl[1], hl[2]}, tl)) return out;
        out.hit = true; out.loc = {tl.x, tl.y, tl.z};
        if (m_.UeVector({hn[0], hn[1], hn[2]}, tn) && (tn.x * tn.x + tn.y * tn.y + tn.z * tn.z) > 1e-12) {
            Vec nn; if (Unit(tn, nn)) out.n = {nn.x, nn.y, nn.z};
        }
        return out;
    }
    bool AllowsSlopeSlide(const trav::V3& start, const trav::V3& end, const mevr::TraceHit& hit) const override {
        using namespace mevr::coord;
        if (!ready_ || !slopePawn_ || !slopeEngine_) return slopeUnknownAllows;
        auto& rf = slopeEngine_->refl();
        if (!slope_.trace) {
            const ULONGLONG now = GetTickCount64();
            if (now < slopeRetry_) return slopeUnknownAllows;
            slopeRetry_ = now + 1000;
            if (!ResolveSlopeTrace()) return SlopeFailure(0, slopeWhy_[0] ? slopeWhy_ : "поля Actor.Trace или PhysicalMaterial не найдены");
        }
        const uint32_t expected = LastHitActor(*slopeEngine_);   // только для лога: совпадение той же поверхности доказывают точка и нормаль ниже (лог 16:56: Actor.Trace и MovementTrace возвращают разных актёров на одной поверхности)
        Vec us, ue, uh;
        if (!m_.TravPoint({start.x, start.y, start.z}, us) || !m_.TravPoint({end.x, end.y, end.z}, ue) ||
            !m_.TravPoint({hit.loc.x, hit.loc.y, hit.loc.z}, uh)) return slopeUnknownAllows;
        const float extent[] = {0.5f, 0.5f, 0.5f};  // тот же бокс 0.005 м, что у TraceWorld::rayFirst
        constexpr uint32_t blocking = 8;             // Actor.TRACEFLAG_Blocking
        uint32_t traced = 0; float loc[3] = {}, normal[3] = {};
        // 29.11 (лог 20:04: Actor.Trace возвращал нулевую точку/нормаль на каждом скате = промах): луч MovementTrace кончается ровно на поверхности, а Actor.Trace до неё не «долетает».
        // Пробуем луч вдоль нормали через точку попадания (0.15 м над и под), затем исходный луч, продлённый на 0.2 м за точку; берём первый с попаданием.
        const double nl = std::sqrt(hit.n.x * hit.n.x + hit.n.y * hit.n.y + hit.n.z * hit.n.z);
        const double dx = end.x - start.x, dy = end.y - start.y, dz = end.z - start.z, dl = std::sqrt(dx * dx + dy * dy + dz * dz);
        struct Ray { trav::V3 a, b; } rays[2]; int nr = 0;
        if (nl > 0.5) rays[nr++] = {{hit.loc.x + hit.n.x / nl * 0.15, hit.loc.y + hit.n.y / nl * 0.15, hit.loc.z + hit.n.z / nl * 0.15},
                                    {hit.loc.x - hit.n.x / nl * 0.15, hit.loc.y - hit.n.y / nl * 0.15, hit.loc.z - hit.n.z / nl * 0.15}};
        if (dl > 1e-6) rays[nr++] = {start, {end.x + dx / dl * 0.2, end.y + dy / dl * 0.2, end.z + dz / dl * 0.2}};
        bool traceHit = false; int usedRay = -1;
        // 29.11 (лог 20:43: оба луча мимо): родной удар зовёт PawnOwner.Trace(..., bTraceActors=true, Extent пропущен, ExtraTraceFlags=1) (TdMove_Barge.uc:61), у нас было Extent 0.5 и флаг 8.
        // Перебираем варианты (флаги, extent) — в лог пишется, какой сработал.
        struct Var { uint32_t flags; float ext; };
        const Var vars[] = {{1u, 0.f}, {8u, 0.5f}, {0u, 0.f}, {1u, 0.5f}, {8u, 0.f}};
        int usedVar = -1;
        for (int ri = 0; ri < nr && !traceHit; ++ri) for (int vi = 0; vi < 5 && !traceHit; ++vi) {
            Vec ra, rb;
            if (!m_.TravPoint({rays[ri].a.x, rays[ri].a.y, rays[ri].a.z}, ra) || !m_.TravPoint({rays[ri].b.x, rays[ri].b.y, rays[ri].b.z}, rb)) continue;
            const float startUe[] = {float(ra.x), float(ra.y), float(ra.z)};
            const float endUe[] = {float(rb.x), float(rb.y), float(rb.z)};
            const float extentV[] = {vars[vi].ext, vars[vi].ext, vars[vi].ext};
            const uint32_t flagsV = vars[vi].flags;
            std::memset(buf_, 0, sizeof(buf_));
            std::memcpy(buf_ + slope_.start, startUe, sizeof(startUe));
            std::memcpy(buf_ + slope_.end, endUe, sizeof(endUe));
            std::memcpy(buf_ + slope_.extent, extentV, sizeof(extentV));
            std::memcpy(buf_ + slope_.actors, &slope_.actorMask, sizeof(uint32_t));
            std::memcpy(buf_ + slope_.flags, &flagsV, sizeof(flagsV));
            if (!CallNumberedNative(slope_.trace, slopePawn_)) return SlopeFailure(2, "вызов Actor.Trace не удался");
            traced = ReadWord(slope_.actor);
            std::memcpy(loc, buf_ + slope_.location, sizeof(loc));
            std::memcpy(normal, buf_ + slope_.normal, sizeof(normal));
            traceHit = traced != 0 || (normal[0] != 0.f || normal[1] != 0.f || normal[2] != 0.f);
            usedRay = ri; usedVar = vi;
        }
        if (traceHit) { static int lastVar = -2; if (usedVar != lastVar) { lastVar = usedVar; MevrGameLog("[slope-material] Actor.Trace попал: луч=%d вариант=%d (flags=%u ext=%.1f) актёр=%08x actorMask=%u", usedRay, usedVar, vars[usedVar].flags, vars[usedVar].ext, traced, slope_.actorMask); } }
        else { static ULONGLONG lastDump = 0; const ULONGLONG nd = GetTickCount64(); if (nd - lastDump > 5000) { lastDump = nd;
            MevrGameLog("[slope-material] трассировка: смещения start=%d end=%d extent=%d actors=%d flags=%d loc=%d normal=%d actor=%d material=%d actorMask=%u", slope_.start, slope_.end, slope_.extent, slope_.actors, slope_.flags, slope_.location, slope_.normal, slope_.actor, slope_.material, slope_.actorMask); } }
        if (!traceHit) {
            static ULONGLONG lastMiss = 0; const ULONGLONG nm = GetTickCount64();
            if (nm - lastMiss > 1000) { lastMiss = nm; MevrGameLog("[slope-material] Actor.Trace не попал ни одним из %d лучей (hit.n.y=%.3f, длина исходного луча %.3f м)", nr, hit.n.y, dl); }
            return SlopeFailure(4, "Actor.Trace не попал в поверхность");
        }
        (void)usedRay;
        Vec tn, unit;
        const double distance = std::hypot(loc[0] - uh.x, loc[1] - uh.y, loc[2] - uh.z);
        const bool vecOk = m_.UeVector({normal[0], normal[1], normal[2]}, tn) && Unit(tn, unit);
        const double dotN = vecOk ? unit.x * hit.n.x + unit.y * hit.n.y + unit.z * hit.n.z : -2.;
        // 28.11 (лог 17:50: «точка или нормаль отличаются» на каждом скате): строгие 8 uu / 0.995 отбрасывали ту же поверхность — берём материал, если точка в 60 uu и нормаль в ~25 градусах; факт расхождения пишем в лог.
        if (!(distance <= 60.) || dotN < .9) {
            static ULONGLONG lastLog = 0; const ULONGLONG nowL = GetTickCount64();
            if (nowL - lastLog > 1000) { lastLog = nowL; MevrGameLog("[slope-material] расхождение: расстояние до точки Actor.Trace=%.1f uu, cos нормалей=%.3f, hit.n.y=%.3f, trace n(UE)=(%.2f,%.2f,%.2f), актёр(trace)=%s", distance, dotN, hit.n.y, normal[0], normal[1], normal[2], rf.ObjName(traced).c_str()); }
            return SlopeFailure(4, "точка или нормаль Actor.Trace отличаются");
        }
        uint32_t material = 0;
        for (const int delta : {0, -4, 4}) {   // +4 по раскладке UE3; соседние слова — если раскладка отличается
            const int at = slope_.material + delta;
            if (at < 0 || at + 4 > int(sizeof(buf_))) continue;
            const uint32_t word = ReadWord(at);
            if (word && rf.IsA(rf.ClassOf(word), slope_.physClass)) { material = word; break; }
        }
        if (!material) return SlopeFailure(5, "Actor.Trace не вернул PhysicalMaterial");
        std::memset(buf_, 0, sizeof(buf_));
        std::memcpy(buf_ + slope_.desired, &slope_.propertyClass, sizeof(uint32_t));
        if (!Call(slope_.property, material)) return SlopeFailure(6, "чтение PhysicalMaterialProperty не удалось");
        const uint32_t properties = ReadWord(slope_.propertyResult);
        uint32_t address = 0, mask = 0, value = 0;
        const bool allowed = properties && rf.IsA(rf.ClassOf(properties), slope_.propertyClass) &&
            rf.BoolLoc(properties, slope_.propertyClass, "bEnableUncontrolledSlide", &address, &mask) &&
            address && rf.U32(address, &value) && (value & mask) != 0;
        if (material != slopeRecentMaterial_ || allowed != slopeRecentDecision_) {
            slopeRecentMaterial_ = material;
            slopeRecentDecision_ = allowed;
            MevrGameLog("[slope-material] актёр(trace)=%s актёр(move)=%s материал=%s допуск=%d нормаль.y=%.3f",
                        rf.ObjName(traced).c_str(), rf.ObjName(expected).c_str(), rf.ObjName(material).c_str(), int(allowed), hit.n.y);
        }
        return allowed;
    }
public:
    // 29.11: как родной barge (TdMove_Barge.uc:61) — Actor.Trace от pawn, flags=1, extent 0; координаты игры (UE), 0 — промах.
    uint32_t TraceActorUe(const float* stU, const float* enU, float* locUe, float* nUe) const {
        if (!ready_ || !slopePawn_ || !slopeEngine_) return 0;
        if (!slope_.trace) { const ULONGLONG now = GetTickCount64(); if (now < slopeRetry_) return 0; slopeRetry_ = now + 1000; if (!ResolveSlopeTrace()) return 0; }
        const float ex[] = {0.f, 0.f, 0.f}; const uint32_t fl = 1u;
        std::memset(buf_, 0, sizeof(buf_));
        std::memcpy(buf_ + slope_.start, stU, 12); std::memcpy(buf_ + slope_.end, enU, 12); std::memcpy(buf_ + slope_.extent, ex, 12);
        std::memcpy(buf_ + slope_.actors, &slope_.actorMask, 4); std::memcpy(buf_ + slope_.flags, &fl, 4);
        if (!CallNumberedNative(slope_.trace, slopePawn_)) return 0;
        const uint32_t actor = ReadWord(slope_.actor);
        if (locUe) std::memcpy(locUe, buf_ + slope_.location, 12); if (nUe) std::memcpy(nUe, buf_ + slope_.normal, 12);
        return actor;
    }
    bool slopeUnknownAllows = false;   // материал не удалось узнать (нет поля/вызова): true = считать поверхность скатной (DriveService ставит false в обучении)
private:
    mutable char slopeWhy_[200] = "";
    struct SlopeLayout {
        uint32_t trace = 0, property = 0, physClass = 0, propertyClass = 0, actorMask = 0;
        int start = -1, end = -1, extent = -1, actors = -1, flags = -1, location = -1, normal = -1;
        int actor = -1, material = -1, desired = -1, propertyResult = -1;
    };
    bool ResolveSlopeTrace() const {
        auto& rf = slopeEngine_->refl();
        SlopeLayout layout;
        const uint32_t actor = rf.FindClass("Actor");
        const uint32_t trace = actor ? rf.FindFunction(actor, "Trace") : 0;
        layout.physClass = rf.FindClass("PhysicalMaterial");
        layout.propertyClass = rf.FindClass("TdPhysicalMaterialProperty");
        if (!trace || !layout.physClass || !layout.propertyClass) {
            std::snprintf(slopeWhy_, sizeof(slopeWhy_), "нет Actor.Trace=%d PhysicalMaterial=%d TdPhysicalMaterialProperty=%d", int(trace != 0), int(layout.physClass != 0), int(layout.propertyClass != 0));
            return false;
        }
        layout.property = rf.FindFunction(layout.physClass, "GetPhysicalMaterialProperty");
        if (!layout.property) { std::snprintf(slopeWhy_, sizeof(slopeWhy_), "нет функции PhysicalMaterial.GetPhysicalMaterialProperty"); return false; }
        const auto fields = rf.Members(trace);
        const auto field = [](const auto& members, const char* name, uint32_t size) -> int {
            for (const auto& member : members)
                if (member.name == name && member.size >= size && member.size <= 256u && member.off <= 256u - member.size)
                    return int(member.off);
            return -1;
        };
        layout.start = field(fields, "TraceStart", 12);
        layout.end = field(fields, "TraceEnd", 12);
        layout.extent = field(fields, "Extent", 12);
        layout.actors = field(fields, "bTraceActors", 4);
        layout.flags = field(fields, "ExtraTraceFlags", 4);
        layout.location = field(fields, "HitLocation", 12);
        layout.normal = field(fields, "HitNormal", 12);
        layout.actor = field(fields, "ReturnValue", 4);
        for (const auto& member : fields)
            if (member.name == "bTraceActors") layout.actorMask = member.mask;
        const int hitInfo = field(fields, "HitInfo", 4);
        const uint32_t linked = rf.LinkedStruct(rf.FindProp(trace, "HitInfo"));
        int physOffset = linked ? field(rf.Members(linked), "PhysMaterial", 4) : -1;
        if (physOffset < 0) physOffset = 4;   // 28.11: LinkedStruct у этой сборки не читается (лог 16:26: не найдены поля: HitInfo.PhysMaterial); раскладка UE3 TraceHitInfo = Material, PhysMaterial, ... — +4; верность проверяется при чтении (IsA PhysicalMaterial)
        for (const auto& member : fields)
            if (member.name == "HitInfo" && hitInfo >= 0 && physOffset >= 0 && uint32_t(physOffset + 4) <= member.size)
                layout.material = hitInfo + physOffset;
        const auto properties = rf.Members(layout.property);
        layout.desired = field(properties, "DesiredClass", 4);
        layout.propertyResult = field(properties, "ReturnValue", 4);
        {   // какое именно поле не найдено — в лог (14:59 28.11: проверка материала молча не работала ни в одной сессии)
            const int offs[] = {layout.start, layout.end, layout.extent, layout.actors, layout.flags, layout.location, layout.normal, layout.actor, layout.material, layout.desired, layout.propertyResult, layout.actorMask ? 0 : -1};
            const char* names[] = {"TraceStart", "TraceEnd", "Extent", "bTraceActors", "ExtraTraceFlags", "HitLocation", "HitNormal", "ReturnValue", "HitInfo.PhysMaterial", "DesiredClass", "GetPhysicalMaterialProperty.ReturnValue", "маска bTraceActors"};
            std::string miss; for (int i = 0; i < 12; ++i) if (offs[i] < 0) { if (!miss.empty()) miss += ", "; miss += names[i]; }
            if (!miss.empty()) { std::snprintf(slopeWhy_, sizeof(slopeWhy_), "не найдены поля: %s", miss.c_str()); return false; }
        }
        layout.trace = trace;
        slope_ = layout;
        return true;
    }
    uint32_t ReadWord(int offset) const {
        uint32_t value = 0;
        std::memcpy(&value, buf_ + offset, sizeof(value));
        return value;
    }
    bool SlopeFailure(int reason, const char* message) const {
        const unsigned bit = 1u << reason;
        if (!(slopeLogMask_ & bit)) {
            slopeLogMask_ |= bit;
            MevrGameLog("[slope-material] неизвестный материал: %s", message);
        }
        return slopeUnknownAllows;
    }
    // 29.11 (дизассемблер ProcessEvent 0114AB80, разбор агента): ProcessEvent зовёт функцию только при UFunction.iNative(+0x94)==0, иначе молча выходит. Actor.Trace — native(277): вызов без обнуления ничего не делал (нулевой буфер на каждый луч, лог 20:43).
    // Обнуляем iNative на время вызова и возвращаем (шаблон SDK для нумерованных natives); только игровой поток.
    bool CallNumberedNative(uint32_t fn, uint32_t target) const {
        uint16_t* pin = reinterpret_cast<uint16_t*>(static_cast<uintptr_t>(fn) + 0x94);
        uint16_t saved = 0; bool patched = false;
        __try { saved = *pin; if (saved) { *pin = 0; patched = true; } } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
        static bool logged = false; if (!logged) { logged = true; MevrGameLog("[slope-material] Actor.Trace iNative=%u (обнуляем на время вызова)", (unsigned)saved); }
        const bool ok = Call(fn, target);
        if (patched) { __try { *pin = saved; } __except (EXCEPTION_EXECUTE_HANDLER) {} }
        return ok;
    }
    bool Call(uint32_t fn, uint32_t target = 0) const {
        using PE = void(__thiscall*)(void*, void*, void*, void*);
        __try {
            reinterpret_cast<PE>(static_cast<uintptr_t>(pe_))(reinterpret_cast<void*>(static_cast<uintptr_t>(target ? target : move_)),
                reinterpret_cast<void*>(static_cast<uintptr_t>(fn)), buf_, nullptr);
            return true;
        } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
    }
    bool ready_ = false;
    uint32_t move_ = 0, fn_ = 0, pe_ = 0;
    int oOwner_ = -1; bool ownerOk_ = false;
    int oHL_ = -1, oHN_ = -1, oEnd_ = -1, oSt_ = -1, oEx_ = -1, oRet_ = -1;
    mevr::coord::Map m_;
    mutable unsigned char buf_[256];
    EngineLink* slopeEngine_ = nullptr;
    uint32_t slopePawn_ = 0;
    mutable SlopeLayout slope_;
    mutable ULONGLONG slopeRetry_ = 0;
    mutable unsigned slopeLogMask_ = 0;
    mutable uint32_t slopeRecentMaterial_ = 0;
    mutable bool slopeRecentDecision_ = false;
};
}  // namespace mevr_game
