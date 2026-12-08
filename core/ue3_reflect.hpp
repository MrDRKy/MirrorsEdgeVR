#pragma once
// Чтение объектов UE3 (Mirror's Edge, build 3716, 32-бит) без SDK: GNames/GObjects -> классы, свойства, экземпляры.
// Память абстрагирована (Mem::Read), поэтому тот же код работает in-process (прокси) и в тестах на синтетической «куче».
// Раскладка проверена на живом процессе 2026-10-14 (docs/ME_ENGINE_ACCESS_2026_10_14.md).
#include <chrono>
#include <cstdint>
#include <algorithm>
#include <cstring>
#include <string>
#include <unordered_map>
#include <vector>
namespace mevr::ue3 {
struct Layout {
    uint32_t gnames_arr = 0x0204E7D8, gobjects_arr = 0x0204A344;   // TArray {Data, Num, Max}
    uint32_t name_text = 0x10;                                      // FNameEntry: текст UTF-16 со смещения 0x10
    uint32_t o_outer = 0x28, o_name = 0x2C, o_class = 0x34, o_index = 0x04;
    uint32_t f_next = 0x40, s_super = 0x3C, s_children = 0x4C, p_elem_size = 0x48, p_offset = 0x64, p_bitmask = 0x84, u_func = 0xAC;   // p_bitmask: UBoolProperty::BitMask
    uint32_t p_struct = 0; // Explicit build-specific link offset; unknown by default.
};
template <class Mem>
class Reflect {
public:
    Reflect(const Mem& m, Layout l = {}) : m_(m), L_(l) {}
    bool U32(uint32_t a, uint32_t* v) const { return a >= 0x10000 && m_.Read(a, v, 4); }
    // Перечитать заголовки TArray: массивы растут и переезжают при загрузке уровней.
    bool Refresh() {
        if (!U32(L_.gnames_arr, &gn_data_) || !U32(L_.gnames_arr + 4, &gn_num_)) return false;
        if (!U32(L_.gobjects_arr, &go_data_) || !U32(L_.gobjects_arr + 4, &go_num_)) return false;
        return gn_num_ >= 100 && gn_num_ <= 4000000 && go_num_ >= 100 && go_num_ <= 4000000;
    }
    bool Init() {
        ok_ = false;
        if (!Refresh()) return false;
        if (Name(0) != "None") return false;
        uint32_t p = Obj(1), idx = 0;   // GObjects[i]->Index == i
        if (!p || !U32(p + L_.o_index, &idx) || idx != 1) return false;
        ok_ = true;
        return true;
    }
    bool Ok() const { return ok_; }
    uint32_t NumObjects() const { return go_num_; }
    std::string Name(uint32_t idx) const {
        if (idx >= gn_num_) return {};
        uint32_t e = 0;
        if (!U32(gn_data_ + 4 * idx, &e) || !e) return {};
        std::string s;
        char16_t c = 0;
        for (int i = 0; i < 128; ++i) {
            if (!m_.Read(e + L_.name_text + 2 * i, &c, 2) || c == 0) break;
            s.push_back(c < 128 ? (char)c : '?');
        }
        return s;
    }
    // Индексы имён (FName.Index) по тексту, без учёта регистра: один проход по GNames на все имена сразу; 0 — не найдено.
    void FindNameIndices(const char* const* names, uint32_t* out, int count) const {
        for (int i = 0; i < count; ++i) out[i] = 0;
        auto eq = [](const std::string& a, const char* s) { size_t n = std::strlen(s); if (a.size() != n) return false; for (size_t i = 0; i < n; ++i) if (std::tolower((unsigned char)a[i]) != std::tolower((unsigned char)s[i])) return false; return true; };
        for (uint32_t idx = 1; idx < gn_num_; ++idx) {
            const std::string s = Name(idx); if (s.empty() || s.size() > 24) continue;
            for (int i = 0; i < count; ++i) if (!out[i] && eq(s, names[i])) out[i] = idx;
        }
    }
    uint32_t Obj(uint32_t i) const { uint32_t p = 0; return (i < go_num_ && U32(go_data_ + 4 * i, &p)) ? p : 0; }
    uint32_t Outer(uint32_t o) const { uint32_t v = 0; return U32(o + L_.o_outer, &v) ? v : 0; }
    uint32_t ClassOf(uint32_t o) const { uint32_t v = 0; return U32(o + L_.o_class, &v) ? v : 0; }
    // Diagnostic read only. Caller confirms the build-specific p_struct offset;
    // the returned descriptor still needs its expected name/Outer/field bounds checked.
    uint32_t LinkedStruct(uint32_t property) {
        if (!ok_ || !L_.p_struct || L_.p_struct > 0x1000) return 0;
        auto alive = [&](uint32_t object) {
            const uint32_t last = (std::max)({L_.o_index, L_.o_name, L_.o_class, L_.p_struct, L_.s_super});
            if (object < 0x10000 || uint64_t(object) + last + 4 > 0x100000000ull) return false;
            uint32_t index = 0;
            if (!U32(object + L_.o_index, &index) || index >= go_num_ || Obj(index) != object) return false;
            const auto name = ObjName(object);
            return !name.empty() && name.rfind("Default__", 0) != 0;
        };
        auto liveType = [&](uint32_t cls, uint32_t base) {
            for (int depth = 0; cls && depth < 40; ++depth) {
                if (!alive(cls)) return false;
                if (cls == base) return true;
                if (!U32(cls + L_.s_super, &cls)) return false;
            }
            return false;
        };
        if (!alive(property)) return 0;
        const uint32_t propClass = FindClass("StructProperty"), structClass = FindClass("ScriptStruct");
        if (!propClass || !structClass || !alive(propClass) || !alive(structClass) || !liveType(ClassOf(property), propClass)) return 0;
        uint32_t descriptor = 0;
        if (!U32(property + L_.p_struct, &descriptor) || !alive(descriptor) || !liveType(ClassOf(descriptor), structClass)) return 0;
        return descriptor;
    }
    std::string ObjName(uint32_t o) const { uint32_t i = 0; return (o && U32(o + L_.o_name, &i)) ? Name(i) : std::string(); }
    std::string InstanceName(uint32_t object) const {
        std::string name = ObjName(object);
        uint32_t number = 0;
        if (!name.empty() && U32(object + L_.o_name + 4, &number) && number > 0)
            name += "_" + std::to_string(number - 1);
        return name;
    }
    std::string ClassName(uint32_t o) const { return ObjName(ClassOf(o)); }
    // Класс по имени (объект с Class.Name == "Class"); карта строится один раз.
    uint32_t FindClass(const std::string& name) {
        if (!classes_built_) {
            for (uint32_t i = 0; i < go_num_; ++i) {
                uint32_t p = Obj(i);
                if (!p) continue;
                if (ClassName(p) == "Class") classes_.emplace(ObjName(p), p);
            }
            classes_built_ = true; classes_n_ = go_num_;
        }
        auto it = classes_.find(name);
        if (it == classes_.end() && classes_n_ != go_num_ && RebuildAllowed(name)) {   // с момента сборки карты подгрузились объекты — собрать заново
            classes_built_ = false; classes_.clear();
            return FindClass(name);
        }
        return it == classes_.end() ? 0 : it->second;
    }
    // Объект свойства по имени (по цепочке SuperField); 0 если нет.
    struct Member { std::string name, cls; uint32_t off = 0, size = 0, mask = 0; };
    // Все поля структуры/класса (только его собственные дети, без Super): имя, класс свойства, смещение, размер элемента, маска bool.
    std::vector<Member> Members(uint32_t cls) const {
        std::vector<Member> r; uint32_t c = 0; U32(cls + L_.s_children, &c);
        for (int n = 0; c && n < 512; ++n) {
            Member m; m.name = ObjName(c); m.cls = ClassName(c);
            if (m.cls.find("Property") != std::string::npos) { U32(c + L_.p_offset, &m.off); U32(c + L_.p_elem_size, &m.size); if (m.cls == "BoolProperty") U32(c + L_.p_bitmask, &m.mask); r.push_back(m); }
            uint32_t nx = 0; if (!U32(c + L_.f_next, &nx)) break; c = nx;
        }
        return r;
    }
    // 07.12: поиск поля/функции по имени обходит сотни полей со сборкой строк; в сканах объектов (двери, стекло, цели)
    // это давало провалы кадра ~28 мс. Результат запоминается по (класс, имя) и сверяется дёшево: FName класса и найденного поля.
    uint32_t FindProp(uint32_t cls, const std::string& prop) const { return Memo(0, cls, prop, [&] { return FindPropSlow(cls, prop); }); }
    uint32_t FindPropSlow(uint32_t cls, const std::string& prop) const {
        for (int depth = 0; cls && depth < 40; ++depth) {
            uint32_t c = 0;
            U32(cls + L_.s_children, &c);
            for (int n = 0; c && n < 20000; ++n) {
                if (ObjName(c) == prop && ClassName(c).find("Property") != std::string::npos) return c;
                uint32_t nx = 0;
                if (!U32(c + L_.f_next, &nx)) break;
                c = nx;
            }
            uint32_t sup = 0;
            if (!U32(cls + L_.s_super, &sup)) break;
            cls = sup;
        }
        return 0;
    }
    // Смещение свойства (по цепочке SuperField); -1 если нет.
    int PropOffset(uint32_t cls, const std::string& prop) const {
        const uint32_t c = FindProp(cls, prop); uint32_t off = 0;
        return (c && U32(c + L_.p_offset, &off)) ? (int)off : -1;
    }
    // UFunction по имени в классе и его предках; 0 если нет. Func (нативный exec / ProcessInternal) лежит в UFunction + u_func.
    uint32_t FindFunction(uint32_t cls, const std::string& name) const { return Memo(1, cls, name, [&] { return FindFunctionSlow(cls, name); }); }
    uint32_t FindFunctionSlow(uint32_t cls, const std::string& name) const {
        for (int depth = 0; cls && depth < 40; ++depth) {
            uint32_t c = 0;
            U32(cls + L_.s_children, &c);
            for (int n = 0; c && n < 20000; ++n) {
                if (ObjName(c) == name && ClassName(c) == "Function") return c;
                uint32_t nx = 0;
                if (!U32(c + L_.f_next, &nx)) break;
                c = nx;
            }
            uint32_t sup = 0;
            if (!U32(cls + L_.s_super, &sup)) break;
            cls = sup;
        }
        return 0;
    }
    uint32_t FuncPtr(uint32_t fn) const { uint32_t v = 0; return (fn && U32(fn + L_.u_func, &v)) ? v : 0; }
    // Первый живой экземпляр класса (не Default__*).
    uint32_t FindInstance(const std::string& cls) const {
        for (uint32_t i = 0; i < go_num_; ++i) {
            uint32_t p = Obj(i);
            if (!p || ClassName(p) != cls) continue;
            if (ObjName(p).rfind("Default__", 0) == 0) continue;
            return p;
        }
        return 0;
    }
    // Класс cls равен base или наследует от него (по цепочке SuperField).
    bool IsA(uint32_t cls, uint32_t base) const {
        for (int i = 0; cls && i < 40; ++i) {
            if (cls == base) return true;
            uint32_t sup = 0;
            if (!U32(cls + L_.s_super, &sup)) return false;
            cls = sup;
        }
        return false;
    }
    // Первый живой экземпляр класса base или его наследника (не Default__*): у игрока в разных уровнях разные подклассы.
    uint32_t FindInstanceDerived(uint32_t base) const {
        for (uint32_t i = 0; i < go_num_; ++i) {
            uint32_t p = Obj(i);
            if (!p || !IsA(ClassOf(p), base)) continue;
            if (ObjName(p).rfind("Default__", 0) == 0) continue;
            return p;
        }
        return 0;
    }
    // Bool-свойство экземпляра: (адрес dword, маска бита); false если не найдено/не bool.
    bool BoolLoc(uint32_t inst, uint32_t cls, const std::string& prop, uint32_t* addr, uint32_t* mask) const {
        const uint32_t p = FindProp(cls, prop);
        uint32_t off = 0, m = 0;
        if (!p || ClassName(p) != "BoolProperty" || !U32(p + L_.p_offset, &off) || !U32(p + L_.p_bitmask, &m) || !m) return false;
        *addr = inst + off; *mask = m;
        return true;
    }
    bool ReadBytes(uint32_t a, void* d, uint32_t n) const { return m_.Read(a, d, n); }
private:
    const Mem& m_;
    Layout L_;
    uint32_t gn_data_ = 0, gn_num_ = 0, go_data_ = 0, go_num_ = 0;
    bool ok_ = false;
    std::unordered_map<std::string, uint32_t> classes_;
    bool classes_built_ = false;
    uint32_t classes_n_ = 0;
public:
    // Пересборка карты классов обходит весь GObjects (~20 мс). Отсутствующее имя, которое ищут каждые 0.4 с,
    // раньше перестраивало её на каждом вызове; теперь не чаще раза в 5 с, а имя запоминается для диагностики.
    long classRebuilds = 0, classMissSkipped = 0; std::string lastMissName;
private:
    std::chrono::steady_clock::time_point lastRebuild_{};
    struct MemoVal { uint32_t clsName = 0, obj = 0, objName = 0, goNum = 0; };
    mutable std::unordered_map<std::string, MemoVal> memo_;
    template <class F> uint32_t Memo(int kind, uint32_t cls, const std::string& name, F&& slow) const {
        uint32_t cn = 0; if (!cls || !U32(cls + L_.o_name, &cn)) return slow();
        std::string key(reinterpret_cast<const char*>(&cls), 4); key.push_back(char('0' + kind)); key += name;
        const auto it = memo_.find(key);
        if (it != memo_.end() && it->second.clsName == cn) {
            const MemoVal& m = it->second;
            if (!m.obj) { if (m.goNum == go_num_) return 0; }   // промах верен, пока не подгрузились объекты
            else { uint32_t on = 0; if (U32(m.obj + L_.o_name, &on) && on == m.objName) return m.obj; }
        }
        if (memo_.size() > 8192) memo_.clear();
        MemoVal v; v.clsName = cn; v.goNum = go_num_; v.obj = slow(); if (v.obj) U32(v.obj + L_.o_name, &v.objName);
        memo_[key] = v; return v.obj;
    }
    bool RebuildAllowed(const std::string& name) {
        const auto now = std::chrono::steady_clock::now(); lastMissName = name;
        if (lastRebuild_.time_since_epoch().count() != 0 && now - lastRebuild_ < std::chrono::seconds(5)) { ++classMissSkipped; return false; }
        lastRebuild_ = now; ++classRebuilds; return true;
    }
};
}  // namespace mevr::ue3
