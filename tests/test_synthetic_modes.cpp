#include "harness.hpp"
#include "../game/synthetic_modes.hpp"
TEST(reset_scene_dimensions_tracks_actual_backbuffer_only_on_success) {
    UINT w=3840,h=2160;
    CHECK(mevr_game::ResetSceneDimensions(D3D_OK,true,5120,2880,w,h));
    CHECK(w==5120 && h==2880);
    CHECK(!mevr_game::ResetSceneDimensions(D3DERR_INVALIDCALL,true,1920,1080,w,h));
    CHECK(w==5120 && h==2880);
    CHECK(!mevr_game::ResetSceneDimensions(D3D_OK,false,1920,1080,w,h));
    CHECK(!mevr_game::ResetSceneDimensions(D3D_OK,true,0,1080,w,h));
    CHECK(w==5120 && h==2880);
    CHECK(mevr_game::ResetSceneDimensions(D3D_OK,true,1920,1080,w,h));
    CHECK(w==1920 && h==1080);
}
using namespace mevr_game;
struct FakeModes {
    UINT countCalls=0, enumCalls=0; bool currentOk=true, enumOk=true; UINT count=2;
    UINT displayWidth=3840, displayHeight=2160, firstWidth=1920, firstHeight=1080;
    UINT Count(UINT,D3DFORMAT){++countCalls;return count;}
    HRESULT Enum(UINT,D3DFORMAT f,UINT i,D3DDISPLAYMODE* out){
        ++enumCalls; if(!out || !enumOk || i>=count)return D3DERR_INVALIDCALL;
        *out={i==0?firstWidth:3840u,i==0?firstHeight:2160u,60,f};return D3D_OK;
    }
    HRESULT Current(UINT,D3DDISPLAYMODE* out){if(!currentOk || !out)return D3DERR_INVALIDCALL;*out={displayWidth,displayHeight,60,D3DFMT_X8R8G8B8};return D3D_OK;}
};
TEST(synthetic_mode_parsing_requires_bounded_even_16_9) {
    CHECK(!ParseSyntheticMode(nullptr).enabled); CHECK(!ParseSyntheticMode("").enabled);
    const auto good=ParseSyntheticMode("4800x2700");CHECK(good.enabled && good.width==4800 && good.height==2700);
    CHECK(!ParseSyntheticMode("4800x2700x").enabled); CHECK(!ParseSyntheticMode("5760x2160").enabled);
    CHECK(!ParseSyntheticMode("999999999999x999").enabled); CHECK(!ParseSyntheticMode("1281x720").enabled);
    CHECK(!ParseSyntheticMode("7680x4320").enabled);
}
TEST(synthetic_mode_native_and_extra_paths_agree) {
    FakeModes f; auto count=[&](UINT a,D3DFORMAT fmt){return f.Count(a,fmt);};
    auto en=[&](UINT a,D3DFORMAT fmt,UINT i,D3DDISPLAYMODE* o){return f.Enum(a,fmt,i,o);};
    auto cur=[&](UINT a,D3DDISPLAYMODE* o){return f.Current(a,o);};
    const auto req=ParseSyntheticMode("4800x2700"); D3DDISPLAYMODE out{};
    CHECK(SyntheticModeCount(req,0,D3DFMT_X8R8G8B8,count,en,cur)==3);
    CHECK(SyntheticModeEnum(req,0,D3DFMT_X8R8G8B8,0,&out,count,en,cur)==D3D_OK && out.Width==1920);
    CHECK(SyntheticModeEnum(req,0,D3DFMT_X8R8G8B8,2,&out,count,en,cur)==D3D_OK && out.Width==4800 && out.Height==2700 && out.RefreshRate==60);
    CHECK(SyntheticModeEnum(req,0,D3DFMT_X8R8G8B8,3,&out,count,en,cur)==D3DERR_INVALIDCALL);
    CHECK(SyntheticModeEnum(req,0,D3DFMT_X8R8G8B8,2,nullptr,count,en,cur)==D3DERR_INVALIDCALL);
}
TEST(synthetic_mode_duplicate_disabled_and_failures_fall_back) {
    FakeModes f; auto count=[&](UINT a,D3DFORMAT fmt){return f.Count(a,fmt);};
    auto en=[&](UINT a,D3DFORMAT fmt,UINT i,D3DDISPLAYMODE* o){return f.Enum(a,fmt,i,o);};
    auto cur=[&](UINT a,D3DDISPLAYMODE* o){return f.Current(a,o);};
    const auto req=ParseSyntheticMode("4800x2700");
    CHECK(SyntheticModeCount({},0,D3DFMT_X8R8G8B8,count,en,cur)==2);
    CHECK(SyntheticModeCount(req,1,D3DFMT_X8R8G8B8,count,en,cur)==2);
    CHECK(SyntheticModeCount(req,0,D3DFMT_A8R8G8B8,count,en,cur)==2);
    CHECK(SyntheticModeCount(ParseSyntheticMode("3840x2160"),0,D3DFMT_X8R8G8B8,count,en,cur)==2);
    f.currentOk=false; CHECK(SyntheticModeCount(req,0,D3DFMT_X8R8G8B8,count,en,cur)==2);
    f.currentOk=true; f.enumOk=false; CHECK(SyntheticModeCount(req,0,D3DFMT_X8R8G8B8,count,en,cur)==2);
    f.enumOk=true; f.count=0; CHECK(SyntheticModeCount(req,0,D3DFMT_X8R8G8B8,count,en,cur)==0);
}
TEST(synthetic_preset_catalog_appends_unique_modes_only) {
    FakeModes f; auto count=[&](UINT a,D3DFORMAT fmt){return f.Count(a,fmt);};
    auto en=[&](UINT a,D3DFORMAT fmt,UINT i,D3DDISPLAYMODE* o){return f.Enum(a,fmt,i,o);};
    auto cur=[&](UINT a,D3DDISPLAYMODE* o){return f.Current(a,o);}; D3DDISPLAYMODE out{};
    CHECK(SyntheticPresetCount(0,D3DFMT_X8R8G8B8,count,en,cur)==3);
    CHECK(SyntheticPresetEnum(0,D3DFMT_X8R8G8B8,0,&out,count,en,cur)==D3D_OK && out.Width==3840 && out.Height==2160);
    CHECK(SyntheticPresetEnum(0,D3DFMT_X8R8G8B8,1,&out,count,en,cur)==D3D_OK && out.Width==4800 && out.Height==2700);
    CHECK(SyntheticPresetEnum(0,D3DFMT_X8R8G8B8,2,&out,count,en,cur)==D3D_OK && out.Width==5120 && out.Height==2880);
    CHECK(SyntheticPresetEnum(0,D3DFMT_X8R8G8B8,3,&out,count,en,cur)==D3DERR_INVALIDCALL);
    CHECK(SyntheticPresetCount(1,D3DFMT_X8R8G8B8,count,en,cur)==2);
    f.displayWidth=1280; f.displayHeight=720; f.firstWidth=1024; f.firstHeight=768; f.count=1;
    CHECK(SyntheticPresetCount(0,D3DFMT_X8R8G8B8,count,en,cur)==3);
    CHECK(SyntheticPresetEnum(0,D3DFMT_X8R8G8B8,2,&out,count,en,cur)==D3D_OK && out.Width==5120 && out.Height==2880);
    CHECK(SyntheticPresetEnum(0,D3DFMT_X8R8G8B8,0,nullptr,count,en,cur)==D3DERR_INVALIDCALL);
    CHECK(SyntheticPresetCount(0,D3DFMT_X8R8G8B8,count,en,cur,ParseSyntheticMode("4800x2700"))==3);
    CHECK(SyntheticPresetCount(0,D3DFMT_X8R8G8B8,count,en,cur,ParseSyntheticMode("2560x1440"))==4);
    CHECK(SyntheticPresetEnum(0,D3DFMT_X8R8G8B8,3,&out,count,en,cur,ParseSyntheticMode("2560x1440"))==D3D_OK && out.Width==2560);
    f.count=2;
    f.currentOk=false; CHECK(SyntheticPresetCount(0,D3DFMT_X8R8G8B8,count,en,cur)==2); f.currentOk=true;
    f.enumOk=false; CHECK(SyntheticPresetCount(0,D3DFMT_X8R8G8B8,count,en,cur)==2);
}
