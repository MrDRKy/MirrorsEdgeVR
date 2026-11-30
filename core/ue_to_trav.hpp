#pragma once
// UE: X forward, Y right, Z up, centimetres / uu. Traversal: X right, Y up, -Z forward, metres.
// This is a reflection, det(M)=-1. Quaternion vector parts are axial vectors: q'=-M*q.
// Independent of game/shared-memory/Traversal headers; adapter must explicitly copy their types.
#include <cmath>
#include <cstdint>

namespace mevr::coord {
struct Vec { double x=0, y=0, z=0; };
struct Quat { double x=0, y=0, z=0, w=1; };
constexpr double pi=3.14159265358979323846;
inline bool Finite(Vec v) { return std::isfinite(v.x)&&std::isfinite(v.y)&&std::isfinite(v.z); }
inline Vec Add(Vec a,Vec b) { return {a.x+b.x,a.y+b.y,a.z+b.z}; }
inline Vec Sub(Vec a,Vec b) { return {a.x-b.x,a.y-b.y,a.z-b.z}; }
inline Vec Scale(Vec v,double s) { return {v.x*s,v.y*s,v.z*s}; }
inline double Dot(Vec a,Vec b) { return a.x*b.x+a.y*b.y+a.z*b.z; }
inline bool Unit(Vec v,Vec& out) {
    if(!Finite(v)) return false;
    const double n=std::hypot(v.x,v.y,v.z);
    if(!std::isfinite(n)||n<1e-12) return false;
    out={v.x/n,v.y/n,v.z/n}; return true;
}
inline bool Unit(Quat q,Quat& out) {
    if(!std::isfinite(q.x)||!std::isfinite(q.y)||!std::isfinite(q.z)||!std::isfinite(q.w)) return false;
    const double n=std::hypot(std::hypot(q.x,q.y),std::hypot(q.z,q.w));
    if(!std::isfinite(n)||n<1e-12) return false;
    out={q.x/n,q.y/n,q.z/n,q.w/n}; return true;
}
inline Vec UeAxes(Vec v) { return {v.y,v.z,-v.x}; }
inline Vec TravAxes(Vec v) { return {-v.z,v.x,v.y}; }
inline bool UeNormal(Vec v,Vec& out) { return Unit(UeAxes(v),out); }
inline bool TravNormal(Vec v,Vec& out) { return Unit(TravAxes(v),out); }
inline bool UeRotation(Quat q,Quat& out) { return Unit(Quat{-q.y,-q.z,q.x,q.w},out); }
inline bool TravRotation(Quat q,Quat& out) { return Unit(Quat{q.z,-q.x,-q.y,q.w},out); }
inline double UeYawRadiansToTrav(double yaw) { return -yaw; }
inline double TravYawRadiansToUe(double yaw) { return -yaw; }
// UE rotator yaw uses 65536 units per turn; canonical output is [-32768,32767].
inline double UeYawUnitsToTrav(int32_t yaw) { return -std::remainder(double(yaw),65536.0)*(2*pi/65536.0); }
inline bool TravYawToUeUnits(double yaw,int32_t& out) {
    if(!std::isfinite(yaw)) return false;
    const double wrapped=std::remainder(-yaw,2*pi);
    int64_t u=std::llround(wrapped*(65536.0/(2*pi)));
    if(u>=32768) u-=65536;
    if(u< -32768) u+=65536;
    out=int32_t(u); return true;
}

// Points use a fixed UE origin; velocity/extent/distance do not. No implicit live calibration.
struct Map {
    double uuPerMetre=100;
    Vec originUe{};
    bool Valid() const { return std::isfinite(uuPerMetre)&&uuPerMetre>1e-9&&Finite(originUe); }
    bool UePoint(Vec v,Vec& out) const { return ConvertUe(Sub(v,originUe),out); }
    bool TravPoint(Vec v,Vec& out) const {
        Vec delta;
        if(!ConvertTrav(v,delta)) return false;
        const Vec p=Add(delta,originUe);
        if(!Finite(p)) return false;
        out=p; return true;
    }
    bool UeVector(Vec v,Vec& out) const { return ConvertUe(v,out); }
    bool TravVector(Vec v,Vec& out) const { return ConvertTrav(v,out); }
    // Extents are nonnegative half-sizes, not signed directions.
    bool UeExtent(Vec v,Vec& out) const {
        if(!Valid()||!Finite(v)||v.x<0||v.y<0||v.z<0) return false;
        const Vec r{v.y/uuPerMetre,v.z/uuPerMetre,v.x/uuPerMetre};
        if(!Finite(r)) return false;
        out=r; return true;
    }
    bool TravExtent(Vec v,Vec& out) const {
        if(!Valid()||!Finite(v)||v.x<0||v.y<0||v.z<0) return false;
        const Vec r{v.z*uuPerMetre,v.x*uuPerMetre,v.y*uuPerMetre};
        if(!Finite(r)) return false;
        out=r; return true;
    }
private:
    bool ConvertUe(Vec v,Vec& out) const {
        if(!Valid()||!Finite(v)) return false;
        const Vec r{v.y/uuPerMetre,v.z/uuPerMetre,-v.x/uuPerMetre};
        if(!Finite(r)) return false;
        out=r; return true;
    }
    bool ConvertTrav(Vec v,Vec& out) const {
        if(!Valid()||!Finite(v)) return false;
        const Vec r{-v.z*uuPerMetre,v.x*uuPerMetre,v.y*uuPerMetre};
        if(!Finite(r)) return false;
        out=r; return true;
    }
};
} // namespace mevr::coord
