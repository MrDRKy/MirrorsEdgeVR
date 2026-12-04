#pragma once
#include <windows.h>
#include <cstdio>
#include <fcntl.h>
#include <io.h>
#include <string>
namespace mevr {
class RunWitnessFile {
 FILE* file_ = nullptr;
 unsigned lines_ = 0;
public:
 RunWitnessFile() = default;
 RunWitnessFile(const RunWitnessFile&) = delete;
 RunWitnessFile& operator=(const RunWitnessFile&) = delete;
 ~RunWitnessFile() { Close(); }
 bool Open(const std::wstring& path) {
  if (file_) return false;
  HANDLE h = CreateFileW(path.c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
  if (h == INVALID_HANDLE_VALUE) return false;
  const int fd = _open_osfhandle(reinterpret_cast<intptr_t>(h), _O_BINARY | _O_WRONLY);
  if (fd < 0) { CloseHandle(h); return false; }
  file_ = _fdopen(fd, "wb");
  if (!file_) { _close(fd); return false; }
  lines_ = 0; return true;
 }
 bool Write(const std::string& line) {
  if (!file_) return false;
  if (std::fwrite(line.data(), 1, line.size(), file_) != line.size() || std::fputc('\n', file_) == EOF) return false;
  return ++lines_ % 10 != 0 || Flush();
 }
 bool Flush() { return file_ && std::fflush(file_) == 0; }
 void Close() { if (file_) { std::fclose(file_); file_ = nullptr; } }
};
}
