#pragma once
// Публикация кадра игры хосту: shared render target'ы D3D9Ex (2 слота x 2 глаза) + метаданные в Local\mevr_frame_v5.
// Вызывается из прокси перед настоящим Present. Если хост не публикует позы — ничего не делает (игра идёт как обычно).
#include <d3d9.h>
#include <windows.h>
#include <cstdarg>
#include <cstdint>
#include "../core/view_roll.hpp"
#include <cstdio>
#include "../core/shm_protocol.hpp"
#include "stereo.hpp"
#include "haptic_out.hpp"
#include "damage_flash.hpp"
#include "sniper_laser.hpp"

namespace mevr_game {
using mevr::FrameMeta;
using mevr::ReadStatus;
using mevr::SeqBlock;
using mevr::ViewsPayload;

// log(level 0=info 1=warn 2=error, text) задаёт прокси.
using LogFn = void (*)(int, const char*);

template <class T>
inline SeqBlock<T>* MapBlock(const char* name) {
    HANDLE h = CreateFileMappingA(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0, (DWORD)sizeof(SeqBlock<T>), name);
    return h ? (SeqBlock<T>*)MapViewOfFile(h, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(SeqBlock<T>)) : nullptr;
}

struct FrameOut {
    // Оригиналы методов: оверлей не должен попадать обратно в stereo draw hooks
    // и менять программный кэш RT/шейдеров игры (state block его не восстанавливает).
    HRESULT (WINAPI* cineSetRT)(IDirect3DDevice9*,DWORD,IDirect3DSurface9*)=nullptr;
    HRESULT (WINAPI* cineSetVS)(IDirect3DDevice9*,IDirect3DVertexShader9*)=nullptr;
    HRESULT (WINAPI* cineSetPS)(IDirect3DDevice9*,IDirect3DPixelShader9*)=nullptr;
    HRESULT (WINAPI* cineDraw)(IDirect3DDevice9*,D3DPRIMITIVETYPE,UINT,const void*,UINT)=nullptr;
    // Alpha-градиент, а не ColorFill-рамка. Изолирован от игрового RT/depth/MRT/viewport/shaders.
    bool DrawCineSides(IDirect3DDevice9* d, IDirect3DSurface9* target, UINT w, UINT h, float strengthL, float strengthR, float strengthUp, float strengthDown, int eye, const Stereo* st) {
        // 22.11 фикс: рамка должна рисоваться и при нулевой виньетке — раньше весь оверлей выходил раньше времени.
        const bool frameWanted=st&&st->cineView.active()&&st->cineSettings.frame;
        if(strengthL<.005f&&strengthR<.005f&&strengthUp<.005f&&strengthDown<.005f&&!frameWanted)return true;
        if(!cineSetRT||!cineSetVS||!cineSetPS||!cineDraw)return false;
        { static bool logged=false; if(!logged) { logged=true;   // одноразовая сверка аспекта RT и FOV (консультант 23.11): анизотропия → правка в хосте
            const auto& f0=st->cur[eye].fov;
            Say(0,"[cine-view] RT=%ux%u spanH=%.3f spanV=%.3f spanV_old=%.3f аспект RT=%.3f аспект FOV=%.3f",w,h,
                (double)(std::tan(f0.right)-std::tan(f0.left)),(double)(std::tan(f0.up)-std::tan(f0.down)),(double)(std::tan(f0.up)+std::tan(f0.down)),
                (double)((float)w/(float)h),(double)((std::tan(f0.right)-std::tan(f0.left))/(std::tan(f0.up)+std::tan(f0.down)))); } }
        IDirect3DStateBlock9* sb=nullptr;
        if(FAILED(d->CreateStateBlock(D3DSBT_ALL,&sb))||!sb)return false;
        if(FAILED(sb->Capture())) { sb->Release();return false; }
        IDirect3DSurface9* rt[4]={}, *depth=nullptr;
        D3DCAPS9 caps{};d->GetDeviceCaps(&caps);
        const UINT count=std::max(1u,std::min(4u,(UINT)caps.NumSimultaneousRTs));
        for(UINT i=0;i<count;++i)d->GetRenderTarget(i,&rt[i]);
        d->GetDepthStencilSurface(&depth);
        if(FAILED(d->BeginScene())) { for(auto* p:rt)if(p)p->Release();if(depth)depth->Release();sb->Release();return false; }
        d->SetDepthStencilSurface(nullptr);
        for(UINT i=1;i<count;++i)cineSetRT(d,i,nullptr);
        bool ok=SUCCEEDED(cineSetRT(d,0,target));
        D3DVIEWPORT9 vp{0,0,w,h,0,1};d->SetViewport(&vp);
        cineSetVS(d,nullptr);cineSetPS(d,nullptr);d->SetTexture(0,nullptr);
        d->SetFVF(D3DFVF_XYZRHW|D3DFVF_DIFFUSE);
        d->SetTextureStageState(0,D3DTSS_COLOROP,D3DTOP_SELECTARG1);d->SetTextureStageState(0,D3DTSS_COLORARG1,D3DTA_DIFFUSE);
        d->SetTextureStageState(0,D3DTSS_ALPHAOP,D3DTOP_SELECTARG1);d->SetTextureStageState(0,D3DTSS_ALPHAARG1,D3DTA_DIFFUSE);
        d->SetTextureStageState(1,D3DTSS_COLOROP,D3DTOP_DISABLE);
        d->SetRenderState(D3DRS_ZENABLE,FALSE);d->SetRenderState(D3DRS_ZWRITEENABLE,FALSE);
        d->SetRenderState(D3DRS_STENCILENABLE,FALSE);d->SetRenderState(D3DRS_SCISSORTESTENABLE,FALSE);
        d->SetRenderState(D3DRS_ALPHATESTENABLE,FALSE);d->SetRenderState(D3DRS_FOGENABLE,FALSE);
        d->SetRenderState(D3DRS_CULLMODE,D3DCULL_NONE);d->SetRenderState(D3DRS_FILLMODE,D3DFILL_SOLID);
        d->SetRenderState(D3DRS_SRGBWRITEENABLE,FALSE);d->SetRenderState(D3DRS_COLORWRITEENABLE,7);
        d->SetRenderState(D3DRS_ALPHABLENDENABLE,TRUE);d->SetRenderState(D3DRS_BLENDOP,D3DBLENDOP_ADD);
        d->SetRenderState(D3DRS_SRCBLEND,D3DBLEND_SRCALPHA);d->SetRenderState(D3DRS_DESTBLEND,D3DBLEND_INVSRCALPHA);
        static mevr::CineVtx vertices[2048];   // один поток Present; общий буфер виньетки и рамки
        int n=0;
        // 25.11 19:14 [01:53]: виньетка воспринималась слишком близко. Внутренние края полос — проекции
        // сценно-закреплённого окна виньетки (глубина CineVignetteFarM, дальше рамки) в ЭТОТ глаз;
        // при недоступных кадрах — фолбэк на прежние экранные доли.
        mevr::CineVignetteEdges vedges; bool vstereo=false;
        {
            mevr::EyeFrame midEye, eyeFrame;
            mevr::Pose midPose=st->head;
            midPose.p=(st->cur[0].pose.p+st->cur[1].pose.p)*.5f;
            if(st->cineView.Eye(st->cam,st->head,midPose,st->uu_per_m,&midEye) &&
               st->cineView.Eye(st->cam,st->head,st->cur[eye].pose,st->uu_per_m,&eyeFrame)) {
                vedges=mevr::CineVignetteEdgesForEye(st->cam.fwd,midEye,eyeFrame,st->cur[eye].fov,st->uu_per_m,
                    st->cineSettings.maxOffDeg*mevr::kPi/180.f,mevr::CineVertLimitDeg*mevr::kPi/180.f);
                vstereo=true;
            }
        }
        // Горизонтальные полосы только на внешнем краю соответствующего глаза.
        auto sideBand=[&](int edge,float s,float wStereo){
            if(s<.005f)return;
            const float Wb=wStereo>0.f?wStereo:mevr::CineSideBandW*s;
            for(int i=0;i<16;++i) {
                float x0,x1;
                mevr::CineBandX(edge,i,16,Wb,&x0,&x1);
                auto v=[&](float x,float y){
                    return mevr::CineVtx{x*(float)w-.5f,y*(float)h-.5f,0,1,D3DCOLOR_ARGB((DWORD)(mevr::CineSideAlpha(x,edge,s,Wb)*255.f),0,0,0)};};
                const mevr::CineVtx a=v(x0,0),b=v(x1,0),c=v(x1,1),e=v(x0,1);
                vertices[n++]=a;vertices[n++]=b;vertices[n++]=c;vertices[n++]=a;vertices[n++]=c;vertices[n++]=e;
            }
        };
        sideBand(eye,mevr::CineShadeStrengthForEye(eye,strengthL,strengthR),
                 vstereo?(eye==0?vedges.xLeft:1.f-vedges.xRight):0.f);
        for(int which=0;which<2;++which) {   // вертикаль: верх/низ при взгляде не туда (кривой меш у ног)
            const float vs=which==0?strengthUp:strengthDown;
            if(vs<.005f)continue;
            float bh=vs*(which==0?mevr::CineTopBandH:mevr::CineBottomBandH);
            if(vstereo)bh=which==0?vedges.yTop:1.f-vedges.yBottom;   // край окна в этом глазе
            for(int i=0;i<16;++i) {
                const float j=(float)i/16.f;
                float y0,y1;
                if(which==0) { y0=bh*j; y1=y0+bh/16.f; }   // полоса от верхнего края вниз
                else { y1=1.f-bh*j; y0=y1-bh/16.f; }        // от нижнего края вверх
                auto v=[&](float x,float y){return mevr::CineVtx{x*(float)w-.5f,y*(float)h-.5f,0,1,D3DCOLOR_ARGB((DWORD)(mevr::CineVertAlpha(y,which,vs,bh)*255.f),0,0,0)};};
                const mevr::CineVtx a=v(0,y0),b=v(1,y0),c=v(1,y1),e=v(0,y1);
                vertices[n++]=a;vertices[n++]=b;vertices[n++]=c;vertices[n++]=a;vertices[n++]=c;vertices[n++]=e;
            }
        }
        if(frameWanted) {
            const auto& fv=st->cur[eye].fov;
            const float tl=std::tan(fv.left),tr2=std::tan(fv.right),tu=std::tan(fv.up),td=std::tan(fv.down);
            const float spanH=tr2-tl,spanV=tu-td;
            const auto& leftFov=st->cur[0].fov;
            const auto& rightFov=st->cur[1].fov;
            const mevr::EyeFov midFov{(leftFov.left+rightFov.left)*.5f,(leftFov.right+rightFov.right)*.5f,
                                      (leftFov.up+rightFov.up)*.5f,(leftFov.down+rightFov.down)*.5f};
            const float frameSpanH=std::tan(midFov.right)-std::tan(midFov.left);
            const float frameSpanV=std::tan(midFov.up)-std::tan(midFov.down);
            const float offX=std::tan(-st->cineView.screenGap()), offY=std::tan(st->cineView.pitchOff());
            const mevr::Vec3 center = spanH > 0 && spanV > 0
                ? mevr::Vec3{(offX-tl)/spanH,(tu-offY)/spanV,0} : mevr::Vec3{.5f,.5f,0};
            mevr::EyeFrame renderedEye, mid;
            mevr::Pose midPose=st->head;
            midPose.p=(st->cur[0].pose.p+st->cur[1].pose.p)*.5f;
            const bool stereoFrame=st->cineSettings.frameHead && spanH>0 && spanV>0 &&
                st->cineView.Eye(st->cam,st->head,st->cur[eye].pose,st->uu_per_m,&renderedEye) &&
                st->cineView.Eye(st->cam,st->head,midPose,st->uu_per_m,&mid);
            const float shapeH=stereoFrame?frameSpanH:spanH, shapeV=stereoFrame?frameSpanV:spanV;
            // Общие mid-спаны для пары (один контур): явные доли рамки .35/.225 (25.11 вечер,
            // «скейл на 20% + сужение по горизонтали»; правило 16:9 снято).
            float locW=0.f, locH=0.f;
            if(shapeH>0&&shapeV>0&&spanH>0&&spanV>0)
                mevr::CineFinderHalfLocal(shapeH,shapeV,&locW,&locH);
            const mevr::CineFinderPlane plane=stereoFrame
                ? mevr::MakeCineFinderPlane(st->cam.fwd,mid,st->uu_per_m,midFov) : mevr::CineFinderPlane{};
            const int fn=locH>0 ? mevr::CineFrameTris(locW,locH,mevr::CineFinderThick*shapeV,mevr::CineFinderRadius*shapeV,
                mevr::CineRgb(255,255,255,255),mevr::CineRgb(90,255,255,255),mevr::CineRgb(110,0,0,0),&vertices[n],2048-n) : 0;
            for(int i=n;i<n+fn;++i) {
                auto& v=vertices[i];
                mevr::Vec3 uv;
                if(stereoFrame) {
                    const auto point=plane.center+(plane.right*v.x+plane.up*v.y)*plane.depth;
                    uv=mevr::ProjectCineFinder(point,renderedEye,tl,tu,spanH,spanV);
                } else uv={center.x+v.x/spanH,center.y+v.y/spanV,0};
                v.x=uv.x*w-.5f;
                v.y=uv.y*h-.5f;
            }
            n+=fn;
        }
        if(ok&&n)ok=SUCCEEDED(cineDraw(d,D3DPT_TRIANGLELIST,n/3,vertices,sizeof(mevr::CineVtx)));
        d->EndScene();
        for(UINT i=0;i<count;++i) { cineSetRT(d,i,rt[i]);if(rt[i])rt[i]->Release(); }
        d->SetDepthStencilSurface(depth);if(depth)depth->Release();
        if (ok && eye == 0 && std::max({strengthL,strengthR,strengthUp,strengthDown}) >= .05f) {
            static uint64_t lastShadeLog = 0;
            const uint64_t now = GetTickCount64();
            if (now - lastShadeLog >= 1000) {
                lastShadeLog = now;
                Say(0,"[cine-shade] L=%.2f R=%.2f U=%.2f D=%.2f",strengthL,strengthR,strengthUp,strengthDown);
            }
        }
        sb->Apply();sb->Release();return ok;
    }
    // Лазер снайперки (docs/specs/ME_SNIPER_LASER_SCOPE_2026_11_29.md п.1): тонкий луч от дула + точка
    // попадания поверх готового кадра глаза (shared RT), отдельно для каждого глаза — стерео-корректно.
    // Оригинальные вызовы cine* (как в DrawCineSides): не заходить обратно в stereo-хуки и не портить
    // кэш RT/шейдеров игры. Математика проекции/полосы/точки — core/sniper_laser.hpp (покрыта тестами).
    // Вне стерео-кадра луча нет: кадр глаза не публиковался (меню/катсцена гасятся гейтом вызывающего).
    bool DrawSniperLaserEye(IDirect3DDevice9* d, IDirect3DSurface9* target, UINT w, UINT h, int eye, const Stereo* st) {
        if (!cineSetRT || !cineSetVS || !cineSetPS || !cineDraw || !st || !st->curValid || !st->eyeFOk) return false;
        mevr::SniperLaserView fr;
        const bool haveLaser = g_sniperLaser.Read(fr);
        const bool haveLens = st->lensActive && st->lensTex && st->lensAlpha[eye] > 0.004f;
        NavArrowView nav;   // 07.12 стрелка «куда бежать» на B (game/nav_arrow.hpp): рисуется в этом же проходе
        const bool haveNav = g_navArrow.Read(nav, GetTickCount64());
        if (!haveLaser && !haveLens && !haveNav) return true;   // выключено/не успел — не ошибка
        IDirect3DStateBlock9* sb=nullptr;
        if(FAILED(d->CreateStateBlock(D3DSBT_ALL,&sb))||!sb)return false;
        if(FAILED(sb->Capture())) { sb->Release();return false; }
        IDirect3DSurface9* rt[4]={}, *depth=nullptr;
        D3DCAPS9 caps{};d->GetDeviceCaps(&caps);
        const UINT count=std::max(1u,std::min(4u,(UINT)caps.NumSimultaneousRTs));
        for(UINT i=0;i<count;++i)d->GetRenderTarget(i,&rt[i]);
        d->GetDepthStencilSurface(&depth);
        bool ok=SUCCEEDED(d->BeginScene());
        if(ok){
            d->SetDepthStencilSurface(nullptr);
            for(UINT i=1;i<count;++i)cineSetRT(d,i,nullptr);
            ok=SUCCEEDED(cineSetRT(d,0,target));
        }
        if(ok){
            D3DVIEWPORT9 vp{0,0,w,h,0,1};d->SetViewport(&vp);
            cineSetVS(d,nullptr);cineSetPS(d,nullptr);d->SetTexture(0,nullptr);
            d->SetFVF(D3DFVF_XYZRHW|D3DFVF_DIFFUSE);
            d->SetTextureStageState(0,D3DTSS_COLOROP,D3DTOP_SELECTARG1);d->SetTextureStageState(0,D3DTSS_COLORARG1,D3DTA_DIFFUSE);
            d->SetTextureStageState(0,D3DTSS_ALPHAOP,D3DTOP_SELECTARG1);d->SetTextureStageState(0,D3DTSS_ALPHAARG1,D3DTA_DIFFUSE);
            d->SetTextureStageState(1,D3DTSS_COLOROP,D3DTOP_DISABLE);d->SetTextureStageState(1,D3DTSS_ALPHAOP,D3DTOP_DISABLE);
            d->SetRenderState(D3DRS_ZENABLE,FALSE);d->SetRenderState(D3DRS_ZWRITEENABLE,FALSE);
            d->SetRenderState(D3DRS_STENCILENABLE,FALSE);d->SetRenderState(D3DRS_SCISSORTESTENABLE,FALSE);
            d->SetRenderState(D3DRS_ALPHATESTENABLE,FALSE);d->SetRenderState(D3DRS_FOGENABLE,FALSE);
            d->SetRenderState(D3DRS_CULLMODE,D3DCULL_NONE);d->SetRenderState(D3DRS_FILLMODE,D3DFILL_SOLID);
            d->SetRenderState(D3DRS_SRGBWRITEENABLE,FALSE);d->SetRenderState(D3DRS_COLORWRITEENABLE,7);
            d->SetRenderState(D3DRS_ALPHABLENDENABLE,TRUE);d->SetRenderState(D3DRS_BLENDOP,D3DBLENDOP_ADD);
            d->SetRenderState(D3DRS_SEPARATEALPHABLENDENABLE,FALSE);
            d->SetRenderState(D3DRS_SRCBLEND,D3DBLEND_SRCALPHA);d->SetRenderState(D3DRS_DESTBLEND,D3DBLEND_INVSRCALPHA);
            // Мир игры (UE-см) -> система глаза по кадру глаза этого PrepareEyes (то же, из чего строится матрица глаза): метры, -z вперёд.
            const float upm = st->uu_per_m > 0.01f ? st->uu_per_m : 100.f;
            const mevr::EyeFrame& ef = st->eyeF[eye];
            auto toEye = [&](const mevr::Vec3& p) {
                const mevr::Vec3 r = (p - ef.pos) * (1.f / upm);
                return mevr::Vec3{r.x*ef.right.x+r.y*ef.right.y+r.z*ef.right.z, r.x*ef.up.x+r.y*ef.up.y+r.z*ef.up.z, -(r.x*ef.fwd.x+r.y*ef.fwd.y+r.z*ef.fwd.z)};
            };
            const float tl=std::tan(st->cur[eye].fov.left),tr=std::tan(st->cur[eye].fov.right),tu=std::tan(st->cur[eye].fov.up),td=std::tan(st->cur[eye].fov.down);
            if (haveLens) {   // линза: диск-апертура у окуляра с текстурой кадра линзы, прозрачность = плавное проявление по расстоянию глаза
                struct TV { float x,y,z,rhw; DWORD c; float u,v; };
                TV fan[26]; bool okLens = true;
                const float R = 2.2f;   // радиус апертуры, см (UE)
                const mevr::Vec3 cE = toEye(st->lensCenter);
                if (!(cE.z < -0.03f)) okLens = false;
                const DWORD col = D3DCOLOR_ARGB((DWORD)(255.f*std::min(1.f, st->lensAlpha[eye])),255,255,255);
                const mevr::QuadVert cv = mevr::ProjectEyePoint(cE,tl,tr,tu,td,0,0,(float)w,(float)h);
                fan[0] = {cv.x,cv.y,0.f,cv.rhw,col,0.5f,0.5f};
                for (int i=0;i<=24 && okLens;++i) {
                    const float an = 6.2831853f*float(i)/24.f, cs=std::cos(an), sn=std::sin(an);
                    const mevr::Vec3 pe = toEye(st->lensCenter + st->lensRight*(cs*R) + st->lensUp*(sn*R));
                    if (!(pe.z < -0.03f)) { okLens = false; break; }
                    const mevr::QuadVert q = mevr::ProjectEyePoint(pe,tl,tr,tu,td,0,0,(float)w,(float)h);
                    fan[1+i] = {q.x,q.y,0.f,q.rhw,col,0.5f+0.5f*cs,0.5f-0.5f*sn};
                }
                if (okLens) {
                    d->SetFVF(D3DFVF_XYZRHW|D3DFVF_DIFFUSE|D3DFVF_TEX1);
                    d->SetTexture(0,st->lensTex);
                    d->SetTextureStageState(0,D3DTSS_COLOROP,D3DTOP_MODULATE);d->SetTextureStageState(0,D3DTSS_COLORARG1,D3DTA_TEXTURE);d->SetTextureStageState(0,D3DTSS_COLORARG2,D3DTA_DIFFUSE);
                    d->SetTextureStageState(0,D3DTSS_ALPHAOP,D3DTOP_SELECTARG1);d->SetTextureStageState(0,D3DTSS_ALPHAARG1,D3DTA_DIFFUSE);
                    d->SetSamplerState(0,D3DSAMP_MINFILTER,D3DTEXF_LINEAR);d->SetSamplerState(0,D3DSAMP_MAGFILTER,D3DTEXF_LINEAR);
                    d->SetSamplerState(0,D3DSAMP_ADDRESSU,D3DTADDRESS_CLAMP);d->SetSamplerState(0,D3DSAMP_ADDRESSV,D3DTADDRESS_CLAMP);
                    cineDraw(d,D3DPT_TRIANGLEFAN,24,fan,sizeof(TV));
                    d->SetTexture(0,nullptr);
                    d->SetFVF(D3DFVF_XYZRHW|D3DFVF_DIFFUSE);
                    d->SetTextureStageState(0,D3DTSS_COLOROP,D3DTOP_SELECTARG1);d->SetTextureStageState(0,D3DTSS_COLORARG1,D3DTA_DIFFUSE);
                }
            }
            const mevr::Vec3 a = mevr::Vec3{fr.startUe[0],fr.startUe[1],fr.startUe[2]}, b = mevr::Vec3{fr.endUe[0],fr.endUe[1],fr.endUe[2]};
            mevr::Vec3 ra = toEye(a), rb = toEye(b);
            const float nz = -0.06f;
            const float dxm=(b.x-a.x)/upm,dym=(b.y-a.y)/upm,dzm=(b.z-a.z)/upm;
            if (haveLaser && mevr::ClipSegNearZ(ra, rb, nz)) {
                const float hw=(float)w, hh=(float)h;
                const mevr::QuadVert va = mevr::ProjectEyePoint(ra,tl,tr,tu,td,0,0,hw,hh);
                const mevr::QuadVert vb = mevr::ProjectEyePoint(rb,tl,tr,tu,td,0,0,hw,hh);
                // Затухание по длине луча (м): точка/луч на большой дистанции чуть тускнеют (подстройка — в шлеме).
                const float fade = mevr::LaserFade(std::sqrt(dxm*dxm+dym*dym+dzm*dzm),30.f,500.f,0.45f);
                const float halfW = std::max(0.7f, hh/1800.f);   // 29.11: «почти не видно точку, светить лазером»: луч ~1 px
                mevr::LaserVert sv[4];
                mevr::LaserVert dv[18];
                int nFan = 0;
                if (fr.hit) {   // точка только при попадании (как TdKillZoneVolume: у промаха Hit скрыт)
                    const float coreR = std::max(1.3f, hh/700.f);   // 29.11: точка была огромной — теперь ~1.5 px, без гало
                    nFan = mevr::LaserDotFan(vb.x, vb.y, vb.rhw, coreR, D3DCOLOR_ARGB((DWORD)(220*fade),255,40,40), dv);
                }
                if (mevr::LaserStrip(va, vb, halfW, D3DCOLOR_ARGB((DWORD)(150*fade),255,60,60), D3DCOLOR_ARGB((DWORD)(230*fade),255,40,40), sv))
                    cineDraw(d,D3DPT_TRIANGLESTRIP,2,sv,sizeof(mevr::LaserVert));
                if (nFan) cineDraw(d,D3DPT_TRIANGLEFAN,16,dv,sizeof(mevr::LaserVert));
            }
            if (haveNav) {   // стрелка «куда бежать»: одна геометрия в мире от середины глаз для обоих глаз (стерео-корректно), математика — core/nav_arrow.hpp
                const mevr::EyeFrame& e0 = st->eyeF[0]; const mevr::EyeFrame& e1 = st->eyeF[1];
                const mevr::Vec3 mid = (e0.pos + e1.pos) * 0.5f, fwd = e0.fwd + e1.fwd;
                float tmin = 10.f;   // наименьшая половина горизонтального FOV (tan) обоих глаз — край поля зрения для цели за спиной
                for (int k = 0; k < 2; ++k) tmin = std::min({tmin, std::fabs(std::tan(st->cur[k].fov.left)), std::fabs(std::tan(st->cur[k].fov.right))});
                const mevr::NavArrowShape sh = mevr::NavArrowBuild(mid, fwd, mevr::Vec3{nav.target[0], nav.target[1], nav.target[2]}, upm, mevr::NavEdgeYaw(tmin));
                { static ULONGLONG tb = 0; const ULONGLONG nw = GetTickCount64(); if (eye == 0 && !sh.ok && nw - tb > 1000) { tb = nw; Say(0,"[nav-draw] форма не построена (цель над/под головой?)"); } }
                if (sh.ok) {
                    mevr::LaserVert av[mevr::NavArrowShape::kVertexCount]; int na = 0;
                    for (int t = 0; t < sh.triangleCount; ++t) {
                        mevr::LaserVert tv[3]; bool okT = true;
                        for (int k = 0; k < 3 && okT; ++k) {
                            const int vi = 3 * t + k;
                            const mevr::Vec3 r = toEye(sh.v[vi]);
                            if (!(r.z < -0.05f)) { okT = false; break; }   // за ближней плоскостью — треугольник пропускаем
                            const mevr::QuadVert q = mevr::ProjectEyePoint(r, tl, tr, tu, td, 0, 0, (float)w, (float)h);
                            const float bright = std::max(0.f, std::min(1.f, sh.brightness[vi]));
                            const float a = std::max(0.f, std::min(1.f, nav.alpha * sh.alpha[vi]));
                            const DWORD rgb = (DWORD)(255.f * bright + 0.5f);
                            const DWORD green = (DWORD)(30.f * bright + 0.5f);
                            tv[k] = {q.x, q.y, 0.f, q.rhw, D3DCOLOR_ARGB((DWORD)(225.f * a), rgb, green, green)};
                        }
                        if (okT) for (int k = 0; k < 3; ++k) av[na++] = tv[k];
                    }
                    if (na) cineDraw(d, D3DPT_TRIANGLELIST, na / 3, av, sizeof(mevr::LaserVert));
                    { static ULONGLONG tl = 0; const ULONGLONG nw = GetTickCount64(); if (eye == 0 && nw - tl > 1000) { tl = nw; Say(0,"[nav-draw] глаз0: треугольников %d из %d, alpha=%.2f, relYaw=%.0f°, край=%d", na / 3, sh.triangleCount, nav.alpha, sh.relYaw * 57.2958f, (int)sh.edge); } }
                }
            }
        }
        d->EndScene();
        for(UINT i=0;i<count;++i) { cineSetRT(d,i,rt[i]);if(rt[i])rt[i]->Release(); }
        d->SetDepthStencilSurface(depth);if(depth)depth->Release();
        sb->Apply();sb->Release();return ok;
    }
    SeqBlock<ViewsPayload>* views = nullptr;
    SeqBlock<FrameMeta>* frame = nullptr;
    IDirect3DTexture9* tex[2][2] = {};
    IDirect3DSurface9* surf[2][2] = {};
    HANDLE sh[2][2] = {};
    IDirect3DQuery9* q[2] = {nullptr, nullptr};   // per-slot EVENT-query: обычный спин или отложенная синхронизация (MEVR_NOSPIN)
    bool qIssued[2] = {false, false};              // был ли Issue у query слота (первое использование ждать нечего)
    int nospin = -1;                              // MEVR_NOSPIN=1: публиковать без спин-ожидания, слот ждать при следующем переиспользовании
    uint64_t viewsIdSeen = 0;                     // frame_id последней прочитанной публикации views (витнес [fpsdist], MEVR_PHASELOCK)
    UINT W = 0, H = 0;
    IDirect3DSurface9* specKeep = nullptr; UINT specW = 0, specH = 0; bool haveSpecImage = false;   // последний кадр спектатора (постоянная копия панели)
    int slot = 0;
    uint64_t frames = 0;
    uint32_t hapticDropsSeen=0,hapticProducerSeen=0,hapticConsumerSeen=0;
    bool failed = false;
    bool haveViews = false;
    ViewsPayload last{};
    LogFn log = nullptr;
    char dir[MAX_PATH] = ".";   // %LOCALAPPDATA%\MeVR
    int dump_n = 0;
    bool mirrorOff_ = GetEnvironmentVariableA("MEVR_MIRROR", nullptr, 0) > 0;   // MEVR_MIRROR=любое — оставить окно как есть (оба глаза)
    int dump_frame = -1;   // MEVR_DUMP=N: сохранить кадр левого глаза N-го опубликованного кадра в dump_eye0.ppm (1/4 размера)
    ULONGLONG calibUntil=0; bool calibWasActive=false;   // авто-калибровка: первые 8 с после входа в катсцену

