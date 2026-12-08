#pragma once
// Ядро «марионетки»: движение игрока целиком ведёт Traversal (vrtest), ME отдаёт мир (трассы), столкновения и триггеры.
// Чистая логика без игры и без потоков: вызывается из хука игрового потока раз в тик (~72 Гц), тестируется на BoxWorld.
// Координаты — мир Traversal (м, Y вверх, вперёд −Z); рига — OpenXR STAGE (x вправо, y вверх, −z вперёд), эффективная
// позиция = R(yaw)·p + tOff, как в vrtest. Перевод в UU делает адаптер (ue_to_trav.hpp).
#include "arm_ik.hpp"
#include "rig_eye.hpp"
#include "visual_arm.hpp"
#include <cmath>
#include <algorithm>
#include "mevr_math.hpp"
#include "vr_loco.hpp"
#include "run_guard.hpp"
#include <vector>
#include "balance_rail.hpp"
#include "balance_assist.hpp"
#include "swing_model.hpp"
#include "zip_line.hpp"
#include "grip_filter.hpp"
#include "../src/shared/gestures/traversal.hpp"
#include "../src/shared/gestures/turning.hpp"
namespace mevr {
// Центр головы вместо шлема: шлем стоит у глаз (спереди), центр вращения головы ~9 см позади и ~6 см ниже. При наклоне головы вниз глаз опускается и уезжает вперёд,
// а центр почти нет — по высоте без наклона поправка нулевая (стоя прямо всё как раньше). Вертикальная поправка, м; прибавляется к высоте шлема.
inline double HeadCenterDy(const Quat& q) {
    const Vec3 f = Rotate(q, {0, 0, -1}), u = Rotate(q, {0, 1, 0});
    const double d = -0.09 * f.y - 0.06 * (u.y - 1.0);
    return std::isfinite(d) ? std::clamp(d, -0.15, 0.15) : 0.0;
}
struct DriveIn {
    double dt = 1.0 / 72;
    Pose head;                        // OpenXR STAGE
    Pose hand[2];
    bool handOk[2] = {true, true};
    Vec3 aim[2] = {{0, 0, -1}, {0, 0, -1}};   // куда смотрит ладонь (aim pose, оси OpenXR)
    bool grip[2] = {false, false}, trigger[2] = {false, false};
    float stickL[2] = {0, 0}, stickR[2] = {0, 0};
    bool turnInputFrozen = false;       // нулевой стик из маски меню не означает физическое отпускание
    bool stickClick = false;          // дэш
    bool crouchBtn = false;
    float runIntensity = 0;           // 0..1 от GestureTracker
    bool jump = false;                // импульс прыжка (jumpCandidate)
    bool headTurnFast = false;        // BlockHeadTurnFast
    bool tracking = true;
    double timeScale = 1.0;           // WorldInfo.TimeDilation (слоумо): физика тела идёт во «внутриигровом» времени, жесты — в реальном
    double yShift = 0;                // добавка к высоте головы/рук: в LOCAL пол на ~1.6 м ниже начала (в STAGE 0)
};
struct DriveObs {                     // что игра реально сделала с марионеткой (мир Traversal)
    bool valid = false;
    double x = 0, feet = 0, z = 0;
    double vx = 0, vy = 0, vz = 0;
    bool headingValid = false; double hx = 0, hz = -1;   // курс игры (единичный, мир Traversal): при взятии управления голова смотрит туда
};
struct DriveOut {
    bool active = false;
    trav::V3 rigOrigin{};             // начало рига в мире: eye_world = R(yaw)·eye_stage + rigOrigin
    double yaw = 0;                   // рад, поворот рига (vrtest yawRad)
    trav::V3 feet{};                  // куда должна встать марионетка: низ капсулы тела
    trav::V3 vel{};                   // скорость тела Traversal, м/с
    double cy = 0.9, hh = 0.9, r = 0.3;   // центр и размеры капсулы тела Traversal (м): цилиндр pawn подгоняется под них
    bool grounded = false;
    bool crouchWatchdog = false, wdHeld = false, wdSticky = false, wdBtn = false; int wdProf = 0, wdFreeExit = 0; float wdEye = 0;   // страж «маленький» сработал на этом тике (диагностика)
    bool runGuardFired = false, runGuardGaveUp = false, runGuardRelease = false; mevr::RunGuardDiag runGuardDiag; double rgTarget = 0, rgSpeed = 0, rgEye = 0; bool rgTucked = false, rgRoom = true; bool rgQuiet = false; int rgQuietWhy = 0; double rgQuietTarget = 0, rgQuietSpeed = 0, rgQuietSec = 0, rgScale = 1, rgRunS = 0;   // 02.12: страж молчит при долгом застое — почему   // страж бега (01.12): событие этого тика для лога
    double turnVignette = 0;
    double fwdX = 0, fwdZ = -1;       // курс головы в мире (единичный), для курса контроллера
    bool balActive = false, balDanger = false, balFell = false, balHapticNow = false;   // балка (D58): режим, опасный, упал, вибрация на этом тике
    double viewRoll = 0;              // итоговый крен вида, рад: балка + воллран (> 0 — верх вправо)
    double balBF = 0, balRoll = 0, balControl = 0; float balHaptic[2] = {0, 0};
    bool swingNear = false, swingActive = false, swingEntered = false, swingReleased = false, swingThrown = false; double swingTheta = 0, swingArmV = 0, swingArmAge = 1e9, swingDir = 0;
    bool zipActive = false, zipEntered = false, zipReleased = false; int zipWhy = 0; double zipDip = 0;   /* zipWhy: 1 грип потерян, 2 конец троса; zipDip: длина пережитого провала грипа, с (в тик возврата) */   // зиплайн: режим, события тика   // перекладина (D58): режим, события тика, угол маятника
};
class DriveCore {
public:
    // Профиль ME: отпрыг от стены выключен (решение пользователя 15.10); вместо бега вверх по стене — отпрыг вверх (wallKickEnabled).
    static trav::Params MeParams() { trav::Params p; p.wallJumpEnabled = false; p.diveEnabled = false; p.dashEnabled = false; p.glideEnabled = false; p.slopeSlideEnabled = true; p.slopeSlideMaxNy = 0.90; p.slopeSlideRunMaxNy = 0.90; p.wallKickMinWall = 2.2; p.wallKickFromStand = true; p.wallKickPlanarDist = 0.8; p.wallKickAutoDist = 0.5; return p; }   // воллклаймб: кромка ниже 2.2 м = хват руками (видео 22.10 09:05); с земли без скорости — рывок, как присасывание в ME; авто в полёте — только у самой стены (спека ME_WALLCLIMB_2026_11_19); coyote 0.45 (T-1291EC06) откачен 26.11 по HMD-жалобе — дефолт Params 0.2, включить: coyoteTime=0.45 в params_live
    DriveCore(const trav::WorldQuery* q) : empty_(), q_(q), wrap_(q, &dynHooks, &dynamicHooks), trv_(MeParams(), &empty_) { trv_.useQuery(&wrap_); }
    double backX_ = 0, backZ_ = 0; bool haveBack_ = false;
    double zBlend_ = 1, zEx_ = 0, zEz_ = 0, zEc_ = 0, zRelX_ = 0, zRelZ_ = 0, zRelDh_ = 0.5, zSw_ = 0, zSwV_ = 0, zVPrev_ = 0, zPh_ = 0, zRoll_ = 0;   // зиплайн «в руке»: смещение кисти от головы, раскачка вдоль троса
    bool zActive_ = false; int zWhy_ = 0; double zDipOut_ = 0; int zIdx_ = -1; double zS_ = 0, zV_ = 0, zCool_ = 0, zGripLost_ = 0; int zLastIdx_ = -1;
    bool swHas_[2] = {false, false}; double swAs_[2] = {0, 0}, swT_ = 0, swPeak_ = 0, swBlend_ = 1, swEx_ = 0, swEz_ = 0, swEc_ = 0; bool swActive_ = false; int swBar_ = -1; double swSign_ = 1, swS_ = 0, swCool_ = 0, swGripLost_ = 0, swOffX_ = 0, swOffZ_ = 0, swOffC_ = 0, swPrevHead_ = 0, swPrevHand_[2] = {0, 0}, swHeadV_ = 0, swHandV_ = 0; bool swHavePrev_ = false, swHandPrevOk_[2] = {false, false};
    bool balActive_ = false; double balFallT_ = 0, balFallSide_ = 1, balHeadRefX_ = 0, balHeadRefZ_ = 0, balLeanOff_ = 0; mevr::BalanceOut balOut_;
    mevr::BalanceRail rail;           // балка уровня (D58); не задана — режима нет
    bool ledgeNarrow = false; double swUntr_ = 0, zUntr_ = 0;
    std::vector<mevr::SwingBar> swingBars; mevr::SwingMode swingMode = mevr::SwingMode::Pendulum; mevr::SwingParams swingParams; bool swingOff = false;
    SwingBar swBlockedBar_; // 0.7 с запрещён только повторный хват прежней оси, не следующей
    double swGestureAge_ = 1e9, swFlightT_ = 0, swFlightSpeed_ = 0;
    bool climbPrev_ = false;
    mevr::RunGuard runGuard; bool runGuardOn = true;   // страж бега (01.12, docs/specs/ME_RUN_GUARD_2026_12_01.md); выкл: loco.runGuard=0 в params_live
    double rgPrevOut_ = 0, rgBodyPre_ = 0, rgLoco_ = 0; bool rgLocoGround_ = true;
    bool swReleaseJump_ = false;
    double swReleaseAge_ = 1e9, swDirV_ = 0;   // возраст жеста на отпускании (лог) и память направления последнего взмаха
    double swPrevBody_ = 0, swBodyV_ = 0, swBodyDir_ = 0; bool swHaveBodyPrev_ = false;   // размах виртуального тела: скорость и память направления вылета
    bool swLaunchHand_[2] = {false,false}; // последние действительно закреплённые кисти
    trav::V3 swReleaseOffset_{}; // поза хвата относительно тела при первом отпускании, до debounce
    std::vector<mevr::ZipLine> zipLines; mevr::ZipParams zipParams; bool zipOff = false; double zipHandDbg[2][3] = {}; double zipRejDist = 1e9, zipRejZs = 0, zipRejDot = 0, zipRejHandDy = 0; int zipRejWhy = 0, zipRejHand = -1;   // диагностика входа на трос: ближайшая рука с грипом и почему не села (1 далеко, 2 рука ниже центра+0.3, 3 посадочная зона, 4 лицом против хода)
    mevr::BalanceModel balModel; mevr::BalanceAssist balAssist; static constexpr double kBalSpeed = 2.45, kBalFallPush = 2.5, kBalFallTime = 0.7;
    double bodyBack = 0.0;           // камера впереди центра капсулы на столько метров вдоль курса: тело (меш pawn) оказывается чуть позади глаз
    // Хук «в любую поверхность» (как у Titanfall): у ME нет размеченных точек, поэтому цель для каждой руки — первое попадание луча руки (дальность hookRange).
    // Включается явно (MEVR_HOOK=1): триггер контроллера запускает хук. Список отдаётся миру (TraceWorld::setHooks) по указателю.
    bool dynamicHooks = false;
    trav::V3 shoulderWorld[2] = {}; bool shoulderWorldOk[2] = {false, false};   // оценка реальных плеч игрока (мир Traversal, м): голова ± 0.18 м вбок, −0.20 м вниз — якорь рук решателя
    trav::V3 elbowWorld[2] = {}; bool elbowWorldOk[2] = {false, false};   // локти по ИК (мир Traversal, м)
    trav::V3 handFing[2] = {}, handPalm[2] = {};   // направление пальцев и нормаль ладони в мире Traversal (единичные): ориентация кисти для решателя руки
    double viewDip = 0;               // опускание вида и рук относительно капсулы, м (приземление на мягкий мат: клип проседает, игрок следует за ним); капсулу и Traversal не трогает
    bool handPinOn[2] = {false, false}; trav::V3 handPin[2] = {};   // внешняя привязка кисти к точке мира (Traversal, м), пока зажат грип
    trav::V3 handWorldRaw[2] = {};   // кисти до привязок к перекладине/тросу/кисти Целесты (реальное положение руки)
    trav::V3 handWorld[2] = {}; bool handWorldOk[2] = {false, false};   // кисти в мире Traversal (м), как их видит игрок: цель ИК рук игры
    struct DbgRay { trav::V3 a, d, wp, wn; bool hit; double range; } dbgRay[2] = {};
    std::vector<trav::HookPoint> dynHooks = std::vector<trav::HookPoint>(2, trav::HookPoint{{0, 0, 0}, 0.0, 0.0});
    trav::Traversal& trv() { return trv_; }
    // 29.11 (поезда: pawn едет, ядро нет -> каждый тик сброс по divergeReset=0.75 м, потом отрыв): сдвиг системы отсчёта опоры целиком — тело, цель слежения и смещение головы; скорость не трогаем (в отличие от сброса).
    // 29.11: вынос тела в заданную точку (зажало в геометрии после клаймба): как сброс по расхождению, но по нашему решению; риг сдвигается вместе с телом.
    void relocate(double x, double feet, double z) {
        const double dx = x - tgt_.x, dz = z - tgt_.z;
        trv_.teleport(x, feet, z); trv_.syncFromGame(x, feet, z, 0, 0, 0, true);
        tOffX_ += dx; tOffZ_ += dz; tgt_.x = x; tgt_.y = feet; tgt_.z = z; loco.vx = 0; loco.vz = 0; lagT_ = 0; relocT_ = 0.5;   // 0.5 с не считаем расхождение с pawn: он ещё догоняет новую точку
    }
    void carryFrame(double dx, double dy, double dz) { trv_.body.x += dx; trv_.body.c += dy; trv_.body.z += dz; tgt_.x += dx; tgt_.y += dy; tgt_.z += dz; }
    const trav::Traversal& trv() const { return trv_; }
    bool gripRideHold() const { return zActive_ || swActive_; }   // 25.11: трос/перекладина держит грип — подбор оружия у кисти не срывает хват посреди езды (driveservice фильтрует до шага ядра, здесь состояние прошлого тика)
    const double* glideDiag() const { return glideDiag_; }   // [расстояние между руками, голова−лев.рука, голова−прав.рука, наклон линии рук (dy/d, правая выше +)] последнего шага, м
    Loco loco;
    turn::Controller turner;
    bool turnNeedsRelease_ = false;
    void ApplyTurnProfile(const std::string& text) {
        turn::Config cfg;
        bool stickCrouch = false;
        size_t pos = 0;
        while (pos < text.size()) {
            const size_t end = text.find('\n', pos);
            std::string line = text.substr(pos, end == std::string::npos ? end : end - pos);
            pos = end == std::string::npos ? text.size() : end + 1;
            const size_t comment = line.find('#'); if (comment != std::string::npos) line.resize(comment);
            const size_t eq = line.find('='); if (eq == std::string::npos) continue;
            auto trim = [](std::string v) { const size_t a = v.find_first_not_of(" \t\r"); if (a == std::string::npos) return std::string{}; return v.substr(a, v.find_last_not_of(" \t\r") - a + 1); };
            const std::string key = trim(line.substr(0, eq)), val = trim(line.substr(eq + 1));
            if (key == "turn.smooth") { if (val == "true" || val == "1") cfg.mode = turn::Mode::Smooth; else if (val == "false" || val == "0") cfg.mode = turn::Mode::Snap; continue; }
            if (key == "turn.stickCrouch") {
                if (val == "true" || val == "1") stickCrouch = true;
                else if (val == "false" || val == "0") stickCrouch = false;
                continue;
            }
            if (key != "turn.snapAngleDeg" && key != "turn.smoothSpeedDeg") continue;
            char* tail = nullptr; const double n = std::strtod(val.c_str(), &tail);
            if (val.empty() || !tail || *tail || !std::isfinite(n)) continue;
            if (key == "turn.snapAngleDeg") cfg.snapAngleDeg = std::clamp(n, 15.0, 180.0);
            else cfg.smoothSpeedDeg = std::clamp(n, 30.0, 360.0);
        }
        if (cfg.mode != turner.config().mode) { turner.reset(); turnNeedsRelease_ = true; }
        if (stickCrouch != stickCrouchEnabled_) {
            stickCrouchEnabled_ = stickCrouch;
            DisarmStickCrouch();
            turner.reset();
            turnNeedsRelease_ = true;
        }
        turner.setConfig(cfg);
    }
    double divergeReset = 0.75;       // м: расхождение с реальной позицией марионетки — телепорт
    double divergeSoft = 0.25, divergeSoftTime = 0.4;   // м, с: небольшое, но устойчивое расхождение (pawn не проходит там, где проходит капсула: застревание «между двух объектов») — тоже возврат к факту
    double lagT_ = 0, relocT_ = 0;
    GripFilter gripF_[2];
    long resets = 0, ticks = 0;
    double maxFollowErr = 0;          // макс. расхождение цель−факт за окно (диагностика)
    void Reset() { started_ = false; haveBack_ = false; lagT_ = 0; gripF_[0].reset(); gripF_[1].reset(); swActive_ = false; zActive_ = false; swCool_ = zCool_ = 1.0; swBlockedBar_ = {}; swFlightT_ = 0; swReleaseJump_ = false; swReleaseAge_ = 1e9; swGestureAge_ = 1e9; swDirV_ = 0; swHaveBodyPrev_ = false; swBodyV_ = 0; swBodyDir_ = 0; climbPrev_ = false; DisarmStickCrouch(); stickCrouchDip_ = 0; }   // респавн/загрузка: общий защитный интервал, без старого перелёта; climbPrev_ — фронт хвата (обнуление скорости на входе) определён и после сброса
    DriveOut step(const DriveIn& in, const DriveObs& obs) {
        DriveOut o;
        if (!obs.valid || !in.tracking || !(in.dt > 0)) { swFlightT_ = 0; DisarmStickCrouch(); return o; }
        // Повреждённый sample нельзя сохранять в offsets при старте/Reset:
        // последующие хорошие позы уже не пересчитывают инициализированный риг.
        const auto finite3 = [](double x,double y,double z) { return std::isfinite(x) && std::isfinite(y) && std::isfinite(z); };
        const auto& hq = in.head.q;
        const double q2 = double(hq.x)*hq.x + double(hq.y)*hq.y + double(hq.z)*hq.z + double(hq.w)*hq.w;
        if (!std::isfinite(in.dt) || !std::isfinite(in.yShift) ||
            !finite3(in.head.p.x,in.head.p.y,in.head.p.z) || !(q2 > .25 && q2 < 4) ||
            !finite3(obs.x,obs.feet,obs.z) || !finite3(obs.vx,obs.vy,obs.vz) ||
            (obs.headingValid && (!std::isfinite(obs.hx) || !std::isfinite(obs.hz)))) { swFlightT_ = 0; DisarmStickCrouch(); return o; }
        ++ticks;
        const float dt = (float)std::min(0.1, in.dt);
        const double hx = in.head.p.x, hy = in.head.p.y, hz = in.head.p.z;
        if (!started_) {   // рига: голова встаёт над марионеткой
            yaw_ = 0;
            if (obs.headingValid) {   // риг поворачивается так, чтобы взгляд головы совпал с курсом игры
                const Vec3 fw = Rotate(in.head.q, {0, 0, -1}); const double fl2 = std::hypot(fw.x, fw.z);
                if (fl2 > 0.35) yaw_ = std::atan2(obs.hz, obs.hx) - std::atan2(fw.z, fw.x);
            }
            { const double c = std::cos(yaw_), s = std::sin(yaw_); tOffX_ = obs.x - (hx * c - hz * s); tOffZ_ = obs.z - (hx * s + hz * c); }
            trv_.teleport(obs.x, obs.feet, obs.z); trv_.syncFromGame(obs.x, obs.feet, obs.z, obs.vx, obs.vy, obs.vz, true);
            loco = Loco{}; started_ = true; haveTarget_ = false;
        } else if (relocT_ > 0) { relocT_ -= dt; lagT_ = 0;
        } else if (haveTarget_) {   // игра могла не пустить марионетку: берём факт (ME — оракул коллизий)
            const double ex = obs.x - tgt_.x, ey = obs.feet - tgt_.y, ez = obs.z - tgt_.z;
            const double e = std::sqrt(ex * ex + ez * ez);
            maxFollowErr = std::max(maxFollowErr, std::max(e, std::fabs(ey)));
            const double lagNow = std::max(e, std::fabs(ey));
            lagT_ = lagNow > divergeSoft ? lagT_ + dt : 0.0;
            if (e > divergeReset || std::fabs(ey) > divergeReset || lagT_ > divergeSoftTime) {
                lagT_ = 0;
                ++resets; trv_.teleport(obs.x, obs.feet, obs.z); trv_.syncFromGame(obs.x, obs.feet, obs.z, obs.vx, obs.vy, obs.vz, true);
                tOffX_ += obs.x - tgt_.x; tOffZ_ += obs.z - tgt_.z;
                loco.vx = (float)obs.vx; loco.vz = (float)obs.vz;
            }
        }
        // курс головы в мире: проекция «вперёд» на горизонталь, при взгляде вниз/вверх — по «вверх» головы (vrtest)
        const Vec3 fwdH = Rotate(in.head.q, {0, 0, -1}), upH = Rotate(in.head.q, {0, 1, 0});
        float fx = fwdH.x, fz = fwdH.z; const float fy = fwdH.y;
        const float fl = std::sqrt(fx * fx + fz * fz);
        if (fl > 0.35f) { fx /= fl; fz /= fl; }
        else {
            float ux = upH.x, uz = upH.z;
            if (fy >= 0) { ux = -ux; uz = -uz; }
            const float ul = std::sqrt(ux * ux + uz * uz);
            if (ul > 0.05f) { fx = ux / ul; fz = uz / ul; } else if (fl > 1e-3f) { fx /= fl; fz /= fl; } else { fx = 0; fz = -1; }
        }
        UpdateStickCrouch(in);
        { turn::Input tin; tin.dt = dt; tin.axisX = in.stickR[0]; tin.axisY = in.stickR[1];
          if (in.turnInputFrozen) { turner.reset(); turnNeedsRelease_ = true; tin.axisX = tin.axisY = 0; }
          else if (turnNeedsRelease_) { if (std::fabs(tin.axisX) < .4 && std::fabs(tin.axisY) < .4) turnNeedsRelease_ = false; else { tin.axisX = 0; tin.axisY = 0; } }
          if (stickCrouchEnabled_) tin.axisY = 0;   // вертикаль у приседа, горизонталь по-прежнему управляет поворотом
          turner.step(tin);
          const double d = turner.deltaYawDeg() * 3.14159265358979 / 180.0;
          if (d != 0) {   // риг вращается вокруг головы
              const double c0 = std::cos(yaw_), s0 = std::sin(yaw_);
              yaw_ += d;
              const double c1 = std::cos(yaw_), s1 = std::sin(yaw_);
              tOffX_ += (c0 * hx - s0 * hz) - (c1 * hx - s1 * hz);
              tOffZ_ += (s0 * hx + c0 * hz) - (s1 * hx + c1 * hz);
          } }
        const float cy = (float)std::cos(yaw_), sy = (float)std::sin(yaw_);
        const float wfx = fx * cy - fz * sy, wfz = fx * sy + fz * cy;
        // --- Балка (D58): рельса вдоль балки, скорость ≈ нативной, падение при потере равновесия
        const double bFeetY = trv_.body.c - trv_.body.hh;
        const bool balPrev = balActive_;
        if (balFallT_ > 0) { balFallT_ -= dt; balActive_ = false; }
        else {
            balActive_ = rail.set && rail.Inside(trv_.body.x, trv_.body.z, bFeetY);
            if (balActive_ && !balPrev) { balModel.Reset(); }
            if (balActive_ && balModel.fell()) { balFallT_ = kBalFallTime; balFallSide_ = balModel.bf() < 0 ? -1.0 : 1.0; balActive_ = false; }
        }
        if (!balActive_ && balFallT_ <= 0 && (balPrev || balModel.fell())) balModel.Reset();   // после падения/выхода модель чистая (иначе BF=1 висит в логе)
        LocoIn li;
        const double tsc = std::isfinite(in.timeScale) ? std::clamp(in.timeScale, 0.05, 1.0) : 1.0;
        li.dt = dt * (float)tsc; li.fx = wfx; li.fz = wfz; li.stickX = in.stickL[0]; li.stickY = in.stickL[1];
        li.runIntensity = std::min(1.0f, in.runIntensity); li.runOver = std::clamp(in.runIntensity - 1.0f, 0.0f, 1.0f); li.headTurnFast = in.headTurnFast;
        li.grounded = trv_.body.grounded; li.ownsVelocity = trv_.ownsVelocity();
        li.landKeep = trv_.landKeep(); li.landKeepDecel = trv_.landKeepDecel(); li.airLock = trv_.airLock(); li.speedScale = trv_.speedScale(); li.wallBlocked = trv_.groundBlocked(); li.sinceBlock = trv_.sinceGroundBlock();
        if (trv_.groundBlocked() || trv_.sinceGroundBlock() < 0.3) { li.blockNx = (float)trv_.groundBlockNx(); li.blockNz = (float)trv_.groundBlockNz(); }   // нормаль свежего упора: прижим в стену ограничен (T-4EF43132)
        if (swFlightT_ > 0) {
            // Сохраняем лишь импульс. Никаких записей позиции/привязки к цели в полёте.
            const bool steer = std::hypot(in.stickL[0], in.stickL[1]) > .2;
            if (steer || swingOff || swingBars.empty() || trv_.body.grounded || trv_.ownsVelocity() ||
                swActive_ || zActive_ || std::hypot(trv_.body.vx,trv_.body.vz) < swFlightSpeed_*.8) swFlightT_ = 0;
            else { li.airLock = std::max(li.airLock, swFlightT_); swFlightT_ = std::max(0.0, swFlightT_ - li.dt); }
        }
        loco.vx = (float)trv_.body.vx; loco.vz = (float)trv_.body.vz;
        rgBodyPre_ = std::hypot(trv_.body.vx, trv_.body.vz); rgLocoGround_ = li.grounded;
        const bool wrote = loco.step(li);
        if (wrote && !trv_.ownsVelocity()) { trv_.body.vx = loco.vx; trv_.body.vz = loco.vz; }
        rgLoco_ = std::hypot(trv_.body.vx, trv_.body.vz);
        if (rail.set && (balActive_ || balFallT_ > 0)) {   // скорость только вдоль балки, не быстрее нативной; при падении — боковой толчок
            double al = trv_.body.vx * rail.dx + trv_.body.vz * rail.dz; al = std::clamp(al, -kBalSpeed, kBalSpeed);
            const double side = balFallT_ > 0 ? balFallSide_ * kBalFallPush : 0.0;
            trv_.body.vx = al * rail.dx + side * rail.nx; trv_.body.vz = al * rail.dz + side * rail.nz;
            if (balFallT_ > 0) loco.vx = (float)trv_.body.vx, loco.vz = (float)trv_.body.vz;
        }
        const float mag = std::min(1.0f, std::sqrt(in.stickL[0] * in.stickL[0] + in.stickL[1] * in.stickL[1]));
        trav::Input ti;
        ti.dt = dt; ti.timeScale = tsc; ti.jump = in.jump; ti.fx = wfx; ti.fz = wfz;
        ti.jumpSwing = in.jump ? std::clamp(in.runIntensity, 0.0f, 1.0f) : -1.0;   // интенсивность взмаха в момент прыжка — для jumpForceMin/Max
        ti.stickX = in.stickL[0]; ti.stickY = in.stickL[1]; ti.stickClick = in.stickClick; ti.crouch = in.crouchBtn || stickCrouchHeld_;
        {   // 28.11 (видео 13:07, лог 590-612 с): сжат на земле, а голова физически выше 1.45 м и стик-присед не держится — «маленький» 22 с. Страж: >0.8 с такого — отпустить присед и встать.
            const double eyeH = in.head.p.y + in.yShift;
            const bool upright = trv_.body.tucked && trv_.body.grounded && !trv_.body.climbing && !trv_.slidingNow() && !stickCrouchHeld_ && eyeH > 1.45;
            if (crouchSuppress_ && (!(in.crouchBtn || stickCrouchHeld_) || eyeH < 1.40)) crouchSuppress_ = false;   // сигнал отпущен или голова реально опустилась — снова слушаем
            staleCrouchT_ = upright ? staleCrouchT_ + dt : 0.0;
            if (staleCrouchT_ > 0.8) {
                const auto d = trv_.crouchDiag(); o.crouchWatchdog = true; o.wdHeld = d.held; o.wdSticky = d.sticky; o.wdBtn = in.crouchBtn; o.wdProf = d.prof; o.wdFreeExit = d.freeExit; o.wdEye = (float)eyeH;
                trv_.releaseCrouch(); crouchSuppress_ = true; staleCrouchT_ = 0.0;
            }
            if (crouchSuppress_) ti.crouch = false;
        }
        ti.moveIntent = std::min(1.0, std::max((double)mag, (double)std::min(1.0f, in.runIntensity)));
        auto effX = [&](double qx, double qz) { return qx * cy - qz * sy + tOffX_; };
        auto effZ = [&](double qx, double qz) { return qx * sy + qz * cy + tOffZ_; };
        ti.head = {effX(hx, hz), hy + in.yShift + HeadCenterDy(in.head.q), effZ(hx, hz)};   // присед/подкат считаются от центра головы, не шлема (взгляд вниз не приседает)
        for (int h = 0; h < 2; ++h) {
            const Vec3& p = in.hand[h].p;
            ti.hand[h].pos = in.handOk[h] ? trav::V3{effX(p.x, p.z), p.y + in.yShift - stickCrouchDip_, effZ(p.x, p.z)} : trav::V3{NAN, NAN, NAN};
            ti.hand[h].grip = in.handOk[h] && in.grip[h];   // фильтр хвата (GripFilter) отключён 17.10: не помог, ухудшил перемахивание
            ti.hand[h].trigger = in.handOk[h] && in.trigger[h];
            ti.hand[h].dir = {in.aim[h].x * cy - in.aim[h].z * sy, in.aim[h].y, in.aim[h].x * sy + in.aim[h].z * cy};
        }
        bool swEntered = false, swReleased = false, swThrown = false;
        if (swCool_ > 0) swCool_ -= dt;
        if (!swActive_ && !zActive_ && !swingOff && !balActive_) {   // хват: рука с зажатым грипом у оси, тело ниже перекладины
            for (size_t bi = 0; bi < swingBars.size() && !swActive_; ++bi) { const auto& b = swingBars[bi]; if (!b.set) continue;
                if (swCool_ > 0 && (!swBlockedBar_.set || SameSwingBar(b,swBlockedBar_))) continue;
                for (int h = 0; h < 2 && !swActive_; ++h) { if (!ti.hand[h].grip || !std::isfinite(ti.hand[h].pos.x + ti.hand[h].pos.y + ti.hand[h].pos.z)) continue;
                    const double hwx = trv_.body.x + (ti.hand[h].pos.x - ti.head.x), hwy = trv_.baseY() + ti.hand[h].pos.y, hwz = trv_.body.z + (ti.hand[h].pos.z - ti.head.z);
                    if (hwy < trv_.body.c + 0.1 || !b.Grabs(hwx, hwy, hwz, 0.3)) continue;   // рука над центром тела (хват вверх), у оси
                    const double vn = trv_.body.vx * b.nx + trv_.body.vz * b.nz, fn = wfx * b.nx + wfz * b.nz;
                    swSign_ = std::fabs(vn) > 0.5 ? (vn > 0 ? 1.0 : -1.0) : (fn >= 0 ? 1.0 : -1.0);
                    swBar_ = (int)bi; swS_ = std::clamp(b.Along(trv_.body.x, trv_.body.z), b.s0, b.s1); swActive_ = true; swEntered = true; swGripLost_ = 0; swHavePrev_ = false; swHandPrevOk_[0] = swHandPrevOk_[1] = false; swHeadV_ = swHandV_ = 0;
                    swT_ = 0; swPeak_ = 0; swBlend_ = 0; swEx_ = trv_.body.x; swEz_ = trv_.body.z; swEc_ = trv_.body.c; swHas_[0] = swHas_[1] = false; swLaunchHand_[0] = swLaunchHand_[1] = false; swGestureAge_ = 1e9; swReleaseAge_ = 1e9; swReleaseJump_ = false; swFlightT_ = 0; swDirV_ = 0; swHaveBodyPrev_ = false; swBodyV_ = 0; swBodyDir_ = 0; } } }
        bool swNear = false;   // в воздухе у перекладины (подлёт): туториал засчитывает ход до самого хвата
        if (!swActive_ && !swingOff && !trv_.body.grounded) for (const auto& b : swingBars) { if (!b.set) continue;
            const double s = b.Along(trv_.body.x, trv_.body.z), l = b.Lat(trv_.body.x, trv_.body.z), dy = b.y - trv_.body.c;
            const double sc = std::clamp(s, b.s0, b.s1), dxp = b.px + sc * b.dx - trv_.body.x, dzp = b.pz + sc * b.dz - trv_.body.z, dh = std::hypot(dxp, dzp);
            const double sp = std::hypot(trv_.body.vx, trv_.body.vz), toward = dh > 0.05 && sp > 0.1 ? (trv_.body.vx * dxp + trv_.body.vz * dzp) / (sp * dh) : 0.0;
            (void)l;   // прыжок к перекладине: триггер туториала стоит у места отрыва, задолго до хвата, поэтому «рядом» = летим в её сторону в пределах 8 м
            if (dh <= 8.0 && dy >= -1.0 && dy <= 3.5 && ((sp >= 2.0 && toward > 0.4) || dh <= 2.2)) { swNear = true; break; } }
        bool zEntered = false, zReleased = false;
        if (zCool_ > 0) zCool_ -= dt;
        zipRejDist = 1e9; zipRejWhy = 0; zipRejHand = -1;
        if (!zActive_ && !swActive_ && !zipOff && !balActive_) {   // трос: рука с грипом у троса, лицом по ходу, рука выше центра тела
            for (size_t zi = 0; zi < zipLines.size() && !zActive_; ++zi) { const auto& zl = zipLines[zi]; if (!zl.set()) continue;
                // 29.11: после схода с троса кулдаун 1 с — только для ЭТОГО троса; на другой (спрыг с троса на трос) можно через 0.15 с и с увеличенным допуском 2.2 м (лог: окно хвата на скорости 10 м/с ~0.2 с, кулдаун блокировал все тросы)
                const bool otherRope = zLastIdx_ >= 0 && (int)zi != zLastIdx_; if (zCool_ > 0 && (!otherRope || zCool_ > 0.85)) continue;
                const double grabR = (zCool_ > 0 && otherRope) ? 2.2 : zipParams.grab;
                for (int h = 0; h < 2 && !zActive_; ++h) { if (!ti.hand[h].grip || !std::isfinite(ti.hand[h].pos.x + ti.hand[h].pos.y + ti.hand[h].pos.z)) continue;
                    const double hwx = trv_.body.x + (ti.hand[h].pos.x - ti.head.x), hwy = trv_.baseY() + ti.hand[h].pos.y, hwz = trv_.body.z + (ti.hand[h].pos.z - ti.head.z);
                    zipHandDbg[h][0] = hwx; zipHandDbg[h][1] = hwy; zipHandDbg[h][2] = hwz;   // для пробы [zipprobe]
                    double dist = 0; const double zs = zl.Nearest(hwx, hwy, hwz, &dist); const bool rejFar = dist > grabR, rejLow = hwy < trv_.body.c + (trv_.body.grounded ? 0.3 : 0.0);
                    if (dist < zipRejDist) { zipRejDist = dist; zipRejZs = zs; zipRejHand = h; zipRejHandDy = hwy - trv_.body.c; zipRejWhy = rejFar ? 1 : rejLow ? 2 : 0; }
                    if (rejFar || rejLow) continue;
                    if (zs > zl.length() - std::min(zipParams.landing, zl.length() * 0.5)) { if (zipRejHand == h) zipRejWhy = 3; continue; }   // у посадочной полосы не садимся (нативно тоже нельзя)
                    const auto zd = zl.Dir(zs); const double hl = std::hypot(zd.x, zd.z); if (hl < 0.2 || (wfx * zd.x + wfz * zd.z) / hl < 0.0) { if (zipRejHand == h) { zipRejWhy = 4; zipRejDot = hl > 1e-6 ? (wfx * zd.x + wfz * zd.z) / hl : 0; } continue; }
                    zIdx_ = (int)zi; zS_ = zs; zV_ = std::max(0.0, (trv_.body.vx * zd.x + trv_.body.vz * zd.z) / hl); zActive_ = true; zEntered = true; zGripLost_ = 0;
                    zRelX_ = ti.hand[h].pos.x - ti.head.x; zRelZ_ = ti.hand[h].pos.z - ti.head.z; zRelDh_ = std::clamp(ti.hand[h].pos.y - ti.head.y, -0.6, 0.95); zBlend_ = 0; zEx_ = trv_.body.x; zEz_ = trv_.body.z; zEc_ = trv_.body.c; zSw_ = zSwV_ = 0; zVPrev_ = zV_; } } }   // тело стартует из точки хвата (zE*) и за 0.2 с приходит под трос; отдельного сдвига zOff нет — он складывался со смешиванием и отбрасывал тело от троса в кадр хвата
        if (swActive_ || zActive_) { ti.jump = false; for (int h = 0; h < 2; ++h) ti.hand[h].grip = false; ti.stickX = ti.stickY = 0; }
        double balHeadLat = 0, balHandLat = 0; bool balHandsOk = false;
        {   // Traversal двигает тело по ПРИРАЩЕНИЮ головы, абсолютные координаты головы смещены от тела произвольно — лист считаем от позы входа
            if (balActive_ && !balPrev) { balHeadRefX_ = ti.head.x; balHeadRefZ_ = ti.head.z; balLeanOff_ = 0; }
            if (balActive_) {
                balHeadLat = (ti.head.x - balHeadRefX_) * rail.nx + (ti.head.z - balHeadRefZ_) * rail.nz;   // физический боковой сдвиг головы с момента входа, +n
                balLeanOff_ = balHeadLat;
                double sum = 0; int n = 0;
                for (int h = 0; h < 2; ++h) if (in.handOk[h] && std::isfinite(ti.hand[h].pos.x + ti.hand[h].pos.z)) { sum += (ti.hand[h].pos.x - ti.head.x) * rail.nx + (ti.hand[h].pos.z - ti.head.z) * rail.nz; ++n; }
                if (n) { balHandLat = sum / n; balHandsOk = true; }
            } else if (balLeanOff_ != 0) {   // выход с балки: смещение гасим плавно, чтобы тело не дёрнулось
                const double step = 1.5 * dt; balLeanOff_ = std::fabs(balLeanOff_) <= step ? 0.0 : balLeanOff_ - std::copysign(step, balLeanOff_);
            }
            if (balLeanOff_ != 0 && rail.set) {
                const double lx = balLeanOff_ * rail.nx, lz = balLeanOff_ * rail.nz;
                ti.head.x -= lx; ti.head.z -= lz;
                for (int h = 0; h < 2; ++h) if (in.handOk[h]) { ti.hand[h].pos.x -= lx; ti.hand[h].pos.z -= lz; }
            }
            if (balActive_) {   // плавно подтянуть тело на ось балки (не телепорт)
                const double e = rail.Lat(trv_.body.x, trv_.body.z), st = std::clamp(e, -1.5 * dt, 1.5 * dt);
                trv_.body.x -= st * rail.nx; trv_.body.z -= st * rail.nz;
            }
        }
        if (dynamicHooks && q_) {
            const double range = trav::Params{}.hookRange;
            for (int h = 0; h < 2; ++h) {
                dynHooks[h].priority = 0;
                const trav::V3& hp = ti.hand[h].pos; const trav::V3& d = ti.hand[h].dir;
                const trav::V3 a{trv_.body.x + (hp.x - ti.head.x), trv_.baseY() + hp.y, trv_.body.z + (hp.z - ti.head.z)};   // мир, как handWorld у Traversal
                const double dl = std::sqrt(d.x * d.x + d.y * d.y + d.z * d.z);
                if (!std::isfinite(a.x + a.y + a.z) || !(dl > 0.5)) continue;
                trav::V3 wp{}, wn{};
                const bool got = q_->rayFirst(a, {a.x + d.x / dl * range, a.y + d.y / dl * range, a.z + d.z / dl * range}, wp, wn);
                dbgRay[h] = {a, d, wp, wn, got, range};
                if (!got) continue;
                if (wn.y > 0.85) continue;   // пол — не точка хука
                dynHooks[h].pos = {wp.x + wn.x * 0.25, wp.y + wn.y * 0.25, wp.z + wn.z * 0.25}; dynHooks[h].priority = 1.0;
            }
        }
        if (ledgeNarrow && trv_.body.grounded && trv_.body.r > 0.10) trv_.body.r = 0.10;   // узкий уступ (LedgeWalkType 1): как нативный ход, капсула r=10 см
        trv_.step(ti);
        {   // 30.11 (GRAB, лог пары 01:25): скорость тела при входе в хват = 0 в ТОТ ЖЕ тик, все три компоненты и все пути входа (уступ/лестница/труба — с разбега/из прыжка/из падения).
            // Было (29.11): фронт climbing читался до trv_.step — vx/vz гасились тиком позже, vy не гасился вовсе; на тике входа o.vel нёс скорость полёта,
            // drive_service писал её в pawn («перенос pawn на цель: рывок 85-88 uu» у каждого хвата в логе 30.11) — pawn летел в стену и хват срывался через ~0.16 с.
            // Бросок при отпускании и перенос разгона не трогаем: carryVx_/Vz_ и память бега loco берутся раньше этой точки, скорость возвращается на выходе, не здесь.
            const bool cl = trv_.body.climbing;
            if (cl && !climbPrev_) { trv_.body.vx = 0; trv_.body.vy = 0; trv_.body.vz = 0; }
            climbPrev_ = cl;
        }
        if (runGuardOn) {   // 01.12 страж бега: стик+мах, а скорость стоит без законной причины -> отпустить присед, добрать скорость по курсу стика, записать, где терялась скорость
            mevr::RunGuardIn gi; gi.dt = dt;
            gi.grounded = trv_.body.grounded; gi.freeMode = trv_.mode() == trav::Traversal::Mode::Free; gi.climbing = trv_.body.climbing; gi.sliding = trv_.slidingNow(); gi.owns = trv_.ownsVelocity();
            gi.special = swActive_ || zActive_ || balActive_ || balFallT_ > 0 || swFlightT_ > 0;
            gi.landKeep = trv_.landKeep(); gi.timeScale = tsc;
            gi.stick = std::min(1.0, std::hypot((double)in.stickL[0], (double)in.stickL[1])); gi.target = loco.targetS; gi.speedScale = trv_.speedScale(); gi.runS = loco.runS; gi.runRef = loco.p.run;
            gi.vx = trv_.body.vx; gi.vz = trv_.body.vz;
            {   // курс как у локомоции: стик в осях головы (вбок rx, вперёд wf)
                const double dx = -wfz * in.stickL[0] + wfx * in.stickL[1], dz = wfx * in.stickL[0] + wfz * in.stickL[1], dl = std::hypot(dx, dz);
                if (dl > 1e-6) { gi.fx = dx / dl; gi.fz = dz / dl; } else { gi.fx = wfx; gi.fz = wfz; }
            }
            gi.wallBlocked = trv_.groundBlocked(); gi.sinceBlock = trv_.sinceGroundBlock(); gi.blockNx = trv_.groundBlockNx(); gi.blockNz = trv_.groundBlockNz();
            gi.tucked = trv_.body.tucked; gi.crouchHeld = ti.crouch; gi.roomToStand = trv_.roomToStand(); gi.eyeH = in.head.p.y + in.yShift;
            gi.bodyPreSpeed = rgBodyPre_; gi.prevOutSpeed = rgPrevOut_; gi.locoSpeed = rgLoco_; gi.locoGrounded = rgLocoGround_;
            const mevr::RunGuardOut go = runGuard.Step(gi);
            if (go.fired || go.gaveUp) {
                o.runGuardFired = go.fired; o.runGuardGaveUp = go.gaveUp; o.runGuardRelease = go.release; o.runGuardDiag = go.diag;
                o.rgTarget = gi.target; o.rgSpeed = std::hypot(gi.vx, gi.vz); o.rgEye = gi.eyeH; o.rgTucked = gi.tucked; o.rgRoom = gi.roomToStand;
            }
            if (go.quiet) { o.rgQuiet = true; o.rgQuietWhy = go.quietWhy; o.rgQuietTarget = go.quietTarget; o.rgQuietSpeed = go.quietSpeed; o.rgQuietSec = go.quietSec; o.rgEye = gi.eyeH; o.rgTucked = gi.tucked; o.rgScale = gi.speedScale; o.rgRunS = gi.runS; }
            if (go.release) trv_.releaseCrouch();
            if (go.boost) { trv_.body.vx = go.vx; trv_.body.vz = go.vz; loco.vx = (float)go.vx; loco.vz = (float)go.vz; }
        }
        {   // 04.11 зажим в щели (лог 105-119 с): стик вперёд, скорость ~0, сжатая капсула на земле -> сужаем радиус по 2 см до squeezeR; выключатель trv().wedgeRelief=false
            const double spd = std::hypot(trv_.body.vx, trv_.body.vz), sm = std::hypot((double)in.stickL[0], (double)in.stickL[1]);
            if (trv_.wedgeRelief && trv_.body.grounded && !trv_.body.climbing && trv_.body.hh < trv_.params().standHH - 0.01 && sm > 0.5 && spd < 0.15) {
                blockT_ += in.dt; if (blockT_ > 0.3) { blockT_ = 0.15; const double sq = trv_.params().squeezeR; if (trv_.body.r - 0.02 >= sq - 1e-9) trv_.body.r -= 0.02; else if (trv_.body.r > sq) trv_.body.r = sq; }
            } else blockT_ = 0.0;
        }
        {   // диагностика D41: метрики рук для лога «глайд включён» (только запись, поведение не меняется)
            const trav::V3 &a0 = ti.hand[0].pos, &a1 = ti.hand[1].pos;
            if (std::isfinite(a0.x + a0.y + a0.z + a1.x + a1.y + a1.z + ti.head.y)) {
                const double dx = a1.x - a0.x, dy = a1.y - a0.y, dz = a1.z - a0.z, d = std::sqrt(dx * dx + dy * dy + dz * dz);
                glideDiag_[0] = d; glideDiag_[1] = ti.head.y - a0.y; glideDiag_[2] = ti.head.y - a1.y; glideDiag_[3] = d > 1e-6 ? dy / d : 0;
            } else glideDiag_[0] = glideDiag_[1] = glideDiag_[2] = glideDiag_[3] = NAN;
        }
        if (swActive_ && swBar_ >= 0 && swBar_ < (int)swingBars.size()) {   // перекладина (D58, переделка 24.10): кисти прибиты к оси, тело двигается руками относительно неё, как при лазании по уступам
            const auto& b = swingBars[swBar_]; swT_ += dt;
            const double hv = ti.head.x * b.nx + ti.head.z * b.nz;   // проекция на ось размаха без знака хвата: 17.11 HMD — знак по взгляду ошибался, взмах считаем в обе стороны
            double hav = 0; int hn = 0; for (int h = 0; h < 2; ++h) if (in.handOk[h] && std::isfinite(ti.hand[h].pos.x + ti.hand[h].pos.z)) { hav += ti.hand[h].pos.x * b.nx + ti.hand[h].pos.z * b.nz; ++hn; }
            if (hn) hav /= hn;
            double headV = 0, handV = 0; bool haveHand = false;
            if (swHavePrev_) {
                headV = (hv - swPrevHead_) / dt;
                for (int h = 0; h < 2; ++h) if (in.handOk[h] && std::isfinite(ti.hand[h].pos.x + ti.hand[h].pos.z) && swHandPrevOk_[h]) {   // 17.11, ревью DeepSeek: только кисти, отслеживаемые в ОБЕИХ кадрах — иначе пропадание одной скачком меняло среднее и армировало бросок
                    const double v = ((ti.hand[h].pos.x * b.nx + ti.hand[h].pos.z * b.nz) - swPrevHand_[h]) / dt;
                    if (!haveHand || std::fabs(v) > std::fabs(handV)) { handV = v; haveHand = true; }
                }
            }
            swPrevHead_ = hv;
            for (int h = 0; h < 2; ++h) { swHandPrevOk_[h] = in.handOk[h] && std::isfinite(ti.hand[h].pos.x + ti.hand[h].pos.z); if (swHandPrevOk_[h]) swPrevHand_[h] = ti.hand[h].pos.x * b.nx + ti.hand[h].pos.z * b.nz; }
            swHavePrev_ = true;
            { const double k = 1.0 - std::exp(-dt / 0.06); const double sel = std::fabs(headV) >= std::fabs(handV) ? headV : handV; swHeadV_ += (std::clamp(sel, -6.0, 6.0) - swHeadV_) * k; }   // взмах = большая по модулю из скоростей головы/кистей
            if (std::fabs(swHeadV_) > std::fabs(swDirV_)) swDirV_ = swHeadV_; else swDirV_ *= std::exp(-dt / 0.35);   // память направления последнего взмаха: вылет идёт по фактическому движению
            const bool anyGrip = (in.handOk[0] || in.handOk[1]) ? ((in.handOk[0] && in.grip[0]) || (in.handOk[1] && in.grip[1])) : ((in.grip[0] || in.grip[1]) && (swUntr_ += dt) < 0.5);   // потеря трекинга контроллера: держим по кнопке до 0.5 с
            const bool tracked = (swLaunchHand_[0] && in.handOk[0] && std::isfinite(ti.hand[0].pos.x+ti.hand[0].pos.y+ti.hand[0].pos.z)) ||
                (swLaunchHand_[1] && in.handOk[1] && std::isfinite(ti.hand[1].pos.x+ti.hand[1].pos.y+ti.hand[1].pos.z));
            if (in.handOk[0] || in.handOk[1]) swUntr_ = 0;
            swGestureAge_ += dt;
            if (anyGrip) {
                swGripLost_ = 0; swReleaseJump_ = false;
                if (tracked && swT_ >= swingParams.throwArm && (std::fabs(swHeadV_) >= swingParams.throwMin || std::fabs(swBodyV_) >= swingParams.throwMin)) swGestureAge_ = 0;
            } else {
                // Намерение фиксируется при отпускании, а не через 0.12 с debounce.
                if (swGripLost_ == 0) {
                    swReleaseAge_ = swGestureAge_;
                    swReleaseJump_ = tracked && swGestureAge_ <= swingParams.releaseArm;
                    if (swReleaseJump_) {
                        swReleaseOffset_ = {}; int n = 0;
                        for (int h=0;h<2;++h) if (swLaunchHand_[h] && in.handOk[h] &&
                            std::isfinite(ti.hand[h].pos.x+ti.hand[h].pos.y+ti.hand[h].pos.z)) {
                            swReleaseOffset_.x += ti.hand[h].pos.x-ti.head.x;
                            swReleaseOffset_.y += trv_.baseY()+ti.hand[h].pos.y-trv_.body.c;
                            swReleaseOffset_.z += ti.hand[h].pos.z-ti.head.z; ++n;
                        }
                        if (n) { swReleaseOffset_.x/=n; swReleaseOffset_.y/=n; swReleaseOffset_.z/=n; }
                        else swReleaseJump_ = false;
                    }
                }
                swGripLost_ += dt;
            }
            // якорь каждой держащей руки: точка оси, к которой рука прихвачена при хвате (скользит только по оси при перехвате)
            double sx = 0, sz = 0, sy = 0; int sn = 0;
            for (int h = 0; h < 2; ++h) {
                const bool g = in.handOk[h] && in.grip[h] && std::isfinite(ti.hand[h].pos.x + ti.hand[h].pos.y + ti.hand[h].pos.z);
                if (!g) { swHas_[h] = false; continue; }
                const double rx = ti.hand[h].pos.x - ti.head.x, rz = ti.hand[h].pos.z - ti.head.z;
                if (!swHas_[h]) { const double hwx = trv_.body.x + rx, hwy = trv_.baseY() + ti.hand[h].pos.y, hwz = trv_.body.z + rz;
                    if (!b.Grabs(hwx, hwy, hwz, 0.45)) continue; swAs_[h] = std::clamp(b.Along(hwx, hwz), b.s0, b.s1); swHas_[h] = true; }
                sx += b.px + swAs_[h] * b.dx - rx; sz += b.pz + swAs_[h] * b.dz - rz; sy += b.y - ti.hand[h].pos.y; ++sn;
            }
            if (sn) {
                swLaunchHand_[0] = swHas_[0]; swLaunchHand_[1] = swHas_[1];
                const double tx = sx / sn, tz = sz / sn, tc = sy / sn + (trv_.body.c - trv_.baseY());   // база так, чтобы кисть была на оси; c — центр капсулы над базой
                swBlend_ = std::min(1.0, swBlend_ + dt / 0.2); const double bl = swBlend_ * swBlend_ * (3.0 - 2.0 * swBlend_);
                trv_.body.x = swEx_ + (tx - swEx_) * bl; trv_.body.z = swEz_ + (tz - swEz_) * bl; trv_.body.c = swEc_ + (tc - swEc_) * bl;
            }
            {   // 17.11 HMD (3): направление вылета — по размаху ВИРТУАЛЬНОГО тела. Жест «подтягивания» двигает кисти в комнате назад, тело вперёд: сырая скорость кистей инвертирована
                const double bv = trv_.body.x * b.nx + trv_.body.z * b.nz;
                double bodyV = 0; if (swHaveBodyPrev_) bodyV = (bv - swPrevBody_) / dt;
                swPrevBody_ = bv; swHaveBodyPrev_ = true;
                const double k = 1.0 - std::exp(-dt / 0.06); swBodyV_ += (std::clamp(bodyV, -6.0, 6.0) - swBodyV_) * k;
                if (std::fabs(swBodyV_) > std::fabs(swBodyDir_)) swBodyDir_ = swBodyV_; else swBodyDir_ *= std::exp(-dt / 0.35);
            }
            trv_.body.grounded = false; trv_.body.vx = trv_.body.vz = trv_.body.vy = 0;
            swPeak_ = std::max(swHeadV_, swPeak_ * std::exp(-dt / 0.4));   // недавний пик рывка вперёд
            const bool gripOff = swGripLost_ >= 0.12;
            if (gripOff) {
                const bool launch = swReleaseJump_ && tracked;
                const double dirSign = std::fabs(swBodyDir_) > 0.3 ? (swBodyDir_ > 0 ? 1.0 : -1.0) : swSign_;   // летим по размаху тела (что видит игрок); запасной знак — с хвата
                const double vf = (launch ? swingParams.launchFwd : 0.0) * dirSign;
                trv_.body.vx = vf * b.nx; trv_.body.vz = vf * b.nz; trv_.body.vy = launch ? swingParams.launchUp : 0.0; loco.vx = (float)trv_.body.vx; loco.vz = (float)trv_.body.vz;
                o.swingArmV = std::fabs(swHeadV_); o.swingArmAge = swReleaseAge_; o.swingDir = dirSign;
                if (launch) {
                    const trav::V3 hand{trv_.body.x+swReleaseOffset_.x,trv_.body.c+swReleaseOffset_.y,trv_.body.z+swReleaseOffset_.z};
                    PlanSwingTransfer(b,hand,dirSign,dt*tsc);
                    loco.vx = (float)trv_.body.vx; loco.vz = (float)trv_.body.vz;
                }
                swBlockedBar_ = b; swActive_ = false; swCool_ = 0.7; swReleased = true; swThrown = launch; swHas_[0] = swHas_[1] = false;
            }
        }
        else if (swActive_) swActive_ = false;   // перекладины больше нет (смена пешки/карты) — не застревать с заглушенным вводом
        if (zActive_ && zIdx_ >= 0 && zIdx_ < (int)zipLines.size() && zipLines[zIdx_].set()) {   // зиплайн: тело едет под тросом
            const auto& zl = zipLines[zIdx_]; const bool anyGrip = (in.handOk[0] || in.handOk[1]) ? ((in.handOk[0] && in.grip[0]) || (in.handOk[1] && in.grip[1])) : ((in.grip[0] || in.grip[1]) && (zUntr_ += dt) < 0.5);
            if (in.handOk[0] || in.handOk[1]) zUntr_ = 0;
            if (anyGrip && zGripLost_ > 0.03) zDipOut_ = zGripLost_;
            zGripLost_ = anyGrip ? 0.0 : zGripLost_ + dt;
            const bool end = mevr::ZipAdvance(zl, zipParams, dt, &zS_, &zV_);
            const auto ap = zl.At(zS_), zd = zl.Dir(zS_);
            { double rx = 0, rz = 0, rd = 0; int rn = 0; for (int h = 0; h < 2; ++h) if (in.handOk[h] && in.grip[h] && std::isfinite(ti.hand[h].pos.x + ti.hand[h].pos.y + ti.hand[h].pos.z)) { rx += ti.hand[h].pos.x - ti.head.x; rz += ti.hand[h].pos.z - ti.head.z; rd += ti.hand[h].pos.y - ti.head.y; ++rn; }
              if (rn) { zRelX_ = rx / rn; zRelZ_ = rz / rn; zRelDh_ = std::clamp(rd / rn, -0.6, 0.95); }
              const double hl = std::hypot(zd.x, zd.z), ux = hl > 1e-3 ? zd.x / hl : 0.0, uz = hl > 1e-3 ? zd.z / hl : 0.0;
              const double acc = (zV_ - zVPrev_) / std::max((double)dt, 1e-3); zVPrev_ = zV_;   // небольшая раскачка вдоль троса: разгон отклоняет назад, торможение — вперёд
              const double om = zipParams.swayOm; zSwV_ += (-om * om * zSw_ - 2.0 * zipParams.swayZeta * om * zSwV_ - zipParams.swayGain * acc) * dt; zSw_ = std::clamp(zSw_ + zSwV_ * dt, -zipParams.swayMax, zipParams.swayMax);
              zPh_ += dt * zipParams.latOm; const double lat = zipParams.latAmp * std::min(1.0, zV_ / 6.0) * (std::sin(zPh_) + 0.35 * std::sin(2.3 * zPh_ + 1.1));   // боковое покачивание тела на тросе
              const double latK = 0.3, armL = std::max(0.5, std::hypot(std::hypot(zRelX_, zRelZ_), zRelDh_));   // качание — кручение вокруг точки руки: вид кренится на угол lat/armL, смещение тела лишь малая доля, чтобы кисть оставалась на тросе
              zRoll_ = -lat / armL;
              const double tx = ap.x - zRelX_ + ux * zSw_ - uz * lat * latK, tz = ap.z - zRelZ_ + uz * zSw_ + ux * lat * latK, hangEff = std::clamp((double)ti.head.y, 1.0, 2.2) + zipParams.eyeBelow, tc = ap.y - hangEff + (trv_.body.c - trv_.baseY());   // 26.11 HMD: «держусь за зиплайн, который делает меня выше, чем надо» (25.11 по кисти — «ниже»; константа hang=1.25 — глаза на трос+0.45): пол трекинга ставим так, чтобы ГЛАЗА были на eyeBelow под тросом (родной подвес ≈0.65 под тросом) независимо от дотяжки и поджатия; кисть при рендере прицеплена к тросу
              zBlend_ = std::min(1.0, zBlend_ + dt / 0.2); const double bl = zBlend_ * zBlend_ * (3.0 - 2.0 * zBlend_);
              trv_.body.x = zEx_ + (tx - zEx_) * bl; trv_.body.z = zEz_ + (tz - zEz_) * bl; trv_.body.c = zEc_ + (tc - zEc_) * bl; trv_.body.grounded = false; }
            trv_.body.vx = zd.x * zV_; trv_.body.vy = zd.y * zV_; trv_.body.vz = zd.z * zV_;
            if (zGripLost_ >= zipParams.gripGrace || end) {
                zWhy_ = end ? 2 : 1;
                const double v = end ? std::min(zV_, zipParams.endSpeed) : zV_;
                trv_.body.vx = zd.x * v; trv_.body.vz = zd.z * v; trv_.body.vy = end ? 0.0 : zd.y * v + 1.0; loco.vx = (float)trv_.body.vx; loco.vz = (float)trv_.body.vz;
                zActive_ = false; zCool_ = 1.0; zLastIdx_ = zIdx_; zReleased = true; zRoll_ = 0;
            }
        } else if (zActive_) { zActive_ = false; zRoll_ = 0; }
        if (zipOff && zActive_) { zActive_ = false; zReleased = true; zRoll_ = 0; }
        if (swingOff && swActive_) { swActive_ = false; swReleased = true; }
        {
            mevr::BalanceIn bi; bi.dt = dt; bi.active = balActive_; bi.bf = balModel.bf(); bi.danger = balModel.danger(); bi.fallen = balModel.fell() || balFallT_ > 0;
            bi.headLat = balHeadLat; bi.handLat = balHandLat; bi.handsOk = balHandsOk;
            bi.rollSign = (rail.nx * (-wfz) + rail.nz * wfx) >= 0 ? 1 : -1;   // +n справа от взгляда?
            if (in.handOk[0] && in.handOk[1]) bi.handTilt = bi.rollSign > 0 ? (double)in.hand[1].p.y - in.hand[0].p.y : (double)in.hand[0].p.y - in.hand[1].p.y;
            else bi.handsOk = false;
            const mevr::BalanceOut bo = balAssist.Step(bi);
            if (balActive_) balModel.Step(dt, bo.control, std::fabs(trv_.body.vx * rail.dx + trv_.body.vz * rail.dz) / kBalSpeed);
            balOut_ = bo; balOut_.rollRad = bo.rollRad;
        }
        events = trv_.events;
        const trav::V3 rr = trv_.renderRig();
        o.active = true;
        {   // сдвиг камеры вперёд от капсулы: догоняет wf*bodyBack не быстрее 0.4 м/с — при снап-повороте голова не прыгает, тело плавно возвращается назад
            const double tx = sy * bodyBack, tz = -cy * bodyBack;   // вперёд по риг-курсу (не по голове): поворот головы не двигает камеру вокруг капсулы
            if (!haveBack_) { backX_ = tx; backZ_ = tz; haveBack_ = true; }
            const double dx = tx - backX_, dz = tz - backZ_, dl = std::sqrt(dx * dx + dz * dz), mx = 0.4 * dt;
            if (dl <= mx) { backX_ = tx; backZ_ = tz; } else { backX_ += dx / dl * mx; backZ_ += dz / dl * mx; }
        }
        const bool stickLow = stickCrouchHeld_ && !trv_.body.climbing && (trv_.slidingNow() || (trv_.body.grounded && trv_.body.tucked));
        const double stickDipTarget = stickLow ? std::clamp(hy + in.yShift - stickCrouchEye_, 0.0, kStickCrouchDip) : 0.0;
        stickCrouchDip_ += (stickDipTarget - stickCrouchDip_) * (1.0 - std::exp(-10.0 * dt));
        const double rigY = rr.y + in.yShift - viewDip;
        const double feetY = trv_.body.c - trv_.body.hh;
        // У подката уже есть собственное опускание рига.
        stickCrouchDip_ = std::min(stickCrouchDip_, std::max(0.0, rigY + hy - feetY - .20));
        o.rigOrigin = {rr.x + tOffX_ + backX_, rigY - stickCrouchDip_, rr.z + tOffZ_ + backZ_};
        if (trv_.body.grounded && !trv_.body.climbing && trv_.body.hh < trv_.params().standHH - 0.01) {   // вентиляция: камера не выше потолка над капсулой (настоящая голова поднялась, мир не двигаем)
            const double ceil = trv_.ceilingY(), eye = o.rigOrigin.y + in.head.p.y;
            if (std::isfinite(ceil) && eye > ceil - 0.10) o.rigOrigin.y -= eye - (ceil - 0.10);
        }
        o.yaw = yaw_;
        for (int h = 0; h < 2; ++h) {   // кисти в мире так, как их видит игрок (риг камеры): цель для ИК рук игры
            const trav::V3& hp = ti.hand[h].pos;
            handWorldOk[h] = in.handOk[h] && std::isfinite(hp.x + hp.y + hp.z);
            const RigPose visualRig{o.rigOrigin.x,o.rigOrigin.y,o.rigOrigin.z,o.yaw,0,true};
            const auto visual=VisualArmFromRig(visualRig,in.head,in.hand[h],in.aim[h],h);
            handWorldOk[h]=handWorldOk[h]&&visual.valid;
            if (handWorldOk[h]) handWorld[h]={visual.wrist.x,visual.wrist.y,visual.wrist.z};
            handWorldRaw[h]=handWorld[h];   // до привязок (перекладина/трос/кисть Целесты): реальная рука для детекторов жестов
            if (handWorldOk[h] && in.grip[h]) {   // хват: кисть на перекладине/тросе, а не там, где контроллер (камера при этом качается с телом)
                if (swActive_ && swBar_ >= 0 && swBar_ < (int)swingBars.size()) { const auto& b = swingBars[swBar_]; const double sh = std::clamp(b.Along(handWorld[h].x, handWorld[h].z), b.s0, b.s1);
                    handWorld[h] = {b.px + sh * b.dx, b.y, b.pz + sh * b.dz}; }
                else if (zActive_ && zIdx_ >= 0 && zIdx_ < (int)zipLines.size() && zipLines[zIdx_].set()) { const auto& zl = zipLines[zIdx_]; double dd = 0; const double zs = zl.Nearest(handWorld[h].x, handWorld[h].y, handWorld[h].z, &dd);
                    const auto pt = zl.At(zs); handWorld[h] = {pt.x, pt.y, pt.z}; }
                else if (handPinOn[h]) handWorld[h] = handPin[h]; }   // рука приклеена к кисти Целесты (отнимание оружия)
            elbowWorldOk[h] = handWorldOk[h]; shoulderWorldOk[h] = false;
            {   // пальцы — по aim-позе (grip у Quest смотрит вверх), ладонь — боковая ось grip (левая +X, правая -X), оба повёрнуты курсом рига
                handFing[h] = {visual.fingers.x,visual.fingers.y,visual.fingers.z};
                handPalm[h] = {visual.palm.x,visual.palm.y,visual.palm.z};
            }
            if (handWorldOk[h]) {   // локоть по двухкостному ИК от оценки плеча (полюс наружу-вниз) — точка для JointTarget руки игры
                const Vec3 hr = Rotate(in.head.q, {1, 0, 0}); double rl = std::hypot(hr.x, hr.z); const double rx = rl > 1e-3 ? hr.x / rl : 1.0, rz = rl > 1e-3 ? hr.z / rl : 0.0;
                const Vec3 rightW{(float)(rx * cy - rz * sy), 0.0f, (float)(rx * sy + rz * cy)};
                const Vec3 headW{(float)visual.head.x,(float)visual.head.y,(float)visual.head.z};
                shoulderWorld[h]={visual.shoulder.x,visual.shoulder.y,visual.shoulder.z};shoulderWorldOk[h]=true;
                const ArmIkOut e = SolveArmBody(headW, rightW, {0, 1, 0}, {(float)handWorld[h].x, (float)handWorld[h].y, (float)handWorld[h].z}, h == 1 ? 1 : -1, 0.36f, 0.20f, 0.2457f, 0.258f);
                elbowWorld[h] = {e.elbow.x, e.elbow.y, e.elbow.z};
            }   // как handWorld у Traversal + вынос камеры вперёд
        }
        o.feet = {trv_.body.x, trv_.body.c - trv_.body.hh, trv_.body.z};   // низ капсулы (подкат/поджатие ниже/выше «стоячей базы»): цилиндр pawn стоит на нём
        o.cy = trv_.body.c; o.hh = trv_.body.hh; o.r = trv_.body.r;
        o.vel = {trv_.body.vx, trv_.body.vy, trv_.body.vz};
        rgPrevOut_ = std::hypot(trv_.body.vx, trv_.body.vz);
        o.grounded = trv_.body.grounded;
        o.fwdX = wfx; o.fwdZ = wfz;
        o.swingNear = swNear; o.swingActive = swActive_; o.swingEntered = swEntered; o.swingReleased = swReleased; o.swingThrown = swThrown; o.swingTheta = 0.0;
        o.zipActive = zActive_; o.zipEntered = zEntered; o.zipReleased = zReleased; o.zipWhy = zReleased ? zWhy_ : 0; o.zipDip = zDipOut_; zDipOut_ = 0; zWhy_ = 0;
        o.balActive = balActive_; o.balBF = balModel.bf(); o.balDanger = balModel.danger(); o.balFell = balModel.fell() || balFallT_ > 0;
        o.viewRoll = balOut_.rollRad + trv_.roll() + (zActive_ ? zRoll_ * zBlend_ : 0.0); o.balRoll = balOut_.rollRad; o.balControl = balOut_.control; o.balHapticNow = balOut_.hapticNow; o.balHaptic[0] = balOut_.haptic[0]; o.balHaptic[1] = balOut_.haptic[1];
        tgt_ = o.feet; haveTarget_ = true;
        return o;
    }
    trav::Events events;
    double yaw() const { return yaw_; }
    double tOffX() const { return tOffX_; }
    double tOffZ() const { return tOffZ_; }
private:
    static constexpr double kStickCrouchDip = .8;
    bool stickCrouchEnabled_ = false, stickCrouchHeld_ = false, stickCrouchNeedsNeutral_ = true;
    double staleCrouchT_ = 0; bool crouchSuppress_ = false;
    double stickCrouchDip_ = 0, stickCrouchEye_ = 0;

