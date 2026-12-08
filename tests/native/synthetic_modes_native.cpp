#define NOMINMAX
#include <windows.h>
#include <d3d9.h>
#include <cstdio>
#include <cstdlib>
int wmain(int argc,wchar_t** argv) {
    if(argc!=2) { std::puts("need candidate DLL path");return 2; }
    HMODULE module=LoadLibraryW(argv[1]); if(!module){std::printf("LoadLibrary failed %lu\n",GetLastError());return 2;}
    using Create=IDirect3D9*(WINAPI*)(UINT);
    auto create=reinterpret_cast<Create>(GetProcAddress(module,"Direct3DCreate9"));
    if(!create){std::puts("missing Direct3DCreate9");return 2;}
    IDirect3D9* d=create(D3D_SDK_VERSION); if(!d){std::puts("Direct3DCreate9 failed");return 2;}
    const UINT n=d->GetAdapterModeCount(D3DADAPTER_DEFAULT,D3DFMT_X8R8G8B8);
    if(!n){std::puts("adapter reports no modes");d->Release();return 2;}
    int found=0, found5120=0;
    for(UINT i=0;i<n;++i){ D3DDISPLAYMODE m{}; if(FAILED(d->EnumAdapterModes(0,D3DFMT_X8R8G8B8,i,&m))){std::printf("enum failed at %u/%u\n",i,n);d->Release();return 1;} if(m.Width==4800 && m.Height==2700)++found; if(m.Width==5120 && m.Height==2880)++found5120; }
    D3DDISPLAYMODE extra{};
    const HRESULT bad=d->EnumAdapterModes(0,D3DFMT_X8R8G8B8,n,&extra);
    const bool expected=std::getenv("MEVR_EXPECT_SYNTHETIC")!=nullptr;
    std::printf("native D3D: modes=%u 4800x2700=%d 5120x2880=%d expected=%d out_of_range=%08lx\n",n,found,found5120,(int)expected,(unsigned long)bad);
    d->Release();
    return found==(expected?1:0) && found5120==(expected?1:0) && FAILED(bad) ? 0 : 1;
}
