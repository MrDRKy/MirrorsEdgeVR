#pragma once
// Масштаб/смещение экранного UV (ScreenPositionScaleBias, c1) для произвольной панели кадра (спека S4).
#include "spectator_layout.hpp"
namespace mevr {
struct PanelUv { float u0 = 0, uw = 1, v0 = 0, vh = 1; };
inline PanelUv UvOf(const PanelRect& r, int sceneW, int sceneH) {
    return {(float)r.x / (float)sceneW, (float)r.w / (float)sceneW, (float)r.y / (float)sceneH, (float)r.h / (float)sceneH};
}
// u = ndc.x*c1[0] + c1[3]; v = ndc.y*c1[1] + c1[2]  ->  то же внутри панели. Для половин глаз даёт прежнее {c1[0]*.5, c1[1], c1[2], c1[3]*.5 + .5*e}.
inline void PanelScreenBias(const float* c1, const PanelUv& p, float* out) {
    out[0] = c1[0] * p.uw; out[1] = c1[1] * p.vh; out[2] = c1[2] * p.vh + p.v0; out[3] = c1[3] * p.uw + p.u0;
}
}  // namespace mevr
