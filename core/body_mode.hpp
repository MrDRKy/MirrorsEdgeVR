#pragma once
// 07.12 (пользователь: «режимы тела: всё тело, только руки с IK»), ключ VR Settings body.mode.
// 0 — всё тело (как раньше); 1 — только руки с IK: нижняя часть тела игрока (Mesh1pLowerBody, ноги) не рисуется владельцу,
// руки (Mesh1p) остаются с IK. Движение, капсула и тень полного тела (Mesh3p, SetOwnerNoSeeWithShadow) не трогаются.
// Ограничение: торс входит в тот же меш, что и руки (SK_UpperBody, research/ME_SHADOW_BODY_IK.md) — он остаётся.
namespace mevr {

inline int BodyModeOf(double v) { return (v > 0.5 && v < 1.5) ? 1 : 0; }

// Решение для нижней части тела на такт: что ей поставить в OwnerNoSee (-1 — ничего не делать).
// firstPerson — Pawn.Mesh == Mesh1p (штатный вид от первого лица; в третьем лице игра сама прячет 1p-меши, их не трогаем);
// lowerNoSee — текущее bOwnerNoSee нижней части; weHid — её спрятали мы (вернуть видимость можем только свою правку).
inline int BodyModeLowerAction(int mode, bool firstPerson, bool lowerNoSee, bool weHid) {
    if (!firstPerson) return -1;
    if (mode == 1) return lowerNoSee ? -1 : 1;
    return (weHid && lowerNoSee) ? 0 : -1;
}

}  // namespace mevr
