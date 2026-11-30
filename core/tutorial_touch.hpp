#pragma once
#include <cstdint>
namespace mevr {
struct TutorialTouchEvidence {
    bool valid=false,sameThread=false,ownTouch=false,expectedCheckpoint=false;
    bool active=false,grounded=false,sliding=false,vaulting=false,wallRunning=false,swinging=false,climbing=false,zipping=false,ledging=false;
    uint64_t now=0,stamp=0;
    uint8_t challenge=0,move=0,physics=0;
};
inline uint8_t TutorialTouchMove(const TutorialTouchEvidence& e) {
    return e.valid&&e.sameThread&&e.ownTouch&&e.expectedCheckpoint&&e.active&&e.grounded&&e.sliding&&
        e.stamp&&e.now>=e.stamp&&e.now-e.stamp<=100&&e.challenge==2&&e.move==1&&e.physics==4 ? 16 : 0;
}
// Забор (CP77, этап 6): cooked EMC_VaultOver принимает нативные 8/9/10. Наш перелаз переносит pawn сам,
// нативный MovementState остаётся 1 (трасса 22.10: Touch volume47 при move=1, затем reset через volume49).
inline uint8_t TutorialVaultMove(const TutorialTouchEvidence& e) {
    return e.valid&&e.sameThread&&e.ownTouch&&e.expectedCheckpoint&&e.active&&!e.grounded&&e.vaulting&&
        e.stamp&&e.now>=e.stamp&&e.now-e.stamp<=100&&e.challenge==6&&e.move==1&&e.physics==4 ? 9 : 0;
}
// Воллран (CP63, этап 8): критерий MOVE_WallRun/WallRunningRight/Left, а Walking в ResetCriteria. Наш воллран
// (Traversal::Mode::WallRun) нативное состояние не меняет (=1) — Touch объёма CP63 откатывает игрока (трасса 22.10).
// wallMove — номер MOVE_WallRunningRight, прочитанный из UEnum EMovement игры (0 — не определён, подмены нет).
inline uint8_t TutorialWallRunMove(const TutorialTouchEvidence& e,uint8_t wallMove) {
    return wallMove&&e.valid&&e.sameThread&&e.ownTouch&&e.expectedCheckpoint&&e.active&&!e.grounded&&e.wallRunning&&
        e.stamp&&e.now>=e.stamp&&e.now-e.stamp<=100&&e.challenge==8&&e.move==1&&e.physics==4 ? wallMove : 0;
}
// Перекладина (CP134, этап EMC_Swing=35): критерий MOVE_Swing. Наш маятник нативный MovementState не меняет (=1); номер MOVE_Swing читается из UEnum EMovement (0 — не определён, подмены нет).
inline uint8_t TutorialSwingMove(const TutorialTouchEvidence& e,uint8_t swingMove) {
    return swingMove&&e.valid&&e.sameThread&&e.ownTouch&&e.expectedCheckpoint&&e.active&&!e.grounded&&e.swinging&&
        e.stamp&&e.now>=e.stamp&&e.now-e.stamp<=100&&e.challenge==35&&e.move==1&&e.physics==4 ? swingMove : 0;
}
// Труба/лестница (CP127 в EMC_Climb=12, CP89 в EMC_Swing=35): критерий MOVE_Climb/MOVE_IntoClimb. Наше лазание (Traversal.body.climbing) нативное состояние не меняет; номер MOVE_Climb читается из UEnum.
// EMC_Turn180=15 (CP19/CP53): критерий MOVE_Grabbing — висение на уступе (тот же body.climbing), номер grabMove из UEnum.
// EMC_CoilJump=37 (CP151): критерий MOVE_Coil — поджатие ног в воздухе (в флаг climbing кладётся «поджато и в воздухе»), номер coilMove из UEnum.
inline uint8_t TutorialClimbMove(const TutorialTouchEvidence& e,uint8_t climbMove,uint8_t grabMove=0,uint8_t coilMove=0) {
    const uint8_t m=e.challenge==15?grabMove:e.challenge==37?coilMove:(e.challenge==12||e.challenge==35)?climbMove:uint8_t(0);
    return m&&e.valid&&e.sameThread&&e.ownTouch&&e.expectedCheckpoint&&e.active&&!e.grounded&&e.climbing&&
        e.stamp&&e.now>=e.stamp&&e.now-e.stamp<=100&&e.move==1&&e.physics==4 ? m : 0;
}
// Этапы, где критерий чекпоинта — MOVE_ZipLine (CP41/61/64/68/81/139/159): SlideOne 2, JumpTimingTwo 3, Climb 12, ZipLine 18, SoftLanding 19, BackToStart 23.
inline bool TutorialZipChallenge(uint8_t c) { return c==2||c==3||c==12||c==18||c==19||c==23; }
// Зиплайн (CP159, EMC_ZipLine=18): критерий MOVE_ZipLine; наше скольжение нативный MovementState не меняет; номер из UEnum EMovement.
inline uint8_t TutorialZipMove(const TutorialTouchEvidence& e,uint8_t zipMove) {
    return zipMove&&e.valid&&e.sameThread&&e.ownTouch&&e.expectedCheckpoint&&e.active&&!e.grounded&&e.zipping&&
        e.stamp&&e.now>=e.stamp&&e.now-e.stamp<=100&&TutorialZipChallenge(e.challenge)&&e.move==1&&e.physics==4 ? zipMove : 0;
}
// Хождение по уступу (CP21, EMC_LedgeWalk=34): критерий MOVE_LedgeWalk. Нативный ход 30 заблокирован (он разворачивает пешку лицом к стене и обнуляет скорость), игрок идёт по уступу сам: на земле, в этапе, касание CP21.
inline uint8_t TutorialLedgeMove(const TutorialTouchEvidence& e,uint8_t ledgeMove) {
    return ledgeMove&&e.valid&&e.sameThread&&e.ownTouch&&e.expectedCheckpoint&&e.active&&e.grounded&&e.ledging&&
        e.stamp&&e.now>=e.stamp&&e.now-e.stamp<=100&&e.challenge==34&&e.move==1&&e.physics==4 ? ledgeMove : 0;
}
struct TutorialMoveLease { uint8_t before=0,assigned=0; bool written=false; };
template<class Read,class Write>
TutorialMoveLease BeginTutorialMove(uint8_t assigned,Read read,Write write) {
    TutorialMoveLease l;
    if(!assigned||!read(l.before)||l.before!=1)return l;
    l.assigned=assigned;l.written=write(assigned);
    return l;
}
template<class Read,class Write>
void EndTutorialMove(const TutorialMoveLease& l,bool identity,Read read,Write write) {
    uint8_t current=0;
    if(l.written&&identity&&read(current)&&current==l.assigned)write(l.before);
}
}

namespace mevr {
// EMC 23 (BackToStart, CP32): ResetCriteria содержит MOVE_Walking, а наше тело в воздухе держит MovementState=1 — касание объёма в полёте отбрасывало на старт до приземления.
// В полёте на этом этапе подменяем состояние на MOVE_Falling (не в списке сброса); зачёт даёт ETE_SkillRoll от нашего кувырка.
inline uint8_t TutorialFallMove(const TutorialTouchEvidence& e,uint8_t fallMove) {
    return fallMove&&e.valid&&e.sameThread&&e.ownTouch&&e.active&&!e.grounded&&e.challenge==23&&
        e.stamp&&e.now>=e.stamp&&e.now-e.stamp<=100&&e.move==1&&e.physics==4 ? fallMove : 0;
}
}
