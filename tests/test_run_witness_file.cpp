#include "harness.hpp"
#include "../core/run_witness_file.hpp"
#include <windows.h>
#include <string>
TEST(run_witness_file_preserves_existing_and_flushes_samples) {
 wchar_t dir[MAX_PATH] = {}; CHECK(GetTempPathW(MAX_PATH, dir) > 0);
 const std::wstring path = std::wstring(dir) + L"mevr_run_witness_" + std::to_wstring(GetCurrentProcessId()) + L"_" + std::to_wstring(GetTickCount64()) + L".log";
 mevr::RunWitnessFile first, second;
 CHECK(first.Open(path)); CHECK(first.Write("pre 1")); CHECK(first.Write("post 1")); CHECK(first.Flush());
 CHECK(!second.Open(path));
 FILE* f = _wfopen(path.c_str(), L"rb"); CHECK(f != nullptr);
 if (f) { char buf[64] = {}; const size_t n = fread(buf, 1, sizeof(buf)-1, f); fclose(f); CHECK(std::string(buf, n) == "pre 1\npost 1\n"); }
 first.Close(); CHECK(DeleteFileW(path.c_str()) != 0);
}
