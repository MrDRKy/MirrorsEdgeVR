#include "harness.hpp"
#include "../core/ue3_reflect.hpp"
#include <vector>
#include <string>
namespace {
// Синтетическая «куча»: плоский буфер по базовому адресу 0x10000.
struct Heap {
    static constexpr uint32_t kBase = 0x10000;
    std::vector<uint8_t> b = std::vector<uint8_t>(1 << 20);
    bool Read(uint32_t a, void* d, uint32_t n) const {
        if (a < kBase || (uint64_t)a - kBase + n > b.size()) return false;
        std::memcpy(d, &b[a - kBase], n);
        return true;
    }
    void W32(uint32_t a, uint32_t v) { std::memcpy(&b[a - kBase], &v, 4); }
    void WF(uint32_t a, float v) { std::memcpy(&b[a - kBase], &v, 4); }
};
struct World {
    Heap h;
    mevr::ue3::Layout L;
    uint32_t next_obj = 0x20000, next_name = 0x18000;
    std::vector<uint32_t> objs, names;
    World() {
        L.gnames_arr = 0x11000;
        L.gobjects_arr = 0x11020;
        names.assign(200, 0);
        objs.assign(200, 0);
        for (int i = 0; i < 200; ++i) Name(i, i == 0 ? "None" : "N" + std::to_string(i));
    }
    void Name(int idx, const std::string& s) {
        uint32_t e = next_name;
        next_name += 0x80;
        h.W32(e, idx);
        for (size_t i = 0; i <= s.size(); ++i) {
            char16_t c = i < s.size() ? (char16_t)s[i] : 0;
            std::memcpy(&h.b[e + L.name_text - Heap::kBase + 2 * i], &c, 2);
        }
        names[idx] = e;
    }
    uint32_t Obj(int index, int nameIdx, uint32_t cls, uint32_t outer) {
        uint32_t o = next_obj;
        next_obj += 0x200;
        h.W32(o + L.o_index, index);
        h.W32(o + L.o_name, nameIdx);
        h.W32(o + L.o_class, cls);
        h.W32(o + L.o_outer, outer);
        objs[index] = o;
        return o;
    }
    void Publish() {
        const uint32_t nd = 0x12000, od = 0x13000;
        for (size_t i = 0; i < names.size(); ++i) h.W32(nd + 4 * i, names[i]);
        for (size_t i = 0; i < objs.size(); ++i) h.W32(od + 4 * i, objs[i]);
        h.W32(L.gnames_arr, nd);
        h.W32(L.gnames_arr + 4, (uint32_t)names.size());
        h.W32(L.gobjects_arr, od);
        h.W32(L.gobjects_arr + 4, (uint32_t)objs.size());
    }
};
}  // namespace
TEST(ue3_reflect_linked_struct_uses_explicit_typed_live_reference) {
    World w;auto& L=w.L;L.p_struct=0x84;
    w.Name(1,"Class");w.Name(2,"ScriptStruct");w.Name(3,"StructProperty");w.Name(4,"FloatProperty");
    w.Name(5,"Camera");w.Name(6,"ViewTarget");w.Name(7,"TViewTarget");w.Name(8,"DerivedStruct");w.Name(9,"Default__TViewTarget");
    const auto meta=w.Obj(1,1,0,0);w.h.W32(meta+L.o_class,meta);
    const auto ss=w.Obj(2,2,meta,0),sp=w.Obj(3,3,meta,0),fp=w.Obj(4,4,meta,0),camera=w.Obj(5,5,meta,0);
    const auto prop=w.Obj(6,6,sp,camera),target=w.Obj(7,7,ss,camera),decoy=w.Obj(8,7,ss,camera),derived=w.Obj(9,8,meta,0);
    w.h.W32(derived+L.s_super,ss);w.h.W32(prop+L.p_struct,target);w.Publish();
    mevr::ue3::Reflect<Heap> r(w.h,L);CHECK(r.Init());CHECK(r.LinkedStruct(prop)==target);CHECK(r.LinkedStruct(prop)!=decoy);
    w.h.W32(target+L.o_class,derived);CHECK(r.LinkedStruct(prop)==target);w.h.W32(target+L.o_class,ss);
    w.h.W32(target+L.o_class,derived);w.objs[9]=0;w.Publish();CHECK(r.LinkedStruct(prop)==0);
    w.objs[9]=derived;w.Publish();w.h.W32(target+L.o_class,ss);
    const auto derivedProperty=w.Obj(10,8,meta,0);w.h.W32(derivedProperty+L.s_super,sp);w.Publish();
    w.h.W32(prop+L.o_class,derivedProperty);CHECK(r.LinkedStruct(prop)==target);
    w.objs[10]=0;w.Publish();CHECK(r.LinkedStruct(prop)==0);w.h.W32(prop+L.o_class,sp);
    const auto middle=w.Obj(11,8,meta,0);w.h.W32(middle+L.s_super,ss);w.h.W32(derived+L.s_super,middle);w.h.W32(target+L.o_class,derived);w.Publish();
    CHECK(r.LinkedStruct(prop)==target);w.objs[11]=0;w.Publish();CHECK(r.LinkedStruct(prop)==0);
    w.h.W32(derived+L.s_super,ss);w.h.W32(target+L.o_class,ss);
    auto unknown=L;unknown.p_struct=0;mevr::ue3::Reflect<Heap> u(w.h,unknown);CHECK(u.Init());CHECK(u.LinkedStruct(prop)==0);
    unknown.p_struct=0x1001;mevr::ue3::Reflect<Heap> huge(w.h,unknown);CHECK(huge.Init());CHECK(huge.LinkedStruct(prop)==0);
    w.h.W32(prop+L.o_index,199);CHECK(r.LinkedStruct(prop)==0);w.h.W32(prop+L.o_index,6);
    w.h.W32(target+L.o_index,199);CHECK(r.LinkedStruct(prop)==0);w.h.W32(target+L.o_index,7);
    w.h.W32(prop+L.o_class,fp);CHECK(r.LinkedStruct(prop)==0);w.h.W32(prop+L.o_class,sp);
    w.h.W32(target+L.o_class,meta);CHECK(r.LinkedStruct(prop)==0);w.h.W32(target+L.o_class,ss);
    w.h.W32(prop+L.p_struct,0);CHECK(r.LinkedStruct(prop)==0);
    w.h.W32(prop+L.p_struct,0xffffffffu);CHECK(r.LinkedStruct(prop)==0);w.h.W32(prop+L.p_struct,target);
    w.h.W32(target+L.o_name,9);CHECK(r.LinkedStruct(prop)==0);w.h.W32(target+L.o_name,7);
    w.h.W32(prop+L.o_name,9);CHECK(r.LinkedStruct(prop)==0);w.h.W32(prop+L.o_name,6);
    mevr::ue3::Reflect<Heap> notInitialized(w.h,L);CHECK(notInitialized.LinkedStruct(prop)==0);
    CHECK(r.LinkedStruct(0)==0);CHECK(r.LinkedStruct(0xfffffffcu)==0);
}
TEST(ue3_reflect_finds_class_property_offset_and_live_instance) {
    World w;
    auto& L = w.L;
    w.Name(1, "Class"); w.Name(2, "Actor"); w.Name(3, "Pawn"); w.Name(4, "Location");
    w.Name(5, "VectorProperty"); w.Name(6, "Hero"); w.Name(7, "Default__Pawn"); w.Name(8, "Velocity");
    uint32_t clsClass = w.Obj(1, 1, 0, 0);
    w.h.W32(clsClass + L.o_class, clsClass);
    uint32_t actor = w.Obj(2, 2, clsClass, 0), pawn = w.Obj(3, 3, clsClass, 0);
    uint32_t vecProp = w.Obj(5, 5, clsClass, 0);
    uint32_t prop = w.Obj(4, 4, vecProp, actor);
    w.h.W32(prop + L.p_offset, 0xE8);
    uint32_t prop2 = w.Obj(6, 8, vecProp, actor);
    w.h.W32(prop2 + L.p_offset, 0x100);
    w.h.W32(actor + L.s_children, prop);
    w.h.W32(prop + L.f_next, prop2);
    w.h.W32(pawn + L.s_super, actor);
    w.Obj(7, 7, pawn, 0);                       // Default__Pawn
    uint32_t hero = w.Obj(8, 6, pawn, 0);
    w.h.WF(hero + 0xE8, 12.5f);
    w.Publish();
    mevr::ue3::Reflect<Heap> r(w.h, L);
    CHECK(r.Init());
    CHECK(r.FindClass("Pawn") == pawn);
    CHECK(r.PropOffset(pawn, "Location") == 0xE8);   // по цепочке SuperField
    CHECK(r.PropOffset(pawn, "Velocity") == 0x100);
    CHECK(r.PropOffset(pawn, "Nope") == -1);
    CHECK(r.FindInstance("Pawn") == hero);
    CHECK(r.IsA(pawn, actor));
    CHECK(!r.IsA(actor, pawn));
    CHECK(r.FindInstanceDerived(actor) == hero);          // экземпляр Pawn (наследник Actor); сами классы — не Actor-экземпляры           // Default__Pawn пропущен
    float f = 0;
    CHECK(r.ReadBytes(hero + 0xE8, &f, 4));
    CHECK_NEAR(f, 12.5f, 1e-6);
}
// 07.12 лаги: поиск поля по имени запоминается; кэш не должен отдавать устаревшее (поле переименовано/класс сменился/подгрузились объекты)
TEST(ue3_reflect_member_memo_revalidates) {
    World w; auto& L = w.L;
    w.Name(1, "Class"); w.Name(2, "Actor"); w.Name(3, "Pawn"); w.Name(4, "Location"); w.Name(5, "VectorProperty"); w.Name(8, "Velocity"); w.Name(9, "Other");
    const uint32_t clsClass = w.Obj(1, 1, 0, 0); w.h.W32(clsClass + L.o_class, clsClass);
    const uint32_t actor = w.Obj(2, 2, clsClass, 0), pawn = w.Obj(3, 3, clsClass, 0), vecProp = w.Obj(5, 5, clsClass, 0);
    const uint32_t prop = w.Obj(4, 4, vecProp, actor); w.h.W32(prop + L.p_offset, 0xE8);
    w.h.W32(actor + L.s_children, prop); w.h.W32(pawn + L.s_super, actor); w.Publish();
    mevr::ue3::Reflect<Heap> r(w.h, L); CHECK(r.Init());
    CHECK(r.PropOffset(pawn, "Location") == 0xE8);
    w.h.W32(prop + L.p_offset, 0xF0); CHECK(r.PropOffset(pawn, "Location") == 0xF0);   // смещение перечитывается
    w.h.W32(prop + L.o_name, 9); CHECK(r.PropOffset(pawn, "Location") == -1);           // поле переименовано -> кэш сброшен
    CHECK(r.PropOffset(pawn, "Velocity") == -1);
    const uint32_t prop2 = w.Obj(6, 8, vecProp, actor); w.h.W32(prop2 + L.p_offset, 0x100); w.h.W32(prop + L.f_next, prop2);
    w.objs.push_back(0); w.Publish(); CHECK(r.Refresh());                                                     // объекты подгрузились -> промах перепроверяется
    CHECK(r.PropOffset(pawn, "Velocity") == 0x100);
    w.h.W32(pawn + L.o_name, 9); CHECK(r.PropOffset(pawn, "Velocity") == 0x100);          // класс на том же адресе с другим FName -> пересчёт
    uint32_t a = 0, m = 0; CHECK(!r.BoolLoc(0x50000, pawn, "Velocity", &a, &m));          // не bool
}
TEST(ue3_reflect_rejects_garbage_memory) {
    Heap h;
    mevr::ue3::Layout L;
    L.gnames_arr = 0x11000;
    L.gobjects_arr = 0x11020;
    mevr::ue3::Reflect<Heap> r(h, L);
    CHECK(!r.Init());
    Heap h2;
    mevr::ue3::Reflect<Heap> r2(h2, {});   // реальные адреса вне кучи
    CHECK(!r2.Init());
    CHECK(r2.FindClass("X") == 0);
    CHECK(r2.FindInstance("X") == 0);
    CHECK(r2.PropOffset(0, "X") == -1);
}
TEST(ue3_reflect_bool_property_location_and_mask) {
    World w;
    auto& L = w.L;
    w.Name(1, "Class"); w.Name(2, "Mgr"); w.Name(3, "bFlag"); w.Name(4, "BoolProperty"); w.Name(5, "bOther");
    uint32_t clsClass = w.Obj(1, 1, 0, 0);
    w.h.W32(clsClass + L.o_class, clsClass);
    uint32_t mgr = w.Obj(2, 2, clsClass, 0), boolCls = w.Obj(4, 4, clsClass, 0);
    uint32_t flag = w.Obj(3, 3, boolCls, mgr), other = w.Obj(5, 5, w.Obj(6, 3, clsClass, 0), mgr);   // other — не Bool
    w.h.W32(flag + L.p_offset, 0x78);
    w.h.W32(flag + L.p_bitmask, 0x1000);
    w.h.W32(mgr + L.s_children, flag);
    w.h.W32(flag + L.f_next, other);
    uint32_t inst = w.Obj(7, 2, mgr, 0);
    w.Publish();
    mevr::ue3::Reflect<Heap> r(w.h, L);
    CHECK(r.Init());
    uint32_t a = 0, m = 0;
    CHECK(r.BoolLoc(inst, mgr, "bFlag", &a, &m));
    CHECK(a == inst + 0x78); CHECK(m == 0x1000);
    CHECK(!r.BoolLoc(inst, mgr, "bOther", &a, &m));
    CHECK(!r.BoolLoc(inst, mgr, "Nope", &a, &m));
}
TEST(ue3_reflect_finds_function_and_its_exec_pointer_through_super_chain) {
    World w;
    auto& L = w.L;
    w.Name(1, "Class"); w.Name(2, "BasePawn"); w.Name(3, "Update1pArms"); w.Name(4, "Function"); w.Name(5, "ChildPawn"); w.Name(6, "NotFn");
    uint32_t clsClass = w.Obj(1, 1, 0, 0);
    w.h.W32(clsClass + L.o_class, clsClass);
    uint32_t base = w.Obj(2, 2, clsClass, 0), child = w.Obj(5, 5, clsClass, 0), fnCls = w.Obj(4, 4, clsClass, 0);
    uint32_t other = w.Obj(7, 6, clsClass, base);          // тот же родитель, но не Function
    uint32_t fn = w.Obj(6, 3, fnCls, base);
    w.h.W32(fn + L.u_func, 0x00ABCDEF);
    w.h.W32(base + L.s_children, other);
    w.h.W32(other + L.f_next, fn);
    w.h.W32(child + L.s_super, base);
    w.Publish();
    mevr::ue3::Reflect<Heap> r(w.h, L);
    CHECK(r.Init());
    CHECK(r.FindFunction(child, "Update1pArms") == fn);   // по цепочке SuperField
    CHECK(r.FindFunction(child, "NotFn") == 0);            // имя совпало бы, но это не UFunction
    CHECK(r.FuncPtr(fn) == 0x00ABCDEFu);
    CHECK(r.FuncPtr(0) == 0);
}