    bool Open(LogFn lg) {
        log = lg;
        views = MapBlock<ViewsPayload>("Local\\mevr_views_v5");
        frame = MapBlock<FrameMeta>("Local\\mevr_frame_v5");
        if (!views || !frame) { failed = true; Say(2, "shared memory unavailable"); return false; }
        mevr::Init(frame);
        { char b[MAX_PATH]; DWORD n = GetEnvironmentVariableA("LOCALAPPDATA", b, MAX_PATH); if (n && n < MAX_PATH - 8) { snprintf(dir, sizeof dir, "%s\\MeVR", b); } }
        char buf[32];
        if (GetEnvironmentVariableA("MEVR_DUMP", buf, sizeof buf)) dump_frame = atoi(buf);
        { char nb[8]; nospin = GetEnvironmentVariableA("MEVR_NOSPIN", nb, sizeof nb) > 0 && nb[0] == '1'; }
        return true;
    }
    bool ViewsFresh(uint64_t seen) const {   // хост опубликовал новую views (frame_id != seen)? Busy/Stale = нет
        if (!views || seen == 0) return false;
        ViewsPayload v;
        if (mevr::Read(views, &v, GetTickCount64(), 1500) != ReadStatus::Ok) return false;
        return v.frame_id != seen;
    }
    void WaitSlotGpu(int s) {   // MEVR_NOSPIN: прошлая запись этого слота (2 кадра назад) должна дойти до ГПУ до перезаписи
        if (nospin <= 0 || !q[s] || !qIssued[s]) return;
        int spin = 0;
        while (q[s]->GetData(nullptr, 0, D3DGETDATA_FLUSH) == S_FALSE && ++spin < 200000) {}
    }
    void Say(int lv, const char* fmt, ...) {
        if (!log) return;
        char b[256]; va_list ap; va_start(ap, fmt); vsnprintf(b, sizeof b, fmt, ap); va_end(ap);
        log(lv, b);
    }
    // Перед Reset/потерей устройства: DEFAULT-ресурсы нужно отпустить.
    void ReleaseGpu() {
        for (int s = 0; s < 2; ++s) for (int e = 0; e < 2; ++e) {
            if (surf[s][e]) { surf[s][e]->Release(); surf[s][e] = nullptr; }
            if (tex[s][e]) { tex[s][e]->Release(); tex[s][e] = nullptr; }
            sh[s][e] = nullptr;
        }
        for (int s = 0; s < 2; ++s) { if (q[s]) { q[s]->Release(); q[s] = nullptr; } qIssued[s] = false; }
        if (specKeep) { specKeep->Release(); specKeep = nullptr; } haveSpecImage = false;
        W = H = 0;
        if (frame) { FrameMeta z{}; mevr::Write(frame, z, GetTickCount64()); }   // хост перестаёт показывать старые хэндлы
    }
    bool CreateGpu(IDirect3DDevice9* d, UINT w, UINT h) {
        for (int s = 0; s < 2; ++s) for (int e = 0; e < 2; ++e) {
            HRESULT hr = d->CreateTexture(w, h, 1, D3DUSAGE_RENDERTARGET, D3DFMT_A8R8G8B8, D3DPOOL_DEFAULT, &tex[s][e], &sh[s][e]);
            if (FAILED(hr) || !sh[s][e]) { Say(2, "shared RT create failed hr=%08lx slot %d eye %d", (unsigned long)hr, s, e); ReleaseGpu(); return false; }
            tex[s][e]->GetSurfaceLevel(0, &surf[s][e]);
        }
        for (int s = 0; s < 2; ++s) d->CreateQuery(D3DQUERYTYPE_EVENT, &q[s]);   // может не создаться: все использования под guard
        W = w; H = h;
        Say(0, "shared RTs created %ux%u (2 slots x 2 eyes)", w, h);
        return true;
    }
    void Dump(IDirect3DDevice9* d, IDirect3DSurface9* src, const char* name) {
        IDirect3DSurface9* sys = nullptr;
        d->CreateOffscreenPlainSurface(W, H, D3DFMT_A8R8G8B8, D3DPOOL_SYSTEMMEM, &sys, nullptr);
        if (sys && SUCCEEDED(d->GetRenderTargetData(src, sys))) {
            D3DLOCKED_RECT lr;
            if (SUCCEEDED(sys->LockRect(&lr, nullptr, D3DLOCK_READONLY))) {
                UINT w4 = W / 2, h4 = H / 2;
                char path[MAX_PATH + 48]; snprintf(path, sizeof path, "%s\\%s", dir, name); FILE* f = fopen(path, "wb");
                if (f) {
                    fprintf(f, "P6\n%u %u\n255\n", w4, h4);
                    for (UINT y = 0; y < h4; ++y) for (UINT x = 0; x < w4; ++x) {
                        const unsigned char* px = (const unsigned char*)lr.pBits + (y * 2) * lr.Pitch + x * 8;
                        fputc(px[2], f); fputc(px[1], f); fputc(px[0], f);
                    }
                    fclose(f);
                    Say(0, "%s written (frame %llu)", name, (unsigned long long)frames);
                }
                sys->UnlockRect();
            }
        }
        if (sys) sys->Release();
    }
    void DumpBackbuffer(IDirect3DDevice9* d, IDirect3DSurface9* bb, const D3DSURFACE_DESC& bd) {
        IDirect3DSurface9* sys = nullptr;
        d->CreateOffscreenPlainSurface(bd.Width, bd.Height, bd.Format, D3DPOOL_SYSTEMMEM, &sys, nullptr);
        if (sys && SUCCEEDED(d->GetRenderTargetData(bb, sys))) {
            D3DLOCKED_RECT lr;
            if (SUCCEEDED(sys->LockRect(&lr, nullptr, D3DLOCK_READONLY))) {
                UINT w4 = bd.Width / 4, h4 = bd.Height / 4;
                char path[MAX_PATH + 48]; snprintf(path, sizeof path, "%s\\dump_bb.ppm", dir); FILE* f = fopen(path, "wb");
                if (f) {
                    fprintf(f, "P6\n%u %u\n255\n", w4, h4);
                    for (UINT y = 0; y < h4; ++y) for (UINT x = 0; x < w4; ++x) {
                        const unsigned char* px = (const unsigned char*)lr.pBits + (y * 2) * lr.Pitch + x * 8;
                        fputc(px[2], f); fputc(px[1], f); fputc(px[0], f);
                    }
                    fclose(f);
                    Say(0, "dump_bb.ppm written %ux%u", bd.Width, bd.Height);
                }
                sys->UnlockRect();
            }
        }
        if (sys) sys->Release();
    }
    // Кадр игры -> shared RT глаз -> метаданные хосту. Если стерео-проход рисовал этот кадр (st->frameDup > 0),
    // левая/правая половина backbuffer идут в левый/правый глаз; иначе (меню, видео) один и тот же кадр в оба глаза.
    // used = позы, с которыми кадр реально нарисован (латч прошлого Present), иначе текущие.
    void OnPresent(IDirect3DDevice9* d, Stereo* st) {
        if (failed || !views) return;
        ViewsPayload v;
        if (mevr::Read(views, &v, GetTickCount64(), 1500) != ReadStatus::Ok || !v.rec_width) { haveViews = false; return; }
        haveViews = true;
        viewsIdSeen = v.frame_id;   // витнес [fpsdist] (дельта между Present) и гейт MEVR_PHASELOCK
        bool trig = false;
        if ((frames & 15) == 0) { char tp[MAX_PATH + 32]; snprintf(tp, sizeof tp, "%s\\dump.trigger", dir); if (GetFileAttributesA(tp) != INVALID_FILE_ATTRIBUTES) { DeleteFileA(tp); trig = true; } }
        if (W && (W != v.rec_width || H != v.rec_height)) ReleaseGpu();
        if (!W && !CreateGpu(d, v.rec_width, v.rec_height)) { failed = true; return; }
        IDirect3DSurface9* bb = nullptr;
        if (FAILED(d->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &bb)) || !bb) return;
        D3DSURFACE_DESC bd{}; bb->GetDesc(&bd);
        const bool stereo = st && st->enabled && st->curValid && st->frameDup > 0;
        bool ok = true;
        bool skipPublish = false;
        if (stereo) {
            const bool specFrame = st->frameSpecDraws > 0;   // этот кадр рисовал вид спектатора вместо глаз: глаза не публикуем, хост повторит прошлый
            if (specFrame) {
                skipPublish = true;
                const mevr::PanelRect sp = mevr::SpecRectFor(mevr::PanelRect{0, 0, (int)bd.Width, (int)bd.Height});
                if (!specKeep || specW != (UINT)sp.w || specH != (UINT)sp.h) {
                    if (specKeep) { specKeep->Release(); specKeep = nullptr; } haveSpecImage = false;
                    if (SUCCEEDED(d->CreateRenderTarget((UINT)sp.w, (UINT)sp.h, D3DFMT_A8R8G8B8, D3DMULTISAMPLE_NONE, 0, FALSE, &specKeep, nullptr))) { specW = (UINT)sp.w; specH = (UINT)sp.h; }
                }
                const RECT src{sp.x, sp.y, sp.x + sp.w, sp.y + sp.h};
                if (specKeep && SUCCEEDED(d->StretchRect(bb, &src, specKeep, nullptr, D3DTEXF_LINEAR))) haveSpecImage = true;
                if (!haveSpecImage) Say(1, "[spectator] не удалось сохранить кадр спектатора");
            } else {
                WaitSlotGpu(slot);   // NOSPIN: слот пишем впервые за 2 кадра — убедиться, что его прошлый кадр дошёл до ГПУ
                const UINT pnl = 2u;
                for (int e = 0; e < 2 && ok; ++e) {
                    RECT r{(LONG)(e * (bd.Width / pnl)), 0, (LONG)((e + 1) * (bd.Width / pnl)), (LONG)bd.Height};
                    ok = SUCCEEDED(d->StretchRect(bb, &r, surf[slot][e], nullptr, D3DTEXF_LINEAR));
                    if (ok) { const float fr = DamageFlash::Frac(GetTickCount64()); if (fr > 0.f) {   // красная рамка урона по краям глаза
                        const LONG bw = (LONG)(W * fr), bh = (LONG)(H * fr); const D3DCOLOR red = D3DCOLOR_XRGB(170, 0, 0);
                        RECT a{0, 0, (LONG)W, bh}, b{0, (LONG)H - bh, (LONG)W, (LONG)H}, c{0, 0, bw, (LONG)H}, g{(LONG)W - bw, 0, (LONG)W, (LONG)H};
                        d->ColorFill(surf[slot][e], &a, red); d->ColorFill(surf[slot][e], &b, red); d->ColorFill(surf[slot][e], &c, red); d->ColorFill(surf[slot][e], &g, red); } }
                    if (ok) { const float fv = FallVignette::Frac(); if (fv > 0.005f) {   // падение: тёмная рамка по краям глаза
                        const LONG bw = (LONG)(W * fv * 0.6f), bh = (LONG)(H * fv); const D3DCOLOR dark = D3DCOLOR_XRGB(6, 8, 16);
                        RECT a{0, 0, (LONG)W, bh}, b{0, (LONG)H - bh, (LONG)W, (LONG)H}, c{0, 0, bw, (LONG)H}, g{(LONG)W - bw, 0, (LONG)W, (LONG)H};
                        d->ColorFill(surf[slot][e], &a, dark); d->ColorFill(surf[slot][e], &b, dark); d->ColorFill(surf[slot][e], &c, dark); d->ColorFill(surf[slot][e], &g, dark); } }
                    const auto modalStamp = g_nativeModalStamp.load(), cineNowMs = GetTickCount64();
                    const bool modal = g_nativeModal.load() && cineNowMs >= modalStamp && cineNowMs - modalStamp < 500;
                    if(ok && st->cineView.active() && !g_menuMap.load() && !modal) {
                        // Авто-калибровка (консультант 23.11): первые 8 с после входа в катсцену — цветные полосы вместо динамики,
                        // потом обычный оверлей. Отдельный вопрос юзеру фиксирует глаз-маппинг независимо от знака.
                        const bool active=st->cineView.active();
                        if(active && !calibWasActive) calibUntil=GetTickCount64()+8000;
                        calibWasActive=active;
                        const bool calibNow=st->cineSettings.calib || (st->cineSettings.calibAuto && GetTickCount64()<calibUntil);
                        if(calibNow) {   // цвета per-eye: eye0 — жёлт(лев)/циан(прав)/красн(верх)/зелён(низ); eye1 — оранж/синий/маджента/белый
                            const UINT t=W/10,v=H/12,m=W/20,mv=H/20;
                            const RECT T{0,(LONG)mv,(LONG)W,(LONG)(mv+v)},B{0,(LONG)(H-mv-v),(LONG)W,(LONG)(H-mv)};
                            const RECT L{(LONG)m,(LONG)mv,(LONG)(m+t),(LONG)(H-mv)},R{(LONG)(W-m-t),(LONG)mv,(LONG)(W-m),(LONG)(H-mv)};
                            if(e==0) { d->ColorFill(surf[slot][e],&L,D3DCOLOR_XRGB(230,210,40)); d->ColorFill(surf[slot][e],&R,D3DCOLOR_XRGB(40,220,220)); d->ColorFill(surf[slot][e],&T,D3DCOLOR_XRGB(220,30,30)); d->ColorFill(surf[slot][e],&B,D3DCOLOR_XRGB(40,200,40)); }
                            else { d->ColorFill(surf[slot][e],&L,D3DCOLOR_XRGB(240,140,30)); d->ColorFill(surf[slot][e],&R,D3DCOLOR_XRGB(40,60,230)); d->ColorFill(surf[slot][e],&T,D3DCOLOR_XRGB(220,40,200)); d->ColorFill(surf[slot][e],&B,D3DCOLOR_XRGB(240,240,240)); }
                            static ULONGLONG tlog=0; const ULONGLONG nw2=GetTickCount64();
                            if(nw2-tlog>500) { tlog=nw2; Say(0,"[cine-calib] gap=%.2f pitch=%.2f shadeL=%.2f R=%.2f Up=%.2f Down=%.2f",
                                (double)st->cineView.gap(),(double)st->cineView.pitchOff(),
                                (double)st->cineView.shadeLeft(),(double)st->cineView.shadeRight(),
                                (double)st->cineView.shadeUp(),(double)st->cineView.shadeDown()); }
                        }
                        else if(mevr_game::g_screenDark.load()&&mevr::CineOverlayFresh(mevr_game::g_screenDarkMs.load(),GetTickCount64())) {}   // HMD 26.11: экран тёмный (смерть/затемнение) — ни рамки, ни виньетки
                        else if(!DrawCineSides(d,surf[slot][e],W,H,st->cineView.shadeLeft(),st->cineView.shadeRight(),st->cineView.shadeUp(),st->cineView.shadeDown(),e,st)) {
                            static bool logged=false;if(!logged) { logged=true;Say(1,"[cine-view] не удалось нарисовать боковой градиент"); }
                        }
                    }
                    // Лазер снайперки: поверх кадра глаза; вне меню/катсцены/затемнения (spec п.1 «выключается…»).
                    if (ok && !g_menuMap.load() && !modal && !st->cineView.active() &&
                        !(g_screenDark.load() && mevr::CineOverlayFresh(g_screenDarkMs.load(), GetTickCount64()))) {
                        if (!DrawSniperLaserEye(d, surf[slot][e], W, H, e, st)) {
                            static bool laserLog = false; if (!laserLog) { laserLog = true; Say(1, "[sniper-laser] не удалось нарисовать луч"); }
                        }
                    }
                }
            }
            if (ok && !mirrorOff_ && mevr::ChooseMirror(st->specMode, haveSpecImage && specKeep) == mevr::MirrorSource::Spectator) {   // окно ПК: последний кадр спектатора на весь backbuffer (он 16:9)
                d->StretchRect(specKeep, nullptr, bb, nullptr, D3DTEXF_LINEAR);
            } else if (ok && !mirrorOff_ && !skipPublish) {   // окно игры показывает только правый глаз (иначе side-by-side обоих глаз); источник — уже опубликованный правый глаз
                const LONG wh = bd.Height, ww = (LONG)((double)W * bd.Height / H), x0 = ((LONG)bd.Width - ww) / 2; RECT dst{x0 < 0 ? 0 : x0, 0, x0 < 0 ? (LONG)bd.Width : x0 + ww, wh};
                d->ColorFill(bb, nullptr, D3DCOLOR_XRGB(0, 0, 0)); d->StretchRect(surf[slot][1], nullptr, bb, &dst, D3DTEXF_LINEAR);
            }
        } else {   // плоский экран: весь кадр с сохранением пропорций по центру левой текстуры
            WaitSlotGpu(slot);
            d->ColorFill(surf[slot][0], nullptr, D3DCOLOR_XRGB(0, 0, 0));
            const LONG h = (LONG)((double)W * bd.Height / bd.Width), y0 = ((LONG)H - h) / 2;
            RECT dst{0, y0, (LONG)W, y0 + h};
            ok = SUCCEEDED(d->StretchRect(bb, nullptr, surf[slot][0], &dst, D3DTEXF_LINEAR));
        }
        if (trig || (dump_frame >= 0 && frames + 1 == (uint64_t)dump_frame)) DumpBackbuffer(d, bb, bd);
        bb->Release();
        if (!ok) { Say(1, "StretchRect failed"); }
        else if (!skipPublish) {
            if (q[slot]) {
                q[slot]->Issue(D3DISSUE_END); qIssued[slot] = true;
                if (nospin <= 0) { int spin = 0; while (q[slot]->GetData(nullptr, 0, D3DGETDATA_FLUSH) == S_FALSE && ++spin < 200000) {} }   // обычный режим: полная доработка ГПУ до публикации; NOSPIN — публикация сразу, слот подождёт своего переиспользования
            }
            FrameMeta m{};
            m.width = W; m.height = H; m.format = D3DFMT_A8R8G8B8; m.slot = (uint32_t)slot; m.mode = stereo ? 0u : 1u;
            for (int s = 0; s < 2; ++s) for (int e = 0; e < 2; ++e) m.shared_handle[s][e] = (uint32_t)(uintptr_t)sh[s][e];
            const bool useCur = st && st->enabled && st->curValid;
            m.used[0] = useCur ? st->cur[0] : v.eye[0]; m.used[1] = useCur ? st->cur[1] : v.eye[1];
            if (st && st->enabled && st->c0recent()) { m.game_yaw = -std::atan2(st->cam.fwd.y, st->cam.fwd.x); m.game_yaw_valid = 1; }
            m.recenter_seq = g_recenterSeq.load(); m.recenter_yaw = g_recenterYaw.load();
            m.scripted = ((st && (st->fovScripted() || st->cineView.active())) ? 1u : 0u) | ((st && st->drive) ? 2u : 0u) | ((st && st->pawnDrive) ? 4u : 0u) | ((st && st->rigActive) ? 6u : 0u) | ((st && st->puppetWanted) ? 8u : 0u) | (mevr::WallClingFlag().load() ? 16u : 0u) | (g_cineGrabWindow.load() ? 32u : 0u);   // бит5: окно хвата Ropeburn — база взгляда не следует за поворотом игры   // бит0 скрипт-камера, бит1 прокси ведёт курс/тело
            if (st && st->uiAnchorOk && (g_menuMap.load() || (g_nativeModal.load() && GetTickCount64()-g_nativeModalStamp.load()<500))) { m.ui_world = 1; m.ui_pos[0] = st->uiA.x; m.ui_pos[1] = st->uiA.y; m.ui_pos[2] = st->uiA.z; m.ui_yaw = st->uiYaw; m.ui_w = st->uiW; }
            if (st && st->enabled) m.board = st->board;
            m.haptic_packet = mevr_game::HapticOut::Read(v.haptic_epoch, v.haptic_ack, GetTickCount64()); m.haptic = m.haptic_packet.command;
            const uint32_t drops=HapticOut::RejectedPushAttempts(),producer=HapticOut::WrongProducerAttempts(),consumer=HapticOut::WrongConsumerAttempts();
            if(drops!=hapticDropsSeen||producer!=hapticProducerSeen||consumer!=hapticConsumerSeen){
                hapticDropsSeen=drops;hapticProducerSeen=producer;hapticConsumerSeen=consumer;
                Say(1,"haptics v5: отброшено в очереди=%u, смен потока producer=%u consumer=%u",drops,producer,consumer);
            }
            m.request_frame_id = useCur ? st->curId : v.frame_id; m.frame_id = ++frames;
            mevr::Write(frame, m, GetTickCount64());
            if (trig || (dump_frame >= 0 && frames == (uint64_t)dump_frame)) { static int seq = 0; char n0[40], n1[40]; ++seq; snprintf(n0, sizeof n0, "dump_eye0_%03d.ppm", seq); snprintf(n1, sizeof n1, "dump_eye1_%03d.ppm", seq); Dump(d, surf[slot][0], n0); Dump(d, surf[slot][1], n1); Dump(d, surf[slot][0], "dump_eye0.ppm"); Dump(d, surf[slot][1], "dump_eye1.ppm"); }
            slot ^= 1;
        }
        if (st) { st->lastStereo = stereo; st->LatchPoses(v); st->curId = v.frame_id; st->frameDup = 0; st->frameSpecDraws = 0; ++st->frameNo; }
    }
};
}  // namespace mevr_game