    void DisarmStickCrouch() {
        stickCrouchHeld_ = false;
        stickCrouchNeedsNeutral_ = true;
    }
    void UpdateStickCrouch(const DriveIn& in) {
        if (!stickCrouchEnabled_) return;
        const float x = in.stickR[0], y = in.stickR[1];
        if (in.turnInputFrozen || !in.handOk[1] || !std::isfinite(x) || !std::isfinite(y)) {
            DisarmStickCrouch();
            return;
        }
        // VRunner: Backward past 0.75, side travel at most 0.6, release with both axes inside 0.15.
        if (std::fabs(x) < .15f && std::fabs(y) < .15f) {
            stickCrouchNeedsNeutral_ = false;
            stickCrouchHeld_ = false;
        } else if (!stickCrouchNeedsNeutral_ && !stickCrouchHeld_ && y < -.75f && std::fabs(x) <= .6f) {
            stickCrouchHeld_ = true;
            const double extraDip = in.crouchBtn ? 0.0 : kStickCrouchDip;
            stickCrouchEye_ = std::max(.30, in.head.p.y + in.yShift - extraDip);
        }
    }
    // Обёртка мира: всё делегируется бэкенду, кроме списка точек хука (динамические, если включены)
    static bool SameSwingBar(const SwingBar& a, const SwingBar& b) {
        return std::hypot(a.px-b.px,a.pz-b.pz)<.01 && std::fabs(a.y-b.y)<.01 &&
            std::fabs(a.dx*b.dx+a.dz*b.dz)>.999;
    }
    void PlanSwingTransfer(const SwingBar& from, const trav::V3& hand, double dirSign, double physicsDt) {
        const double speed=swingParams.launchFwd, g=trv_.params().gravity;
        if (!q_ || !std::isfinite(speed+g) || speed<=0 || g<=0) return;
        double nearest=8.0; trav::V3 target{}; bool found=false;
        for(const auto& b:swingBars) {
            if(!b.set || SameSwingBar(from,b)) continue;
            const double along=std::clamp(b.Along(hand.x,hand.z),b.s0,b.s1);
            const trav::V3 p{b.px+along*b.dx,b.y,b.pz+along*b.dz};
            const double dx=p.x-hand.x,dz=p.z-hand.z,d=std::hypot(dx,dz);
            if(!std::isfinite(d+p.y) || d<1 || d>=nearest || std::fabs(p.y-hand.y)>2 ||
                (dx*from.nx+dz*from.nz)*dirSign < .85*d) continue;
            nearest=d; target=p; found=true;
        }
        if(!found) return;
        // Не выбираем дальнюю цель сквозь ближайшую стену. Сам полёт тоже
        // проходит штатные свипы Traversal, помощь не обходит коллизии.
        trav::V3 hit{},normal{};
        if(q_->rayFirst(hand,target,hit,normal)) return;
        const double t=nearest/speed;
        const double vy=(target.y-hand.y)/t + .5*g*(t+physicsDt);
        if(!std::isfinite(vy) || vy < -4 || vy > 6.5) return;
        trv_.body.vx=(target.x-hand.x)/t; trv_.body.vz=(target.z-hand.z)/t; trv_.body.vy=vy;
        swFlightT_=t+.12; swFlightSpeed_=speed;
    }
    class HookWrap : public trav::WorldQuery {
     public:
        HookWrap(const trav::WorldQuery* q, const std::vector<trav::HookPoint>* h, const bool* on) : q_(q), h_(h), on_(on) {}
        bool fits(const trav::Aabb& a) const override { return q_->fits(a); }
        double sweepAxis(const trav::Aabb& a, int axis, double delta) const override { return q_->sweepAxis(a, axis, delta); }
        double groundTop(double x, double z, double r, double yFrom) const override { return q_->groundTop(x, z, r, yFrom); }
        double surfaceBelow(const trav::Aabb& a) const override { return q_->surfaceBelow(a); }
        bool sphereSweep(const trav::V3& a, const trav::V3& b, double r, trav::Hit& h) const override { return q_->sphereSweep(a, b, r, h); }
        bool findFlatAbove(const trav::V3& stop, double sh, double fs, trav::V3& fp) const override { return q_->findFlatAbove(stop, sh, fs, fp); }
        bool rayFirst(const trav::V3& A, const trav::V3& B, trav::V3& wp, trav::V3& wn) const override { return q_->rayFirst(A, B, wp, wn); }
        bool allowsSlopeSlide(const trav::V3& a, const trav::V3& b, const trav::V3& point, const trav::V3& normal) const override {
            return q_->allowsSlopeSlide(a, b, point, normal);
        }
        bool plateFree(const trav::V3& c, double hx, double hy, double hz) const override { return q_->plateFree(c, hx, hy, hz); }
        bool barPoint(const trav::V3& P, const trav::V3& D, double md, trav::V3& anchor) const override { return q_->barPoint(P, D, md, anchor); }
        // 08.12: без пересылки pipePoint уходил в заглушку базы (false) — в игре трубы всегда брались стержнем (test_pipe_grip)
        bool pipePoint(const trav::V3& a, const trav::V3& b, double grabR, double r, trav::V3& anchor, trav::V3& n) const override { return q_->pipePoint(a, b, grabR, r, anchor, n); }
        trav::WallHit scanWall(const trav::Aabb& a, double cd) const override { return q_->scanWall(a, cd); }
        bool ladderAt(const trav::Aabb& a) const override { return q_->ladderAt(a); }
        const std::vector<trav::HookPoint>* hooks() const override { return *on_ ? h_ : q_->hooks(); }
     private:
        const trav::WorldQuery* q_; const std::vector<trav::HookPoint>* h_; const bool* on_;
    };
    trav::World empty_;
    const trav::WorldQuery* q_ = nullptr;
    HookWrap wrap_;
    trav::Traversal trv_;
    double blockT_ = 0.0;
    bool started_ = false, haveTarget_ = false;
    double yaw_ = 0, tOffX_ = 0, tOffZ_ = 0;
    double glideDiag_[4] = {NAN, NAN, NAN, NAN};
    trav::V3 tgt_{};
};
}  // namespace mevr
