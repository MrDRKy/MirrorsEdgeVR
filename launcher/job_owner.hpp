#pragma once
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <stdexcept>
#include <string>
namespace mevr {
class LauncherJob {
public:
    LauncherJob() {
        handle_=CreateJobObjectW(nullptr,nullptr);
        if (!handle_) throw std::runtime_error("CreateJobObject failed");
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
        limits.BasicLimitInformation.LimitFlags=JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
        if (!SetInformationJobObject(handle_,JobObjectExtendedLimitInformation,&limits,sizeof(limits))) {
            CloseHandle(handle_); handle_=nullptr; throw std::runtime_error("SetInformationJobObject failed");
        }
    }
    ~LauncherJob() { Close(); }
    LauncherJob(const LauncherJob&)=delete; LauncherJob& operator=(const LauncherJob&)=delete;
    HANDLE Handle() const { return handle_; }
    void Close() { if(handle_) { CloseHandle(handle_); handle_=nullptr; } }
private:
    HANDLE handle_=nullptr;
};
inline bool StartOwnedProcess(const wchar_t* exe, std::wstring cmd, const wchar_t* cwd, HANDLE job, PROCESS_INFORMATION* out) {
    *out={}; if (!job) { SetLastError(ERROR_INVALID_HANDLE); return false; }
    STARTUPINFOW si{}; si.cb=sizeof(si); PROCESS_INFORMATION pi{};
    if (!CreateProcessW(exe,cmd.data(),nullptr,nullptr,FALSE,CREATE_NO_WINDOW|CREATE_SUSPENDED,nullptr,cwd,&si,&pi)) return false;
    // Assign while suspended: children cannot escape ownership before assignment.
    bool assigned=AssignProcessToJobObject(job,pi.hProcess)!=FALSE;
    bool resumed=assigned && ResumeThread(pi.hThread)!=static_cast<DWORD>(-1);
    if (!resumed) {
        DWORD error=GetLastError(); TerminateProcess(pi.hProcess,2); WaitForSingleObject(pi.hProcess,2000);
        CloseHandle(pi.hThread); CloseHandle(pi.hProcess); SetLastError(error); return false;
    }
    *out=pi; return true;
}
} // namespace mevr
