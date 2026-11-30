#pragma once
// Вес и отдача оружия на кисти (docs/specs/ME_WEAPON_SYSTEM_2026_10_29.md §1, §3). Включается параметрами weapon.weight.on / weapon.recoil.on
// (по умолчанию выключено = прежнее поведение). Работает над калиброванной кистью: wrist (см, UE-мир), fingers = F, palm = N, сторона S = F x N.
// Шаг считается один раз за такт игрового потока (sample=true); визуальный проход берёт кэш, поэтому два вызова за кадр не сглаживают дважды.
#include <atomic>
#include <chrono>
#include <string>
#include <cmath>
#include <mutex>
#include <random>
#include <algorithm>
#include "../core/weapon_aim.hpp"
#include "../core/weapon_recoil.hpp"
#include "../core/weapon_grip.hpp"
#include "../core/weapon_math.hpp"
#include "../core/hand_spin.hpp"
#include "../core/offhand_attach.hpp"
#include "../core/longgun_support.hpp"
void MevrGameLog(const char* fmt, ...);
namespace mevr_game {

class WeaponShape {
public:
    static inline std::atomic<bool> sWeightOn{false}, sRecoilOn{false}, sSupportOn{false};
    static inline std::atomic<float> sStrength{1.f}, sRecoilScale{1.f}, sRotationScale{0.25f};
    // Опорная кисть на пистолете: смещение (см) и поворот (°) в осях самой кисти (F вперёд по пальцам, N ладонь, S вбок) и сжатие пальцев при хвате
    static inline std::atomic<float> sOffPos[3] = {1.f, 0.75f, 0.f}, sOffRot[3] = {5.f, 5.f, 0.f}, sOffCurl{0.6f}, sRecoilRandom{1.f}, sRecoilSupport{0.5f};   // sRecoilRandom: сила разброса отдачи; sRecoilSupport: множитель отдачи при хвате второй рукой   // подобрано пользователем в шлеме 31.10
    // Опорная кисть на длинном оружии: фиксированное место под стволом (core/longgun_support.hpp). lgFixed=0 возвращает прежний «как взял — так и держит».
    static inline float lgSig_ = 0.f;
    static inline mevr::wpn::V3 mzPrev_{}, mzCap_{}; static inline int mzStable_ = 0; static inline int mzSince_ = 0, mzN_ = 0, mzRej_ = 0; static inline bool mzHave_ = false, mzCapOk_ = false;   // 29.11: дуло в системе ведущей кисти — хват опорной ставится только когда оно устоялось (при подборе оно «долетает»: длина ствола 26 см, потом 35 — место хвата каждый раз разное)
    static inline std::atomic<float> sLgFixed{1.f}, sLgAlong{0.45f}, sLgDown{1.5f}, sLgSide{0.f}, sLgPitch{0.f}, sLgYaw{0.f}, sLgRoll{0.f};
    // MP5K: левая на передней вертикальной рукоятке (HMD 26.11), значения — оценка (core/longgun_support.hpp Mp5kForegripDefault), подстройка offhand.mp5k_*
    static constexpr auto kMp5k = mevr::Mp5kForegripDefault();
    static inline std::atomic<float> sMp5k[6] = {float(kMp5k.along), float(kMp5k.downCm), float(kMp5k.sideCm), float(kMp5k.pitchDeg), float(kMp5k.yawDeg), float(kMp5k.rollDeg)};   // along, down, side, pitch, yaw, roll
    static void ResetMp5k() { const mevr::LongGunGrip d = mevr::Mp5kForegripDefault(); sMp5k[0] = float(d.along); sMp5k[1] = float(d.downCm); sMp5k[2] = float(d.sideCm); sMp5k[3] = float(d.pitchDeg); sMp5k[4] = float(d.yawDeg); sMp5k[5] = float(d.rollDeg); }
    static constexpr auto kPump = mevr::PumpForendDefault();
    static inline std::atomic<float> sPump[6] = {float(kPump.along), float(kPump.downCm), float(kPump.sideCm),
                                               float(kPump.pitchDeg), float(kPump.yawDeg), float(kPump.rollDeg)};   // 27.11: цевьё помпового дробовика (core/longgun_support.hpp PumpForendDefault), offhand.pump_*
    static void ResetPump() { const mevr::LongGunGrip d = mevr::PumpForendDefault(); sPump[0] = float(d.along); sPump[1] = float(d.downCm); sPump[2] = float(d.sideCm); sPump[3] = float(d.pitchDeg); sPump[4] = float(d.yawDeg); sPump[5] = float(d.rollDeg); }
    static void ResetLongGun() { sLgFixed = 1.f; sLgAlong = 0.45f; sLgDown = 1.5f; sLgSide = 0.f; sLgPitch = 0.f; sLgYaw = 0.f; sLgRoll = 0.f; ResetMp5k(); ResetPump(); }
    static void ResetOffhand() { ResetLongGun(); sOffPos[0] = 1.f; sOffPos[1] = 0.75f; sOffPos[2] = 0.f; sOffRot[0] = 5.f; sOffRot[1] = 5.f; sOffRot[2] = 0.f; sOffCurl = 0.6f; }
    static void RestoreDefaults() { ResetOffhand(); sWeightOn = false; sSupportOn = false; sRecoilOn = false; sStrength = 1.f; sRotationScale = 0.25f; sRecoilScale = 1.f; sRecoilRandom = 1.f; sRecoilSupport = 0.5f; }
    static bool ParseKey(const std::string& key, double v) {
        if (key == "weight.on") { sWeightOn = v > 0.5; return true; }
        if (key == "weight.strength") { sStrength = float(std::clamp(v, 0.0, 2.0)); return true; }
        if (key == "weight.rotation") { sRotationScale = float(std::clamp(v, 0.0, 2.0)); return true; }
        if (key == "support.on") { sSupportOn = v > 0.5; return true; }
        if (key == "support.mode") return true;   // 30.10: только «держать» (грип зажат — рука на оружии); переключение и смешанный режим убраны
        if (key == "offhand.posF") { sOffPos[0] = float(std::clamp(v, -15.0, 15.0)); return true; } if (key == "offhand.posN") { sOffPos[1] = float(std::clamp(v, -15.0, 15.0)); return true; } if (key == "offhand.posS") { sOffPos[2] = float(std::clamp(v, -15.0, 15.0)); return true; }
        if (key == "offhand.pitch") { sOffRot[0] = float(std::clamp(v, -180.0, 180.0)); return true; } if (key == "offhand.yaw") { sOffRot[1] = float(std::clamp(v, -180.0, 180.0)); return true; } if (key == "offhand.roll") { sOffRot[2] = float(std::clamp(v, -180.0, 180.0)); return true; }
        if (key == "offhand.lgFixed") { sLgFixed = v > 0.5 ? 1.f : 0.f; return true; } if (key == "offhand.lgAlong") { sLgAlong = float(std::clamp(v, 0.0, 1.0)); return true; } if (key == "offhand.lgDown") { sLgDown = float(std::clamp(v, -15.0, 15.0)); return true; }
        if (key == "offhand.lgSide") { sLgSide = float(std::clamp(v, -15.0, 15.0)); return true; } if (key == "offhand.lgPitch") { sLgPitch = float(std::clamp(v, -180.0, 180.0)); return true; } if (key == "offhand.lgYaw") { sLgYaw = float(std::clamp(v, -180.0, 180.0)); return true; } if (key == "offhand.lgRoll") { sLgRoll = float(std::clamp(v, -180.0, 180.0)); return true; }
        { static const char* mk[6] = {"offhand.mp5k_along", "offhand.mp5k_down", "offhand.mp5k_side", "offhand.mp5k_pitch", "offhand.mp5k_yaw", "offhand.mp5k_roll"};
          for (int i = 0; i < 6; ++i) if (key == mk[i]) { sMp5k[i] = float(i == 0 ? std::clamp(v, 0.0, 1.0) : i < 3 ? std::clamp(v, -15.0, 15.0) : std::clamp(v, -180.0, 180.0)); return true; } }
        { static const char* pk[6] = {"offhand.pump_along", "offhand.pump_down", "offhand.pump_side", "offhand.pump_pitch", "offhand.pump_yaw", "offhand.pump_roll"};
          for (int i = 0; i < 6; ++i) if (key == pk[i]) { sPump[i] = float(i == 0 ? std::clamp(v, 0.0, 1.0) : i < 3 ? std::clamp(v, -15.0, 15.0) : std::clamp(v, -180.0, 180.0)); return true; } }
        if (key == "offhand.curl") { sOffCurl = float(std::clamp(v, 0.0, 1.0)); return true; }
        if (key == "recoil.on") { sRecoilOn = v > 0.5; return true; }
        if (key == "recoil.random") { sRecoilRandom = float(std::clamp(v, 0.0, 3.0)); return true; }
        if (key == "recoil.support") { sRecoilSupport = float(std::clamp(v, 0.0, 1.5)); return true; }
        if (key == "recoil.scale") { sRecoilScale = float(std::clamp(v, 0.0, 3.0)); return true; }
        return false;
    }
    // Выстрел (игровой поток): импульс отдачи. Возвращает false, если отдача выключена.
    static bool OnShot(const std::string& weaponClass) {
        if (!sRecoilOn.load()) return false;
        std::lock_guard<std::mutex> lk(mu_);
        SetClass(weaponClass);
        recoil_.scales.global = sRecoilScale.load();
        recoil_.scales.random = sRecoilRandom.load(); recoil_.scales.twoHand = sRecoilSupport.load();
        std::uniform_real_distribution<double> u(-1.0, 1.0);
        recoil_.Fire(supportW_ >= 0.5, false, false, 1.0, u(rng_), u(rng_));   // вторая рука (в том числе жёстко прикреплённая на пистолете) смягчает отдачу
        return true;
    }
    // Левая рука (игровой поток, каждый такт): позиция кисти в см (UE-мир), аналог грипа 0..1.
    static void SetSupport(bool ok, const float pos[3], float grip, bool consumed = false) {
        std::lock_guard<std::mutex> lk(mu_); leftOk_ = ok; if (ok) for (int i = 0; i < 3; ++i) left_[i] = pos[i]; leftGrip_ = grip; leftConsumed_ = consumed;
    }
    static void SetMuzzle(bool ok, const float p[3]) {
        std::lock_guard<std::mutex> lk(mu_); muzzleOk_ = ok && p && std::isfinite(p[0]) && std::isfinite(p[1]) && std::isfinite(p[2]);
        if (muzzleOk_) for (int i = 0; i < 3; ++i) muzzle_[i] = p[i];
    }
    // Вызывать при каждой смене оружия в руке (не только при выстреле): класс задаёт веса сглаживания и отдачи.
    static void SetWeaponClass(const std::string& name) { std::lock_guard<std::mutex> lk(mu_); SetClass(name); }
    static void SetClass(const std::string& name) {
        if (name == cls_) return; cls_ = name;
        const mevr::WeaponClass c = mevr::ClassifyWeapon(name);
        smoother_.cls = c; recoil_.cls = c; oneHanded_ = name.find("Pistol") != std::string::npos;   // пистолет — одноручное: вторая рука крепится, прицел не трогает
    }
    static void Reset() { std::lock_guard<std::mutex> lk(mu_); smoother_.Reset(); recoil_.Reset(); support_.Reset(); supportW_ = 0; have_ = false; att_.Release(); attached_ = false; rOk_ = false; calOk_ = false; muzzleOk_ = false; leftConsumed_ = false; mzHave_ = false; mzN_ = 0; mzRej_ = 0; mzStable_ = 0; mzCapOk_ = false; }
    // Начало отсчёта для сглаживания (плечо правой руки, см, UE-мир): вес считается относительно тела, иначе на бегу оружие отстаёт от игрока.
    static void SetOrigin(const double o[3]) { std::lock_guard<std::mutex> lk(mu_); for (int i = 0; i < 3; ++i) origin_[i] = o[i]; originOk_ = true; }
    static void ClearOrigin() { std::lock_guard<std::mutex> lk(mu_); originOk_ = false; }
    // Применить к кисти. sample — игровой поток (считает шаг), иначе берём дельту последнего шага и накладываем на текущую позу
    // (визуальный проход идёт по другим входным данным, абсолютную позу из кэша брать нельзя).
    static void Apply(mevr::arm::V3& wrist, mevr::arm::V3& fingers, mevr::arm::V3& palm, bool sample) {
        if (sample) TrackSpin(fingers, palm);
        if (!sWeightOn.load() && !sRecoilOn.load() && !sSupportOn.load()) { bool h; { std::lock_guard<std::mutex> lk(mu_); h = have_; } if (h) Reset(); return; }
        std::lock_guard<std::mutex> lk(mu_);
        if (sample) Step(wrist, fingers, palm);
        if (!have_) return;
        using namespace mevr::wpn;
        const V3 F = Norm({fingers.x, fingers.y, fingers.z}), N0 = Norm({palm.x, palm.y, palm.z});
        const V3 S = Norm(Cross(F, N0)), N = Cross(S, F);
        if (Len(F) < 0.5 || Len(S) < 0.5) return;
        const V3 nf = Rotate(drot_, F), nn = Rotate(drot_, N);
        wrist = {wrist.x + dpos_[0], wrist.y + dpos_[1], wrist.z + dpos_[2]};
        fingers = {float(nf.x), float(nf.y), float(nf.z)}; palm = {float(nn.x), float(nn.y), float(nn.z)};
    }
    // Итоговая правая кисть после веса/отдачи (мир, см) — к ней крепится опорная кисть на одноручном оружии
    static void SetLeadFinal(const mevr::arm::V3& wrist, const mevr::arm::V3& fingers, const mevr::arm::V3& palm) {
        using namespace mevr::wpn; const V3 F = Norm({fingers.x, fingers.y, fingers.z}), N0 = Norm({palm.x, palm.y, palm.z}), S = Norm(Cross(F, N0));
        std::lock_guard<std::mutex> lk(mu_); if (Len(F) < 0.5 || Len(S) < 0.5) { rOk_ = false; return; }
        rR_ = FromBasis(F, Cross(S, F), S); rP_ = {wrist.x, wrist.y, wrist.z}; rOk_ = true;
    }
    // Левая кисть (уже откалибрована, мир, см): на одноручном оружии при хвате второй рукой подменяем её жёстким оффсетом от правой.
    // Захват — на игровом такте (sample). Расстояние от настоящей левой до места крепления — вход автомата захвата (ушла далеко — отпускаем).
    // Профиль хвата текущего оружия в осях профиля, с отражением по ведущей руке (mirror = -1 для левой ведущей).
    static mevr::LongGunGrip CurGrip(double mirror) {
        mevr::LongGunGrip lg; lg.along = sLgAlong.load(); lg.downCm = sLgDown.load(); lg.sideCm = sLgSide.load(); lg.pitchDeg = sLgPitch.load(); lg.yawDeg = sLgYaw.load(); lg.rollDeg = sLgRoll.load();
                if (mevr::HasFrontVerticalGrip(cls_)) { lg.along = sMp5k[0].load(); lg.downCm = sMp5k[1].load(); lg.sideCm = sMp5k[2].load(); lg.pitchDeg = sMp5k[3].load(); lg.yawDeg = sMp5k[4].load(); lg.rollDeg = sMp5k[5].load(); }   // HMD 26.11: передняя рукоятка MP5K
                else if (mevr::HasPumpForend(cls_)) { lg.along = sPump[0].load(); lg.downCm = sPump[1].load(); lg.sideCm = sPump[2].load(); lg.pitchDeg = sPump[3].load(); lg.yawDeg = sPump[4].load(); lg.rollDeg = sPump[5].load(); }   // 27.11: цевьё дробовика
                else if (mevr::HasSniperForend(cls_)) { const auto sg = mevr::SniperForendDefault(); lg.along = sg.along; lg.downCm = sg.downCm; lg.sideCm = sg.sideCm; lg.pitchDeg = sg.pitchDeg; lg.yawDeg = sg.yawDeg; lg.rollDeg = sg.rollDeg; }   // 29.11: Barrett M95
                else if (mevr::HasRifleForend(cls_)) { const auto rg = mevr::RifleForendFor(cls_); lg.along = rg.along; lg.downCm = rg.downCm; lg.sideCm = rg.sideCm; lg.pitchDeg = rg.pitchDeg; lg.yawDeg = rg.yawDeg; lg.rollDeg = rg.rollDeg; }   // 29.11: SCAR/G36/Minimi/SMG
                lg.sideCm *= mirror;
                lg.yawDeg *= mirror;
                lg.rollDeg *= mirror;
        return lg;
    }
    // 29.11 (HMD 17:51, «насильно: пушка докручивается до места, где рука стоит, всегда одно положение»): линия «ведущая кисть -> опорная» берётся НЕ с того, как рука оказалась в момент хвата,
    // а с заданного места под стволом (профиль по классу) в осях ведущей кисти. Оружие поворачивается так, чтобы это место смотрело на настоящую левую. false — дуло ещё не выучено.
    static bool CanonLine(mevr::wpn::V3* out) {
        using namespace mevr::wpn;
        if (oneHanded_ || !rOk_ || !mzHave_ || mzN_ < 20 || sLgFixed.load() <= 0.5f) return false;
        const double mirror = lead_ == 0 ? -1.0 : 1.0;
        const mevr::LongGunGrip lg = CurGrip(mirror);
        V3 fw, ff, fn;
        if (!mevr::LongGunSupportPose(rP_, rP_ + Rotate(rR_, mzPrev_), lg, &fw, &ff, &fn)) return false;
        const V3 centre = fw + ff * lg.palmToWristCm;
        *out = Rotate(Conj(rR_), centre - rP_);
        return Len(*out) > 5.0;
    }
    static inline int lead_ = 1;
    static bool AttachSupport(mevr::arm::V3& wrist, mevr::arm::V3& fingers, mevr::arm::V3& palm, bool sample, int lead) {
        using namespace mevr::wpn; std::lock_guard<std::mutex> lk(mu_); lead_ = lead;
        if (!rOk_ || !sSupportOn.load()) { if (sample) { att_.Release(); attached_ = false; attDistM_ = 1e9; calOk_ = false; } return false; }
        const V3 F = Norm({fingers.x, fingers.y, fingers.z}), N0 = Norm({palm.x, palm.y, palm.z}), S = Norm(Cross(F, N0));
        if (Len(F) < 0.5 || Len(S) < 0.5) return false;
        const double mirror = lead == 0 ? -1.0 : 1.0;
        const Q lq = FromBasis(F, Cross(S, F), S); const V3 lp{wrist.x, wrist.y, wrist.z};
        if (!oneHanded_) {
            const bool active = support_.state() == mevr::SupportState::Joining || support_.state() == mevr::SupportState::Held;
            if (sample && muzzleOk_ && rOk_) {   // 28.11: замер показа — где и как повёрнута НАСТОЯЩАЯ левая относительно ствола (в параметрах профиля), раз в 0.4 с, пока она рядом со стволом
                static std::chrono::steady_clock::time_point tPose{}; const auto nw = std::chrono::steady_clock::now();
                if (nw - tPose > std::chrono::milliseconds(400)) {
                    mevr::LongGunGrip rg; const V3 mz{muzzle_[0], muzzle_[1], muzzle_[2]}; const V3 Nn = Cross(S, F);
                    if (mevr::LongGunGripFromPose(rP_, mz, lp, F, Nn, &rg) && rg.along > -0.1 && rg.along < 1.4 && std::fabs(rg.downCm) < 30 && std::fabs(rg.sideCm) < 30) {
                        tPose = nw;
                        MevrGameLog("[weapon-поза-кисти] %s состояние=%d: настоящая левая along=%.2f down=%.1f side=%.1f pitch=%.0f yaw=%.0f roll=%.0f (в осях профиля, ведущая рука=%d)",
                            cls_.c_str(), (int)support_.state(), rg.along, rg.downCm, rg.sideCm * mirror, rg.pitchDeg, rg.yawDeg * mirror, rg.rollDeg * mirror, lead);
                    }
                }
            }
            // 29.11 (HMD 14:09, «двуручные пушки хватает не там»): положение дула в системе ведущей кисти учится С МОМЕНТА ВЗЯТИЯ оружия (рука ещё одна, оружие спокойно в руке),
            // а не на кадре присоединения второй руки: раньше первый же сырой отсчёт дула (оно читается с запозданием) навсегда фиксировал место хвата.
            // Среднее по времени с отбраковкой скачков; кисть садится только когда накоплено ≥20 отсчётов (≈0.3-0.5 с), дальше намертво.
            if (sample && muzzleOk_ && rOk_ && !att_.active) {
                const V3 mzW{muzzle_[0], muzzle_[1], muzzle_[2]}; const V3 m = Rotate(Conj(rR_), mzW - rP_);
                if (!mzHave_) { mzPrev_ = m; mzN_ = 1; mzHave_ = true; }
                else if (mzN_ < 30 || Len(m - mzPrev_) < 6.0) { const double k = std::max(1.0 / (mzN_ + 1), 0.03); mzPrev_ = mzPrev_ + (m - mzPrev_) * k; if (mzN_ < 100000) ++mzN_; mzRej_ = 0; }
                else if (++mzRej_ > 20) { mzPrev_ = m; mzN_ = 1; mzRej_ = 0; }   // 20 подряд «выбросов» — это не выбросы: оружие/хват другие, учим заново
            }
            if (!leftOk_ || leftConsumed_ || !muzzleOk_) { if (sample) { att_.Release(); attached_ = false; } return false; }
            if (support_.state() == mevr::SupportState::Idle) { if (sample) { att_.Release(); attached_ = false; } return false; }
            Q aq; V3 ap;
            Q cq = lq; V3 cp = lp; bool recapture = sample && active && !att_.active && mzHave_ && mzN_ >= 20;
            V3 mzL{0, 0, 0};   // 29.11: дуло в системе ведущей кисти, сглаженное; опорная кисть каждый кадр жёстко садится в точку по нему (дуло никогда не «устаивается»)
            mzL = mzHave_ ? mzPrev_ : V3{0, 0, 0};
            if (sLgFixed.load() > 0.5f) {   // 13.11: заданное красивое место под стволом вычисляется ОДИН раз при хвате (и при смене ручек) и дальше крепится жёстко к ведущей кисти по всем осям, как раньше при свободном хвате; по дулу (оно читается с запозданием) каждый кадр не считаем
                mevr::LongGunGrip lg = CurGrip(mirror);
                const float sig = lg.along * 1000.f + lg.downCm * 31.f + lg.sideCm * 57.f + lg.pitchDeg * 7.f + lg.yawDeg * 13.f + lg.rollDeg * 17.f;
                if (sample && active && att_.active && std::fabs(sig - lgSig_) > 1e-4f) recapture = true;
                if (recapture) {
                    V3 fw, ff, fn;
                    if (mevr::LongGunSupportPose(rP_, rP_ + Rotate(rR_, mzL), lg, &fw, &ff, &fn)) {
                        cp = fw; cq = FromBasis(ff, fn, Norm(Cross(ff, fn))); lgSig_ = sig;
                        if (!att_.active) MevrGameLog("[weapon-хват] вторая рука: ведущая кисть (%.1f,%.1f,%.1f) дуло (%.1f,%.1f,%.1f) длина %.1f см -> запястье опорной (%.1f,%.1f,%.1f); контроллер опорной (%.1f,%.1f,%.1f), расстояние %.1f см",
                            rP_.x, rP_.y, rP_.z, muzzle_[0], muzzle_[1], muzzle_[2], Len(V3{muzzle_[0], muzzle_[1], muzzle_[2]} - rP_), cp.x, cp.y, cp.z, lp.x, lp.y, lp.z, Len(lp - cp));
                    } else recapture = false;
                }
            }
            if (recapture) att_.Capture(rR_, rP_, cq, cp);
            if (!att_.active || supportW_ <= 0.001f) { if (sample) { att_.Release(); attached_ = false; } return false; }
            att_.Place(rR_, rP_, &aq, &ap);
            const double w = std::clamp<double>(supportW_, 0.0, 1.0);
            const V3 np = Lerp(lp, ap, w); const Q nq = Slerp(lq, aq, w);
            const V3 nf = Rotate(nq, {1,0,0}), nn = Rotate(nq, {0,1,0});
            wrist = {float(np.x),float(np.y),float(np.z)}; fingers = {float(nf.x),float(nf.y),float(nf.z)}; palm = {float(nn.x),float(nn.y),float(nn.z)};
            attached_ = active; return true;
        }
        // Хват всегда в одном месте относительно ведущей кисти: база (kBase*) + настройка пользователя; где рука была в момент хвата — не важно
        att_.relPos = V3{kBasePosF, kBasePosN, kBasePosS}; att_.relRot = AxisAngle({1, 0, 0}, kBaseRollRad); att_.active = true;
        Q aq; V3 ap; att_.Place(rR_, rP_, &aq, &ap);
        { const double d2r = 0.017453292519943295; const V3 off{sOffPos[0].load(), sOffPos[1].load(), sOffPos[2].load() * mirror};   // настройка пользователя в осях опорной кисти
          ap = ap + Rotate(aq, off);
          const Q rl = Mul(AxisAngle({0, 1, 0}, sOffRot[1].load() * d2r * mirror), Mul(AxisAngle({0, 0, 1}, sOffRot[0].load() * d2r), AxisAngle({1, 0, 0}, sOffRot[2].load() * d2r * mirror)));
          aq = Normalize(Mul(aq, rl)); }
        if (sample) { attDistM_ = Len(lp - ap) * 0.01; calOk_ = true; }   // расстояние от настоящей (откалиброванной) левой кисти до места хвата — вход автомата захвата
        if (supportW_ <= 0.001f) { if (sample) attached_ = false; return false; }
        attached_ = true;
        const double w = std::clamp<double>(supportW_, 0.0, 1.0);   // вход/выход плавно (blendIn/blendOut автомата)
        const V3 np = Lerp(lp, ap, w); const Q nq = Slerp(lq, aq, w);
        const V3 nf = Rotate(nq, {1, 0, 0}), nn = Rotate(nq, {0, 1, 0});
        wrist = {float(np.x), float(np.y), float(np.z)}; fingers = {float(nf.x), float(nf.y), float(nf.z)}; palm = {float(nn.x), float(nn.y), float(nn.z)};
        return true;
    }
    // База хвата в осях ведущей кисти (F вперёд, N ладонь, S вбок), см: опорная кисть сбоку от пистолета со стороны ладони ведущей, ладонью к нему (поворот 180° вокруг пальцев)
    static constexpr double kBasePosF = 0.0, kBasePosN = 9.0, kBasePosS = 0.0, kBaseRollRad = 3.141592653589793;
    // Вес хвата опорной кисти 0..1 (для позы пальцев: сжатие sOffCurl)
    static float OffhandWeight() { std::lock_guard<std::mutex> lk(mu_); const bool active = oneHanded_ ? attached_ : support_.state() != mevr::SupportState::Idle; return active ? std::clamp(supportW_, 0.f, 1.f) : 0.f; }
    static float NativeOffhandWeight() { std::lock_guard<std::mutex> lk(mu_); return !oneHanded_ && att_.active && leftOk_ && !leftConsumed_ && muzzleOk_ ? std::clamp(supportW_,0.f,1.f) : 0.f; }
    static bool OffhandAttached() { std::lock_guard<std::mutex> lk(mu_); return attached_ && supportW_ > 0.5f; }
    // Пик угловой скорости кисти (рад/с, мир UE) за последние ~0.15 с — для вращения брошенного оружия
    static float SupportWeight() { std::lock_guard<std::mutex> lk(mu_); return supportW_; }   // 0..1: насколько вторая рука держит оружие (для лога)
    static double SupportAimAngleDeg() { std::lock_guard<std::mutex> lk(mu_); return mevr::wpn::AngleDeg(drot_, mevr::wpn::Q{}); }
    static void SpinPeak(float out[3]) { std::lock_guard<std::mutex> lk(spinMu_); for (int i = 0; i < 3; ++i) out[i] = float(spin_.peak[i]); }
private:
    static void TrackSpin(const mevr::arm::V3& fingers, const mevr::arm::V3& palm) {
        using namespace mevr::wpn;
        const V3 F = Norm({fingers.x, fingers.y, fingers.z}), N0 = Norm({palm.x, palm.y, palm.z});
        const V3 S = Norm(Cross(F, N0)); if (Len(F) < 0.5 || Len(S) < 0.5) return;
        const auto now = std::chrono::steady_clock::now(); std::lock_guard<std::mutex> lk(spinMu_);
        const double dt = std::chrono::duration<double>(now - spinLast_).count(); spinLast_ = now;
        spin_.Step(dt, FromBasis(F, Cross(S, F), S));
    }
    static inline mevr::OffhandAttach att_; static inline bool attached_ = false, oneHanded_ = false, rOk_ = false; static inline double attDistM_ = 1e9; static inline bool calOk_ = false; static inline mevr::wpn::Q rR_; static inline mevr::wpn::V3 rP_;
    static inline std::mutex spinMu_; static inline mevr::HandSpin spin_; static inline std::chrono::steady_clock::time_point spinLast_{};
    static void Step(const mevr::arm::V3& wrist, const mevr::arm::V3& fingers, const mevr::arm::V3& palm) {
        using namespace mevr::wpn;
        const V3 F = Norm({fingers.x, fingers.y, fingers.z}), N0 = Norm({palm.x, palm.y, palm.z});
        const V3 S = Norm(Cross(F, N0)), N = Cross(S, F);
        if (Len(F) < 0.5 || Len(S) < 0.5 || !Finite(V3{wrist.x, wrist.y, wrist.z})) { dpos_[0] = dpos_[1] = dpos_[2] = 0.f; drot_ = mevr::wpn::Q{}; return; }   // мусор на входе: без поправки, а не старая дельта
        const auto now = std::chrono::steady_clock::now();
        double dt = have_ ? std::chrono::duration<double>(now - last_).count() : 0.0; last_ = now;
        if (!(dt > 0) || dt > 0.25) dt = have_ ? 1.0 / 72 : 0.0;
        const V3 org = originOk_ ? V3{origin_[0], origin_[1], origin_[2]} : V3{};
        const Q inRot = FromBasis(F, N, S);
        Pose target{V3{wrist.x, wrist.y, wrist.z} - org, inRot};
        bool twoHanded = false;
        if (sSupportOn.load()) {
            const V3 sup = V3{left_[0], left_[1], left_[2]} - org;   // всё в системе относительно плеча, как и target.pos
            mevr::wpn::V3 canonLine{}; const bool canonOk = !oneHanded_ && CanonLine(&canonLine);
            mevr::SupportIn in; in.dt = dt; in.tracked = leftOk_ && (oneHanded_ || muzzleOk_); in.enabled = true; in.grip = leftGrip_;
            const V3 muzzle = V3{muzzle_[0], muzzle_[1], muzzle_[2]} - org;
            in.dist = !leftOk_ ? 1e9 : oneHanded_ ? (calOk_ ? attDistM_ : Len(sup - (target.pos + F * 6.0)) * 0.01) : muzzleOk_ ? (canonOk ? Len(sup - (target.pos + Rotate(target.rot, canonLine))) * 0.01 : mevr::SupportDistanceToBarrelCm(sup, target.pos, muzzle) * 0.01) : 1e9;   // 29.11 (HMD 19:15): хват берётся у ЗАДАННОГО места, а не в любой точке ствола — иначе разные хваты вдоль ствола крутили оружие по-разному
            in.distMain = leftOk_ ? Len(sup - target.pos) * 0.01 : 1e9;
            in.consumed = leftConsumed_;
            const bool wasActive = support_.state() == mevr::SupportState::Joining || support_.state() == mevr::SupportState::Held;
            support_.p.allowNear = !oneHanded_; support_.p.mode = mevr::GripMode::Hold; support_.p.releaseWhenFar = oneHanded_; support_.p.enterR = oneHanded_ ? 0.09 * 1.3 : 0.08; support_.p.exitR = oneHanded_ ? 0.20 * 1.3 : 0.16;   // зона хвата +30% (31.10)
            const mevr::SupportOut so = support_.Step(in);
            const bool active = so.state == mevr::SupportState::Joining || so.state == mevr::SupportState::Held;
            if (active && !wasActive) { line0_ = mevr::CaptureLine(target.rot, target.pos, sup); if (!oneHanded_) { mevr::wpn::V3 cl; if (CanonLine(&cl)) line0_ = cl; att_.Release(); } }
            twoHanded = so.twoHanded && !oneHanded_;
            const bool blendLeaving = so.state == mevr::SupportState::Leaving && leftOk_ && muzzleOk_ && !leftConsumed_;
            if (!oneHanded_ && so.w > 0 && leftOk_ && (active || blendLeaving)) target.rot = mevr::TwoPointAim(target.rot, target.pos, sup, line0_, so.w, 5.0); // входы в см, минимальная длина линии 5 см
            supportW_ = so.w;
        } else if (supportW_ != 0) { support_.Reset(); supportW_ = 0; }
        smoother_.enabled = sWeightOn.load(); smoother_.strength = sStrength.load(); smoother_.rotationScale = sRotationScale.load();
        Pose p = smoother_.Step(dt, target, twoHanded, dt == 0.0);
        V3 pos = p.pos; Q rot = p.rot;
        if (sRecoilOn.load()) {
            recoil_.scales.global = sRecoilScale.load(); recoil_.Step(dt);
            const mevr::RecoilOut r = recoil_.Out();
            const V3 f = Rotate(rot, {1, 0, 0}), s = Rotate(rot, {0, 0, 1});
            // ось тангажа — горизонталь, перпендикулярная стволу: Cross(f, Z); положительный угол поднимает f к +Z (не зависит от крена ладони). У вертикального ствола — запасная ось S.
            V3 pitchAxis = Cross(f, V3{0, 0, 1}); if (Len(pitchAxis) < 0.1) pitchAxis = Cross(s, f) * 0.0 + s; else pitchAxis = Norm(pitchAxis);
            const double rad = 0.017453292519943295;
            rot = Normalize(Mul(AxisAngle(V3{0, 0, 1}, r.yawDeg * rad), Mul(AxisAngle(pitchAxis, r.pitchDeg * rad), Mul(AxisAngle(f, r.rollDeg * rad), rot))));
            pos = pos - Rotate(rot, {1, 0, 0}) * r.backCm;
        }
        const V3 d = (pos + org) - V3{wrist.x, wrist.y, wrist.z};
        dpos_[0] = float(d.x); dpos_[1] = float(d.y); dpos_[2] = float(d.z);
        drot_ = Normalize(Mul(rot, Conj(inRot)));
        have_ = true;
    }
    static inline std::mt19937 rng_{0x4D455652u};
    static inline std::mutex mu_;
    static inline mevr::WeaponSmoother smoother_;
    static inline mevr::WeaponRecoil recoil_;
    static inline mevr::SupportGrip support_;
    static inline mevr::wpn::V3 line0_;
    static inline float left_[3] = {}, muzzle_[3] = {}, leftGrip_ = 0.f, supportW_ = 0.f; static inline bool leftOk_ = false, muzzleOk_ = false, leftConsumed_ = false;
    static inline std::string cls_;
    static inline float dpos_[3] = {}; static inline mevr::wpn::Q drot_;
    static inline double origin_[3] = {}; static inline bool originOk_ = false;
    static inline bool have_ = false;
    static inline std::chrono::steady_clock::time_point last_{};
};

}  // namespace mevr_game
