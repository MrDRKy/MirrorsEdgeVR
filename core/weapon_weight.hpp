#pragma once
// Вес оружия как сглаживание (docs/specs/ME_WEAPON_SYSTEM_2026_10_29.md §1; числа из TF2VR FUN_18004c840/FUN_18004e130, VR_WEAPONS_GOLD_STANDARD §16.2).
#include "weapon_math.hpp"
#include <cstring>
#include <string>
namespace mevr {

enum class WeaponClass { Light, Medium, Heavy };
struct WeightProfile { double posTau, rotTau; };   // секунды: время сглаживания позиции / поворота

inline WeightProfile WeightFor(WeaponClass c) {
    switch (c) {
        case WeaponClass::Light: return {0.04, 0.06};
        case WeaponClass::Heavy: return {0.09, 0.13};
        default: return {0.065, 0.09};
    }
}

// Класс по имени оружия: списки TF2VR (22 имени) и ME; всё неизвестное — Medium (как «по умолчанию» в TF2VR).
inline WeaponClass ClassifyWeapon(const std::string& name) {
    static const char* const light[] = {"mp_weapon_semipistol", "mp_weapon_autopistol", "mp_weapon_wingman", "mp_weapon_wingman_n",
        "mp_weapon_smart_pistol", "mp_weapon_smart_pistol_og", "mp_weapon_alternator_smg", "mp_weapon_car", "mp_weapon_r97", "mp_weapon_pdw"};
    static const char* const heavy[] = {"mp_weapon_lmg", "mp_weapon_lstar", "mp_weapon_esaw", "mp_weapon_sniper", "mp_weapon_doubletake",
        "mp_weapon_smr", "mp_weapon_epg", "mp_weapon_grenade_launcher", "mp_weapon_mgl", "mp_weapon_rocket_launcher", "mp_weapon_arc_launcher", "mp_weapon_defender"};
    for (auto* n : light) if (name == n) return WeaponClass::Light;
    for (auto* n : heavy) if (name == n) return WeaponClass::Heavy;
    // ME: TdWeapon_Pistol_* лёгкие, TdWeapon_Heavy тяжёлое, TdWeapon_Light (автомат/ружьё) — среднее
    if (name.find("Pistol") != std::string::npos) return WeaponClass::Light;
    if (name.find("Heavy") != std::string::npos) return WeaponClass::Heavy;
    return WeaponClass::Medium;
}

// Экспоненциальное сглаживание позы оружия. alpha = 1 - exp(-dt/tau): не зависит от частоты кадров.
struct WeaponSmoother {
    WeaponClass cls = WeaponClass::Medium;
    double strength = 1.0;         // 0..2, масштаб обоих τ (слайдер «вес»); 0 = без сглаживания
    double rotationScale = 0.25;   // 1 = прежняя инерция вращения, 0 = без задержки вращения
    double twoHandRotScale = 0.65; // двуручно прицел жёстче (TF2VR)
    bool enabled = true;
    wpn::Pose Step(double dt, const wpn::Pose& target, bool twoHanded, bool reset = false) {
        const bool bad = !wpn::Finite(target.pos) || !wpn::Finite(target.rot) || !std::isfinite(dt);
        if (bad) return cur_;                                   // мусор на входе: держим последнее
        const wpn::Pose tgt{target.pos, wpn::Normalize(target.rot)};
        if (reset || !enabled || !have_) { cur_ = tgt; have_ = true; return cur_; }
        if (dt <= 0) return cur_;
        const WeightProfile p = WeightFor(cls);
        const double k = std::clamp(strength, 0.0, 2.0);
        const double pt = p.posTau * k, rt = p.rotTau * k * std::clamp(rotationScale, 0.0, 2.0) * (twoHanded ? twoHandRotScale : 1.0);
        const double ap = pt > 1e-9 ? 1.0 - std::exp(-dt / pt) : 1.0, ar = rt > 1e-9 ? 1.0 - std::exp(-dt / rt) : 1.0;
        cur_.pos = wpn::Lerp(cur_.pos, tgt.pos, ap);
        cur_.rot = wpn::Slerp(cur_.rot, tgt.rot, ar);
        return cur_;
    }
    const wpn::Pose& Current() const { return cur_; }
    void Reset() { have_ = false; }
private:
    wpn::Pose cur_; bool have_ = false;
};

}  // namespace mevr
