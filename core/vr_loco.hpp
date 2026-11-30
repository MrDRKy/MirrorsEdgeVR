#pragma once
// Локомоция TRS-стиля, перенесённая из parallel/claude-gestures/vrtest/vrtest.cpp (ветка vrLoco, строки ~905–975):
// горизонтальная скорость тела по стику и маху рук. Чистая функция без игры — работает в игровом потоке перед Traversal::step.
// Единицы: метры, секунды; плоскость (x,z), «вперёд» — курс головы (fx,fz) в мире Traversal.
#include <algorithm>
#include <cmath>
namespace mevr {
struct LocoParams {
    // Менее «дёрганый» бег (15.10, по отзыву): потолок угловой скорости разворота, спад отзывчивости с ростом скорости, слабая подтяжка, плавный мах рук.
    // Сверка: Burst тянет вектор к цели с постоянным ускорением, у TRS поворот ограничен кривой по скорости (числа в .uasset не извлечены).
    // Отзывчивость (19.11, запрос «поотзывчивее разворот, подубрать инертность»): быстрее малые коррекции курса
    // (пропорциональный доворот), меньше сглаживание маха; прежние значения 15.10: 3.0 / 2.5 / спад до 0.5 / 0.2.
    float turnScale = 4.5f, accelUp = 5.0f, frictionPull = 1.0f, turnMax = 3.5f, runSmoothTau = 0.12f;
    float turnFloor = 1.2f;   // нижняя граница скорости доворота, рад/с (19.11): без неё малые коррекции курса гасятся экспоненциально и ощущаются «инертными»; довод асимптотический, перелёта нет
    float stickExpo = 0.7f;   // 0..1: подмешивание квадратичной кривой на КАЖДУЮ ось стика при выборе направления (TRS StickSmoothCurve): малое отклонение вбок почти не меняет курс
    // Стик-отклик (22.11, «чуть отклоняю — резко»). ОТКАЧЕН 26.11 по HMD-жалобе («перемещение менее комфортно, не похоже на Burst/VRunner»):
    // умолчания = поведение до пакета 23.11 (жёсткий порог 0.2, линейная величина, мгновенная цель/курс, спад разворота 19.11 от 3 до 7 м/с).
    // Включить кривую 22.11: gateIn=0.15 gateOut=0.30 magExpo=0.5 targetSlew=9 alignRate=8 turnRefLow=0 turnRefTop=7.2 sideDamp=1 (params_live loco.*).
    float gateIn = 0.2f, gateOut = 0.2f;     // smoothstep-гейт: ниже gateIn цель 0, выше gateOut — полная; 0.2/0.2 — прежний жёсткий порог
    float magExpo = 0.0f;                    // ease-in величины ходьбы: 0 — линейно (19.11), 1 — квадрат (как CF_WalkingSpeedScale VRunner)
    float targetSlew = 0.0f;                 // м/с² на изменение цели: дрейф/дропауты стика не передаются скорости мгновенно; 0 — мгновенно
    float alignRate = 0.0f;                  // рад/с доворота вектора к курсу на низкой скорости (≤1.5 м/с); 0 — мгновенная подмена, как раньше
    float turnNear = 4.5f, turnFar = 3.15f;  // отзывчивость разворота у turnRefLow и на turnRefTop м/с (19.11: 4.5 → 3.15)
    float turnRefLow = 3.0f, turnRefTop = 7.0f, turnCurvePow = 1.0f;   // спад от turnRefLow до turnRefTop м/с степенью turnCurvePow; 3/7/1 — ровно формула 19.11 (1−0.3·clamp((v−3)/4))
    float sideDamp = 0.0f;                   // 0..1: гашение малого бокового стика при беге вперёд (24.11, T-1290A8D5); 0 — направление по stickExpo, как до 23.11
    float walk = 3.0f, run = 7.2f;       // м/с: ходьба от стика, максимум бега от маха
    float airAccel = 1.0f, airFriction = 0.5f, airMax = 7.0f;
    // Память скорости (26.10): помеха (воллклаймб, хват, удар о стену, посадка) снимает скорость, а набор с нуля идёт 1.2–1.5 с.
    // Помним скорость бега до помехи memWindow с после неё и до этой скорости разгоняем memAccel м/с². memWindow = 0 — выкл.
    // Сильный мах (отключаемая проба, MECHANICS M02 / VISION): мах сильнее «полного» слегка поднимает цель и разгон, с убывающей отдачей. strongSwing = 0 — выкл.
    float strongSwing = 0.0f, strongGain = 0.10f, strongK = 0.5f;
    float memWindow = 1.5f, memAccel = 12.0f, memMin = 4.0f, memAirMax = 3.0f, memRunS = 0.6f;
    // Упор в стену на бегу (15.11): пока тело упирается, скорость набирается ускорением к стику без поворота вектора;
    // blockSnap с после упора курс доворачивается к стику со скоростью blockTurn рад/с (13 = 90° за 0.12 с) вместо обычного ограничения. blockSnap = 0 — выкл (прежнее поведение).
    float blockSnap = 0.25f, blockTurn = 13.0f;
    float blockPress = 1.5f;   // упор в стену: сколько м/с прижима в стену оставлять в цели стика (19.11): не долбиться на полной скорости, но продолжать пробовать угол/cornerSlip; 0 — чистое скольжение вдоль
    // Отодвигание головы от стены (22.11, Burst): push=0 — поведение до 22.11; радиус сферы, скорость возврата и допуск наклона над столом.
    // ВЫКЛ 26.11 (HMD-жалоба): при входе в хват ownsVelocity сбрасывает накопленное смещение одним тиком — цель pawn прыгает («телепорт при хвате»). Включить: loco.headPush=1.
    float headPush = 0.0f, headPushR = 0.15f, headReturn = 2.0f, headLeanDepth = 0.25f;
};
struct LocoIn {
    float dt = 1.0f / 72;
    float fx = 0, fz = -1;          // курс головы (единичный)
    float stickX = 0, stickY = 0;   // стик: x вправо, y вперёд
    float runIntensity = 0;         // 0..1 от GestureTracker (мах рук)
    float runOver = 0;              // 0..1: мах сильнее полного
    bool headTurnFast = false;      // BlockHeadTurnFast: держим прежнюю цель
    bool grounded = true;
    bool ownsVelocity = false;      // Traversal ведёт скорость сам
    double landKeep = 0, landKeepDecel = 0;
    double airLock = 0;
    double speedScale = 1.0;
    bool wallBlocked = false;       // в прошлом шаге тело на земле упёрлось в стену
    double sinceBlock = 1e9;        // секунд с последнего упора
    float blockNx = 0, blockNz = 0;   // нормаль стены последнего упора (0,0 = нет свежего упора): локомоция не разворачивает курс «в стену»
};
struct Loco {
    LocoParams p;
    float vx = 0, vz = 0;
    float heldRun = 0, runS = 0, overS = 0;
    float targetS = 0;                     // цель после slew (22.11): к ней сходится скорость, brake считает по «сырой» цели
    float mem = 0, memT = 0, memAir = 0;   // запомненная скорость бега, остаток окна, время в помехе (с)
    bool boosting = false;                 // в этом тике шёл ускоренный набор до памяти
    // Отзывчивость разворота от скорости (22.11, перенос VRunner): turnNear у нуля → turnFar на turnRefTop степенью turnCurvePow;
    // turnScale остаётся общим множителем (база 4.5 = значение 19.11), поэтому прежняя крутилка и откат работают.
    float turnScaleAt(float cur) const {
        const float t = std::clamp((cur - p.turnRefLow) / std::max(0.1f, p.turnRefTop - p.turnRefLow), 0.0f, 1.0f);
        const float e = p.turnCurvePow > 1e-3f ? std::pow(t, p.turnCurvePow) : (t >= 1.0f ? 1.0f : 0.0f);
        return p.turnScale * (p.turnNear + (p.turnFar - p.turnNear) * e) / 4.5f;
    }
    // Возвращает true, если скорость изменена локомоцией (иначе ведёт Traversal).
    bool step(const LocoIn& in) {
        const float dt = in.dt;
        const float rx = -in.fz, rz = in.fx;
        const float sl = std::sqrt(in.stickX * in.stickX + in.stickY * in.stickY);
        const float mag = std::min(1.0f, sl);
        // Плавный гейт (22.11): цель набирается smoothstep от gateIn к gateOut, без ступеньки на 0.2. gateOut≤gateIn — прежний жёсткий порог.
        float gate = 1.0f;
        if (p.gateOut > p.gateIn + 1e-4f) {
            const float g = std::clamp((mag - p.gateIn) / (p.gateOut - p.gateIn), 0.0f, 1.0f);
            gate = g * g * (3.0f - 2.0f * g);
        } else gate = mag > p.gateOut ? 1.0f : 0.0f;
        const bool stickOn = gate > 0.0f;   // стик отклонён выше gateIn: условие движения/памяти (M02)
        const float stickDot = stickOn ? in.stickY / std::max(1e-4f, sl) : 1.0f;
        const float magS = mag * ((1.0f - p.magExpo) + p.magExpo * mag);   // ease-in величины (CF_WalkingSpeedScale): 10% входа — доли скорости
        const float walkSpeed = stickOn ? p.walk * magS : 0.0f;
        runS += (in.runIntensity - runS) * (p.runSmoothTau > 1e-4f ? 1.0f - std::exp(-dt / p.runSmoothTau) : 1.0f);
        overS += (in.runOver - overS) * (p.runSmoothTau > 1e-4f ? 1.0f - std::exp(-dt / p.runSmoothTau) : 1.0f);
        const float strong = p.strongSwing > 0.5f ? 1.0f + p.strongGain * (1.0f - std::exp(-overS / std::max(1e-3f, p.strongK))) : 1.0f;   // убывающая отдача: потолок 1 + gain
        float runTarget = runS * p.run * 0.5f * (1.0f + stickDot) * strong;
        if (in.headTurnFast) runTarget = heldRun; else heldRun = runTarget;
        const float rawTarget = (stickOn ? std::max(walkSpeed, runTarget) : 0.0f) * gate * (float)in.speedScale;
        // Slew цели (22.11): скачки от дрейфа/смены маха сглаживаются; торможение и brake ниже остаются прежними.
        if (p.targetSlew > 1e-3f) { const float md = p.targetSlew * dt; targetS += std::clamp(rawTarget - targetS, -md, md); }
        else targetS = rawTarget;
        float dirx = in.fx, dirz = in.fz;
        if (stickOn) {
            auto ex = [&](float v) { return v * ((1.0f - p.stickExpo) + p.stickExpo * std::fabs(v)); };
            const float forward = std::clamp(in.stickY, 0.f, 1.f);
            const float smallSide = std::clamp((.36f - std::fabs(in.stickX)) / .16f, 0.f, 1.f);
            const float sideEase = smallSide * smallSide * (3.f - 2.f * smallSide);
            const float sx = ex(in.stickX) * (1.f - p.sideDamp * p.stickExpo * forward * sideEase);
            const float sy = ex(in.stickY);
            const float dx = rx * sx + in.fx * sy, dz = rz * sx + in.fz * sy;
            const float dl = std::sqrt(dx * dx + dz * dz);
            if (dl > 1e-4f) { dirx = dx / dl; dirz = dz / dl; }
        }
        boosting = false;
        if (p.memWindow > 1e-3f) {
            const float curNow = std::sqrt(vx * vx + vz * vz);
            const bool busy = !in.grounded || in.ownsVelocity;   // воздух или тело ведёт Traversal (воллклаймб, хват, лазание)
            if (busy) { memAir += dt; if (memAir > p.memAirMax) { mem = 0; memT = 0; } }
            else {
                if (memAir > 0) { memAir = 0; if (mem > 0) memT = p.memWindow; }   // помеха кончилась: окно разгона пошло
                if (!stickOn) { mem = 0; memT = 0; }   // стик отпущен — остановка намеренная
                else if (mag >= 0.9f && runS >= p.memRunS && curNow >= p.memMin && curNow >= mem - 0.3f) { mem = curNow; memT = p.memWindow; }   // бежим: помним
                else if (memT > 0) { memT -= dt; if (memT <= 0) { mem = 0; memT = 0; } }
            }
        } else { mem = 0; memT = 0; memAir = 0; }
        if (in.ownsVelocity) return false;
        if (in.grounded && in.landKeep > 0) {
            const float cur = std::sqrt(vx * vx + vz * vz);
            const float k = cur > 1e-4f ? std::max(0.0f, cur - (float)in.landKeepDecel * dt) / cur : 0.0f;
            vx *= k; vz *= k; return true;
        }
        if (in.grounded) {
            float cur = std::sqrt(vx * vx + vz * vz);
            const bool moveOn = stickOn && rawTarget > 1e-3f;
            if (p.blockSnap > 1e-3f && in.wallBlocked && moveOn) {   // упираемся: остаток скорости вдоль стены не трогаем, добавляем ускорение к стику
                float ddx = dirx * targetS - vx, ddz = dirz * targetS - vz;
                if (std::fabs(in.blockNx) + std::fabs(in.blockNz) > 1e-3f && p.blockPress >= 0) {   // нормаль свежего упора: прижим в стену не больше blockPress — не долбимся на полной скорости (T-4EF43132)
                    const float vn = (vx + ddx) * in.blockNx + (vz + ddz) * in.blockNz;   // желаемая составляющая «в стену» (<0)
                    if (vn < -p.blockPress) { const float cut = vn + p.blockPress; ddx -= cut * in.blockNx; ddz -= cut * in.blockNz; }   // оставить не больше blockPress м/с прижима
                }
                const bool boost = memT > 0 && cur < mem - 0.05f && mag >= 0.9f && runS >= p.memRunS;
                boosting = boost;
                const float a = boost ? std::max(p.accelUp, p.memAccel) : p.accelUp * strong;
                const float dl = std::sqrt(ddx * ddx + ddz * ddz);
                if (dl > 1e-5f) { const float st = std::min(dl, a * dt) / dl; vx += ddx * st; vz += ddz * st; }
                return true;
            }
            const bool snap = p.blockSnap > 1e-3f && moveOn && in.sinceBlock < p.blockSnap;   // только что отошли от стены: быстрый доворот к стику; «пинг-понг» у длинной стены исключает ограничение прижима blockPress, а не это
            if (cur > 1.5f) {
                const float vdx = vx / cur, vdz = vz / cur;
                const float cr = vdx * dirz - vdz * dirx;
                const float dt_ = std::clamp(vdx * dirx + vdz * dirz, -1.0f, 1.0f);
                const float ang = std::acos(dt_);
                const float ts = turnScaleAt(cur);   // кривая от скорости (22.11): 4.5 у нуля → 3.15 на 7.2 м/с при дефолтах
                const float rate = snap ? p.blockTurn : std::clamp(std::max(ang * ts, p.turnFloor), 0.0f, p.turnMax);   // малые коррекции не медленнее turnFloor
                const float stp = std::min(ang, rate * dt);
                const float sgn = cr >= 0 ? 1.0f : -1.0f;
                const float c = std::cos(stp), sn = std::sin(sgn * stp);
                vx = (vdx * c - vdz * sn) * cur; vz = (vdz * c + vdx * sn) * cur;
                if (p.blockPress >= 0 && in.sinceBlock < p.blockSnap && std::fabs(in.blockNx) + std::fabs(in.blockNz) > 1e-3f) {   // окно после упора: в стену — не быстрее прижима (blockTurn не разгоняет «долбление»)
                    const float vn = vx * in.blockNx + vz * in.blockNz;
                    if (vn < -p.blockPress) { vx -= (vn + p.blockPress) * in.blockNx; vz -= (vn + p.blockPress) * in.blockNz; }
                }
            } else if (stickOn || cur > 1e-4f) {
                // Плавный доворот с места (22.11): на малой скорости направление не дёргается за шумом стика — поворот не быстрее alignRate.
                if (p.alignRate > 1e-3f && cur > 1e-4f) {
                    const float cr = (vx / cur) * dirz - (vz / cur) * dirx;
                    const float ang = std::acos(std::clamp((vx * dirx + vz * dirz) / cur, -1.0f, 1.0f));
                    const float stp = std::min(ang, p.alignRate * dt), sgn = cr >= 0 ? 1.0f : -1.0f;
                    const float c = std::cos(stp), sn = std::sin(sgn * stp), vdx = vx / cur, vdz = vz / cur;
                    vx = (vdx * c - vdz * sn) * cur; vz = (vdz * c + vdx * sn) * cur;
                } else { vx = dirx * cur; vz = dirz * cur; }
            }
            const bool brake = !stickOn || rawTarget <= 1e-3f || (dirx * vx + dirz * vz < -0.5f * cur);
            float ncur = cur;
            if (brake) ncur = ncur > 1.0f ? std::max(0.0f, ncur - 12.0f * dt) : 0.0f;
            else {
                const bool boost = memT > 0 && ncur < mem - 0.05f && mag >= 0.9f && runS >= p.memRunS;
                boosting = boost;
                ncur += std::clamp(targetS - ncur, -4.0f * dt, (boost ? std::max(p.accelUp, p.memAccel) : p.accelUp * strong) * dt);
            }
            if (cur > 1e-4f) { const float k = ncur / cur; vx *= k; vz *= k; }
            else if (ncur > 0) { vx = dirx * ncur; vz = dirz * ncur; }
            if (stickOn && ncur > 1.5f) {
                const float f = std::min(dt * p.frictionPull, 1.0f);
                vx += (dirx * ncur - vx) * f; vz += (dirz * ncur - vz) * f;
            }
            return true;
        }
        if (in.airLock <= 0) {
            float sp = std::sqrt(vx * vx + vz * vz);
            const float inheritedSpeed = sp; // импульс глайда/прыжка уже принадлежит телу, не airAccel
            if (stickOn) {
                const float f = std::min(dt * p.airFriction, 1.0f);
                vx -= (vx - dirx * sp) * f; vz -= (vz - dirz * sp) * f;
                vx += dirx * p.airAccel * dt; vz += dirz * p.airAccel * dt;
                sp = std::sqrt(vx * vx + vz * vz);
                const float limit = std::max(p.airMax, inheritedSpeed);
                if (sp > limit) { vx *= limit / sp; vz *= limit / sp; }
            } else { const float k = 1.0f - std::min(dt * p.airFriction, 1.0f); vx *= k; vz *= k; }
            return true;
        }
        return false;
    }
};
}  // namespace mevr
