#pragma once
// Тело следует за головой, взгляд — нет. Взгляд глаза в мире: E = B + (head − ref), где B — «база» курса, которую ведёт хост.
// B не зависит от курса игры g в данный кадр: пока тело догоняет голову нашим RX, B неподвижна и взгляд определяется только
// головой (без подёргиваний из-за задержки обратной связи). Любое другое изменение курса игры (стик пользователя, захват
// уступа, телепорт/загрузка) уходит в B, и взгляд следует за ним. err = E − g — на сколько взгляд ушёл от тела: до release_deg
// RX = 0, после engage_deg тело догоняет голову. Движение стиком поворачивается на err (идёт туда, куда смотришь).
// Скриптовая камера (кат-сцена: FOV-признак от прокси или быстрое вращение без наших/пользовательских команд) погони не вызывает.
// Углы: «влево» положительный (как yaw головы XR); RX > 0 — поворот игры вправо.
#include <cmath>
namespace mevr {
struct BodyTurnParams {
    float engage_deg = 30.f, release_deg = 8.f, gain_per_rad = 1.6f, max_rx = 1.f, min_rx = 0.45f;
    float scripted_dps = 45.f, scripted_frames = 3, calm_s = 0.6f, grace_s = 0.5f;
};
struct BodyTurnIn {
    float head_rel = 0;       // yaw головы − ref.yaw (рад, влево +)
    float game_yaw = 0;       // курс игровой камеры (рад, влево +)
    bool game_valid = false;
    float user_turn = 0;      // правый стик пользователя по X (-1..1)
    bool fov_scripted = false;
    bool hold_base = false;    // 29.11: окно хвата Ropeburn: игра сама разворачивает контроллер к противнику — взгляд остаётся там, где смотрела камера, тело не догоняет голову
    bool self_driven = false;  // прокси сам ведёт курс тела (марионетка): вращение игры — наше, не скрипт
    float dt = 0.014f;
};
struct BodyTurnOut { float rx = 0; float base_yaw = 0; bool base_valid = false; float err = 0; bool scripted = false; };
class BodyTurn {
public:
    explicit BodyTurn(BodyTurnParams p = {}) : p_(p) {}
    BodyTurnOut Update(const BodyTurnIn& in) {
        BodyTurnOut o;
        const float kPi = 3.14159265f, D = kPi / 180.f;
        const float dt = (std::isfinite(in.dt) && in.dt > 0 && in.dt < 0.25f) ? in.dt : 0.014f;
        float dg = 0; bool dgOk = false;
        const bool gv = in.game_valid && std::isfinite(in.game_yaw);
        if (gv) {
            if (have_prev_) { dg = Wrap(in.game_yaw - prev_); dgOk = true; } else { base_ = in.game_yaw; base_ok_ = true; }
            prev_ = in.game_yaw; have_prev_ = true;
        } else have_prev_ = false;
        const bool userTurn = std::fabs(in.user_turn) > 0.1f;
        const bool followCmd = std::fabs(last_rx_) > 0.02f || (since_cmd_ < p_.grace_s && !userTurn);
        if (std::fabs(last_rx_) > 0.02f || userTurn) since_cmd_ = 0; else since_cmd_ += dt;
        const bool ours = followCmd || userTurn;
        // скриптовое вращение: быстрое вращение без наших команд
        const bool fast = dgOk && !ours && !in.self_driven && std::fabs(dg) / dt > p_.scripted_dps * D;
        if (fast) { if (++fast_ >= p_.scripted_frames) { scripted_ = true; calm_ = 0; } } else fast_ = 0;
        if (scripted_) { if (dgOk && !ours && !in.self_driven && std::fabs(dg) / dt > 10.f * D) calm_ = 0; else { calm_ += dt; if (calm_ >= p_.calm_s) scripted_ = false; } }
        // база: любое вращение игры, кроме нашего «тело догоняет голову», уходит в B
        if (dgOk && !(followCmd && !userTurn) && !in.hold_base) base_ = Wrap(base_ + dg);
        o.base_yaw = base_; o.base_valid = base_ok_;
        const bool scr = scripted_ || in.fov_scripted || in.hold_base;
        o.scripted = scr;
        const float err = base_ok_ && gv ? Wrap(base_ - in.game_yaw + in.head_rel) : in.head_rel;
        o.err = err;
        if (scr) { engaged_ = false; last_rx_ = 0; return o; }
        const float a = std::fabs(err);
        if (a > p_.engage_deg * D) engaged_ = true; else if (a < p_.release_deg * D) engaged_ = false;
        if (engaged_ && std::isfinite(err)) {
            float mag = p_.gain_per_rad * (a - p_.release_deg * D); if (mag > p_.max_rx) mag = p_.max_rx; if (mag < p_.min_rx) mag = p_.min_rx;
            o.rx = err > 0 ? -mag : mag;
        }
        last_rx_ = o.rx;
        return o;
    }
    // 28.11: игра сама повернула контроллер (катсцена/возрождение) — база и погоня сбрасываются на новый курс, взгляд (после RefTracker::Set) смотрит туда же.
    void Rebase(float g) { base_ = g; base_ok_ = std::isfinite(g); prev_ = g; have_prev_ = false; engaged_ = false; scripted_ = false; fast_ = 0; last_rx_ = 0; since_cmd_ = 10.f; calm_ = 0; }
private:
    static float Wrap(float a) { const float kPi = 3.14159265f; while (a > kPi) a -= 2 * kPi; while (a < -kPi) a += 2 * kPi; return a; }
    BodyTurnParams p_;
    bool have_prev_ = false, engaged_ = false, scripted_ = false, base_ok_ = false;
    float prev_ = 0, base_ = 0, last_rx_ = 0, since_cmd_ = 10.f, calm_ = 0; int fast_ = 0;
};
}  // namespace mevr
