#pragma once
#include <filesystem>
#include <random>
#include <stdexcept>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <fcntl.h>
#include <unistd.h>
#endif

// Write beside the destination, never truncate an existing document.
template <class Data>
inline void writeAtomic(const std::filesystem::path &path, const Data &b) {
  auto checkFile = [](bool ok, const char *message) {
    if (!ok)
      throw std::runtime_error(message);
  };
  namespace fs = std::filesystem;
  auto status = fs::symlink_status(path);
  checkFile(!fs::exists(status) || fs::is_regular_file(status),
            "Select a regular file");
  auto tmp = path;
  tmp += "." + std::to_string(std::random_device{}()) + ".tmp";
#ifdef _WIN32
  HANDLE file = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW,
                            FILE_ATTRIBUTE_NORMAL, nullptr);
  checkFile(file != INVALID_HANDLE_VALUE, "Cannot create temporary mission");
  DWORD written = 0;
  bool ok = WriteFile(file, b.data(), DWORD(b.size()), &written, nullptr) &&
            written == b.size() && FlushFileBuffers(file);
  ok = CloseHandle(file) && ok;
  if (ok && MoveFileExW(tmp.c_str(), path.c_str(),
                        MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
    return;
  DeleteFileW(tmp.c_str());
#else
  int file = ::open(tmp.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0600);
  checkFile(file >= 0, "Cannot create temporary mission");
  bool ok = ::write(file, b.data(), b.size()) == ssize_t(b.size()) &&
            ::fsync(file) == 0;
  ok = ::close(file) == 0 && ok;
  if (ok && ::rename(tmp.c_str(), path.c_str()) == 0)
    return;
  ::unlink(tmp.c_str());
#endif
  throw std::runtime_error("Cannot save mission. Original file unchanged.");
}
