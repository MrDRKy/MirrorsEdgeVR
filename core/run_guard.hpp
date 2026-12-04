#pragma once
// Страж бега (01.12.2026, docs/specs/ME_RUN_GUARD_2026_12_01.md): стик отклонён и руки машут, а скорость тела не набирается
// без законной причины -> выйти из застрявшего приседа и добрать скорость по курсу; заодно сказать, где терялась скорость.
#include <cmath>
#include <algorithm>
namespace mevr {
struct RunGuardIn {
    double dt = 1.0 / 72;
    bool grounded = false, freeMode = false, climbing = false, sliding = false, owns = false;
    bool special = false;            // трос/перекладина/балка/полёт после качания
    double landKeep = 0, timeScale = 1.0;
    double stick = 0, target = 0;    // величина стика (0..1), цель локомоции (м/с) — уже умноженная на speedScale
    double speedScale = 1.0;         // множитель Traversal (присед/посадка с пикирования): страж сравнивает с целью без него (02.12)
    double runS = 0;                 // сглаженный мах (для отчёта «почему молчу»: без маха это не жалоба)
    double runRef = 7.2;             // скорость бега локомоции: «медленно» для отчёта = ниже половины
    double vx = 0, vz = 0;           // скорость тела после шага Traversal
    double fx = 0, fz = 1;           // курс (единичный)
    bool wallBlocked = false; double sinceBlock = 1e9, blockNx = 0, blockNz = 0;
    bool tucked = false, crouchHeld = false, roomToStand = true; double eyeH = 1.7;
    // диагностика: где терялась скорость
    double bodyPreSpeed = 0;         // скорость тела в начале тика, до локомоции
    double prevOutSpeed = 0;         // скорость тела на выходе прошлого тика
    double locoSpeed = 0;            // после шага локомоции, до Traversal
    bool locoGrounded = true;        // что локомоция получила как «на земле»
};
struct RunGuardDiag { int ticks = 0, trvCut = 0, outsideCut = 0, locoAir = 0, landKeep = 0, tucked = 0; double stallSec = 0, minSpeed = 1e9, maxSpeed = 0; };
struct RunGuardOut {
    bool fired = false;              // начали помогать на этом тике (для лога)
    bool gaveUp = false;             // сдались на этом тике (для лога)
    bool boost = false; double vx = 0, vz = 0;   // новая скорость тела
    bool release = false;            // отпустить присед
    bool quiet = false; int quietWhy = 0; double quietTarget = 0, quietSpeed = 0, quietSec = 0;   // 02.12: долгий застой, а страж молчит — почему (раз за эпизод)
    RunGuardDiag diag;               // окно застоя на момент fired/gaveUp
};
class RunGuard {
public:
    // Причины молчания (битовая маска quietWhy)
    static constexpr int kWhyNotFree = 1, kWhyClimb = 2, kWhySlide = 4, kWhyOwns = 8, kWhySpecial = 16, kWhyLandKeep = 32, kWhySlowMo = 64,
                         kWhyLowTarget = 128, kWhyReversal = 256, kWhyWall = 512, kWhyCrouch = 1024, kWhyAboveLim = 2048, kWhyRising = 4096, kWhyCooldown = 8192;
    double stallTime = 0.4, accel = 12.0, giveUpTime = 2.0, cooldown = 2.0;
    double minRise = 1.5;            // м/с²: если за окно застоя скорость росла быстрее — это разгон, а не застой (02.12; штатный accelUp=5)
    double quietAfter = 1.0;         // с медленного бега с махом до отчёта «почему молчу»
    RunGuardOut Step(const RunGuardIn& in) {
        RunGuardOut o;
        const double dt = std::max(0.0, in.dt);
        const double cur = std::hypot(in.vx, in.vz);
        // отчёт «почему молчу»: на земле, стик и мах, а скорость ниже половины бега дольше quietAfter — и страж не помогает
        const bool complain = in.grounded && in.stick >= 0.9 && in.runS >= 0.6 && cur < 0.5 * in.runRef && !active_;
        if (complain) quietT_ += dt; else { quietT_ = 0; quietSent_ = false; }
        int why = 0;
        if (cool_ > 0) { cool_ -= dt; Reset(); why |= kWhyCooldown; return Quiet(o, in, cur, why); }
        const double scale = std::clamp(in.speedScale, 0.05, 1.0);
        const bool crouchOk = in.tucked && (in.crouchHeld || in.eyeH < 1.40 || !in.roomToStand);
        const double target = crouchOk ? in.target : in.target / scale;   // урезанная цель без законной причины — не оправдание
        if (!in.freeMode) why |= kWhyNotFree;
        if (in.climbing) why |= kWhyClimb;
        if (in.sliding) why |= kWhySlide;
        if (in.owns) why |= kWhyOwns;
        if (in.special) why |= kWhySpecial;
        if (in.landKeep > 0) why |= kWhyLandKeep;
        if (in.timeScale < 0.95) why |= kWhySlowMo;
        if (target < 2.5) why |= kWhyLowTarget;
        const bool eligible = in.grounded && in.stick >= 0.9 && why == 0;
        if (cur > 0.5 && (in.vx * in.fx + in.vz * in.fz) < 0) why |= kWhyReversal;
        if ((in.wallBlocked || in.sinceBlock < 0.3) && (in.blockNx * in.fx + in.blockNz * in.fz) < -0.3) why |= kWhyWall;
        if (crouchOk) why |= kWhyCrouch;
        const double lim = (active_ ? 0.8 : 0.5) * target;
        if (cur >= lim) why |= kWhyAboveLim;
        if (!eligible || why) { Reset(); return Quiet(o, in, cur, why); }
        if (stall_ <= 0) winStart_ = cur;
        stall_ += dt;
        d_.ticks++; d_.stallSec = stall_; d_.minSpeed = std::min(d_.minSpeed, cur); d_.maxSpeed = std::max(d_.maxSpeed, cur);
        if (in.locoSpeed - cur > 0.03) d_.trvCut++;
        if (in.prevOutSpeed - in.bodyPreSpeed > 0.03) d_.outsideCut++;
        if (!in.locoGrounded) d_.locoAir++;
        if (in.landKeep > 0) d_.landKeep++;
        if (in.tucked) d_.tucked++;
        if (stall_ < stallTime) return o;
        if (!active_ && cur - winStart_ >= minRise * stall_) {   // скорость растёт — идёт разгон, окно начинаем заново
            Reset(); return Quiet(o, in, cur, kWhyRising);
        }
        if (!active_) { active_ = true; activeT_ = 0; o.fired = true; o.diag = d_; }
        activeT_ += dt;
        if (activeT_ > giveUpTime && cur < 0.5 * target) { o.gaveUp = true; o.diag = d_; Reset(); cool_ = cooldown; return o; }
        o.release = in.tucked && in.roomToStand && !in.crouchHeld;
        const double fl = std::hypot(in.fx, in.fz);
        if (fl > 1e-6) {
            const double ns = std::min(target, cur + accel * dt);
            o.boost = true; o.vx = in.fx / fl * ns; o.vz = in.fz / fl * ns;
        }
        return o;
    }
private:
    RunGuardOut& Quiet(RunGuardOut& o, const RunGuardIn& in, double cur, int why) {
        if (quietT_ >= quietAfter && !quietSent_) {
            quietSent_ = true; o.quiet = true; o.quietWhy = why; o.quietTarget = in.target / std::clamp(in.speedScale, 0.05, 1.0); o.quietSpeed = cur; o.quietSec = quietT_;
        }
        return o;
    }
    void Reset() { stall_ = 0; active_ = false; activeT_ = 0; d_ = RunGuardDiag{}; }
    double stall_ = 0, activeT_ = 0, cool_ = 0, winStart_ = 0, quietT_ = 0; bool active_ = false, quietSent_ = false; RunGuardDiag d_;
};
}  // namespace mevr
