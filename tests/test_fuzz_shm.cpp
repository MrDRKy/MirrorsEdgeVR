#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include "harness.hpp"
#include "../core/shm_protocol.hpp"
#include <random>
#include <string>
#include <filesystem>
static void ExerciseShmWriter(bool other_arch);
namespace {
struct RaceMap { volatile LONG stop = 0; mevr::SeqBlock<mevr::ViewsPayload> block; };
mevr::ViewsPayload Pattern(uint32_t id) {
    mevr::ViewsPayload v{}; v.frame_id=id; v.host_time_ms=id; v.session_state=5; v.flags=id;
    v.rec_width=id; v.rec_height=id^0xa55a;
    v.ref_pos={static_cast<float>(id),static_cast<float>(id),static_cast<float>(id)};
    v.ref_yaw=static_cast<float>(id); v.ref_valid=id;
    for (int i=0;i<4;++i) v.stick[i]=static_cast<float>(id);
    for (int i=0;i<2;++i) { v.hand[i].p={static_cast<float>(id),static_cast<float>(id),static_cast<float>(id)}; v.eye[i].fov.left=static_cast<float>(id); }
    return v;
}
bool Coherent(const mevr::ViewsPayload& v) {
    uint32_t id=static_cast<uint32_t>(v.frame_id);
    if (v.host_time_ms!=id||v.flags!=id||v.rec_width!=id||v.rec_height!=(id^0xa55a)) return false;
    if(v.ref_valid!=id||v.ref_yaw!=static_cast<float>(id)||v.ref_pos.x!=static_cast<float>(id)||
       v.ref_pos.y!=static_cast<float>(id)||v.ref_pos.z!=static_cast<float>(id)) return false;
    for (float s:v.stick) if (s!=static_cast<float>(id)) return false;
    for (int i=0;i<2;++i) if (v.hand[i].p.z!=static_cast<float>(id)||v.eye[i].fov.left!=static_cast<float>(id)) return false;
    return true;
}
// A separate test process writes shared memory. This avoids C++ thread data races.
// No game/host, driver or XR session is created. Child exits before the test main.
struct ChildDispatch {
    ChildDispatch() {
        if (wcsstr(GetCommandLineW(),L"--mevr-night-shm-reader-cross")) {
            ExerciseShmWriter(true);
            std::printf("cross-arch shm: %d failed checks\n",th::Failures()); std::fflush(stdout);
            ExitProcess(th::Failures()?1:0);
        }
        const wchar_t* cmd=GetCommandLineW(); const wchar_t* prefix=L"--mevr-night-shm-writer=";
        const wchar_t* arg=wcsstr(cmd,prefix); if (!arg) return;
        std::wstring name=arg+wcslen(prefix);
        if (name.find(L"Local\\mevr_night_test_")!=0||name.find_first_of(L" \"")!=std::wstring::npos) ExitProcess(3);
        HANDLE h=OpenFileMappingW(FILE_MAP_ALL_ACCESS,FALSE,name.c_str()); if (!h) ExitProcess(4);
        auto map=static_cast<RaceMap*>(MapViewOfFile(h,FILE_MAP_ALL_ACCESS,0,0,sizeof(RaceMap))); if (!map) ExitProcess(5);
        uint64_t start=GetTickCount64();
        for (uint32_t id=2;id<1000000 && GetTickCount64()-start<5000;++id) {
            if (InterlockedCompareExchange(&map->stop,0,0)) break;
            mevr::Write(&map->block,Pattern(id),GetTickCount64());
            if ((id&255)==0) Sleep(0);
        }
        UnmapViewOfFile(map); CloseHandle(h); ExitProcess(0);
    }
} child_dispatch;
}
TEST(fuzz_shm_interrupted_write_never_returns_partial_pose_seed_5014) {
    std::mt19937 rng(0x5014); mevr::SeqBlock<mevr::ViewsPayload> b{};
    for (int run=0;run<3000;++run) {
        mevr::Init(&b); auto original=Pattern(rng()%1000000+1); mevr::Write(&b,original,1000);
        mevr::ViewsPayload out{}; CHECK(mevr::Read(&b,&out,1001,50)==mevr::ReadStatus::Ok); CHECK(Coherent(out));
        b.seq|=1; b.payload.hand[0].p.z=-123; b.payload.rec_width=999;
        out.frame_id=0xabcdef;
        CHECK(mevr::Read(&b,&out,1001,50)==mevr::ReadStatus::Busy); CHECK(out.frame_id==0xabcdef);
        mevr::Init(&b); auto recovered=Pattern(rng()%1000000+1); mevr::Write(&b,recovered,1002);
        CHECK(mevr::Read(&b,&out,1003,50)==mevr::ReadStatus::Ok); CHECK(Coherent(out));
    }
}
static void ExerciseShmWriter(bool other_arch) {
    std::wstring name=L"Local\\mevr_night_test_"+std::to_wstring(GetCurrentProcessId())+L"_"+std::to_wstring(GetTickCount64());
    HANDLE mapping=CreateFileMappingW(INVALID_HANDLE_VALUE,nullptr,PAGE_READWRITE,0,sizeof(RaceMap),name.c_str()); CHECK(mapping!=nullptr); if (!mapping) return;
    auto map=static_cast<RaceMap*>(MapViewOfFile(mapping,FILE_MAP_ALL_ACCESS,0,0,sizeof(RaceMap))); CHECK(map!=nullptr);
    if (!map) { CloseHandle(mapping); return; }
    map->stop=0; mevr::Init(&map->block); mevr::Write(&map->block,Pattern(1),GetTickCount64());
    wchar_t own_exe[32768]; GetModuleFileNameW(nullptr,own_exe,32768);
    std::filesystem::path path=own_exe;
    if (other_arch) {
#ifdef _WIN64
        path=path.parent_path()/L"tests_x86.exe";
#else
        path=path.parent_path()/L"tests_x64.exe";
#endif
    }
    std::wstring exe=path.wstring();
    std::wstring cmd=L"\""+exe+L"\" --mevr-night-shm-writer="+name;
    STARTUPINFOW si{}; si.cb=sizeof(si); PROCESS_INFORMATION pi{};
    bool started=CreateProcessW(exe.c_str(),cmd.data(),nullptr,nullptr,FALSE,CREATE_NO_WINDOW,nullptr,nullptr,&si,&pi)!=FALSE; CHECK(started);
    if (started) {
        CloseHandle(pi.hThread); uint64_t until=GetTickCount64()+500; uint32_t accepted=0, changed=0;
        while (GetTickCount64()<until) {
            mevr::ViewsPayload out{}; auto status=mevr::Read(&map->block,&out,GetTickCount64(),10000);
            if (status==mevr::ReadStatus::Ok) { ++accepted; if(out.frame_id>1) ++changed; CHECK(Coherent(out)); }
            else CHECK(status==mevr::ReadStatus::Busy);
        }
        InterlockedExchange(&map->stop,1); DWORD wait=WaitForSingleObject(pi.hProcess,6000); CHECK(wait==WAIT_OBJECT_0);
        if (wait!=WAIT_OBJECT_0) { TerminateProcess(pi.hProcess,6); WaitForSingleObject(pi.hProcess,1000); }
        DWORD code=9; GetExitCodeProcess(pi.hProcess,&code); CHECK(code==0); CHECK(accepted>0); CHECK(changed>0); CloseHandle(pi.hProcess);
    }
    UnmapViewOfFile(map); CloseHandle(mapping);
}
TEST(fuzz_shm_live_cross_process_torn_read_coherence) { ExerciseShmWriter(false); }
TEST(fuzz_shm_boundaries_versions_stale_and_wrap_are_explicit) {
    mevr::SeqBlock<mevr::ViewsPayload> b{}; mevr::ViewsPayload out{}; mevr::Init(&b);
    CHECK(mevr::Read(&b,&out,0,50)==mevr::ReadStatus::NotReady);
    mevr::Write(&b,Pattern(1),100); CHECK(mevr::Read(&b,&out,150,50)==mevr::ReadStatus::Ok);
    CHECK(mevr::Read(&b,&out,151,50)==mevr::ReadStatus::Stale);
    b.version++; CHECK(mevr::Read(&b,&out,100,50)==mevr::ReadStatus::BadVersion);
    b.version=mevr::kVersion; b.seq=0xfffffffe; mevr::Write(&b,Pattern(2),101);
    // seq при переполнении пропускает зарезервированный 0 (исправлено 2026-10-14): публикация читается сразу.
    CHECK(mevr::Read(&b,&out,101,50)==mevr::ReadStatus::Ok); CHECK(b.seq==2u);
    mevr::Write(&b,Pattern(3),102); CHECK(mevr::Read(&b,&out,102,50)==mevr::ReadStatus::Ok); CHECK(Coherent(out));
}
