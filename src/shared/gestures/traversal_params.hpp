// traversal_params.hpp — все параметры traversal.hpp в одном списке (источник правды): структура, значения по умолчанию,
// описания и загрузка/выгрузка профиля игры (текст "имя = значение"). Новая механика = новые строки здесь; флаг <механика>Enabled
// отключает её целиком. Профиль на каждую игру — отдельный .ini (см. profiles/), загружается applyProfile().
#pragma once
#include <cstdio>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <string>
#include <type_traits>
#include <vector>

// X(тип, имя, по_умолчанию, "описание/источник")
#define TRAV_PARAMS(X) \
  X(double, standR, 0.30, "радиус стоячей капсулы, м") \
  X(double, standHH, 0.90, "полувысота стоячей капсулы, м") \
  X(double, tuckR, 0.18, "радиус поджатой капсулы (Chakram AirTuckRadius)") \
  X(double, squeezeR, 0.10, "самый узкий радиус капсулы в щели (между перилами/стенами уже поджатой), м — чтобы вставать на всю высоту, а не лежать") \
  X(double, groundCrouch, 1.0, "присед на земле (физический/кнопка): капсула садится, 0 — выкл (тогда только подкат/поджатие в воздухе)") \
  X(double, ventHeadroom, 0.12, "запас над капсулой под низким потолком (вентиляция), м: растём не вплотную к потолку, иначе порожек пола выше 2 см останавливает ход (лог 02.11)") \
  X(double, crouchHH, 0.40, "полувысота капсулы приседа на земле, м (вентиляции, лазы)") \
  X(double, fallDmgRegenDelay, 5.0, "после урона от падения здоровье не восстанавливается столько секунд (родная регенерация ME стартует сразу, т.к. урон пишем напрямую)") \
  X(double, crouchWalkScale, 0.5, "скорость ходьбы в приседе на земле, доля от обычной (в ME медленнее); 1 = без замедления") \
  X(double, softLandMaxFall, 10.0, "присед/подкат на посадке гасит урон падения только до этой высоты, м; выше — смертельное падение как в ME (10 м); 0 = всегда гасить") \
  X(double, crouchR, 0.20, "радиус капсулы приседа на земле, м") \
  X(double, handIk, 0.0, "ИК рук игры: 1 — руки ME тянутся к контроллерам (штатный WorldIK), 0 — анимация игры") \
  X(double, tuckHH, 0.35, "полувысота поджатой капсулы (Chakram AirTuckHalfHeight)") \
  X(double, headHH, 0.20, "капсула на хвате: +-20 см вокруг головы (Burst HeightOver/UnderHead)") \
  X(double, gravity, 12.0, "гравитация, м/с2") \
  X(double, jumpSpeed, 4.5, "скорость прыжка, м/с") \
  X(double, jumpForceMin, -1, "сила прыжка при слабом взмахе, м/с; <0 — масштабирование от взмаха выключено") \
  X(double, jumpForceMax, -1, "сила прыжка при полном взмахе, м/с; действует вместе с jumpForceMin>=0") \
  X(bool, tuckEnabled, true, "авто-поджатие капсулы в прыжке (Burst/Chakram air-tuck)") \
  X(bool, ladderAutoClimb, false, "автоступенька/подъём отпрыгом по размеченной лестнице; выкл: подниматься хватами рук") \
  X(double, coyoteTime, 0.20, "койот-время, с (Chakram 0.2; Burst 0.45 из T-1291EC06 откачен 26.11 по HMD-жалобе на броски с клаймба)") \
  X(double, jumpBufferTime, 0.15, "буфер прыжка, с (Chakram)") \
  X(double, jumpBufferMaxHeight, 0.0, "прыжок, нажатый в воздухе, запоминается для посадки, только если стоячие ноги не выше, м (0 — без ограничения)") \
  X(double, standUpVelocity, -1.0, "поджатая встаёт при vy < этого (Burst MinFallStandupVelocity)") \
  X(double, camReturnSpeed, 10.0, "возврат смещения камеры, 1/с (Chakram ClimbCameraReturnSpeed)") \
  X(double, depenetrate, 0.14, "на сколько отодвигаться от стены, чтобы встать стоя, м") \
  X(double, cornerSlip, 0.10, "обход угла на бегу: задел угла капсулой не больше стольких метров обходится сдвигом вбок без потери скорости; 0 = выключено") \
  X(double, cornerSlipMinSpeed, 3.0, "обход угла: только при скорости в препятствие не меньше, м/с") \
   X(double, shuttleWindow, 0.6, "«челнок» (T-4EF43132): упор в противоположную стену считается тем же эпизодом, если случился в течение стольких секунд после предыдущего; счётчик идёт в лог") \
  X(double, stepHeight, 0.40, "высота ступеньки на ходу, м; 0 = выключено (Chakram StepHeight)")   X(double, runStepHeight, 0.8, "уступ, который берётся на бегу без потери скорости, м (ME TdMove_StepUp: ручка 33–148 uu); не выше stepHeight — выкл.")   X(double, runStepMinSpeed, 3.5, "скорость, с которой работает runStepHeight, м/с")   X(double, stepDown, 0.35, "спуск: на сколько вниз держим пол на ходу (склон, лестница вниз), м; 0 — выкл. (ME: прижатие к полу на MaxStepHeight)") \
  X(bool, dashEnabled, true, "дэш: наклон стика + клик стика (Control Resonant)") \
  X(double, dashStickMin, 0.5, "минимальный наклон стика для дэша") \
  X(double, dashSpeed, 14.0, "скорость дэша, м/с (TRS charge-movement / отчёт refs)") \
  X(double, dashTime, 0.20, "длительность дэша, с") \
  X(double, dashExitSpeed, 8.0, "скорость на выходе из дэша не больше max(скорость входа, это), м/с") \
  X(double, dashCooldown, 0.30, "пауза после дэша до следующего, с (на земле дэшей подряд сколько угодно, но не чаще; цифр Control Resonant в открытых источниках нет — подбор)") \
  X(double, dashAirCharges, 2, "сколько дэшей в воздухе до касания земли/хвата") \
  X(double, dashAirLock, 0.15, "после дэша воздушное управление заблокировано, с (читать airLock())") \
  X(bool, slideEnabled, true, "подкат: резкий присед головой на скорости или кнопка (Burst/Chakram)") \
  X(bool, slopeSlideEnabled, false, "автоматическое скольжение вниз по крутому уклону (ME)") \
  X(double, slopeSlideMaxNy, 0.82, "скат по склону только при нормали.y не выше этого (13.11: тутор, пологий спуск 0.85–0.86 после Целесты в оригинале просто бег; Escape 0.79 скользит). В ME у скольжения ещё флаг физ. материала bEnableUncontrolledSlide, которого мы не видим") \
  X(double, slopeSlideRunMaxNy, 0.72, "скат по склону на бегу (не после прыжка/падения) только при нормали.y не выше этого: ME WalkableFloorZ 0.71, пологое проходимо без съезда") \
  X(double, slideMinSpeed, 3.5, "минимальная горизонтальная скорость для подката, м/с (Burst)") \
  X(double, slideDuckVel, -1.2, "скорость головы вниз для триггера, м/с, среднее за slideDuckWindow (Burst)") \
  X(double, slideDuckWindow, 0.22, "окно усреднения скорости головы, с (Burst: 20 кадров)") \
  X(double, slideHH, 0.40, "полувысота капсулы подката, м (Chakram 0.45, Burst ~0.35)") \
  X(double, slideR, 0.25, "радиус капсулы подката, м") \
  X(double, slideBoost, 2.5, "добавка скорости при входе, м/с; затухает между 1.5 и 5 м/с (Chakram)") \
  X(double, slideBoostFrom, 1.5, "скорость, ниже которой добавка полная") \
  X(double, slideBoostTo, 5.0, "скорость, выше которой добавки нет") \
  X(double, slideMaxSpeed, 16.0, "потолок скорости подката, м/с (Chakram slope cap)") \
  X(double, slideCoast, 0.78, "сколько секунд скорость не падает (Chakram)") \
  X(double, slideDecel, 3.333, "затем торможение, м/с2 (Chakram)") \
  X(double, slideMinTime, 0.25, "минимум длительности подката, с") \
  X(double, slideExitSpeed, 2.0, "подкат заканчивается ниже этой скорости, м/с") \
  X(double, slideStandRise, 0.12, "подкат по приседу головой кончается, когда голова поднялась на столько, м") \
  X(double, slideJumpBoost, 1.2, "множитель горизонтальной скорости при прыжке из подката (Chakram)") \
  X(double, slideBufferedMinTime, 0.6, "подкат, начатый приседом до приземления: минимум длительности, с (раннее нажатие не должно давать мелкий подкат)") \
  X(double, slideCooldown, 0.30, "пауза между подкатами, с") \
  X(double, slideLandDuckIgnore, 0.25, "после посадки столько секунд просадка головы не запускает подкат (колени при приземлении), с; кнопка работает") \
  X(double, slideSlopeMinNy, 0.25, "slide: floor normal.y above this counts as slope (0.25 ~ 75 deg; was 0.5 = 60 deg, slide broke on steeper)") \
  X(bool, slideEdgeCarry, true, "slide does not end at an edge: fly at slide speed and continue on landing while crouch is held") \
  X(double, slideAirMax, 1.2, "slide: seconds in flight off an edge during which it still counts as a slide") \
  X(double, rollMinFall, 2.0, "кувырок вместо подката: высота падения не меньше, м (ME TdMove_Landing.SkillRollLandingHeight = 200 uu); присед можно нажать в любой момент падения") \
  X(double, ventRollMinFall, 1.0, "кувырок после выпадения из вентиляции (сход с края из-под низкого потолка): порог высоты падения, м (08.12)") \
  X(double, rollMaxFall, 10.0, "кувырок: выше этой высоты падения кувырка нет (родное смертельное падение ME FallingUncontrolledHeight=1000 uu; 08.12: было 9 — падение 9.04 м без кувырка, хотя игра бы спасла); 0 = без предела") \
  X(double, rollWindow, 0.35, "кувырок: окно после посадки, в котором ещё можно нажать присед, с (ME: 0.2 с до касания; для VR шире: 0.2 -> 0.35 27.11, HMD: «перекат чаще не срабатывает», в логе 22:42 ни одного кувырка при падениях 7.6-9.4 м)") \
  X(double, rollAirBuffer, 0.5, "кувырок: присед в воздухе засчитывается, только если нажат не раньше, чем за столько секунд до посадки (ME: 0.2 с)") \
  X(double, softWindow, 0.45, "мягкая посадка (гасит урон): присед не раньше, чем за столько секунд до касания, с") \
  X(bool, rollSpin, false, "кувырок: крутить камеру/игрока вперёд на 360° (выкл. — комфортная мягкая посадка без вращения)") \
  X(double, rollSpinTime, 0.6, "кувырок с вращением: длительность оборота, с") \
  X(bool, rollByGaze, true, "кувырок: направление по взгляду (false — по вектору скорости, как раньше)") X(bool, rollKeepMomentum, true, "кувырок: сохранять входную горизонтальную скорость без cap/decel; false — прежнее торможение") \
  X(double, rollMinSpeed, 2.0, "кувырок: минимальная скорость вперёд (даже при падении отвесно), м/с") \
  X(double, rollMaxSpeed, 4.0, "кувырок: потолок горизонтальной скорости, м/с (без добавки подката)") \
  X(double, rollDecel, 14.0, "кувырок: торможение с начала, м/с2") \
  X(double, rollMinTime, 0.30, "кувырок: минимальная длительность, с") \
  X(double, rollMode, 0, "кувырок: 0 — штатно (присед/жест на посадке), 1 — авто (всегда при высокой посадке, без жеста), 2 — выкл. (никогда; урон по прежним правилам приседа)")  \
  X(bool, wallJumpEnabled, true, "прыжок от стены в воздухе (Chakram contact wall-jump)") \
  X(double, wallJumpContactDist, 0.12, "касание стены: зазор до капсулы не больше, м (Chakram 0.12)") \
  X(double, wallJumpCoyote, 0.12, "прыжок разрешён ещё столько секунд после отрыва от стены") \
  X(double, wallJumpAway, 3.5, "скорость от стены по нормали, м/с (Chakram)") \
  X(double, wallJumpUp, 6.0, "вертикальная скорость прыжка от стены, м/с (Chakram)") \
  X(double, wallJumpRetention, 1.0, "доля горизонтальной скорости вдоль стены, которая сохраняется [0..1]") \
  X(double, wallJumpAirLock, 0.15, "после прыжка от стены воздушное управление заблокировано, с (читать airLock())") \
  X(double, wallJumpMinAir, 0.2, "прыжок от стены касанием возможен не раньше, чем через столько секунд после отрыва от земли (повторный жест сразу после прыжка не отбрасывает от стены)") \
  X(double, wallJumpSamePlane, 0.8, "та же стена: той же нормали и плоскость ближе этого, м — повторно нельзя до приземления/хвата (Chakram)") \
  X(bool, wallKickNeedFacing, true, "отпрыг вверх: только лицом к стене (взгляд), без запасного поиска по скорости; false — как раньше") X(double, wallKickAirFaceCos, 0.5, "отпрыг вверх в полёте: минимальный косинус между взглядом и скоростью (0.5 = 60°)") X(bool, wallKickEnabled, true, "отпрыг вверх (аналог TdMove_WallClimb в ME): прыжок лицом к высокой стене на ходу — рывок вверх вдоль стены")   X(bool, wallKickByVelocity, false, "отпрыг вверх: направление по скорости тела, как в ME; false — по взгляду, затем по скорости")   X(double, wallKickDist, 1.0, "дистанция до стены для отпрыга вверх, м (ME WallClimbingMaxDistance2D 120 uu)")   X(bool, wallKickYieldsToRun, true, "воллран приоритетнее залезания: отпрыг вверх не берётся, если скорость вдоль стены уже годится для бега по стене")   X(double, wallKickAutoMinSpeed, 2.0, "авто-отпрыг в полёте: мин. скорость НА стену, м/с (ниже — это воллран/скольжение, не отпрыг)")   X(double, wallKickAutoDist, 1.0, "авто-отпрыг в полёте: стена не дальше этого от капсулы, м (ME-профиль 0.5 — рывок только у самой стены, не в отдалении)")   X(double, wallKickMinSpeed, 1.5, "минимальная скорость на стену, м/с")   X(double, wallKickFaceCos, 0.80, "взгляд на стену: cos угла к нормали (ME WallClimbingVerticalStartAngle 33°)")   X(double, wallKickMinWall, 1.8, "кромка стены в пределах рук: стена ниже этого не берётся рывком (хват/запрыгивание), м над ногами (ME MinWallHeight 180 uu)")   X(bool, wallKickFromStand, false, "рывок вверх без скорости на стену (ME: присасывание 400 uu/с): прыжок с земли лицом к стене — рывок даже из упора; false — прежний порог wallKickMinSpeed")   X(double, wallKickSuck, 4.9, "скорость на стену, подставляемая в формулу подъёма при рывке из упора, м/с (ME 400 uu/с)")   X(double, wallKickProbeLo, 1.2, "нижняя высота щупа стены над ногами (пояс), м")   X(double, wallKickProbeHi, 1.9, "верхняя высота щупа стены над ногами, м (у общего профиля = wallKickMinWall+0.1)")   X(double, wallKickPlanarCos, 0.92, "одна ли стена на двух высотах: минимальный косинус между нормалями")   X(double, wallKickPlanarDist, 0.45, "допустимый сдвиг стены между щупами при согласных нормалях, м")   X(bool, wallKickYieldGrab, true, "рядом есть доступный хват (память грипа/держим рукой) — рывка нет, хватаемся руками")   X(double, wallKickRiseMin, 1.2, "подъём отпрыга на малой скорости, м")   X(double, wallKickRiseMax, 2.4, "подъём отпрыга на скорости wallKickSpeedFull и выше, м (ME: до ~1.9 м добавки к прыжку)")   X(double, wallKickSpeedFull, 6.5, "скорость на стену для полного подъёма, м/с (ME AddOnSpeed2DMaxLimit 650 uu/с)")   X(double, wallKickAway, 0.0, "отлёт от стены после отпрыга, м/с (0 — вдоль стены, см. wallKickCling)")   X(double, wallKickHandReach, 1.7, "запас рук: подъём = высота верха стены над ногами − столько, м (руки должны достать до кромки)")   X(double, wallKickProbeR, 0.2, "радиус сферы поиска стены, м (сфера цепляет ниши/цоколь, луч — нет)")   X(double, wallKickCling, 0.7, "длительность подъёма вдоль стены, с (0 — обычный отпрыг с отлётом)")   X(double, wallKickClingGrav, 0.35, "множитель гравитации во время подъёма вдоль стены")   X(double, wallKickRiseSpeed, 1.0, "множитель скорости подъёма вдоль стены (1 — как рассчитано под высоту; больше — быстрее и выше)")   X(double, wallKickPress, 1.5, "прижим к стене во время подъёма, м/с")   X(double, wallKickTangentKeep, 0.5, "доля скорости вдоль стены, сохраняемая при отпрыге [0..1]")   X(bool, wallKickAirAuto, true, "как в ME (Jump bCheckForWallClimb): в прыжке стена в пределах wallKickDist по курсу — отпрыг вверх сам, без второго нажатия")   X(double, wallKickAirWindow, 0.9, "окно после прыжка для авто-отпрыга, с")   X(bool, bounceEnabled, true, "отпрыг от опоры под ногами (аналог SpringBoard ME): пока ноги прошли над поверхностью — короткий дабл-джамп")   X(double, bounceWindow, 0.45, "окно отпрыга после того, как под ногами была поверхность, с")   X(double, bounceReach, 1.0, "глубина поиска опоры под ногами, м")   X(double, bounceMinAir, 0.09, "минимум времени в воздухе до отпрыга (не от своего же прыжка), с")   X(double, bounceSpeedMul, 1.0, "сила обычного отпрыга от опоры (без спрингборда), доля прыжка")   X(bool, bounceNeedsSpring, false, "отпрыг только над спрингбордом (две ступени впереди, как TdMove_SpringBoard); false — от любой опоры")   X(double, springSpeedMul, 1.5, "сила отпрыга над спрингбордом (ME SpringBoardJumpZ 950 / BaseJumpZ 630 = 1.5)")   X(double, springH1Min, 0.35, "спрингборд: первая ступень не ниже, м (ME 64 uu -20)")   X(double, springH1Max, 0.95, "спрингборд: первая ступень не выше, м (ME 64 uu +20)")   X(double, springH2Min, 0.65, "спрингборд: вторая ступень не ниже, м (ME SpringBoardMinHeight 80 uu)")   X(double, springH2Max, 1.70, "спрингборд: вторая ступень не выше, м (ME SpringBoardMaxHeight 148 uu)")   X(bool, springGroundJump, true, "спрингборд: усиленный прыжок при нажатии на бегу перед двумя ступенями (как CanDoMove в ME), без второго нажатия в воздухе")   X(double, springGroundMinSpeed, 2.0, "спрингборд с земли: мин. скорость, м/с (ME SpringBoardJumpXYMin 400 uu/с с запасом)")   X(double, springGroundMaxDist, 2.6, "спрингборд с земли: первый уступ не дальше, м")   X(double, springSecondWindow, 1.0, "второй усиленный прыжок после спрингборда: не позже стольких секунд после отрыва")   X(double, springGapMin, 0.5, "спрингборд: мин. расстояние между краями ступеней, м (ME 112 uu -20)")   X(double, springGapMax, 2.2, "спрингборд: макс. расстояние между краями ступеней, м (ME 112 uu +20)")   X(double, bounceXYMin, 4.0, "мин. горизонтальная скорость отпрыга, м/с (ME SpringBoardJumpXYMin 400 uu/с)")   X(double, wallKickTurnWindow, 1.0, "после отпрыга вверх: окно, когда новый прыжок уходит туда, куда смотришь, с")   X(double, wallKickTurnSpeed, 5.0, "скорость того прыжка, м/с")   X(double, wallKickTurnUp, 1.0, "его подъём, доля jumpSpeed")   X(bool, hangJumpEnabled, true, "прыжок с виса: кнопка прыжка на хвате отпускает руки и выбрасывает (TRS ProcessWallJump)") \
  X(double, hangJumpHandTime, 0.16, "окно средней скорости руки, с (TRS WallJumpHandTime)") \
  X(double, hangJumpBodyTime, 0.5, "окно средней скорости тела, с (TRS WallJumpVelocityTime)") \
  X(double, hangJumpHandWeight, 0.5, "вес движения руки (TRS WallJumpHandAffection)") \
  X(double, hangJumpBodyWeight, 0.5, "вес скорости тела (TRS WallJumpSavedVelAffection)") \
  X(double, hangJumpYMask, 0.85, "множитель вертикали скорости тела (TRS WalljumpVelocityMask)") \
  X(double, hangJumpBoost, 1.5, "общий множитель (TRS ClimbingJumpVelocityBoost)") \
  X(double, hangJumpMinUp, 3.5, "минимальная вертикаль прыжка с виса, м/с (у TRS нет — висящий без движения просто падал бы)") \
  X(double, hangJumpMax, 12.0, "потолок скорости прыжка с виса, м/с (у TRS нет)") \
  X(double, hangJumpLowGravTime, 1.0, "после прыжка с виса пониженная гравитация, с (TRS GravityMultiplierTime)") \
  X(double, hangJumpLowGravMul, 0.5, "множитель гравитации в этом окне (у TRS в BP — подбирать в шлеме)") \
  X(double, climbRegrabLock, 0.3, "после прыжка с виса новый хват заблокирован, с") \
  X(bool, diveEnabled, true, "пикирование вниз в воздухе + супергеройская посадка (наше, в рефах нет)") \
  X(double, diveMinAir, 0.3, "в воздухе не меньше столько секунд (Burst MinTimeFallingToDash 0.5 — мягче)") \
  X(double, diveMinHeight, 1.2, "высота ног над поверхностью внизу не меньше, м") \
  X(double, diveSpeed, 14.0, "скорость пикирования не меньше, м/с") \
  X(double, diveMaxFall, 20.0, "потолок скорости падения, м/с (Burst MaxFallSpeedZ)") \
  X(double, diveHorizKeep, 0.6, "доля горизонтальной скорости, остающаяся при входе в пикирование") \
  X(double, diveLandLock, 0.25, "после посадки с пикирования столько секунд скорость движения снижена (speedScale())") \
  X(double, diveLandSpeedScale, 0.5, "множитель скорости движения в этом окне") \
  X(bool, diveByCrouch, true, "пикирование приседом (кнопка или резкий присед головой) — только с большой высоты, см. diveCrouchMinHeight")   X(double, diveCrouchMinHeight, 2.5, "присед запускает пикирование только если ноги выше поверхности на столько, м (ниже — присед готовит подкат при приземлении)")   X(bool, diveByHands, true, "пикирование жестом: обе руки резко вниз (по мотивам TRS ChargingFist: жест рук, не кнопка)")   X(double, diveGlideLock, 0.4, "после выхода из глайда жест рук не запускает пикирование столько секунд (руки опускаются при выходе из позы Т)") \
  X(double, diveHandVel, 4.2, "скорость каждой руки вниз, м/с, среднее за diveHandWindow")   X(double, diveHandWindow, 0.15, "окно усреднения скорости рук, с")   X(double, slideLandBuffer, 0.25, "присед за столько секунд до приземления даёт подкат при касании земли")   X(double, diveCooldown, 0.5, "пауза между пикированиями, с") \
  X(bool, glideEnabled, true, "глайд: поза «Т» руками в воздухе, не кнопка (TRS Fly)") \
  X(bool, glideByPose, true, "глайд позой «Т»: руки в стороны (TRS)") \
  X(bool, glideByTriggers, true, "глайд зажатием обоих курков в воздухе (Batman: Arkham Shadow); крен — стиком X, пикирование/торможение — стиком Y") \
  X(double, glideTriggerHold, 0.1, "удержать оба курка столько секунд до входа") \
  X(double, glideTriggerGrace, 0.06, "отпускание курка короче этого не прерывает глайд") \
  X(double, glideExitMeanBelow, 1.0, "выход из глайда: средняя высота рук ниже головы больше этого, м (руки опущены вниз; крен и поворот рук вбок не выход, как в TRS)") \
  X(double, glideExitMeanAbove, 0.6, "выход из глайда: средняя высота рук выше головы больше этого, м") \
  X(double, glidePitchSink, 5.0, "в режиме курков: стик вперёд добавляет к снижению до стольких м/с (пикирование), стик назад гасит снижение") \
  X(double, glideEnterSpread, 0.9, "расстояние между руками для входа, м (у TRS в BP; выход 0.65)") \
  X(double, glideExitSpread, 0.65, "руки ближе этого — выход из глайда, м (TRS ExitDistanceBetweenHands)") \
  X(double, glideHandBelowMin, -0.15, "руки ниже головы не меньше, м (TRS 0.10–0.25 от середины рук)") \
  X(double, glideHandBelowMax, 0.60, "руки ниже головы не больше, м") \
  X(double, glideAxisCos, 0.5, "ось рук к «вправо» головы: косинус не меньше (TRS HandDiviationToleranceXY 0.8)") \
  X(double, glideEnterBank, 0.35, "вход только при почти ровных руках: |крен| не больше") \
  X(double, glideHold, 0.15, "удержать позу столько секунд до входа (TRS ForwardPoseHoldTime)") \
  X(double, glideGrace, 0.4, "дрожание позы короче этого не прерывает (TRS)") \
  X(double, glideExitGrace, 0.12, "в глайде потеря позы дольше этого — выход (быстрее входной льготы glideGrace: глайд не «держит»)")   X(double, diveGlideHandVel, 3.4, "пикирование из глайда жестом рук: скорость каждой руки вниз, м/с (выше обычной diveHandVel — опускание рук при выходе не должно срабатывать)")   X(double, glideLandRedirect, 0.5, "после посадки из глайда столько секунд скорость гасится (направление не меняется, стик её не разворачивает), 0 — выкл")   X(double, glideLandBrake, 10, "торможение после посадки из глайда, м/с²")   X(double, glideLandAirWindow, 2.0, "посадка считается «после глайда», если с выхода из глайда прошло не больше стольких секунд")   X(double, glideMinHeight, 0.5, "вход только если ноги выше поверхности внизу на столько, м (наше)") \
  X(double, glideAccel, 5.0, "ускорение вперёд, м/с2 (TRS FlyingForwardAcceleration)") \
  X(double, glideVelBlend, 0.3, "доля направления текущей скорости в направлении ускорения (TRS VelAndCameraXLerp)") \
  X(double, glideLateral, 15.0, "боковое ускорение от крена, м/с2 (TRS FlyingLateralAcceleration)") \
  X(double, glideBankDead, 0.1, "мёртвая зона крена (наше)") \
  X(double, glideSink, 1.5, "целевая скорость снижения, м/с (у TRS в BP — подбирать)") \
  X(double, glideLiftRange, 2.0, "разность скоростей, при которой регулятор работает на полную гравитацию, м/с") \
  X(double, glideMaxSpeed, 14.0, "потолок скорости, м/с (TRS MaxFlyingVelocity)") \
  X(double, glideBrake, 14.0, "торможение выше потолка, м/с2 (TRS FlyingBrakingFriction)") \
  X(double, glideMaxTime, 8.0, "максимум секунд глайда, 0 — без предела (у TRS топливо в BP; наше)") \
  X(bool, hookEnabled, true, "хук: захват точки триггером, качание на верёвке, подтягивание рывком руки на себя") \
  X(double, hookRange, 15.0, "дальность прицеливания, м (Burst ThrowDistance 15)") \
  X(double, hookMinRange, 1.0, "ближе этого точки не берутся, м (Chakram MinRange 1; TRS 3.25)") \
  X(double, hookCone, 25.0, "полуугол конуса прицеливания от направления руки, град (Burst 15; увеличен по результатам прогона в шлеме 2026-10-12)") \
  X(double, hookAimPerDeg, 0.15, "штраф к дальности за градус отклонения, м/град (Burst AimDistancePerAngle)") \
  X(double, hookStickyDeg, 10.0, "для уже выбранной точки конус шире на столько, град (Chakram)") \
  X(double, hookStickyRange, 1.15, "для уже выбранной точки дальность больше в столько раз (Chakram)") \
  X(double, hookAimMemory, 0.25, "после потери цели прицел помнится столько секунд: курок в это время всё ещё берёт её (буфер действия)") \
  X(double, hookPressCone, 40.0, "при нажатии курка без цели в прицеле — расширенный конус, град (подстраховка захвата)") \
  X(double, hookTapHold, 0.35, "быстрое нажатие и отпускание: захват, найденный в окне hookFuzzyWindow, держится минимум столько секунд") \
  X(double, hookLandKeep, 0.6, "после посадки с хука столько секунд скорость не разворачивается стиком (читать landKeep()), качание направляли стиком в воздухе") \
  X(double, hookLandKeepAfter, 0.4, "посадка считается «с хука», если хук кончился не раньше стольких секунд назад") \
  X(double, hookFuzzyWindow, 0.4, "триггер, нажатый чуть раньше, чем точка попала под прицел, захватывает её, как только она появится, в течение стольких секунд (Burst Fuzzy Hook Fire)") \
  X(bool, hookRatchet, true, "храповик Burst: верёвка укорачивается вслед за приближением к точке — игрок остаётся на дуге, слабины нет") \
  X(double, hookRatchetMin, 2.0, "храповик не укорачивает верёвку короче этого, м (Burst CharacterPullLimitDistance 200 см)") \
  X(double, hookRatchetRate, 10.0, "скорость укорочения верёвки храповиком, 1/с (Burst FInterpTo 10)") \
  X(bool, hookPosClamp, true, "жёсткая страховка: если положение вышло за сферу верёвки, оно возвращается на сферу (в рефах только скорость, здесь ещё и положение)") \
  X(double, hookPosSlack, 0.02, "допуск положения за сферой верёвки, м") \
  X(bool, hookArcAuto, true, "авто-дуга при зацепе: длина верёвки подбирается так, чтобы низшая точка качания не задевала пол/препятствия (в рефах дуга задаётся фиксированно; наше)")   X(double, hookArcMaxLen, 12.0, "максимальная длина дуги, м (TRS RopeDistanceMax 12): если игрок дальше самой длинной безопасной дуги (не задевающей пол), его подтягивает к ней; ближе — дуга по его дистанции до точки") \
  X(double, hookArcClearance, 0.35, "запас ног над поверхностью на низшей точке дуги, м")   X(double, hookArcShrink, 3.0, "скорость втягивания верёвки к целевой длине дуги, 1/с (TRS AdaptiveShrinkSpeed 3, Chakram 4)")   X(double, hookRopeMin, 1.5, "минимальная длина верёвки, м (Chakram MinRopeLength)") \
  X(double, hookRopeMax, 25.0, "максимальная длина верёвки, м (Chakram MaxRopeLength)") \
  X(double, hookRetract, 8.0, "жёсткость втягивания верёвки, 1/с (Chakram RetractSpeed)") \
  X(double, hookMaxRetract, 9.0, "потолок втягивания, м/с (Chakram MaxRetractSpeed)") \
  X(double, hookAirFriction, 0.1, "трение тангенциальной скорости на хуке, 1/с (Chakram AirFrictionWhileHooked)") \
  X(double, hookMaxSwingSpeed, 12.0, "мягкий потолок скорости качания, м/с, 0 — выкл (TRS MaxRopeSwingSpeed)") \
  X(double, hookMaxHold, 4.0, "максимум удержания, с (Chakram MaxHoldDurationSeconds)") \
  X(double, hookBlockedTime, 1.0, "линия рука→якорь перекрыта дольше — отпустить, с (TRS MaxCollisionTime)") \
  X(double, hookLeaveDist, 5.0, "ушли дальше дальности на столько — отпустить, м (Chakram GroundCaptureHoldDistance)") \
  X(double, hookCooldown, 0.35, "пауза после отпускания, с (Chakram HookReentryCooldownSeconds)") \
  X(double, hookFlickSpeed, 3.0, "рывок руки на себя: скорость не меньше, м/с (TRS WavingVelocityLimit)") \
  X(double, hookFlickCos, 0.5, "рывок руки НА СЕБЯ: косинус угла между скоростью руки и направлением от цели не меньше (TRS 90 град; у TRS скорость с обратным знаком, поэтому его «к цели» = «от цели»)") \
  X(double, hookFlickWindow, 0.06, "окно средней скорости руки, с (TRS 0.05)") \
  X(double, hookFlickDelay, 0.2, "взмах учитывается после захвата не раньше, с (TRS WavingActivatorDelay)") \
  X(double, hookPullSpeed, 14.0, "скорость подтягивания к цели, м/с (кривая TRS в BP — наше значение)") \
  X(double, hookPullAccel, 50.0, "ускорение подтягивания, м/с2 (TRS fallback ConstantAcceleration)") \
  X(double, hookPullArrive, 2.5, "подтягивание кончается ближе этого, м (TRS AcceptanceRadius)") \
  X(double, hookPullExit, 12.0, "потолок скорости на выходе из подтягивания, м/с (TRS HookFlyingExitVelocity)") \
  X(double, hookPullMaxTime, 2.5, "максимум подтягивания, с (TRS MaxFlyingTime)") \
  X(bool, wallRunEnabled, true, "бег по стене в воздухе (TRS структура, Chakram числа, Burst взгляд/койот)") \
  X(double, wallRunMinAlong, 3.0, "скорость вдоль стены для входа, м/с (Chakram 4.0; TRS 4.5; Burst 2.0)") \
  X(double, wallRunAngleCos, 0.5, "вход: скорость вдоль стены / горизонтальная не меньше (угол к плоскости стены ≤ 60°)") \
  X(double, wallRunHeadCos, 0.1, "вход: взгляд головы к направлению бега, косинус не меньше (почти любой, кроме взгляда назад; Burst 40° оказался слишком строгим)") \
  X(double, wallRunMinHeight, 0.4, "ноги выше поверхности внизу не меньше, м (Chakram)")   X(double, wallRunMinWallHeight, 1.7, "бег по стене: стена не ниже, м над ногами (ME WallRunningMinWallHeight 192 uu)")   X(double, wallRunSolidTol, 0.15, "бег по стене: допуск сплошности стены на высоте тела/головы, м") \
  X(double, wallRunEntryGrace, 0.06, "касание стены годится для входа, если было не раньше стольких секунд (раньше — ровно прошлый кадр)")   X(double, wallRunBlockGate, 0.8, "вход в воллран запрещён столько секунд после наземного упора в стену (T-4EF43132: неверный отпрыг с воллрана); 0 = выкл.")   X(double, wallRunHookAssist, 0.6, "после хука (верёвка/подтягивание/отпускание не раньше стольких секунд назад) вход на стену без стика и взгляда вдоль стены, порог скорости ниже")   X(double, wallRunIntentFreeSpeed, 5.0, "скорость вдоль стены, при которой стик/махи для входа не нужны, м/с (быстрый ход — уже намерение)") \
  X(double, wallRunMinIntent, 0.2, "намерение бежать (Input.moveIntent) не меньше (Burst MinWallrunInput)") \
  X(double, wallRunTarget, 7.5, "целевая скорость вдоль стены, м/с (Chakram WallRunDesiredSpeed)") \
  X(double, wallRunAccel, 30.0, "разгон до цели, м/с2 (Chakram)") \
  X(double, wallRunOverDecay, 4.5, "торможение выше цели, м/с2 (Chakram WallRunOverspeedDecay)") \
  X(double, wallRunMaxSpeed, 14.0, "потолок скорости, м/с (Chakram)") \
  X(double, wallRunMeHeight, 1.7, "воллран как в ME: подъём до этой высоты над местом прыжка (ME InitialZHeight 170 uu), м; 0 — старый профиль wallRunRise")   X(double, wallRunMeGrav, 8.2, "ускорение подъёма воллрана ME, м/с2 (820 uu/с2)") \
  X(double, wallRunRise, 3.5, "начальная вертикальная скорость, м/с, спадает к нулю за wallRunRiseTime (Chakram)") \
  X(double, wallRunRiseTime, 0.6, "длительность подъёма, с (Chakram)") \
  X(double, wallRunGravFrom, 0.1, "после подъёма гравитация растёт с этой доли... (Chakram)") \
  X(double, wallRunGravRamp, 2.2, "...до полной за столько секунд (Chakram)") \
  X(double, wallRunMaxTime, 2.0, "максимум секунд на стене (Burst и Chakram)") \
  X(double, wallRunLostTime, 0.1, "потеря контакта/намерения дольше — сход, с (Chakram)") \
  X(double, wallRunHeadExitCos, 0.087, "взгляд ушёл от направления бега дальше ~85° — сход (Burst MinWallrunLookAngle)") \
  X(double, wallRunStick, 1.8, "скорость прилипания к стене, м/с (Chakram WallRunStickSpeed)") \
  X(double, wallRunClearance, 0.02, "зазор капсулы до стены при беге, м (Chakram)") \
  X(double, wallRunBypass, 0.30, "обход мелкого препятствия на беге по стене: сдвиг вверх/вниз/от стены до этого значения, м; 0 = сход как раньше") \
  X(double, wallRunTiltDeg, 9.0, "крен камеры от стены на беге по стене, град (TRS 2.5, Burst 3 по умолчанию; чуть заметнее)")   X(double, wallRunTiltRate, 4.0, "скорость наката/возврата крена, 1/с (TRS 2.5)")   X(double, wallRunJumpDelay, 0.3, "прыжок, нажатый в первые столько секунд бега по стене, отбрасывается (это прыжок, которым вошли на стену)")   X(double, wallRunCooldown, 0.1, "пауза перед новым бегом по стене, с (Burst)") \
  X(double, wallRunJumpCoyote, 0.3, "прыжок от стены разрешён столько секунд после схода с неё, с (Chakram WallJumpCoyoteTime)") \
  X(bool, climbEnabled, true, "хват и лазание") \
  X(double, gripMemory, 0.2, "хват засчитывается, если кромка была в досягаемости не позже стольких секунд до сжатия кулака (0 — выкл)")   X(double, gripMemoryDist, 0.3, "и рука при сжатии ушла от той точки не дальше, м")   X(double, gripSweepR, 0.12, "Burst: радиус сферы поиска хвата") \
  X(double, gripSearchWindow, 3.0, "поиск опоры идёт только столько секунд после нажатия грипа; дольше — просто кулак до отпускания (HMD 26.11); 0 — без ограничения") \
  X(double, gripMagnetR, 0.25, "магнит хвата: при сжатом грипе, если обычный поиск не нашёл, кромка (забор/уступ) в пределах стольких метров от пути кисти за кадр берётся; пока кисть к ней приближается — ждёт; 0 — выкл (07.12)") \
  X(double, gripRHi, 0.18,"лестница радиуса хвата: старт (небрежный замах ловится большим); при gripRSteps=0 не действует") \
  X(double, gripRLo, 0.10, "лестница радиуса хвата: финал (тонкая кромка берётся малым)") \
  X(double, gripRSteps, 0, "число проходов лестницы радиуса; 0 — фиксированный gripSweepR как раньше (откат 26.11: 3 проходов с 0.18 м ловили кромку дальше от кисти — снап тела при хвате)") \
  X(double, gripEscape, 0, "рука внутри геометрии: проба назад на столько метров и повтор от поверхности (VRunner 35 см); 0 — выкл (откат 26.11: якорь до 35 см за кистью)") \
  X(double, gripBack, 0.05, "Burst: отступ назад от ладони") \
  X(double, gripAhead, 0.12, "Burst: вперёд от ладони") \
  X(double, sweepMin, 0.05, "Burst: длина свипа покоя") \
  X(double, sweepMax, 0.22, "Burst: длина свипа при быстрой руке") \
  X(double, substep, 0.10, "Burst: шаг подшагов быстрой руки") \
  X(double, slopeCos, 0.8191520442889918, "cos35: плоскость хвата (Burst MinClimbSlope)") \
  X(double, overhangCos, -0.573576436351046, "cos125: нависание (Burst MinClimbOverhang)") \
  X(bool, gripRecovery, true, "хват: второй проход после неудачи — отступ старта от стены и более мелкая глубина поиска площадки (тонкие перекладины)")   X(double, surfaceDepth, 0.05, "Burst ClimbSurfaceSearchDepth") \
  X(double, searchHeight, 0.30, "Burst ClimbSearchHeight: кромка до 30 см над рукой") \
  X(double, wallDrop, 0.01, "Burst ClimbWallSearchHeight") \
  X(double, wallDepth, 0.20, "Burst ClimbWallSearchDepth") \
  X(double, flatSpace, 0.04, "Burst ClimbFlatSearchSpace") \
  X(double, fenceThick, 0.10, "Забор: толщина верха не больше, м (поза кисти хвата)") \
  X(double, fenceDrop, 0.15, "Забор: позади верха нет опоры ближе, м") \
  X(double, barMaxDist, 0.30, "Burst GripParams MaxDistance (стержни)") \
  X(double, pipeGrabR, 0.50, "трубы: захват, если путь кисти прошёл не дальше стольких м от оси (0 — только по лучу руки, как стержни); 08.12: было 0.30 — в Stormdrain руки в прыжке мимо трубы шли в 0.37-0.47 м, родной TdLadderVolume трубы 0.64 м от оси") \
  X(double, pipeRadius, 0.05, "трубы: радиус, м (ось глубже линии хвата на радиус; поза пальцев по нему)") \
  X(double, maxClimbSpeed, 20.0, "Burst MaxClimbSpeed") \
  X(double, offsetRate, 2.0, "Burst: скорость гашения PositionOffset, м/с") \
  X(double, offsetFollow, 0.3, "Burst: доля скорости движения в гашении") \
  X(double, offsetSlack, 0.5, "Burst: порог скорости движения, м/с") \
  X(double, offsetEase, 6.0, "плавное торможение подтаскивания к точке хвата, 1/с; 0 = чистый Burst") \
  X(double, offsetMinSpeed, 0.2, "минимальная скорость подтаскивания в конце, м/с") \
  X(double, velSmooth, 10.0, "Burst: VInterpTo скорости лазания") \
  X(double, maxReleaseSpeed, 12.0, "максимум скорости при отпускании хвата, м/с") \
  X(double, climbCarryTime, 0.8, "короткий хват (подъём на объект): после отпускания вернуть горизонтальную скорость бега, что была при входе в хват (не выше maxReleaseSpeed); дольше этого времени — не возвращать; 0 = выкл")

