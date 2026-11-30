#pragma once
// Датчик трассировки ME из игрового потока (эксперимент P1b): вызов TdMove.MovementTrace через ProcessEvent.
// Запускается один раз по файлу %LOCALAPPDATA%\MeVR\trace.on; результаты — в лог. Метод проверки — из апстрима (ENGINE_NOTES:1400-1450):
// слот 61 vtable, буфер параметров отравлен 0xCD, чтобы отличить «функция ничего не сделала» от «вернула ноль».
#include <windows.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>
#include "engine.hpp"
void MevrGameLog(const char* fmt, ...);   // определена в d3d9_proxy.cpp
#define MEVR_TLOG(...) ::MevrGameLog(__VA_ARGS__)
namespace mevr_game {
class TraceProbe {
public:
    struct Param { std::string name, cls; int off = -1, size = 0; };
    // Вызывать каждый игровой тик; true, если проба что-то сделала в этом тике.
    bool Tick(EngineLink& eng, uint32_t pawn) {
        if (done_ || !pawn) return false;
        const DWORD now = GetTickCount();
        if (now - last_check_ < 500) return false;
        last_check_ = now;
        if (!TriggerPresent()) return false;
        Run(eng, pawn);
        done_ = true;
        return true;
    }
    void Rearm() { done_ = false; }
private:
    bool done_ = false; DWORD last_check_ = 0;
    static bool TriggerPresent() {
        wchar_t b[MAX_PATH];
        if (!GetEnvironmentVariableW(L"LOCALAPPDATA", b, MAX_PATH)) return false;
        const std::wstring p = std::wstring(b) + L"\\MeVR\\trace.on";
        if (GetFileAttributesW(p.c_str()) == INVALID_FILE_ATTRIBUTES) return false;
        DeleteFileW(p.c_str());
        return true;
    }
    static bool Call(void* pe, uint32_t obj, uint32_t fn, void* parms) {
        using PE = void(__thiscall*)(void*, void*, void*, void*);
        __try {
            reinterpret_cast<PE>(pe)(reinterpret_cast<void*>(static_cast<uintptr_t>(obj)), reinterpret_cast<void*>(static_cast<uintptr_t>(fn)), parms, nullptr);
            return true;
        } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
    }
    static void Walk(EngineLink& eng, uint32_t fn, std::vector<Param>* out, int* total) {
        auto& r = eng.refl();
        uint32_t head = 0; r.U32(fn + 0x4C, &head);
        *total = 0;
        for (uint32_t c = head; c && out->size() < 32;) {
            Param p; p.name = r.ObjName(c); p.cls = r.ClassName(c);
            uint32_t off = 0, es = 0; r.U32(c + 0x64, &off); r.U32(c + 0x48, &es);
            p.off = (int)off; p.size = (int)es;
            if (p.cls.find("Property") == std::string::npos) break;
            out->push_back(p);
            if (p.off + p.size > *total) *total = p.off + p.size;
            uint32_t nx = 0; if (!r.U32(c + 0x40, &nx)) break; c = nx;
        }
    }
    static void Run(EngineLink& eng, uint32_t pawn) {
        auto& r = eng.refl();
        const uint32_t moveCls = r.FindClass("TdMove");
        const uint32_t move = moveCls ? r.FindInstanceDerived(moveCls) : 0;
        const uint32_t fn = moveCls ? r.FindFunction(moveCls, "MovementTrace") : 0;
        MEVR_TLOG("[trace] TdMove cls=%08x инстанс=%08x (%s) MovementTrace fn=%08x", moveCls, move, r.ClassName(move).c_str(), fn);
        if (!move || !fn) return;
        uint32_t flags = 0, vt = 0, pe = 0, pawnVt = 0, pawnPe = 0; uint16_t inat = 0xFFFF;
        r.U32(fn + 0x90, &flags); r.ReadBytes(fn + 0x94, &inat, 2);
        r.U32(move, &vt); r.U32(vt + 61 * 4, &pe);
        r.U32(pawn, &pawnVt); r.U32(pawnVt + 61 * 4, &pawnPe);
        MEVR_TLOG("[trace] flags=%08x iNative=%u vtbl[61]: TdMove=%08x (апстрим 0114AB80) pawn=%08x (апстрим 00B8E5D0) Func=%08x", flags, (unsigned)inat, pe, pawnPe, r.FuncPtr(fn));
        std::vector<Param> ps; int total = 0; Walk(eng, fn, &ps, &total);
        for (const auto& p : ps) MEVR_TLOG("[trace]   param %-14s %-16s off=%d size=%d", p.name.c_str(), p.cls.c_str(), p.off, p.size);
        auto find = [&](const char* n) { for (const auto& p : ps) if (p.name == n) return p.off; return -1; };
        const int oHL = find("HitLocation"), oHN = find("HitNormal"), oEnd = find("End"), oSt = find("Start"), oEx = find("Extent"), oRet = find("ReturnValue");
        if (oHL < 0 || oHN < 0 || oEnd < 0 || oSt < 0 || oEx < 0 || oRet < 0 || total <= 0 || total > 256) { MEVR_TLOG("[trace] раскладка параметров не разобрана (total=%d)", total); return; }
        if (pe != 0x0114AB80u) { MEVR_TLOG("[trace] vtbl[61] не совпал с апстримом — вызов отменён"); return; }
        float loc[3]; if (!r.ReadBytes(pawn + eng.locOffset(), loc, 12)) return;
        struct Res { bool ok = false, ret = false; float hl[3] = {}, hn[3] = {}; bool untouched = false; };
        auto trace = [&](const float s[3], const float e[3], const float ex[3]) {
            Res res; unsigned char buf[256]; std::memset(buf, 0xCD, sizeof buf);
            std::memcpy(buf + oSt, s, 12); std::memcpy(buf + oEnd, e, 12); std::memcpy(buf + oEx, ex, 12);
            res.ok = Call(reinterpret_cast<void*>(static_cast<uintptr_t>(pe)), move, fn, buf);
            if (!res.ok) return res;
            std::memcpy(res.hl, buf + oHL, 12); std::memcpy(res.hn, buf + oHN, 12);
            uint32_t rv = 0; std::memcpy(&rv, buf + oRet, 4); res.ret = (rv & 1u) != 0;
            uint32_t hl0; std::memcpy(&hl0, buf + oHL, 4); res.untouched = (hl0 == 0xCDCDCDCDu);
            return res;
        };
        const float zero[3] = {2.f, 2.f, 2.f};   // нулевой Extent функция отвергает без записи результата (измерено 2026-10-15)
        const float zero0[3] = {0, 0, 0};
        {   // вниз
            float s[3] = {loc[0], loc[1], loc[2]}, e[3] = {loc[0], loc[1], loc[2] - 300.f};
            Res a = trace(s, e, zero);
            MEVR_TLOG("[trace] ВНИЗ от (%.1f,%.1f,%.1f): ok=%d ret=%d untouched=%d hit=(%.2f,%.2f,%.2f) n=(%.3f,%.3f,%.3f)", loc[0], loc[1], loc[2], (int)a.ok, (int)a.ret, (int)a.untouched, a.hl[0], a.hl[1], a.hl[2], a.hn[0], a.hn[1], a.hn[2]);
        }
        {   // контроль: нулевой Extent
            float s[3] = {loc[0], loc[1], loc[2]}, e[3] = {loc[0], loc[1], loc[2] - 300.f};
            Res a = trace(s, e, zero0);
            MEVR_TLOG("[trace] ВНИЗ Extent=0: ok=%d ret=%d untouched=%d", (int)a.ok, (int)a.ret, (int)a.untouched);
        }
        {   // вверх (контроль)
            float s[3] = {loc[0], loc[1], loc[2] + 50.f}, e[3] = {loc[0], loc[1], loc[2] + 4000.f};
            Res a = trace(s, e, zero);
            MEVR_TLOG("[trace] ВВЕРХ: ok=%d ret=%d untouched=%d hit=(%.2f,%.2f,%.2f)", (int)a.ok, (int)a.ret, (int)a.untouched, a.hl[0], a.hl[1], a.hl[2]);
        }
        for (int hz = 0; hz < 3; ++hz)
            for (int k = 0; k < 8; ++k) {   // веер 15 м: уровень груди и колена
                const float ang = k * 0.785398f, z = loc[2] - (hz == 0 ? 0.f : hz == 1 ? 50.f : 75.f);
                float s[3] = {loc[0], loc[1], z}, e[3] = {loc[0] + 3000.f * std::cos(ang), loc[1] + 3000.f * std::sin(ang), z};
                Res a = trace(s, e, zero);
                if (a.ret) MEVR_TLOG("[trace] веер h%d %d: ret=1 дальность %.0f n=(%.2f,%.2f,%.2f)", hz, k, std::sqrt((a.hl[0] - loc[0]) * (a.hl[0] - loc[0]) + (a.hl[1] - loc[1]) * (a.hl[1] - loc[1])), a.hn[0], a.hn[1], a.hn[2]);
                else MEVR_TLOG("[trace] веер h%d %d: нет попадания", hz, k);
            }
        {   // лучи в реальные актёры уровня: ближайшие StaticMeshActor/InterpActor/BlockingVolume по Location
            struct Cand { float d; uint32_t o; float p[3]; std::string cls; };
            std::vector<Cand> cs; const uint32_t n = r.NumObjects();
            for (uint32_t i = 0; i < n; ++i) {
                const uint32_t o = r.Obj(i); if (!o) continue;
                const std::string cn = r.ClassName(o);
                if (cn != "StaticMeshActor" && cn != "InterpActor" && cn != "BlockingVolume" && cn != "TdLadderVolume" && cn != "StaticMeshCollectionActor") continue;
                if (r.ObjName(o).rfind("Default__", 0) == 0) continue;
                float p[3]; if (!r.ReadBytes(o + eng.locOffset(), p, 12)) continue;
                const float dx = p[0] - loc[0], dy = p[1] - loc[1], dz = p[2] - loc[2], d = std::sqrt(dx * dx + dy * dy + dz * dz);
                if (!(d > 120.f && d < 6000.f)) continue;
                Cand c; c.d = d; c.o = o; std::memcpy(c.p, p, 12); c.cls = cn; cs.push_back(c);
            }
            std::sort(cs.begin(), cs.end(), [](const Cand& a, const Cand& b) { return a.d < b.d; });
            MEVR_TLOG("[trace] актёров-кандидатов: %d", (int)cs.size());
            for (size_t i = 0; i < cs.size() && i < 8; ++i) {
                float s[3] = {loc[0], loc[1], loc[2]}, e[3] = {cs[i].p[0], cs[i].p[1], cs[i].p[2]};
                Res a = trace(s, e, zero);
                const float dh = std::sqrt((a.hl[0] - loc[0]) * (a.hl[0] - loc[0]) + (a.hl[1] - loc[1]) * (a.hl[1] - loc[1]) + (a.hl[2] - loc[2]) * (a.hl[2] - loc[2]));
                MEVR_TLOG("[trace] -> %s %s d=%.0f at (%.0f,%.0f,%.0f): ret=%d путь до попадания %.0f n=(%.2f,%.2f,%.2f)", cs[i].cls.c_str(), r.ObjName(cs[i].o).c_str(), cs[i].d, cs[i].p[0], cs[i].p[1], cs[i].p[2], (int)a.ret, a.ret ? dh : -1.f, a.hn[0], a.hn[1], a.hn[2]);
            }
        }
        {   // семантика: старт внутри геометрии / нулевая длина / FindClosest
            const float ex[3] = {2.f, 2.f, 2.f};
            struct Case { const char* n; float s[3], e[3]; };
            const Case cs[] = {
                {"старт внутри пола, вниз", {loc[0], loc[1], 3.f}, {loc[0], loc[1], -50.f}},
                {"старт внутри пола, вверх (выйти)", {loc[0], loc[1], 3.f}, {loc[0], loc[1], 60.f}},
                {"нулевая длина над полом", {loc[0], loc[1], 50.f}, {loc[0], loc[1], 50.f}},
                {"нулевая длина внутри пола", {loc[0], loc[1], 3.f}, {loc[0], loc[1], 3.f}},
                {"1 мм вниз над полом (7.5)", {loc[0], loc[1], 7.5f}, {loc[0], loc[1], 7.0f}},
                {"касание: 8.0 -> 7.0", {loc[0], loc[1], 8.f}, {loc[0], loc[1], 7.f}},
                {"старт касанием 7.0 -> вглубь 6.0", {loc[0], loc[1], 7.f}, {loc[0], loc[1], 6.f}},
                {"старт касанием 7.0 -> вбок 100", {loc[0], loc[1], 7.f}, {loc[0] + 100.f, loc[1], 7.f}},
                {"старт 7.2 -> вбок (над полом)", {loc[0], loc[1], 7.2f}, {loc[0] + 100.f, loc[1], 7.2f}},
                {"вниз с 100 до -100 (сквозь пол)", {loc[0], loc[1], 100.f}, {loc[0], loc[1], -100.f}},
            };
            for (const auto& c : cs) {
                Res a = trace(c.s, c.e, ex);
                MEVR_TLOG("[trace] кейс «%s»: ok=%d ret=%d untouched=%d hit=(%.2f,%.2f,%.2f) n=(%.2f,%.2f,%.2f)", c.n, (int)a.ok, (int)a.ret, (int)a.untouched, a.hl[0], a.hl[1], a.hl[2], a.hn[0], a.hn[1], a.hn[2]);
            }
        }
        {   // таблица: старт z0 -> конец z1 при Extent e: что возвращает MovementTrace (пол: верх z=5)
            const float exs[] = {1.f, 2.f, 4.f};
            const float z0s[] = {30.f, 15.f, 12.f, 10.f, 9.f, 8.f, 7.f, 6.f};
            const float z1s[] = {-50.f, 0.f, 3.f};
            for (float e : exs) for (float z0 : z0s) {
                char line[400]; int n = 0; n += snprintf(line + n, sizeof line - n, "e=%.0f z0=%5.1f:", e, z0);
                for (float z1 : z1s) {
                    const float ex3[3] = {e, e, e}, s[3] = {loc[0], loc[1], z0}, en[3] = {loc[0], loc[1], z1};
                    Res a = trace(s, en, ex3);
                    n += snprintf(line + n, sizeof line - n, "  ->%5.1f: %s", z1, a.ret ? "" : "нет");
                    if (a.ret) n += snprintf(line + n, sizeof line - n, "z=%.2f", a.hl[2]);
                }
                MEVR_TLOG("[trace] таблица %s", line);
            }
        }
        {   // с объёмом (капсула ME ≈ 34x34x?): вниз с Extent
            float ex[3] = {34.f, 34.f, 10.f}, s[3] = {loc[0], loc[1], loc[2]}, e[3] = {loc[0], loc[1], loc[2] - 300.f};
            Res a = trace(s, e, ex);
            MEVR_TLOG("[trace] ВНИЗ с Extent(34,34,10): ok=%d ret=%d hit z=%.2f", (int)a.ok, (int)a.ret, a.hl[2]);
        }
        {   // тонкий луч: старт чуть выше пола, чтобы не начинать внутри капсулы игрока
            float s[3] = {loc[0] + 60.f, loc[1], loc[2]}, e[3] = {loc[0] + 60.f, loc[1], loc[2] - 300.f};
            Res a = trace(s, e, zero);
            MEVR_TLOG("[trace] ВНИЗ в стороне (+60): ret=%d hit z=%.2f n=(%.3f,%.3f,%.3f)", (int)a.ret, a.hl[2], a.hn[0], a.hn[1], a.hn[2]);
        }
        {   // время
            LARGE_INTEGER f, t0, t1; QueryPerformanceFrequency(&f);
            std::vector<double> us; us.reserve(2000);
            float s[3] = {loc[0], loc[1], loc[2]}, e[3] = {loc[0], loc[1], loc[2] - 300.f};
            int faults = 0;
            for (int i = 0; i < 2000; ++i) {
                QueryPerformanceCounter(&t0); Res a = trace(s, e, zero); QueryPerformanceCounter(&t1);
                if (!a.ok) ++faults;
                us.push_back((t1.QuadPart - t0.QuadPart) * 1e6 / (double)f.QuadPart);
            }
            std::sort(us.begin(), us.end());
            double tot = 0; for (double v : us) tot += v; MEVR_TLOG("[trace] среднее %.1f мкс", tot / us.size());
            MEVR_TLOG("[trace] время вызова: медиана %.1f мкс, p95 %.1f, макс %.1f, сбоев %d из 2000", us[us.size() / 2], us[us.size() * 95 / 100], us.back(), faults);
        }
    }
};
}  // namespace mevr_game
