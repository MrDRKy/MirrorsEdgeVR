#include "../launcher/job_owner.hpp"
#include "../launcher/launcher_env.hpp"
#include "harness.hpp"
namespace {
struct JobChildDispatch {
    JobChildDispatch() {
        if(wcsstr(GetCommandLineW(),L"--mevr-night-job-child")) { Sleep(10000); ExitProcess(9); }
    }
} job_child_dispatch;
}
TEST(launcher_native_job_close_kills_only_owned_test_child) {
    mevr::LauncherJob job; wchar_t exe[32768]; CHECK(GetModuleFileNameW(nullptr,exe,32768)>0);
    PROCESS_INFORMATION pi{}; auto cmd=mevr::QuoteWindowsArg(exe)+L" --mevr-night-job-child";
    bool started=mevr::StartOwnedProcess(exe,cmd,nullptr,job.Handle(),&pi); CHECK(started); if(!started) return;
    CloseHandle(pi.hThread); BOOL in_job=FALSE;
    CHECK(IsProcessInJob(pi.hProcess,job.Handle(),&in_job)); CHECK(in_job);
    CHECK(WaitForSingleObject(pi.hProcess,0)==WAIT_TIMEOUT);
    job.Close(); DWORD wait=WaitForSingleObject(pi.hProcess,3000); CHECK(wait==WAIT_OBJECT_0);
    if(wait!=WAIT_OBJECT_0) { TerminateProcess(pi.hProcess,2); WaitForSingleObject(pi.hProcess,1000); }
    CloseHandle(pi.hProcess);
}
TEST(launcher_native_rejects_missing_job_without_starting_child) {
    PROCESS_INFORMATION pi{};
    CHECK(!mevr::StartOwnedProcess(L"this_exe_must_not_start.exe",L"test",nullptr,nullptr,&pi));
    CHECK(pi.hProcess==nullptr); CHECK(pi.hThread==nullptr);
}
TEST(launcher_native_failed_assignment_closes_suspended_test_child_handles) {
    wchar_t exe[32768]; GetModuleFileNameW(nullptr,exe,32768);
    DWORD before=0,after=0; CHECK(GetProcessHandleCount(GetCurrentProcess(),&before));
    PROCESS_INFORMATION pi{};
    CHECK(!mevr::StartOwnedProcess(exe,mevr::QuoteWindowsArg(exe)+L" --mevr-night-job-child",nullptr,INVALID_HANDLE_VALUE,&pi));
    CHECK(pi.hProcess==nullptr); CHECK(pi.hThread==nullptr);
    CHECK(GetProcessHandleCount(GetCurrentProcess(),&after)); CHECK(after==before);
}