namespace trav {

struct Params {
#define X(t, n, d, doc) t n = d;
  TRAV_PARAMS(X)
#undef X
};

// Перечень параметров для меню/инструментов: имя, bool ли, умолчание, подпись.
struct ParamInfo { const char* name; bool isBool; double def; const char* doc; };
inline const std::vector<ParamInfo>& paramList() {
  static const std::vector<ParamInfo> v = {
#define X(t, n, d, doc) {#n, std::is_same<t, bool>::value, (double)(d), doc},
      TRAV_PARAMS(X)
#undef X
  };
  return v;
}
inline bool getParam(const Params& p, const std::string& key, double& out) {
#define X(t, n, d, doc) if (key == #n) { out = (double)p.n; return true; }
  TRAV_PARAMS(X)
#undef X
  return false;
}
inline bool setParam(Params& p, const std::string& key, double v) {
#define X(t, n, d, doc) if (key == #n) { p.n = (t)v; return true; }
  TRAV_PARAMS(X)
#undef X
  return false;
}

inline std::string dumpProfile(const Params& p) {
  std::string out = "# профиль traversal: имя = значение; # — комментарий\n";
  char buf[160];
#define X(t, n, d, doc) \
  { std::snprintf(buf, sizeof buf, "%.10g", (double)p.n); out += std::string(#n) + " = " + buf + "   # " + doc + "\n"; }
  TRAV_PARAMS(X)
#undef X
  return out;
}

// Применяет текст профиля поверх p. Неизвестные ключи и мусор попадают в errors (если задан); возвращает true без ошибок.
inline bool applyProfile(Params& p, const std::string& text, std::vector<std::string>* errors = nullptr) {
  bool ok = true;
  size_t pos = 0;
  int line = 0;
  while (pos <= text.size()) {
    size_t e = text.find('\n', pos);
    if (e == std::string::npos) e = text.size();
    std::string ln = text.substr(pos, e - pos);
    pos = e + 1;
    ++line;
    const size_t h = ln.find('#');
    if (h != std::string::npos) ln.resize(h);
    const size_t eq = ln.find('=');
    if (eq == std::string::npos) {
      if (ln.find_first_not_of(" \t\r") != std::string::npos) { ok = false; if (errors) errors->push_back("строка " + std::to_string(line) + ": нет '='"); }
      continue;
    }
    auto trim = [](std::string s) {
      const size_t a = s.find_first_not_of(" \t\r"), b = s.find_last_not_of(" \t\r");
      return a == std::string::npos ? std::string() : s.substr(a, b - a + 1);
    };
    const std::string key = trim(ln.substr(0, eq)), val = trim(ln.substr(eq + 1));
    bool known = false;
#define X(t, n, d, doc) \
  if (!known && key == #n) { \
    known = true; \
    if (val == "true") p.n = (t)1; else if (val == "false") p.n = (t)0; \
    else { char* end = nullptr; const double v = std::strtod(val.c_str(), &end); \
      if (val.empty() || end == val.c_str() || *end != 0 || !std::isfinite(v)) { ok = false; if (errors) errors->push_back("строка " + std::to_string(line) + ": значение '" + val + "' для " + key); } \
      else p.n = (t)v; } \
  }
    TRAV_PARAMS(X)
#undef X
    if (!known) { ok = false; if (errors) errors->push_back("строка " + std::to_string(line) + ": неизвестный параметр '" + key + "'"); }
  }
  return ok;
}

inline bool loadProfileFile(Params& p, const char* path, std::vector<std::string>* errors = nullptr) {
#ifdef _MSC_VER
  FILE* f = nullptr;
  fopen_s(&f, path, "rb");
#else
  FILE* f = std::fopen(path, "rb");
#endif
  if (!f) { if (errors) errors->push_back(std::string("нет файла ") + path); return false; }
  std::string text;
  char b[4096];
  size_t n;
  while ((n = std::fread(b, 1, sizeof b, f)) > 0) text.append(b, n);
  std::fclose(f);
  return applyProfile(p, text, errors);
}

}  // namespace trav
