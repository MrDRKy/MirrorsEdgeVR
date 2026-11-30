#define NOMINMAX
#include "harness.hpp"
#include "../game/tutorial_trace.hpp"
#include <fstream>
namespace mevr_game {
struct TutorialTraceTestAccess {
    static void Attach(TutorialTrace& t,HANDLE file){t.file_=file;}
    static void Row(TutorialTrace& t,const std::string& row){t.Line(row);}
    static bool Capped(const TutorialTrace& t){return t.capped_&&t.file_==INVALID_HANDLE_VALUE;}
};
}
TEST(tutorial_trace_file_cap_keeps_whole_rows_and_explicit_truncation_marker) {
    using namespace mevr_game;wchar_t dir[MAX_PATH]{},path[MAX_PATH]{};
    CHECK(GetTempPathW(MAX_PATH,dir)>0);CHECK(GetTempFileNameW(dir,L"mtt",0,path)!=0);CHECK(DeleteFileW(path));
    HANDLE file=CreateFileW(path,GENERIC_WRITE,FILE_SHARE_READ,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);CHECK(file!=INVALID_HANDLE_VALUE);if(file==INVALID_HANDLE_VALUE)return;
    TutorialTrace trace;TutorialTraceTestAccess::Attach(trace,file);TutorialTraceTestAccess::Row(trace,"{\"kind\":\"before\"}");
    TutorialTraceTestAccess::Row(trace,std::string(16*1024*1024,'x'));CHECK(TutorialTraceTestAccess::Capped(trace));
    TutorialTraceTestAccess::Row(trace,"ignored");std::ifstream input(path,std::ios::binary);std::string first,last,extra;
    CHECK(bool(std::getline(input,first)));CHECK(bool(std::getline(input,last)));CHECK(!std::getline(input,extra));
    CHECK(first=="{\"kind\":\"before\"}");CHECK(last.find("capture_limit")!=std::string::npos&&last.find("true")!=std::string::npos);input.close();CHECK(DeleteFileW(path));
}
