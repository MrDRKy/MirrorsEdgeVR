// Фильтр хвата: короткий провал сигнала grip (<0.1 с: рука разжалась на усилии, дрожь порога) не отпускает хват.
// Нажатие мгновенное; настоящее отпускание проходит с задержкой holdTime.
#pragma once
namespace mevr {
class GripFilter {
public:
    bool step(bool raw, double dt) {
        if (raw) { on_ = true; off_ = 0; }
        else if (on_) { off_ += dt; if (off_ >= holdTime) { on_ = false; off_ = 0; } }
        return on_;
    }
    void reset() { on_ = false; off_ = 0; }
    double holdTime = 0.10;
private:
    bool on_ = false; double off_ = 0;
};
}
