#pragma once
// Опорная (левая) кисть на длинном оружии: всегда в одном заданном месте под стволом, а не там, где рука была в момент хвата (12.11, пожелание пользователя).
// Чистая математика без движка; координаты в см в системе кисти (Z вверх), как у WeaponShape.
#include "weapon_math.hpp"
#include <string>
namespace mevr {
struct LongGunGrip {
    double along = 0.45;        // где вдоль линии «ведущая кисть -> дуло», 0..1 (0.45 — примерно цевьё)
    double downCm = 1.5;        // вниз от линии ствола, см
    double sideCm = 0.0;        // вбок (перпендикуляр к стволу и вертикали), см
    double pitchDeg = 0, yawDeg = 0, rollDeg = 0;   // поворот кисти: pitch вокруг оси «вбок», yaw вокруг ладони, roll вокруг пальцев
    double palmToWristCm = 8.5; // центр ладони -> запястье (ведётся запястье)
};
// Профиль по классу оружия. MP5K (HMD 26.11): левая на передней вертикальной рукоятке — ладонь вбок к рукоятке, дальше и ниже цевья.
// 27.11 08:37 (видео 2:05–2:09, пользователь показал нужное место): по логу хвата реальная левая была на along 0.79 (запястье, +8.5 см кисть), 2.7 см ниже и 11.8 см вбок от линии «ведущая кисть -> дуло»; CSV: держал стабильно ±3 см.
// Прежняя ОЦЕНКА по кадрам видео 26.11 08:39–08:52 и пропорциям MP5K (костей/сокета рукоятки у меша нет: только Wep_Root/Slide/Flash); подстройка — offhand.mp5k_* (WeaponShape).
// 28.11 16:26 (показ пользователя, лог [weapon-поза-кисти] 70–93 с, стабильно ±1 см/±3°): центр ладони along 0.74, 2.8 см ниже, 4.8 см вбок, pitch -5, yaw 32, roll -97. ПОВОРОТ кисти раньше не замерялся (профиль 27.11 был только по запястью, yaw=0).
inline constexpr LongGunGrip Mp5kForegripDefault() { LongGunGrip g; g.along = 0.74; g.downCm = 2.8; g.sideCm = -4.8; g.pitchDeg = -5.0; g.yawDeg = 32.0; g.rollDeg = -97.0; return g; }
inline bool HasFrontVerticalGrip(const std::string& cls) { return cls.find("MP5K") != std::string::npos; }
// 27.11 08:37 (видео 2:40–2:43, показ пользователя): в момент хвата реальная левая была на along 0.60, 0.8 вниз, 8.3 вбок; за время показа кисть сместилась относительно правой на ~4 см вперёд и ~9 см вбок (CSV) — итог ОЦЕНКА along 0.65, down 1.0, side 0 (под стволом); перепроверить в шлеме, подстройка offhand.pump_*.
// Помповый дробовик (Remington870/Neostead; HMD 26.11 22:42, «сделай нормальный охват»): левая ладонью снизу на цевье (pump), а не на линии ствола.
// Дуло от ведущей кисти ~80 см, цевьё ~45-50% этой длины, ладонь на ~4.5 см ниже оси (по ОЦЕНКЕ пропорций Remington870 и логов хвата 350-379 с: прежние 1.5 см
// сажали кисть в ствол, а расстояние до настоящей левой было 16-25 см); подстройка offhand.pump_* (WeaponShape). Не проверено в шлеме.
// 28.11 (видео 13:07, показ пользователя на Remington, CSV 86–101 с стабильно, лог 80–95 с): запястье реальной левой при хвате в конце показа (лог 95.500): along 0.59, down 2.3 см, side -7.7 см (левее ствола); прежняя оценка side 0 ставила кисть на линию ствола.
// 28.11 16:26 (показ пользователя, Remington, лог [weapon-поза-кисти] 105–122 с): центр ладони along 0.55, 3.6 см ниже, 3.3 см вбок, pitch -31, yaw 41, roll -23 (с поворотом; прежние 0.59/0.55/-7.7 были без поворота).
inline constexpr LongGunGrip PumpForendDefault() { LongGunGrip g; g.along = 0.55; g.downCm = 3.6; g.sideCm = -3.3; g.pitchDeg = -31.0; g.yawDeg = 41.0; g.rollDeg = -23.0; return g; }
inline bool HasPumpForend(const std::string& cls) { return cls.find("Shotgun_") != std::string::npos; }
// 29.11 (HMD 12:27, показ пользователя на Barrett M95, лог [weapon-поза-кисти] 445–453 с, стабильно ±1 см/±4°): центр ладони along 0.37, 2.0 см над линией «ведущая кисть -> дуло» (down -2.0), 6.9 см вбок, pitch ~0, yaw 22, roll -56.
// 30.11 (видео 11:30, показ пользователя, лог 400–420 с, медиана 46 отсчётов; разброс больше 29.11: down −6…+6 см, roll −63…−91): along 0.40, down 1.3, side −9.3, pitch 12, yaw 21, roll −86.
inline constexpr LongGunGrip SniperForendDefault() { LongGunGrip g; g.along = 0.40; g.downCm = 1.3; g.sideCm = -9.3; g.pitchDeg = 12.0; g.yawDeg = 21.0; g.rollDeg = -86.0; return g; }
inline bool HasSniperForend(const std::string& cls) { return cls.find("Sniper_") != std::string::npos; }
// 29.11 (HMD 14:09, FN SCAR-L: «сделай нормальный хват»): штурмовые винтовки/пулемёт/SMG (кроме MP5K с рукояткой) — цевьё снизу как у помпы, ладонь дальше по стволу. Стартовая ОЦЕНКА по профилю Remington (замер пользователя 28.11); уточнять показом (лог [weapon-поза-кисти]) и offhand.*.
inline constexpr LongGunGrip RifleForendDefault() { LongGunGrip g; g.along = 0.60; g.downCm = 3.6; g.sideCm = -3.3; g.pitchDeg = -31.0; g.yawDeg = 41.0; g.rollDeg = -23.0; return g; }
// 29.11 (HMD 17:51, показ пользователя по классам; медианы лога [weapon-поза-кисти], docs: tmp_userlogs/grip_table.md): свой хват на SCAR-L, G36, Minimi, TMP; прочие — RifleForendDefault.
inline LongGunGrip RifleForendFor(const std::string& cls) {
    LongGunGrip g = RifleForendDefault();
    auto set = [&](double al, double dn, double sd, double pt, double yw, double rl) { g.along = al; g.downCm = dn; g.sideCm = sd; g.pitchDeg = pt; g.yawDeg = yw; g.rollDeg = rl; };
    if (cls.find("FNSCARL") != std::string::npos) set(0.71, 2.8, -3.0, -17.5, 45.5, -31.0);
    else if (cls.find("HKG36") != std::string::npos) set(0.77, 2.6, -4.2, -19.5, 37.5, -52.0);
    else if (cls.find("FNMinimi") != std::string::npos) set(0.56, 4.0, -6.5, -17.5, 45.5, -39.0);
    else if (cls.find("SteyrTMP") != std::string::npos) set(0.85, 9.8, -2.7, -10.0, 35.0, -60.0);
    return g;
}
inline bool HasRifleForend(const std::string& cls) { return !HasFrontVerticalGrip(cls) && (cls.find("AssaultRifle_") != std::string::npos || cls.find("Machinegun_") != std::string::npos || cls.find("SMG_") != std::string::npos); }
inline LongGunGrip LongGunGripFor(const std::string& cls) { return HasFrontVerticalGrip(cls) ? Mp5kForegripDefault() : HasPumpForend(cls) ? PumpForendDefault() : HasSniperForend(cls) ? SniperForendDefault() : HasRifleForend(cls) ? RifleForendFor(cls) : (false) ? RifleForendFor(cls) : LongGunGrip{}; }
// Возвращает false, если ствол вырожден (дуло рядом с рукой / нет данных). Выход: запястье и направления пальцев/ладони (единичные).
inline bool LongGunSupportPose(wpn::V3 main, wpn::V3 muzzle, const LongGunGrip& g, wpn::V3* wrist, wpn::V3* fingers, wpn::V3* palm) {
    using namespace wpn;
    if (!Finite(main) || !Finite(muzzle)) return false;
    const V3 axis = muzzle - main; const double len = Len(axis);
    if (len < 5.0) return false;
    const V3 bar = axis * (1.0 / len);
    const V3 up{0, 0, 1};
    V3 down = (bar * Dot(up, bar) - up);   // 28.11: было up*Dot — вектор не перпендикулярен стволу при наклоне (ось «вниз» = мировая вертикаль), ладонь и пальцы выходили неортогональными              // -(вертикаль без составляющей вдоль ствола)
    if (Len(down) < 0.2) down = Norm(Cross(bar, V3{1, 0, 0})); else down = Norm(down);   // ствол почти вертикален: любое перпендикулярное
    const V3 side = Norm(Cross(bar, down));
    const V3 centre = main + bar * (len * std::clamp(g.along, 0.0, 1.0)) + down * g.downCm + side * g.sideCm;
    const V3 N0 = down * -1.0;                      // ладонь смотрит на ствол (вверх)
    const V3 S0 = Norm(Cross(bar, N0));
    const double d2r = 0.017453292519943295;
    const Q q = Mul(AxisAngle(N0, g.yawDeg * d2r), Mul(AxisAngle(S0, g.pitchDeg * d2r), AxisAngle(bar, g.rollDeg * d2r)));
    const V3 F = Rotate(q, bar), N = Rotate(q, N0);
    *fingers = F; *palm = N; *wrist = centre - F * g.palmToWristCm;
    return true;
}
// Обратная задача (28.11, «С поворотом что-то не так»): по реальной кисти (запястье, пальцы F, ладонь N) и оси «ведущая кисть -> дуло» восстановить параметры профиля
// (along/down/side/pitch/yaw/roll) так, чтобы LongGunSupportPose дал ту же кисть. Нужна для замера показа пользователя: прежние профили проверялись только по положению запястья, не по повороту.
inline bool LongGunGripFromPose(wpn::V3 main, wpn::V3 muzzle, wpn::V3 wrist, wpn::V3 fingers, wpn::V3 palm, LongGunGrip* out) {
    using namespace wpn;
    if (!Finite(main) || !Finite(muzzle) || !Finite(wrist) || !Finite(fingers) || !Finite(palm)) return false;
    const V3 axis = muzzle - main; const double len = Len(axis);
    if (len < 5.0 || Len(fingers) < 0.5 || Len(palm) < 0.5) return false;
    const V3 bar = axis * (1.0 / len), up{0, 0, 1};
    V3 down = (bar * Dot(up, bar) - up);   // 28.11: было up*Dot — вектор не перпендикулярен стволу при наклоне (ось «вниз» = мировая вертикаль), ладонь и пальцы выходили неортогональными
    if (Len(down) < 0.2) down = Norm(Cross(bar, V3{1, 0, 0})); else down = Norm(down);
    const V3 side = Norm(Cross(bar, down));
    const V3 N0 = down * -1.0, S0 = Norm(Cross(bar, N0));
    const V3 F = Norm(fingers), N = Norm(palm);
    LongGunGrip g = *out;
    const V3 centre = wrist + F * g.palmToWristCm, rel = centre - main;
    g.along = Dot(rel, bar) / len; g.downCm = Dot(rel, down); g.sideCm = Dot(rel, side);
    const double r2d = 57.29577951308232;
    g.pitchDeg = std::asin(std::clamp(Dot(F, N0), -1.0, 1.0)) * r2d;
    g.yawDeg = std::atan2(-Dot(F, S0), Dot(F, bar)) * r2d;
    const double d2r = 0.017453292519943295;
    const Q yp = Mul(AxisAngle(N0, g.yawDeg * d2r), AxisAngle(S0, g.pitchDeg * d2r));
    const V3 Nu = Rotate(yp, N0);
    g.rollDeg = std::atan2(Dot(F, Cross(Nu, N)), Dot(Nu, N)) * r2d;
    *out = g;
    return true;
}
}
