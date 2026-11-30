#pragma once
// Только представление катсцены. Не меняет сцену/пешку, матрицу отсечения или калибровку.
#include "vr_view.hpp"
#include "scripted_anchor.hpp"
#include "cutscene_zone.hpp"
#include <string>
#include <sstream>
#include <cstdlib>
#include <algorithm>
namespace mevr {
struct CineViewSettings {
    int mode = 0;
    float freeDeg = 15, followTau = 0.6f, maxSpeed = 45;
    float radius = 0.15f, freeRadius = 2.f, recenterS = 1, maxOffDeg = 30;
    bool vignette = true, frame = true, calib = false, calibAuto = false, frameHead = true;
};
inline CineViewSettings ParseCineViewSettings(const std::string& text) {
    CineViewSettings s; std::istringstream in(text); std::string line;
    auto trim=[](std::string t) { auto a=t.find_first_not_of(" \t\r"); return a==std::string::npos?std::string():t.substr(a,t.find_last_not_of(" \t\r")-a+1); };
    while(std::getline(in,line)) {
        line=line.substr(0,line.find('#')); const auto eq=line.find('='); if(eq==std::string::npos)continue;
        const auto key=trim(line.substr(0,eq)), value=trim(line.substr(eq+1));
        char* end=nullptr; const double d=std::strtod(value.c_str(),&end);
        if(end==value.c_str() || *end || !std::isfinite(d))continue;
        if(key=="host.cine_mode") { if(d==std::floor(d)&&d>=0&&d<=3)s.mode=(int)d; }
        else if(key=="host.cine_free_deg")s.freeDeg=(float)std::clamp(d,0.,60.);
        else if(key=="host.cine_tau")s.followTau=(float)std::clamp(d,.1,3.);
        else if(key=="host.cine_speed")s.maxSpeed=(float)std::clamp(d,5.,120.);
        else if(key=="host.cine_radius_m")s.radius=(float)std::clamp(d,0.,.5);
        else if(key=="host.cine_free_radius_m")s.freeRadius=(float)std::clamp(d,0.,5.);
        else if(key=="host.cine_recenter_s")s.recenterS=(float)std::clamp(d,0.,5.);
        else if(key=="host.cine_max_off_deg")s.maxOffDeg=(float)std::clamp(d,5.,90.);
        else if(key=="host.cine_frame")s.frame=d>.5;
        else if(key=="host.cine_calib")s.calib=d>.5;
        // Старый ключ мог сохраниться включённым от прежнего дефолта меню.
        else if(key=="host.cine_debug_calib")s.calibAuto=d>.5;
        else if(key=="host.cine_frame_head")s.frameHead=d>.5;
        // 25.11: прежний host.cine_vignette был auto-default старого меню и сохранялся выключенным — больше не читается
        // (как cine_calib_auto). Новое явное выключение — host.cine_shade=0, сохраняется пунктом меню.
        else if(key=="host.cine_shade")s.vignette=d>.5;
    }
    return s;
}
inline bool CineAllowed(bool menu, bool tutorial, int mode) { return !menu && (!tutorial || mode>0); }
// HMD 26.11: экран игры тёмный (смерть: Health<=0, или штатное затемнение Camera.FadeAmount почти полное) -> рамку и
// виньетку катсцены не рисуем. Непрочитанный признак ничего не прячет.
inline bool CineScreenDark(int health, bool healthKnown, float fadeAmount, bool fadeKnown) {
    return (healthKnown && health<=0) || (fadeKnown && fadeAmount>=.9f);
}
// Признак пишет игровой тик; если тик остановился (загрузка/смена пешки) дольше 1 с — признак не действует.
inline bool CineOverlayFresh(unsigned long long writtenMs, unsigned long long nowMs) { return nowMs>=writtenMs && nowMs-writtenMs<=1000; }
inline float CineWrap(float x) { return std::remainder(x,2.f*kPi); }
// Предельная ширина в долях кадра глаза. Фактическая ширина пропорциональна положению головы.
// 25.11: это доли ФОЛБЭКА (экранный режим, если стерео-проекция окна недоступна).
constexpr float CineSideBandW=.82f, CineTopBandH=.67f, CineBottomBandH=.82f;
constexpr float CineVertLimitDeg=30.f;   // вертикальный порог заполнения (100% на 30° от курса по pitch)
inline float CineShadeStrengthForEye(int eye, float left, float right) { return eye == 0 ? left : right; }
inline float CineShadeAlpha(float inward, float width, float strength) {
    if (width <= 0.f) return 0.f;
    const float a = std::clamp(1.f - inward / width, 0.f, 1.f);
    return a * (2.f - a) * std::clamp(strength,0.f,1.f);
}
inline float CineSideAlpha(float x, int edge, float strength, float width = CineSideBandW) {
    return CineShadeAlpha(edge == 0 ? x : 1.f - x, width, strength);
}
// Геометрия полосы для отрисовки: нормализованные x0..x1 внутри [0,1] (левый глаз у левого края, правый у правого).
inline void CineBandX(int eye, int i, int n, float bw, float* x0, float* x1) {
    const float t=(float)i/(float)n;
    if(eye==0) { *x0=bw*t; *x1=*x0+bw/(float)n; }
    else { *x1=1.f-bw*t; *x0=*x1-bw/(float)n; }
}
// Вертикальный градиент: which 0 — верхний край, 1 — нижний. height — ширина полосы в долях кадра
// (стерео-режим: проекция края окна в глаз; фолбэк: доля от констант выше).
inline float CineVertAlpha(float y, int which, float strength, float height) {
    return CineShadeAlpha(which == 0 ? y : 1.f - y, height, strength);
}
inline float CineVertAlpha(float y, int which, float strength) {   // фолбэк: прежняя экранная доля
    return CineVertAlpha(y, which, strength, strength * (which == 0 ? CineTopBandH : CineBottomBandH));
}
// Вершина оверлея (XYZRHW), общая для рамки-указателя и превью. Цвет ARGB (a в старшем байте), без зависимости от windows.h.
struct CineVtx { float x, y, z, rhw; uint32_t c; };
constexpr uint32_t CineRgb(uint32_t a, uint32_t r, uint32_t g, uint32_t b) { return (a << 24) | (r << 16) | (g << 8) | b; }
inline Vec3 CineFrameCenter(Vec3 target, const EyeFrame& eye, const EyeFov& fov) {
    const float left = std::tan(fov.left), right = std::tan(fov.right);
    const float down = std::tan(fov.down), up = std::tan(fov.up);
    if (!(right > left && up > down)) return {.5f, .5f, 0};
    using eyedetail::Dot;
    const float depth = std::max(.01f, Dot(target, eye.fwd));
    const float x = (Dot(target, eye.right) / depth - left) / (right - left);
    const float y = (up - Dot(target, eye.up) / depth) / (up - down);
    return {std::clamp(x, .22f, .78f), std::clamp(y, .15f, .85f), 0};
}
// 25.11 вечер: «скейл на 20% уменьшить» + «по горизонтали тоже сузить» — явные ОБЕ доли mid-размаха:
// высота .225 = .28125*.8 (-20%), ширина .35 (общий -20% дал бы .4, плюс доп. сужение по горизонтали).
// Пропорция 14:9 больше не обязана быть 16:9 (прежнее правило 25.11 20:19 «рамка = граница 16:9» снято).
constexpr float CineFinderHalfW=.35f, CineFinderHalfH=.225f, CineFinderThick=.0025f, CineFinderRadius=.008f;
constexpr float CineFinderNearM=.455f;
// Размер пары глаз считается по ОБЩИМ midSpanH/midSpanV: пер-глазовые коррекции высоты дали бы два разных
// контура; в каждый глаз проецируется одна и та же плана.
inline void CineFinderHalfLocal(float midSpanH, float midSpanV, float* halfW, float* halfH) {
    *halfW = CineFinderHalfW*midSpanH;
    *halfH = CineFinderHalfH*midSpanV;
}
struct CineFinderPlane { Vec3 center, right, up; float depth; };
// 25.11 вечер (вижн, прогон 21:49): рамка — МАСКА НА ПРЕДЪЯВЛЯЕМОЙ КАРТИНКЕ сцены, а не элемент HUD.
// Базис планы — от НАПРАВЛЕНИЯ КУРСА: fwd = курс; right = «вправо игры» = cross(мировая вертикаль, fwd)
// (тот же знак камеры, что у окна виньетки); up = cross(fwd, right) — питч курса наклоняет плану назад.
// Питч/рысканье КУРСА доворачивают рамку (курс меняет Rotation — маска с ним); движения ГОЛОВЫ её не
// вращают — она объект сцены и в каждый глаз проецируется как есть («как будто камера поднимается, а у
// неё Rotation зафиксирован»). Прежний head-follow базис среднего глаза (25.11 20:19) крутил рамку с
// головой — против вижна («не должна крутиться, когда я головой кручу»). Центр — указатель: проекция
// курса сцены в взгляд, один на пару глаз.
inline CineFinderPlane MakeCineFinderPlane(Vec3 direction, const EyeFrame& mid, float unitsPerMeter, const EyeFov& fov) {
    const float depth = CineFinderNearM * unitsPerMeter;
    const auto center = CineFrameCenter(direction, mid, fov);
    const float left = std::tan(fov.left), right = std::tan(fov.right);
    const float down = std::tan(fov.down), up = std::tan(fov.up);
    const Vec3 view = mid.fwd + mid.right * (left + center.x * (right-left)) +
                      mid.up * (up - center.y * (up-down));
    bool ok = true;
    const Vec3 fwd = vrdetail::Norm(direction, &ok);
    Vec3 basisR{}, basisU{};
    if (ok) {
        basisR = vrdetail::Norm(Cross3(Vec3{0,0,1}, fwd), &ok);   // вырожден только для курса строго вверх/вниз
        if (ok) basisU = Cross3(fwd, basisR);   // right ⊥ fwd, оба единичные: up ортонормирован
    }
    if (!ok) { basisR = mid.right; basisU = mid.up; }   // вырожденный курс (строго вертикальный): база глаза, без NaN
    return {mid.pos + view * depth, basisR, basisU, depth};
}
inline Vec3 ProjectCineFinder(Vec3 point, const EyeFrame& eye, float left, float up, float spanH, float spanV) {
    using eyedetail::Dot;
    const Vec3 view = point - eye.pos;
    const float depth = std::max(.01f, Dot(view, eye.fwd));
    return {(Dot(view, eye.right)/depth-left)/spanH,
            (up-Dot(view, eye.up)/depth)/spanV, 0};
}
// Виньетка как одна сценно-закреплённая апертура на глубине ДАЛЬШЕ рамки (19:14 [01:53]: «прям очень близко
// к глазу»). Окно центрировано на курсе сцены: половина угла по горизонтали = порогу принудительного
// доворота (maxOffDeg), по вертикали = CineVertLimitDeg. Внутренние края полос — проекции краёв окна
// в КОНКРЕТНЫЙ глаз: при повороте/трансляции головы края ведут как объект на этой глубине.
// Точное ограничение по глубине: боковые полосы рисуются только на внешнем поле своего глаза, поэтому
// бинокулярная диспарантность их внутренних краёв несопоставима (нос чист по требованию) — реальная
// глубина боковых полос недоказуема; доказуемы вертикальные полосы (обa глаза, диспарантность 0
// для горизонтальных краёв корректно) и параллакс при трансляции головы: сдвиг края = IPD/глубина.
constexpr float CineVignetteFarM=1.f;   // глубина окна виньетки (метры), дальше рамки (.455 м)
struct CineVignetteEdges { float xLeft=.5f, xRight=.5f, yTop=.5f, yBottom=.5f; };   // нормализованные края в глазе
inline CineVignetteEdges CineVignetteEdgesForEye(Vec3 courseFwd, const EyeFrame& mid, const EyeFrame& eye,
                                                 const EyeFov& fov, float unitsPerMeter,
                                                 float halfYawRad, float halfPitchRad) {
    CineVignetteEdges e;
    const float tl=std::tan(fov.left), tr=std::tan(fov.right), tu=std::tan(fov.up), td=std::tan(fov.down);
    const float spanH=tr-tl, spanV=tu-td;
    bool ok=true;
    const Vec3 rightDir=vrdetail::Norm(Cross3(Vec3{0,0,1},courseFwd),&ok);   // «вправо игры» от курса (знак камеры)
    if (!ok || !(spanH>0) || !(spanV>0)) return e;
    const float depth=CineVignetteFarM*unitsPerMeter;
    const Vec3 apex=mid.pos+courseFwd*depth;
    const float maxTanArg=kPi/2.f-.0001f;   // maxOffDeg может быть 90°: tan ограничиваем ниже полюса (ревью 25.11)
    const float tanH=std::tan(std::min(halfYawRad,maxTanArg)), tanV=std::tan(std::min(halfPitchRad,maxTanArg));
    e.xRight=ProjectCineFinder(apex+rightDir*(depth*tanH),eye,tl,tu,spanH,spanV).x;
    e.xLeft =ProjectCineFinder(apex-rightDir*(depth*tanH),eye,tl,tu,spanH,spanV).x;
    e.yTop  =ProjectCineFinder(apex+Vec3{0,0,depth*tanV},eye,tl,tu,spanH,spanV).y;
    e.yBottom=ProjectCineFinder(apex-Vec3{0,0,depth*tanV},eye,tl,tu,spanH,spanV).y;
    return e;
}
// Рамка-указатель «куда смотреть» (референс 22.11, правки 23.11): прямоугольная, толстые скруглённые уголки
// со свечением И тенью-подложкой, без крестика. Координаты ЛОКАЛЬНЫЕ: центр (0,0), x вправо, y ВВЕРХ, tan-единицы;
// вызывающий код сам проецирует через FOV глаза и контр-вращает по крену головы.
inline int CineFrameTris(float halfW, float halfH, float thick, float radius, uint32_t white, uint32_t glow, uint32_t shadow, CineVtx* out, int maxVerts) {
    constexpr int kArc = 8, kCap = 6;
    const int perCornerTris = 4 + 2 * kArc + 2 * kCap;
    const int need = 4 * perCornerTris * 3 * 3;   // слои: тень + свечение + белое
    if (!out || maxVerts < need) return 0;
    int n = 0;
    const uint32_t ga = (glow >> 24) & 255, gr = (glow >> 16) & 255, gg = (glow >> 8) & 255, gb = glow & 255;
    struct Layer { float dx, dy, tMul, rAdd; bool opaque; uint32_t c; };
    const Layer layers[3] = {
        {thick * 1.0f, -thick * 1.2f, 1.2f, thick * .2f, false, shadow},   // тень вплотную (видео 23.11: «отвалилась от неё»)
        {0, 0, 1.5f, thick * .5f, false, glow},
        {0, 0, 1.f, 0.f, true, white},
    };
    for (const Layer& L : layers) {
        const float T = thick * L.tMul, R = radius + L.rAdd, T2 = T * .5f;
        const uint32_t c = L.c;
        const float armH = (halfW - R) * .8f, armV = (halfH - R) * .8f;   // длинные плечи, прямоугольник
        // Полупрозрачные слои: плечо начинается ЗА внешним кольцом (sqrt(R²-(R-T)²)) — без двойного бленда у уголков (ревью 23.11).
        const float armX0 = L.opaque ? 0.f : std::sqrt(std::max(R * R - (R - T) * (R - T), 0.f));
        for (int ci = 0; ci < 4; ++ci) {
            const float sx = (ci & 1) ? -1.f : 1.f, sy = (ci & 2) ? -1.f : 1.f;
            const float ax = -sx, ay = -sy;
            const float cx = sx * halfW + L.dx, cy = sy * halfH + L.dy;
            const float acx = cx + ax * R, acy = cy + ay * R;
            auto quad = [&](float x0, float y0, float x1, float y1) {
                const float lx = std::min(x0, x1), rx = std::max(x0, x1), ty = std::min(y0, y1), by = std::max(y0, y1);
                out[n++] = {lx, ty, 0, 1, c}; out[n++] = {rx, ty, 0, 1, c}; out[n++] = {rx, by, 0, 1, c};
                out[n++] = {lx, ty, 0, 1, c}; out[n++] = {rx, by, 0, 1, c}; out[n++] = {lx, by, 0, 1, c};
            };
            quad(cx + ax * (R + armX0), cy, cx + ax * (R + armX0 + armH), cy + ay * T);
            quad(cx, cy + ay * R, cx + ax * T, cy + ay * (R + armV));
            const float aA = ax > 0 ? 180.f : 0.f, aB = ay > 0 ? 270.f : 90.f;
            float d = aB - aA;
            while (d > 180.f) d -= 360.f;
            while (d < -180.f) d += 360.f;
            const float Rin = std::max(R - T, T * .4f);   // фикс артефактов: внутренний радиус не уходит в минус (дуги не выворачиваются)
            for (int k = 0; k < kArc; ++k) {
                const float t0 = aA + d * (float)k / kArc, t1 = aA + d * (float)(k + 1) / kArc;
                const float c0 = std::cos(t0 * kPi / 180.f), s0 = std::sin(t0 * kPi / 180.f);
                const float c1 = std::cos(t1 * kPi / 180.f), s1 = std::sin(t1 * kPi / 180.f);
                out[n++] = {acx + Rin * c0, acy + Rin * s0, 0, 1, c};
                out[n++] = {acx + R * c0, acy + R * s0, 0, 1, c};
                out[n++] = {acx + R * c1, acy + R * s1, 0, 1, c};
                out[n++] = {acx + Rin * c0, acy + Rin * s0, 0, 1, c};
                out[n++] = {acx + R * c1, acy + R * s1, 0, 1, c};
                out[n++] = {acx + Rin * c1, acy + Rin * s1, 0, 1, c};
            }
            const float ends[2][3] = {{cx + ax * (R + armH), cy + ay * T2, ax > 0 ? 0.f : 180.f},
                                      {cx + ax * T2, cy + ay * (R + armV), ay > 0 ? 90.f : 270.f}};
            for (int e = 0; e < 2; ++e) {
                const float ex = ends[e][0], ey = ends[e][1], phi = ends[e][2];
                for (int k = 0; k < kCap; ++k) {
                    const float t0 = (phi - 90.f + 180.f * (float)k / kCap) * kPi / 180.f;
                    const float t1 = (phi - 90.f + 180.f * (float)(k + 1) / kCap) * kPi / 180.f;
                    out[n++] = {ex, ey, 0, 1, c};
                    out[n++] = {ex + T2 * std::cos(t0), ey + T2 * std::sin(t0), 0, 1, c};
                    out[n++] = {ex + T2 * std::cos(t1), ey + T2 * std::sin(t1), 0, 1, c};
                }
            }
        }
    }
    return n;
}
class CutsceneView {
public:
    void Update(bool on, uint64_t epoch, const SceneCam& cam, const Pose& head, const VrRef& ref, float dt, const CineViewSettings& settings) {
        // 23.11 лог: детектор/камерная матрица мерцают (ВХОД/ВЫХОД каждые 0.4-7 с) и каждое мигание сбрасывало якорь — рамка «летает рандомно».
        // Короткие пропадания (до 1.2 с) держат состояние; длинные пропадания, смена карты/режима — честный сброс.
        if(settings.mode==0) { Reset(); return; }
        if(!on) {
            if(active_ && dropoutLeft_>0.f) {
                dropoutLeft_-=std::max(dt,0.f);
                wallV_*=std::exp(-dt/.08f);
                if (ValidPose(head)) { UpdateDeviation(cam,head); UpdateShade(head); }   // мир заморожен, голова живая
                return;
            }
            Reset(); return;
        }
        dropoutLeft_=1.2f;
        const AnchorFrame af{{cam.right.x,cam.right.y,cam.right.z},{cam.up.x,cam.up.y,cam.up.z},{cam.fwd.x,cam.fwd.y,cam.fwd.z}};
        if(!on || settings.mode<1 || settings.mode>3 || !AnchorValid(af) || !ValidPose(head) ||
           !Finite(ref.pos) || !std::isfinite(ref.yaw) || !Finite(cam.pos)) { Reset();return; }
        const bool reset=!active_ || epoch!=epoch_ || settings.mode!=s_.mode ||
            eyedetail::Len(ref.pos-lastRef_.pos)>.01f || std::fabs(CineWrap(ref.yaw-lastRef_.yaw))>.001f ||
            eyedetail::Len(cam.pos-lastPos_)>15000.f;
        anchor_.update(true,reset,af);
        if(reset) {
            yaw_=std::atan2(anchor_.frame().fwd.y,anchor_.frame().fwd.x);
            origin_.pos=head.p; origin_.yaw=HeadYawXr(head.q);
            originPitch_=HeadPitch(head); shadeLeft_=0; shadeRight_=0; active_=true;
        }
        epoch_=epoch; lastRef_=ref; lastPos_=cam.pos; s_=settings;
        if(!std::isfinite(dt) || dt<=0)return;
        dt=std::min(dt,.1f);
        if(s_.mode!=1 && s_.mode!=2) { shadeLeft_=0;shadeRight_=0;shadeDown_=0;shadeUp_=0;lastGap_=0;lastScreenGap_=0;lastPitch_=0;return; }
        UpdateDeviation(cam,head);
        const float gap=lastGap_;
        const float band=s_.freeDeg*kPi/180.f;
        const float excess=std::max(0.f,std::fabs(gap)-band);
        // 21.11 фидбек: взгляд надолго в стороне — мир плавно возвращает сцену в поле зрения (в «Свободном» тоже).
        // Короткий осмотр мир не трогает; включение только после удержания recenterS секунд.
        if(excess>0.f) outside_+=dt; else if(!drifting_) outside_=0.f;
        if(!drifting_ && s_.recenterS>0.f && outside_>=s_.recenterS) drifting_=true;
        if(drifting_ && std::fabs(gap)<2.f*kPi/180.f) drifting_=false;   // начав, доводит до камеры сцены, а не до края допуска
        // Жёсткий предел (21.11 «пусть нельзя будет»): дальше maxOffDeg мир доворачивает; скорость набегает плавно (фидбек 22.11: «не супер плавная»).
        const float lim=s_.maxOffDeg*kPi/180.f, over=std::fabs(gap)-lim;
        const float desiredWall=over>0.f?std::min(over*6.f,300.f*kPi/180.f):0.f;
        wallV_+=(desiredWall-wallV_)*(1.f-std::exp(-dt/(desiredWall>wallV_?.15f:.08f)));
        float delta=over>0.f?wallV_*dt:0.f;
        if(drifting_)
            delta+=std::min(std::fabs(gap)*(1.f-std::exp(-dt/s_.followTau)),s_.maxSpeed*kPi/180.f*dt);
        yaw_=CineWrap(yaw_+std::copysign(delta,gap));
        UpdateShade(head);
    }
    bool active() const { return active_; }
    float yaw() const { return yaw_; }
    float gap() const { return active_ ? lastGap_ : 0; }        // yaw сцены минус yaw глаза + поворот головы (рад): для виньетки (голова важна)
    float screenGap() const { return active_ ? lastScreenGap_ : 0; } // цель относительно ЭКРАНА без поворота головы: для рамки
    float pitchOff() const { return active_ ? lastPitch_ : 0; } // pitch сцены минус pitch головы (рад, + сцена выше)
    float shade() const { return shadeLeft()>shadeRight() ? shadeLeft() : shadeRight(); }   // максимальная из сторон (для логов/совместимости)
    float shadeLeft() const { return active_&&(s_.mode==1||s_.mode==2)&&s_.vignette ? shadeLeft_ : 0; }
    float shadeRight() const { return active_&&(s_.mode==1||s_.mode==2)&&s_.vignette ? shadeRight_ : 0; }
    float shadeDown() const { return active_&&(s_.mode==1||s_.mode==2)&&s_.vignette ? shadeDown_ : 0; }
    float shadeUp() const { return active_&&(s_.mode==1||s_.mode==2)&&s_.vignette ? shadeUp_ : 0; }
    bool Eye(const SceneCam& cam, const Pose& head, const Pose& eye, float scale, EyeFrame* out) const {
        if(!active_ || !out || !ValidPose(head) || !ValidPose(eye) || !Finite(cam.pos) || !std::isfinite(scale) || scale<=0)return false;
        if(s_.mode==3) {
            const Vec3 d=Rotate(Conj(head.q),eye.p-head.p);
            *out={cam.right,cam.up,cam.fwd,cam.pos+(cam.right*d.x+cam.up*d.y+cam.fwd*(-d.z))*scale};return true;
        }
        // Сдвиг один на пару глаз: граница не сжимает IPD. Не менять общую ref хоста.
        Pose p=eye; const Vec3 offset=head.p-origin_.pos;
        const float radius=s_.mode==2?s_.freeRadius:s_.radius;
        const auto zone=ZoneStep({offset.x,offset.z},radius,{},1.f,-1.f);
        p.p.x-=zone.shift.x; p.p.z-=zone.shift.z;
        if(s_.mode==1)p.p.y-=offset.y-std::clamp(offset.y,-radius,radius);
        SceneCam base=cam;const float c=std::cos(yaw_),sn=std::sin(yaw_);
        base.fwd={c,sn,0};base.right={-sn,c,0};base.up={0,0,1};
        return EyeFrameInGame(base,p,origin_,scale,out);
    }
    void ForceExit() { Reset(); }   // игра явно вернула управление: выйти сразу, без затухания dropout
private:
    void UpdateDeviation(const SceneCam& cam, const Pose& head) {
        // Текущее отклонение взгляда от курса сцены: камера/курс в знаке UE, вклад головы — настоящий знак XR.
        // Вырожденная камера (нулевой/невалидный fwd — бывает при мерцании детектора): держим последнее
        // корректное отклонение, без NaN (ревью 25.11).
        if (!Finite(cam.fwd) || eyedetail::Len(cam.fwd)<1e-4f) return;
        const float horizontal=std::hypot(cam.fwd.x,cam.fwd.y);
        const float target=horizontal>.1f ? std::atan2(cam.fwd.y,cam.fwd.x) : yaw_;
        // XR-влево +, UE-вправо +. Голова на цели снимает необходимость вращать мир.
        lastGap_=CineWrap(target-yaw_+CineWrap(HeadYawXr(head.q)-origin_.yaw));
        lastScreenGap_=CineWrap(target-yaw_);   // рамка стоит на цели ОТНОСИТЕЛЬНО ЭКРАНА (экран в cine-режимах не вращается с головой), без вклада головы (ревью 23.11)
        // Вертикаль (21.11 «смотрю ниже — видно кривой меш»): разница pitch курса сцены и головы; голову не наклоняет.
        const float ap=std::asin(std::clamp(cam.fwd.z/eyedetail::Len(cam.fwd),-1.f,1.f));
        lastPitch_=ap-HeadPitch(head);
    }
    void UpdateShade(const Pose& head) {
        // 25.11 19:14 [02:27][02:43][03:06]: заполнение — текущее угловое отклонение взгляда от центра рамки
        // (курса сцены), а не накопленный поворот головы от входа. Ровно на рамке 0 даже после поворота сцены,
        // линейно до порога принудительного доворота (maxOffDeg), на пороге 1.0 — дальше мира доворачивает.
        // Знаки: gap/pitchOff в знаке курса камеры (UE), вклад головы внутри gap — настоящий знак XR
        // (XR-влево +  -> взгляд UE-влево  -> курс справа от взгляда  -> растёт ЛЕВАЯ полоса).
        const float lim=s_.maxOffDeg*kPi/180.f;
        shadeLeft_=std::clamp(lastGap_/lim,0.f,1.f);
        shadeRight_=std::clamp(-lastGap_/lim,0.f,1.f);
        // pitchOff: + сцена выше взгляда  -> взгляд отклонён вниз  -> нижняя полоса.
        const float vlim=CineVertLimitDeg*kPi/180.f;
        shadeUp_=std::clamp(-lastPitch_/vlim,0.f,1.f);
        shadeDown_=std::clamp(lastPitch_/vlim,0.f,1.f);
    }
    static float HeadPitch(const Pose& head) {
        return std::asin(std::clamp(Rotate(head.q,{0,0,-1}).y,-1.f,1.f));
    }
    static bool Finite(Vec3 v) { return std::isfinite(v.x)&&std::isfinite(v.y)&&std::isfinite(v.z); }
    static bool ValidPose(const Pose& p) {
        const auto q=p.q;const float n=q.x*q.x+q.y*q.y+q.z*q.z+q.w*q.w;
        return Finite(p.p)&&std::isfinite(n)&&n>.98f&&n<1.02f;
    }
    void Reset() { active_=false;outside_=0;shadeDown_=0;shadeUp_=0;shadeLeft_=0;shadeRight_=0;wallV_=0;lastGap_=0;lastScreenGap_=0;lastPitch_=0;dropoutLeft_=0;drifting_=false;anchor_.reset(); }
    CineViewSettings s_; ScriptedAnchor anchor_; bool active_=false;uint64_t epoch_=0;
    float yaw_=0,outside_=0,shadeDown_=0,shadeUp_=0,shadeLeft_=0,shadeRight_=0,wallV_=0,lastGap_=0,lastScreenGap_=0,lastPitch_=0,dropoutLeft_=0,originPitch_=0;bool drifting_=false;VrRef origin_,lastRef_;Vec3 lastPos_;
};
}
