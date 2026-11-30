#pragma once
#include <cmath>
#include <limits>
namespace mevr {
// T-2F1C9334: источник стартового yaw спауна/Continue нативно не доказан (декомпил research/me-uc/TdGame —
// только объявления классов, тел RestartPlayer/Possess нет). Журнал сравнивает три источника и НИЧЕГО не вращает.
// Непрочитанный источник = NAN: «неопределено» = старое поведение (курс контроллера на перехвате).
struct SpawnYawSample {
    double pawnDeg = std::numeric_limits<double>::quiet_NaN(), ctrlDeg = std::numeric_limits<double>::quiet_NaN(),
           camPitch = std::numeric_limits<double>::quiet_NaN(), camYaw = std::numeric_limits<double>::quiet_NaN(), camRoll = std::numeric_limits<double>::quiet_NaN();
    static double DeltaDeg(double a, double b) {   // разница углов в (-180,180]; NAN — источник не прочитан
        if (!std::isfinite(a) || !std::isfinite(b)) return std::numeric_limits<double>::quiet_NaN();
        double d = std::fmod(a - b, 360.0); if (d <= -180) d += 360; if (d > 180) d -= 360; return d;
    }
    bool CamPlausible() const {   // CameraCache.POV.Rotation — гипотеза смещения +16: мусорное чтение отсекаем
        return std::isfinite(camYaw) && std::isfinite(camPitch) && std::isfinite(camRoll) &&
               std::fabs(camRoll) < 90 && std::fabs(camPitch) < 180 && std::fabs(camYaw) <= 360;
    }
    const char* Tag(double tolDeg = 5.0) const {
        const double pc = DeltaDeg(pawnDeg, ctrlDeg);
        const double pcam = CamPlausible() ? DeltaDeg(pawnDeg, camYaw) : std::numeric_limits<double>::quiet_NaN();
        const double ccam = CamPlausible() ? DeltaDeg(ctrlDeg, camYaw) : std::numeric_limits<double>::quiet_NaN();
        if (!std::isnan(pc) && std::fabs(pc) <= tolDeg) return "pawn=контроллер";
        if (!std::isnan(pcam) && std::fabs(pcam) <= tolDeg) return "pawn=камера";
        if (!std::isnan(ccam) && std::fabs(ccam) <= tolDeg) return "контроллер=камера";
        return "неопределено";
    }
};
}  // namespace mevr
