#pragma once
// Якорь мировой ориентации на входе в катсцену (интервью п.8): глаз берёт кадр, защёлкнутый при входе, пока камеру ведёт сцена; голова добавляется поверх.
// Вход - защёлка кандидата, выход/прерывание - сброс, смена уровня внутри катсцены - новая защёлка (новая эпоха), невалидный кандидат не защёлкивается.
// Чистое ядро: в игру не подключено (stereo.hpp держит свой entryCam), включение - отдельный шаг.
#include <cmath>
namespace mevr {
struct AnchorVec { float x = 0, y = 0, z = 0; };
struct AnchorFrame { AnchorVec right, up, fwd; };
inline bool AnchorValid(const AnchorFrame& f) {
    const AnchorVec* v[3] = {&f.right, &f.up, &f.fwd};
    for (const AnchorVec* p : v) { if (!std::isfinite(p->x) || !std::isfinite(p->y) || !std::isfinite(p->z)) return false; }
    const float n = f.fwd.x * f.fwd.x + f.fwd.y * f.fwd.y + f.fwd.z * f.fwd.z;
    return n > 0.5f && n < 1.5f;
}
class ScriptedAnchor {
public:
    void update(bool scripted, bool levelChanged, const AnchorFrame& candidate) {
        if (!scripted) { active_ = false; return; }
        if ((!active_ || levelChanged) && AnchorValid(candidate)) { frame_ = candidate; active_ = true; ++epoch_; }
    }
    void reset() { active_ = false; }
    bool active() const { return active_; }
    const AnchorFrame& frame() const { return frame_; }
    int epoch() const { return epoch_; }
private:
    AnchorFrame frame_; bool active_ = false; int epoch_ = 0;
};
}  // namespace mevr
