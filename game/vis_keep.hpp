#pragma once
// Руки и ноги игрока не должны пропадать из-за отсечения по границам (frustum/occlusion): ME считает границы SkeletalMeshComponent по родной
// анимации, а мод двигает кости IK-решателем, и кисть, вынесенная за родные границы (хват второй рукой, руки по бокам), уходит из кадра.
// Включаем фиксированные границы компонента (bComponentUseFixedSkelBounds) и расширяем Bounds самого меша;.
// Заодно пишем в лог флаги скрытия (HiddenGame/bOwnerNoSee) рук и тела при их изменении — для диагностики пропаж.
#include <atomic>
#include <cstdint>
#include <cstring>
#include <cstdlib>
#include <cmath>
#include "engine.hpp"

void MevrGameLog(const char* fmt, ...);

namespace mevr_game {
class VisKeep {
public:
    // MEVR_VISKEEP=0 — выключить расширение границ (A/B: свет на руках, L1 07.12)
    static inline std::atomic<bool> sOn{[] { const char* e = std::getenv("MEVR_VISKEEP"); return !(e && e[0] == '0'); }()};
    void Tick(EngineLink& eng, uint32_t pawn) {
        if (!pawn) return; const DWORD nw = GetTickCount(); if (nw - last_ < 500u) return; last_ = nw;
        auto& rf = eng.refl(); const uint32_t tp = rf.FindClass("TdPawn"); if (!tp) return;
        static const char* props[3] = {"Mesh1p", "Mesh3p", "Mesh1pLowerBody"};   // 07.12: ноги 1p тоже (куллинг тела, O1)
        for (int i = 0; i < 3; ++i) {
            const int o = rf.PropOffset(tp, props[i]); uint32_t m = 0; if (o < 0 || !rf.U32(pawn + o, &m) || !m) continue;
            const uint32_t mc = rf.ClassOf(m); if (!mc) continue;
            uint32_t a = 0, mk = 0, bits = 0; bool hid = false, ons = false, fixedOn = false;
            if (rf.BoolLoc(m, mc, "HiddenGame", &a, &mk) && rf.U32(a, &bits)) hid = (bits & mk) != 0;
            if (rf.BoolLoc(m, mc, "bOwnerNoSee", &a, &mk) && rf.U32(a, &bits)) ons = (bits & mk) != 0;
            if (hid != hid_[i] || ons != ons_[i] || !seen_[i]) { seen_[i] = true; hid_[i] = hid; ons_[i] = ons;
                MevrGameLog("[vis] %s %08X: HiddenGame=%d bOwnerNoSee=%d", props[i], (unsigned)m, (int)hid, (int)ons); }
            {   // проба [shadowbody] (MEVR_SHADOWPROBE=1, по умолчанию выкл., только чтение, раз на адрес меша): отбрасывает ли меш тень и есть ли ParentAnimComponent (research/ME_SHADOW_BODY_IK.md)
                static const bool sp = [] { const char* e = std::getenv("MEVR_SHADOWPROBE"); return e && e[0] == '1'; }();
                if (sp && shadowSeen_[i] != m) { shadowSeen_[i] = m; int cs = -1, chs = -1, cds = -1; uint32_t sa = 0, sm2 = 0, sb = 0;
                    if (rf.BoolLoc(m, mc, "CastShadow", &sa, &sm2) && rf.U32(sa, &sb)) cs = (sb & sm2) != 0;
                    if (rf.BoolLoc(m, mc, "bCastHiddenShadow", &sa, &sm2) && rf.U32(sa, &sb)) chs = (sb & sm2) != 0;
                    if (rf.BoolLoc(m, mc, "bCastDynamicShadow", &sa, &sm2) && rf.U32(sa, &sb)) cds = (sb & sm2) != 0;
                    const uint32_t skc = rf.FindClass("SkeletalMeshComponent"); const int oPa = skc ? rf.PropOffset(skc, "ParentAnimComponent") : -1; uint32_t par = 0; if (oPa >= 0) rf.U32(m + oPa, &par);
                    MevrGameLog("[shadowbody] %s %08X: CastShadow=%d bCastHiddenShadow=%d bCastDynamicShadow=%d HiddenGame=%d ParentAnimComponent=%08X (-1 нет свойства)", props[i], (unsigned)m, cs, chs, cds, (int)hid, (unsigned)par); } }
            if (!sOn.load()) continue;
            if (rf.BoolLoc(m, mc, "bComponentUseFixedSkelBounds", &a, &mk) && rf.U32(a, &bits)) { fixedOn = (bits & mk) != 0; if (!fixedOn) { bits |= mk; eng.mem().Write(a, &bits, 4); } }
            const uint32_t sc = rf.FindClass("SkeletalMeshComponent"), sk = rf.FindClass("SkeletalMesh");
            const int oSm = sc ? rf.PropOffset(sc, "SkeletalMesh") : -1, oB = sk ? rf.PropOffset(sk, "Bounds") : -1; uint32_t sm = 0;
            if (oSm >= 0 && oB >= 0 && rf.U32(m + oSm, &sm) && sm) {
                float b[7] = {}; rf.ReadBytes(sm + oB, b, 28);   // FBoxSphereBounds: Origin[3], BoxExtent[3], SphereRadius
                if (b[3] < 500.f || b[6] < 900.f) { const float big[7] = {b[0], b[1], b[2], 600.f, 600.f, 600.f, 1100.f}; eng.mem().Write(sm + oB, big, 28);
                    if (!logged_[i]) { logged_[i] = true; MevrGameLog("[vis] %s: границы меша были extent=(%.0f,%.0f,%.0f) r=%.0f -> расширены до 600/1100, FixedSkelBounds было %d", props[i], b[3], b[4], b[5], b[6], (int)fixedOn); } } }
            else if (!logged_[i]) { logged_[i] = true; MevrGameLog("[vis] %s: SkeletalMesh.Bounds не найден (SkeletalMesh=%d Bounds=%d)", props[i], oSm, oB); }
        }
    }
    // Эксперимент (MEVR_FOVLOCK=1, по умолчанию выкл.): UE3 отсекает объекты по FOV камеры игры, широкий FOV мы пишем в DefaultFOV/FOVAngle (fov_force.hpp), но во время катсцены
    // FOV задаёт камера катсцены (Matinee) и отсечение идёт по узкому конусу: пропадают предметы и тело Фейт у краёв глаза шлема (жалоба 02.11). Здесь на камере игрока
    // включается Camera.bLockedFOV/LockedFOV = целевой FOV (штатный SetFOV): тест, ослабляет ли это отсечение в катсцене. Читаем обратно и логируем.
    void FovLockTick(EngineLink& eng, float targetDeg, bool force = false) {   // force: проба R2 08.12 — карта главного меню (MEVR_MENUFOVLOCK=1)
        static const bool envOn = [] { const char* e = std::getenv("MEVR_FOVLOCK"); return e && e[0] == '1'; }();
        const bool on = envOn || force;
        const DWORD nw = GetTickCount(); if (!on || nw - lastLock_ < 1000u || !eng.ctrl()) return; lastLock_ = nw;
        auto& rf = eng.refl(); const uint32_t pcc = rf.FindClass("TdPlayerController"), cc = rf.FindClass("Camera"); if (!pcc || !cc) return;
        const int pco = rf.PropOffset(pcc, "PlayerCamera"); uint32_t cam = 0; if (pco < 0 || !rf.U32(eng.ctrl() + pco, &cam) || !cam) return;
        uint32_t a = 0, mk = 0, bits = 0; const int oLF = rf.PropOffset(cc, "LockedFOV");
        if (oLF < 0 || !rf.BoolLoc(cam, cc, "bLockedFOV", &a, &mk) || !rf.U32(a, &bits)) { static bool lg = false; if (!lg) { lg = true; MevrGameLog("[fovlock] нет полей Camera.bLockedFOV/LockedFOV (oLF=%d)", oLF); } return; }
        float cur = 0; rf.ReadBytes(cam + oLF, &cur, 4);
        if (!(bits & mk) || std::fabs(cur - targetDeg) > 0.5f) { bits |= mk; eng.mem().Write(a, &bits, 4); eng.mem().Write(cam + oLF, &targetDeg, 4); MevrGameLog("[fovlock] Camera %08X: bLockedFOV=1 LockedFOV %.0f -> %.0f", (unsigned)cam, cur, targetDeg); }
    }
private:
    DWORD last_ = 0, lastLock_ = 0; bool hid_[3] = {}, ons_[3] = {}, seen_[3] = {}, logged_[3] = {}; uint32_t shadowSeen_[3] = {};
};
}  // namespace mevr_game
