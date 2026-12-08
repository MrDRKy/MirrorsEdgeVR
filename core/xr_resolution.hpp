#pragma once
#include <cstdint>
#include <algorithm>
namespace mevr {
struct XrExtent { uint32_t width, height; };
inline XrExtent XrRenderExtent(XrExtent recommended, XrExtent maximum) {
    if (!recommended.width || !recommended.height || maximum.width < recommended.width || maximum.height < recommended.height) return recommended;
    return {std::max(recommended.width,std::min(maximum.width,2560u)),
            std::max(recommended.height,std::min(maximum.height,2880u))};
}
template<class Create, class Destroy>
bool CreateXrEyePair(XrExtent preferred, XrExtent fallback, Create create, Destroy destroy, XrExtent& actual) {
    const auto attempt=[&](XrExtent s) {
        if (!s.width || !s.height || !create(0,s)) return false;
        if (!create(1,s)) { destroy(0); return false; }
        actual=s; return true;
    };
    if (attempt(preferred)) return true;
    return (preferred.width!=fallback.width || preferred.height!=fallback.height) && attempt(fallback);
}
}
