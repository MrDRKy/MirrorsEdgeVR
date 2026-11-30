#pragma once
#include "arm_solve.hpp"
namespace mevr { namespace arm {
// Мягкий предел руки. Жёсткий предел давал излом: рука резко замыкалась, плечо начинало ехать 1:1 с кистью.
// Здесь избыток расстояния e=d-reach сначала поглощает растяжение руки по кривой L*(1-exp(-e/L)):
// наклон 1 в нуле (плечо не двигается), затем плавно -> 0 (плечо берёт остаток, наклон растёт без скачка).
// L = reach*softPct/100, т.е. рука не растягивается больше чем на softPct%. Без состояния, зависит только от расстояния.
inline float SoftReachScale(float distance,float reach,float softPct) {
    if(!std::isfinite(distance)||!std::isfinite(reach)||!std::isfinite(softPct)||reach<1.f||softPct<=0.f)return 1.f;
    const float e=distance-reach,limit=reach*std::min(softPct,12.f)*.01f;
    if(!(e>0.f)||!(limit>0.f))return 1.f;
    return 1.f+limit*(1.f-std::exp(-e/limit))/reach;
}
}}
