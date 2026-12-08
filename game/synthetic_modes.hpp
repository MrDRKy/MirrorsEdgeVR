#pragma once
#include <windows.h>
#include <d3d9.h>
#include <cstdlib>
#include <climits>
#include <cerrno>
#include <array>
namespace mevr_game {
inline bool ResetSceneDimensions(HRESULT reset, bool described, UINT width, UINT height, UINT& sceneW, UINT& sceneH) {
    if (FAILED(reset) || !described || !width || !height) return false;
    sceneW=width; sceneH=height;
    return true;
}
struct SyntheticMode { UINT width=0, height=0; bool enabled=false; };
inline SyntheticMode ParseSyntheticMode(const char* text) {
    if (!text || *text<'0' || *text>'9') return {};
    char* end=nullptr; errno=0; const unsigned long w=std::strtoul(text,&end,10);
    if (errno || !end || (*end!='x' && *end!='X') || end[1]<'0' || end[1]>'9') return {};
    char* tail=nullptr; errno=0; const unsigned long h=std::strtoul(end+1,&tail,10);
    if (errno || !tail || *tail || w<640 || w>7680 || h<360 || h>4320 || (w&1) ||
        static_cast<unsigned long long>(w)*h>16588800ull || w*9ull!=h*16ull) return {};
    return {static_cast<UINT>(w),static_cast<UINT>(h),true};
}
template<class Enum, class Current>
bool SyntheticModeAvailable(const SyntheticMode& req,UINT adapter,D3DFORMAT format,UINT native,Enum enumerate,Current current,D3DDISPLAYMODE* result) {
    if (!req.enabled || adapter!=D3DADAPTER_DEFAULT || format!=D3DFMT_X8R8G8B8 || !native || native==UINT_MAX) return false;
    D3DDISPLAYMODE display{};
    if (FAILED(current(adapter,&display)) || !display.RefreshRate) return false;
    for (UINT i=0;i<native;++i) {
        D3DDISPLAYMODE m{};
        if (FAILED(enumerate(adapter,format,i,&m))) return false;
        if (m.Width==req.width && m.Height==req.height) return false;
    }
    if (result) *result={req.width,req.height,display.RefreshRate,format};
    return true;
}
template<class Count, class Enum, class Current>
UINT SyntheticModeCount(const SyntheticMode& req,UINT adapter,D3DFORMAT format,Count count,Enum enumerate,Current current) {
    const UINT native=count(adapter,format);
    return native + (SyntheticModeAvailable(req,adapter,format,native,enumerate,current,nullptr) ? 1u : 0u);
}
template<class Count, class Enum, class Current>
HRESULT SyntheticModeEnum(const SyntheticMode& req,UINT adapter,D3DFORMAT format,UINT index,D3DDISPLAYMODE* out,Count count,Enum enumerate,Current current) {
    if (!out) return D3DERR_INVALIDCALL;
    const UINT native=count(adapter,format);
    if (index==native && SyntheticModeAvailable(req,adapter,format,native,enumerate,current,out)) return D3D_OK;
    return enumerate(adapter,format,index,out);
}
template<class Enum, class Current>
unsigned SyntheticPresetList(UINT adapter,D3DFORMAT format,UINT native,Enum enumerate,Current current,D3DDISPLAYMODE (&out)[4],SyntheticMode extra={}) {
    if(adapter!=D3DADAPTER_DEFAULT || format!=D3DFMT_X8R8G8B8 || !native || native==UINT_MAX) return 0;
    D3DDISPLAYMODE display{}; if(FAILED(current(adapter,&display)) || !display.RefreshRate) return 0;
    const std::array<SyntheticMode,4> reqs={SyntheticMode{3840,2160,true},SyntheticMode{4800,2700,true},SyntheticMode{5120,2880,true},extra};
    for(UINT i=0;i<native;++i) {
        D3DDISPLAYMODE m{}; if(FAILED(enumerate(adapter,format,i,&m))) return 0;
    }
    unsigned n=0;
    for(unsigned j=0;j<reqs.size();++j) {
        if(!reqs[j].enabled) continue;
        bool duplicate=false; for(unsigned k=0;k<n;++k) if(out[k].Width==reqs[j].width && out[k].Height==reqs[j].height) duplicate=true;
        if(!duplicate) out[n++]={reqs[j].width,reqs[j].height,display.RefreshRate,format};
    }
    return n;
}
template<class Count,class Enum,class Current>
UINT SyntheticPresetCount(UINT adapter,D3DFORMAT format,Count count,Enum enumerate,Current current,SyntheticMode extra={}) {
    const UINT native=count(adapter,format); D3DDISPLAYMODE modes[4]{};
    const unsigned n=SyntheticPresetList(adapter,format,native,enumerate,current,modes,extra);
    return n ? n : native;
}
template<class Count,class Enum,class Current>
HRESULT SyntheticPresetEnum(UINT adapter,D3DFORMAT format,UINT index,D3DDISPLAYMODE* out,Count count,Enum enumerate,Current current,SyntheticMode extra={}) {
    if(!out) return D3DERR_INVALIDCALL;
    const UINT native=count(adapter,format); D3DDISPLAYMODE modes[4]{};
    const unsigned n=SyntheticPresetList(adapter,format,native,enumerate,current,modes,extra);
    if(n) { if(index>=n) return D3DERR_INVALIDCALL; *out=modes[index]; return D3D_OK; }
    return enumerate(adapter,format,index,out);
}
}
