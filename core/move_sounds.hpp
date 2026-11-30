// Каденс шагов для марионетки: pawn ведётся скоростью, анимация шагов (AnimNotify -> PlayFootStepSound) не играет,
// поэтому звук шага вызываем сами по пройденному пути. Возврат: 0 = нет шага, -1 = левая нога, +1 = правая
// (знак — как у TdPawn.PlayFootStepSound(FootDown): минус левая, плюс правая).
#pragma once
namespace mevr {
class MoveSounds {
public:
    int stepFoot(bool grounded, double speed, double dt) {
        if (!grounded || !(speed >= minSpeed)) { acc_ = 0; return 0; }
        acc_ += speed * dt;
        const double stride = 0.7 + 0.22 * speed;   // шаг: ходьба ~0.9 м, бег ~2 м
        if (acc_ < stride) return 0;
        acc_ -= stride; left_ = !left_;
        return left_ ? -1 : 1;
    }
    void reset() { acc_ = 0; }
    double minSpeed = 0.5;   // ходьба по комнате ~0.8-1.2 м/с
private:
    double acc_ = 0; bool left_ = false;
};
}
