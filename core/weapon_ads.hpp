#pragma once
// Прицеливание (ADS) с гистерезисом (TF2VR: 180061150–180061280, docs/research/TF2VR_BREAKTHROUGH_2026_10_29.md). Чистая логика, метры/градусы.
// Входные величины: боковое смещение глаза от линии прицела, расстояние глаза за прицелом, угол между осью прицела и взглядом.
#include "weapon_math.hpp"
namespace mevr {

struct AdsParams {
    double enterLat = 0.040, enterDistMin = 0.05, enterDistMax = 1.25, enterAngDeg = 28.0;    // вход
    double holdLat = 0.055, holdDistMin = 0.03, holdDistMax = 1.40, holdAngDeg = 38.0;        // удержание (шире — гистерезис)
};

struct AdsIn {
    wpn::V3 eye, sightPos, sightDir, gaze;   // мировые: глаз, точка прицела, ось прицела (куда смотрит ствол), направление взгляда
};

class AdsDetector {
public:
    AdsParams p;
    // Возвращает true, пока прицеливание активно. Мусорный вход сбрасывает состояние.
    bool Step(const AdsIn& in) {
        using namespace wpn;
        const V3 axis = Norm(in.sightDir), gaze = Norm(in.gaze);
        if (!Finite(in.eye) || !Finite(in.sightPos) || Len(axis) < 0.5 || Len(gaze) < 0.5) { on_ = false; return false; }
        const V3 rel = in.eye - in.sightPos;
        const double dist = -Dot(rel, axis);                          // глаз за прицелом: положительное расстояние назад по оси
        const V3 lat = rel + axis * dist;                             // составляющая смещения, перпендикулярная оси
        const double latLen = Len(lat);
        const double ang = std::acos(std::clamp(Dot(axis, gaze), -1.0, 1.0)) * 57.29577951308232;
        const double lm = on_ ? p.holdLat : p.enterLat, dmin = on_ ? p.holdDistMin : p.enterDistMin;
        const double dmax = on_ ? p.holdDistMax : p.enterDistMax, am = on_ ? p.holdAngDeg : p.enterAngDeg;
        on_ = latLen <= lm && dist >= dmin && dist <= dmax && ang <= am;
        return on_;
    }
    bool on() const { return on_; }
    void Reset() { on_ = false; }
private:
    bool on_ = false;
};

}  // namespace mevr