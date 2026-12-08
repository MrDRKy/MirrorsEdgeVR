#pragma once
// Детектор катсцены без bCinematicMode (в логе 03.11 он не ставился ни в начальных, ни в сцене с сумкой): признаки читаются на игровом потоке.
// Дальняя камера рендера считается признаком только вместе с явной блокировкой ввода.
// Вход - 2 тика подряд по жёсткому признаку или 2 с по мягкому (только блокировка ввода при phys 4, см. Soft), выход - 0.5 с без признаков. ignoreMove>0 при ходьбе (Physics!=0) катсценой не считается (игра отключает ввод и вне сцен).
#include <cmath>
namespace mevr {
// ownMove — идёт собственный клип/состояние мода (удар в прыжке, разоружение SnatchFwd); dead — игрок мёртв (Health<=0).
struct CineSample { int ignoreMove = 0; int phys = 1; bool viewTargetPawn = true, viewTargetKnown = false; float renderDistUu = -1.f; bool ownMove = false, dead = false;
    bool freeLookState = false;   // 27.11: контроллер в состоянии "Ropeburn" (скриптовое сбивание с ног, окно захвата оружия): взгляд свободен, это не катсцена
    bool knownBagScene = false;  // SeqAct_Interp подтверждает сцену передачи сумки на Edge_p
};
class CineDetect {
public:
    static constexpr float kFarUu = 300.f, kLoadUu = 15000.f, kExitSec = 0.5f, kReleaseSec = 0.35f, kSoftSec = 1.5f; static constexpr int kEnterTicks = 2;
    // Жёсткий признак: камеру ведёт игра (ViewTarget не пешка, дальняя камера при блокировке) или пешка без физики (phys 0) при блокировке ввода.
    static bool Hard(const CineSample& s) {
        if (s.dead) return false;   // HMD 26.11: при смерти экран чёрный, рамку не показывать
        if (s.knownBagScene && !s.ownMove && !s.freeLookState && s.ignoreMove >= 2 && s.phys == 4) return true;
        if (s.ignoreMove > 0 && s.phys == 0) return true;
        if (s.viewTargetKnown && !s.viewTargetPawn) return true;
        return s.ignoreMove >= 2 && s.renderDistUu > kFarUu && s.renderDistUu < kLoadUu;
    }
    // Мягкий: только блокировка ввода при phys 4 (марионетка мода всегда phys 4) и камере у игрока — катсцена лишь если держится kSoftSec
    // (лог2 26.11: лифт 1.3 с, наш удар/разоружение ~1 с; сцена с сумкой 04.11 — больше 9 с). Свой клип мода и смерть — никогда.
    // 27.11 (лог 22:42): ignoreMove==1 — одиночная блокировка кода игры (смерть, Health=1 при MOVE_IntoClimb 50 с, удар/разоружение) — НЕ катсцена:
    // ложный вход держал вид 50 с. Скриптовые сцены (лифт-поездка 16-18 с, катсцены) идут с ignoreMove>=2 (Kismet «Disable Player Input»: движение+взгляд).
    // Гипотеза по данным 3 сессий, подтверждается пробой [cineprobe] (теперь включена по умолчанию: bCinematicMode/phys/ignoreMove на входах).
    static bool Soft(const CineSample& s) { return !s.dead && !s.ownMove && s.ignoreMove >= 2 && s.phys == 4; }
    static bool Raw(const CineSample& s) { return Hard(s) || Soft(s); }
    // 27.11 (лог 22:42, сессия 1, 384.2 и 430.4 с): оба ВХОДа пришлись на тик смерти от падения (Health 100->0) и держались по 4 с — «застрял в катсцене».
    // После смерти рамка/виньетка не нужны: смерть защёлкивается на kDeadHoldSec (смерть -> чёрный экран -> возрождение), детектор сбрасывается.
    static constexpr float kDeadHoldSec = 6.0f;
    void update(CineSample s, float dt) {
        if (s.dead) deadT_ = kDeadHoldSec; else if (deadT_ > 0.f) { deadT_ -= dt; s.dead = true; }
        if (s.dead && active_) reset();
        if (s.freeLookState) { reset(); return; }   // свободный вид: рамку не держим, счётчики входа обнулены; после выхода из состояния вход идёт как обычно
        const bool h = Hard(s), so = Soft(s);
        if (h) ++hits_; else hits_ = 0;
        if (so) softT_ += dt; else softT_ = 0.f;
        if (h || so) { if (active_) quiet_ = 0.f; else if (hits_ >= kEnterTicks || softT_ >= kSoftSec) { active_ = true; ++entries_; quiet_ = 0.f; } }
        else if (active_) {
            // 30.11 (HMD, финал): игра вернула управление (ignoreMove=0, phys!=0, камера у пешки), а мы держали катсцену ещё 0.5 с (+1.2 с затухания в cutscene_view) —
            // стик уже работает, но взгляд/руки/бег не отданы, на финальном забеге набирался урон. Явное возвращение управления выходит за kReleaseSec.
            const bool released = s.ignoreMove == 0 && s.phys != 0 && (!s.viewTargetKnown || s.viewTargetPawn);
            quiet_ += dt; if (quiet_ >= (released ? kReleaseSec : kExitSec)) active_ = false;
        }
    }
    bool active() const { return active_; }
    int entries() const { return entries_; }
    void reset() { active_ = false; hits_ = 0; quiet_ = 0.f; softT_ = 0.f; }   // deadT_ не трогаем: защёлка смерти живёт сама
private:
    bool active_ = false; int hits_ = 0, entries_ = 0; float quiet_ = 0.f, softT_ = 0.f, deadT_ = 0.f;
};
}  // namespace mevr
