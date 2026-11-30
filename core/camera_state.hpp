#pragma once
// Пункт 8 спеки: скриптовая камера / катсцены. Игровое вращение камеры в Scripted не крутит голову.
#include "mevr_math.hpp"
namespace mevr {
enum class CamMode { Gameplay, Scripted, Loading };
struct CamFrameIn {
    bool game_camera_scripted = false;
    bool level_loading = false;
    Pose game_cam;      // поза камеры игры в мире UE
    Pose head_local;    // поза головы в комнате, УЖЕ в UE-осях, UU
};
struct CamFrameOut {
    CamMode mode = CamMode::Gameplay;
    Pose view;          // итоговая поза «центрального глаза» в мире UE
    bool fade = false;  // кадр смены режима: затемнить (комфорт)
};
class CameraState {
public:
    explicit CameraState(bool translate_follow = true, int debounce_frames = 3)
        : translate_follow_(translate_follow), debounce_(debounce_frames < 1 ? 1 : debounce_frames) {}

    CamFrameOut Update(const CamFrameIn& in) {
        CamFrameOut out;
        if (in.level_loading) {
            out.mode = CamMode::Loading;
            out.view = have_last_ ? last_view_ : Gameplay(in);
            return out;
        }
        const bool want = in.game_camera_scripted;
        if (want != (mode_ == CamMode::Scripted)) ++streak_; else streak_ = 0;
        if (streak_ >= debounce_) {
            streak_ = 0;
            out.fade = true;
            if (want) {
                mode_ = CamMode::Scripted;
                entry_q_ = YawOnly(in.game_cam.q);
                entry_p_ = in.game_cam.p;
            } else {
                mode_ = CamMode::Gameplay;
            }
        }
        out.mode = mode_;
        if (mode_ == CamMode::Scripted) {
            Vec3 base = translate_follow_ ? in.game_cam.p : entry_p_;
            out.view = {base + Rotate(entry_q_, in.head_local.p), Normalize(Mul(entry_q_, in.head_local.q))};
        } else {
            out.view = Gameplay(in);
        }
        last_view_ = out.view;
        have_last_ = true;
        return out;
    }

private:
    static Quat YawOnly(Quat q) { return QuatYawZ(YawZ(q)); }
    static Pose Gameplay(const CamFrameIn& in) {
        Quat y = YawOnly(in.game_cam.q);
        return {in.game_cam.p + Rotate(y, in.head_local.p), Normalize(Mul(y, in.head_local.q))};
    }
    bool translate_follow_;
    int debounce_;
    CamMode mode_ = CamMode::Gameplay;
    int streak_ = 0;
    Quat entry_q_;
    Vec3 entry_p_;
    Pose last_view_;
    bool have_last_ = false;
};
}  // namespace mevr
