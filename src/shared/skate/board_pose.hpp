#pragma once
// Поза видимой доски в пространстве рендера хоста (OpenXR-оси: x вправо, y вверх, z назад). Чистая логика, без зависимостей.
// Доска: нос = f, верх = u, право r = f×u. Pivot — центр верха деки; низ колёс на 0.08 м ниже pivot.
// Состояния — как SkateBoardState: 0 Stowed, 1 InHand, 2 Placing, 3 Riding, 4 Air.
#include <cmath>
namespace mevr {
struct BoardPoseIn {
    unsigned state = 0, hand = 0, from_air = 0;      // hand: 1 левая, 2 правая
    float place_t = 0;                               // 0..1 прогресс постановки
    float dir_x = 0, dir_z = -1;                     // курс доски в STAGE (горизонталь); (0,0) → курс головы
    float head[3] = {0, 0, 0}, head_fwd_x = 0, head_fwd_z = -1;
    float hand_pos[2][3] = {{0, 0, 0}, {0, 0, 0}}, hand_aim[2][3] = {{0, 0, -1}, {0, 0, -1}};
    float floor_y = 0;
};
struct BoardPoseOut { bool visible = false; float p[3] = {0, 0, 0}, f[3] = {0, 0, -1}, u[3] = {0, 1, 0}, r[3] = {1, 0, 0}; };
constexpr float kBoardRideHeight = 0.08f;   // pivot над полом при езде
namespace boarddetail {
inline bool Fin(const float* v, int n) { for (int i = 0; i < n; ++i) if (!std::isfinite(v[i])) return false; return true; }
inline bool Unit(float x, float y, float z, float* o) { const float l = std::sqrt(x * x + y * y + z * z); if (!(l > 1e-6f)) return false; o[0] = x / l; o[1] = y / l; o[2] = z / l; return true; }
inline void Frame(BoardPoseOut* o, const float* f, const float* up) {   // f — нос (будет приведён), up — желаемый верх
    float r[3] = {f[1] * up[2] - f[2] * up[1], f[2] * up[0] - f[0] * up[2], f[0] * up[1] - f[1] * up[0]};
    if (!Unit(r[0], r[1], r[2], o->r)) { o->r[0] = 1; o->r[1] = 0; o->r[2] = 0; }
    o->f[0] = f[0]; o->f[1] = f[1]; o->f[2] = f[2];
    const float* rr = o->r; o->u[0] = rr[1] * f[2] - rr[2] * f[1]; o->u[1] = rr[2] * f[0] - rr[0] * f[2]; o->u[2] = rr[0] * f[1] - rr[1] * f[0];
}
inline float Smooth(float t) { t = t < 0 ? 0 : (t > 1 ? 1 : t); return t * t * (3 - 2 * t); }
}  // namespace boarddetail
inline BoardPoseOut BoardPose(const BoardPoseIn& in) {
    using namespace boarddetail;
    BoardPoseOut o;
    if (in.state == 0 || in.state > 4 || !Fin(in.head, 3) || !std::isfinite(in.floor_y) || !std::isfinite(in.place_t)) return o;
    const float up[3] = {0, 1, 0};
    auto hand_pose = [&](float* p, float* f) {   // доска в руке: центр в кисти, нос по направлению контроллера
        const int h = in.hand == 2 ? 1 : 0;
        if (!Fin(in.hand_pos[h], 3) || !Fin(in.hand_aim[h], 3) || !Unit(in.hand_aim[h][0], in.hand_aim[h][1], in.hand_aim[h][2], f)) return false;
        p[0] = in.hand_pos[h][0]; p[1] = in.hand_pos[h][1]; p[2] = in.hand_pos[h][2]; return true;
    };
    auto ground_pose = [&](float* p, float* f) {   // под ногами на полу, курс — dir (или курс головы)
        if (std::isfinite(in.dir_x) && std::isfinite(in.dir_z) && Unit(in.dir_x, 0, in.dir_z, f)) {}
        else if (std::isfinite(in.head_fwd_x) && std::isfinite(in.head_fwd_z) && Unit(in.head_fwd_x, 0, in.head_fwd_z, f)) {}
        else return false;
        p[0] = in.head[0]; p[1] = in.floor_y + kBoardRideHeight; p[2] = in.head[2]; return true;
    };
    float p[3], f[3];
    if (in.state == 1) { if (!hand_pose(p, f)) return o; }
    else if (in.state == 2) {
        float hp[3], hf[3], gp[3], gf[3];
        if (!hand_pose(hp, hf) || !ground_pose(gp, gf)) return o;
        const float s = Smooth(in.place_t);
        for (int i = 0; i < 3; ++i) { p[i] = hp[i] + (gp[i] - hp[i]) * s; f[i] = hf[i] + (gf[i] - hf[i]) * s; }
        if (!Unit(f[0], f[1], f[2], f)) { f[0] = gf[0]; f[1] = gf[1]; f[2] = gf[2]; }
    } else if (!ground_pose(p, f)) return o;
    o.visible = true; o.p[0] = p[0]; o.p[1] = p[1]; o.p[2] = p[2];
    Frame(&o, f, up);
    return o;
}
}  // namespace mevr
