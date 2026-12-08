// Режиссёр анимаций тела ME для марионетки: по состоянию Traversal выдаёт команды «сыграть/остановить клип слота».
// Родное дерево анимаций в марионетке держит MovementState=Walking (лог 25.10: в воздухе 1/0/WalkingState 0..5 — ноги бегут),
// запись AnimationMovementState его не переключает, поэтому — как у подката/переката — играем клипы слотом PlayCustomAnim
// (нативные ходы делают то же самое: TdMove_Jump/Falling/Landing/WallRun/Coil/MeleeAir/Balance... через PlayMoveAnim).
// Длины и слоты клипов — из AS_C1P_Unarmed (docs/evidence/me-autonomous-2026-10-17/movement-assets/final-notifies.json) и .uc ходов.
// Звуки приходят вместе с клипом (Footstep/CharacterSound нотифаи), отдельно звучат только прыжок/хват/посадка (кьюсы игрока).
#pragma once
#include <cmath>
#include <cstdint>
namespace mevr {

enum class BodyClip : uint8_t {
    Slide, SlideEnd, Roll, WallRunStartR, WallRunStartL, WallJumpL, WallJumpR, ZipStart, ZipOff,
    JumpStill, JumpSlow, JumpFast, JumpAir, LandHard, WallRunLoopR, WallRunLoopL, ZipLoop, HangFree, PipeHang,
    MeleeAir, MeleeAirStill, MeleeSlide, MeleeLow, WallKick, BalanceFwd, BalanceStill, VaultOver, VaultOverHigh, Coil, CoilEnd,
    SlopeSlideStart, SlopeSlideLoop,
    Count
};
struct BodyClipDef { const char* name; uint8_t slot; bool loop; float len; };
inline const BodyClipDef& ClipDef(BodyClip c) {
    static const BodyClipDef t[(int)BodyClip::Count] = {
        {"CrouchSlide", 2, false, 1.50f}, {"CrouchSlideToCrouch", 2, false, 0.50f}, {"fallinglandroll", 2, false, 1.27f},
        {"wallrunrightstart", 2, false, 0.50f}, {"wallrunleftstart", 2, false, 0.50f},
        {"WallrunJumpLeft", 3, false, 1.50f}, {"WallrunJumpRight", 3, false, 1.50f},
        {"ZiplineStart", 2, false, 1.23f}, {"SwingJumpOff", 2, false, 0.83f},
        {"JumpStill", 3, false, 1.00f}, {"JumpSlow", 3, false, 1.50f}, {"JumpFast", 3, false, 1.50f}, {"JumpAir", 3, true, 1.50f},
        {"FallingLandHard2", 2, false, 2.00f},
        {"WallrunRight", 2, true, 0.53f}, {"WallrunLeft", 2, true, 0.53f}, {"ZipLine", 2, true, 4.00f},
        {"HangFree", 2, true, 2.00f}, {"PipeClimbUpLeftHandStill", 2, true, 0.03f},
        {"MeleeInAir", 2, false, 0.57f}, {"MeleeInAirStill", 2, false, 0.73f}, {"MeleeSlide", 2, false, 0.67f}, {"MeleeCrouchHit", 2, false, 0.47f},
        {"wallrunverticalstart", 2, false, 0.30f}, {"walkbalancefwd", 2, true, 0.80f}, {"walkbalancestill", 2, true, 2.00f},
        {"VaultOver", 2, false, 0.83f}, {"VaultOverHigh", 2, false, 1.33f}, {"JumpCoil", 2, false, 0.83f}, {"JumpCoilEnd", 2, false, 0.60f},
        {"crouchslideintoend45", 2, false, 0.667f}, {"crouchslideend45", 2, true, 0.667f},
    };
    return t[(int)c];
}

struct AnimCmd { bool stop = false; BodyClip clip = BodyClip::Slide; uint8_t slot = 2; float in = 0.2f, out = 0.2f, rate = 1.f; };
struct AnimOut { AnimCmd cmd[8]; int n = 0; void play(BodyClip c, float in, float out, float rate = 1.f) { if (n < 8) { AnimCmd a; a.clip = c; a.slot = ClipDef(c).slot; a.in = in; a.out = out; a.rate = rate; cmd[n++] = a; } }
                 void stopSlot(uint8_t s, float out) { if (n < 8) { AnimCmd a; a.stop = true; a.slot = s; a.out = out; cmd[n++] = a; } } };

struct BodyAnimIn {
    double dt = 0; bool active = true;
    bool grounded = true, tucked = false, climbing = false, onPipe = false, zip = false, swing = false, balance = false, sliding = false;
    bool slopeSliding = false;
    bool wallRun = false, wallRunRight = true;
    double speed = 0;        // горизонтальная скорость, м/с
    double feetY = 0;        // высота ног, м
    double surfaceBelow = 1e9;   // расстояние от ног до поверхности под телом, м (1e9 — нет данных)
    bool jumped = false, landed = false, rolled = false, rollMesh = false, slideBegan = false, slideEnded = false, wallKicked = false, wallJumped = false, hangJumped = false;
    bool tuckBegan = false, tuckEnded = false, zipEntered = false, zipReleased = false, grabbed = false;
    double fallHeight = 0;   // высота падения при посадке, м
    double rollDur = 1.27;   // длительность нашего кувырка, с (клип подгоняем по Rate)
    bool strikeAir = false, strikeSlide = false, strikeLow = false;
    bool hangAnim = true, balanceAnim = true, vaultAnim = true;
    bool coilZone = false;   // в зоне колючки/препятствия (авто-поджатие): поджатие разрешено сразу
    bool airCrouch = false;  // игрок осознанно приседает в воздухе (кнопка или голова вниз)
    bool bounced = false;    // отпрыг от опоры/спрингборда в этом кадре: это прыжок, а не волт
    double hardLandM = 3.5;  // посадка с большей высоты (без кувырка) — тяжёлый клип FallingLandHard2
};

class BodyAnim {
public:
    bool vaultNow() const { return vault_; }
    void Reset() { *this = BodyAnim(); }
    // Возвращает команды на этот кадр.
    AnimOut Step(const BodyAnimIn& in) {
        AnimOut o; const double dt = in.dt;
        if (!in.active) { if (any_) { o.stopSlot(2, 0.2f); o.stopSlot(3, 0.2f); } Reset(); return o; }
        any_ = true; t_ += dt;
        const bool wasAir = !prevGrounded_;
        // --- воздух: слот 3 (прыжок/полёт), как нативные TdMove_Jump/Falling
        if (in.grounded) airT_ = 0; else airT_ += dt;
        const bool busyAir = in.climbing || in.zip || in.swing || in.wallRun || in.slopeSliding || (t_ - rollT_) < 0.9;
        if (in.jumped && !in.climbing) {
            const BodyClip c = in.speed < 0.5 ? BodyClip::JumpStill : in.speed < 4.0 ? BodyClip::JumpSlow : BodyClip::JumpFast;
            if (!in.zip && !in.swing) { o.play(c, 0.15f, 0.15f); air_ = 1; airClipLen_ = ClipDef(c).len; airClipT_ = 0; jumpT_ = t_; takeoffY_ = in.feetY; }
        } else if (!in.grounded && air_ == 0 && !busyAir && !coil_ && airT_ > 0.12 && !(t_ - slideEndT_ < 0.3)) {
            o.play(BodyClip::JumpAir, 0.25f, 0.2f); air_ = 2; takeoffY_ = in.feetY; airLoopT_ = 0;
        }
        if (air_ == 2 && !in.grounded) { airLoopT_ += dt; if (airLoopT_ > 1.0) { airLoopT_ = 0; o.play(BodyClip::JumpAir, 0.2f, 0.2f); } }   // игра может сама сбросить слот (её ходы зовут StopCustomAnim) — подтверждаем цикл раз в секунду
        if (air_ == 1) { airClipT_ += dt; if (!in.grounded && airClipT_ > airClipLen_ - 0.35) { o.play(BodyClip::JumpAir, 0.35f, 0.2f); air_ = 2; airLoopT_ = 0; } }
        if (busyAir && air_ != 0 && !in.grounded) { o.stopSlot(3, 0.15f); air_ = 0; }
        // --- приземление
        if (in.grounded && (air_ != 0 || wasAir)) {
            if (air_ != 0 || airLongT_ > 0.12) o.stopSlot(3, 0.15f);
            air_ = 0;
            if (in.landed && !in.rolled && !in.slopeSliding && in.fallHeight >= in.hardLandM) landPend_ = 0.1;   // кадр кувырка может прийти позже посадки
        }
        if (landPend_ > 0) { landPend_ -= dt; if (in.rolled || in.slopeSliding || !in.grounded) landPend_ = 0; else if (landPend_ <= 0) o.play(BodyClip::LandHard, 0.05f, 0.25f); }
        airLongT_ = in.grounded ? 0 : airLongT_ + dt;
        // --- кувырок, подкат, удары
        if (in.slopeSliding) {
            if (!slope_) {
                slopeT_ = 0; slopeLoop_ = false;
                o.play(BodyClip::SlopeSlideStart, 0.15f, 0.2f); o.stopSlot(3, 0.1f); air_ = 0;
            } else if (!slopeLoop_) {
                slopeT_ += dt;
                if (slopeT_ >= ClipDef(BodyClip::SlopeSlideStart).len - 0.15f) {
                    o.play(BodyClip::SlopeSlideLoop, 0.15f, 0.2f); slopeLoop_ = true;
                }
            }
        } else if (in.rolled) { rollT_ = t_; o.stopSlot(3, 0.1f); air_ = 0;
            // 07.12 днём (лог 18:56: 6 кувырков, клип кувырка не играл, тело стояло базовой стойкой, пока крутился меш): при вращении меша
            // тело держит группировку (JumpCoil, последний кадр) до конца кувырка; без вращения меша — родной клип кувырка
            if (!in.rollMesh) o.play(BodyClip::Roll, 0.2f, 0.2f, in.rollDur > 0.2 ? (float)(1.27 / in.rollDur) : 1.f);
            else { o.play(BodyClip::Coil, 0.1f, -1.f); rollTuck_ = true; } }
        else if (slope_) {
            if (in.jumped || !in.grounded) o.stopSlot(2, 0.12f);
            else if (in.sliding) o.play(BodyClip::Slide, 0.15f, 0.2f);
            else { slideEndT_ = t_; o.play(BodyClip::SlideEnd, 0.1f, 0.2f); }
        }
        else if (in.slideBegan) { o.play(BodyClip::Slide, 0.4f, 0.4f); o.stopSlot(3, 0.1f); air_ = 0; }
        else if (in.slideEnded && rollTuck_) { rollTuck_ = false; o.stopSlot(2, 0.25f); }   // конец кувырка: выход из группировки, без «вставания» из подката
        else if (in.slideEnded) { slideEndT_ = t_; o.play(BodyClip::SlideEnd, 0.1f, 0.2f); }
        if (rollTuck_ && (t_ - rollT_) > in.rollDur + 0.4) { rollTuck_ = false; o.stopSlot(2, 0.25f); }   // страховка: конец кувырка не пришёл
        if (in.strikeAir) o.play(in.speed < 2.0 ? BodyClip::MeleeAirStill : BodyClip::MeleeAir, 0.1f, 0.2f);
        if (in.strikeSlide && !in.slopeSliding) o.play(BodyClip::MeleeSlide, 0.1f, 0.1f);
        if (in.strikeLow) o.play(BodyClip::MeleeLow, 0.1f, 0.2f);
        // --- поджатие ног в воздухе (Coil)
        // поджатие — только осознанное в воздухе (>0.3 с после отрыва) или над колючкой; присед жеста прыжка в момент отрыва — обычный прыжок
        // уровень, не фронт: прыжок авто-поджимает ноги в момент отрыва (tuckBegan до порога), а осознанный присед/колючка приходят позже при уже поджатых ногах
        const bool wantCoil = !in.grounded && !busyAir && in.tucked && (in.coilZone || (in.airCrouch && airT_ > 0.12));
        // 07.12 «поджатие должно выигрывать»: слот полёта гасим и не переподтверждаем, JumpCoil держит последний кадр (blendOut<0, UE3 AnimNodeSlot)
        if (wantCoil && !coil_) { if (air_ != 0) o.stopSlot(3, 0.12f); air_ = 0; o.play(BodyClip::Coil, 0.15f, -1.f); coil_ = true; coilHold_ = 0.3; }
        if (coil_ && wantCoil) coilHold_ = 0.3;
        if (coil_ && !wantCoil) { coilHold_ -= dt; if ((coilHold_ <= 0 || in.tuckEnded) && !in.grounded) { coil_ = false; o.play(BodyClip::CoilEnd, 0.25f, 0.35f); } }
        if ((in.grounded || busyAir) && coil_) {   // посадка или хват/трос/воллран: снять удержанный кадр поджатия, если слот 2 этим кадром никто не занял;
            bool slot2 = false; for (int i = 0; i < o.n; ++i) if (!o.cmd[i].stop && o.cmd[i].slot == 2) slot2 = true;   // клип слота 2 ниже по Step идёт после стопа и перекрывает его
            if (!slot2) o.stopSlot(2, 0.15f); coil_ = false; }
        // --- воллран: старт-клип, затем цикл; выход — стоп слота 2, прыжок со стены — клип слота 3
        if (in.wallRun) {
            if (!wr_) { wr_ = true; wrRight_ = in.wallRunRight; wrT_ = 0; o.stopSlot(3, 0.1f); air_ = 0; o.play(wrRight_ ? BodyClip::WallRunStartR : BodyClip::WallRunStartL, 0.15f, 0.15f); wrLoop_ = false; }
            wrT_ += dt; wrRight_ = in.wallRunRight;
            if (!wrLoop_ && wrT_ > 0.42) { wrLoop_ = true; o.play(wrRight_ ? BodyClip::WallRunLoopR : BodyClip::WallRunLoopL, 0.1f, 0.15f); }
        } else if (wr_) {
            wr_ = false; wrLoop_ = false; wrEndT_ = t_; wrEndRight_ = wrRight_; o.stopSlot(2, 0.15f);
        }
        if (!wr_ && (t_ - wrEndT_) < 0.3 && (in.jumped || in.wallJumped || in.wallKicked)) { wrEndT_ = -1e9; o.play(wrEndRight_ ? BodyClip::WallJumpR : BodyClip::WallJumpL, 0.2f, 0.2f); air_ = 1; airClipLen_ = 1.5f; airClipT_ = 0; }
        if (in.wallKicked && !wr_) o.play(BodyClip::WallKick, 0.1f, 0.2f);
        // --- хват/вис (уступ, труба)
        const bool hangNow = in.climbing && !in.zip && in.hangAnim;
        if (hangNow && !hang_) { hang_ = true; o.stopSlot(3, 0.1f); air_ = 0; o.play(in.onPipe ? BodyClip::PipeHang : BodyClip::HangFree, 0.2f, 0.25f); }
        else if (!hangNow && hang_) { hang_ = false; o.stopSlot(2, 0.2f); }
        // --- зиплайн
        if (in.zipEntered) { zip_ = true; zipT_ = 0; zipLoop_ = false; o.stopSlot(3, 0.1f); air_ = 0; o.play(BodyClip::ZipStart, 0.2f, 0.4f); }
        if (zip_ && in.zip) { zipT_ += dt; if (!zipLoop_ && zipT_ > 1.1) { zipLoop_ = true; o.play(BodyClip::ZipLoop, 0.3f, 0.3f); } }
        if (in.zipReleased) { zip_ = false; zipLoop_ = false; o.play(BodyClip::ZipOff, 0.2f, 0.2f); }
        else if (zip_ && !in.zip) { zip_ = false; zipLoop_ = false; o.stopSlot(2, 0.2f); }
        // --- балка
        const bool balNow = in.balance && in.grounded && in.balanceAnim;
        if (balNow) { const bool moving = in.speed > 0.25; if (!bal_ || moving != balMoving_) { bal_ = true; balMoving_ = moving; o.play(moving ? BodyClip::BalanceFwd : BodyClip::BalanceStill, 0.3f, 0.3f); } }
        else if (bal_) { bal_ = false; o.stopSlot(2, 0.25f); }
        // --- волт: прыжок с разбега над препятствием (поверхность под телом выше точки отрыва), поджатые ноги
        vault_ = false;
        if (in.bounced) { if (vaultPlayed_) o.stopSlot(2, 0.12f); vaultPlayed_ = true; vaultBlockT_ = t_ + 1.5; }   // отпрыг от спрингборда — обычный прыжок
        if (t_ >= vaultBlockT_ && in.vaultAnim && !in.grounded && !busyAir && in.surfaceBelow < 1e8 && t_ - jumpT_ < 1.2) {
            const double surfY = in.feetY - in.surfaceBelow, rise = surfY - takeoffY_;
            if (in.speed >= 3.0 && rise >= 0.3 && rise <= 1.5 && in.tucked) vault_ = true;
        }
        if (vault_ && !vaultPlayed_) { vaultPlayed_ = true; o.stopSlot(3, 0.1f); air_ = 0; o.play(vaultRise() > 1.0 ? BodyClip::VaultOverHigh : BodyClip::VaultOver, 0.12f, 0.2f); }
        if (in.grounded && t_ >= vaultBlockT_) vaultPlayed_ = false;
        if (in.surfaceBelow < 1e8) vaultRise_ = (in.feetY - in.surfaceBelow) - takeoffY_;
        prevGrounded_ = in.grounded;
        slope_ = in.slopeSliding;
        return o;
    }
    // Состояние для тестов/лога.
    int airState() const { return air_; }
    bool hanging() const { return hang_; }
    bool coiling() const { return coil_; }
private:
    double vaultRise() const { return vaultRise_; }
    bool any_ = false, prevGrounded_ = true, wr_ = false, wrLoop_ = false, wrRight_ = true, wrEndRight_ = true, hang_ = false, zip_ = false, zipLoop_ = false, bal_ = false, balMoving_ = false, coil_ = false, vault_ = false, vaultPlayed_ = false;
    double coilHold_ = 0, vaultBlockT_ = -1e9, landPend_ = 0;
    bool slope_ = false, slopeLoop_ = false;
    double slopeT_ = 0;
    int air_ = 0;   // 0 нет, 1 клип прыжка, 2 цикл полёта
    bool rollTuck_ = false;
    double t_ = 0, airT_ = 0, airLongT_ = 0, airClipT_ = 0, airClipLen_ = 1.5, jumpT_ = -1e9, rollT_ = -1e9, slideEndT_ = -1e9, wrT_ = 0, wrEndT_ = -1e9, zipT_ = 0, takeoffY_ = 0, vaultRise_ = 0, airLoopT_ = 0;
};
}
