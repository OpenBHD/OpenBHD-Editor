#pragma once
#include <algorithm>
#include <cerrno>
#include <filesystem>
#include <functional>
#include <random>
#include <stdexcept>
#include <string>
#include <vector>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <fcntl.h>
#include <unistd.h>
#endif

namespace storage {
namespace fs = std::filesystem;
inline std::string reason(std::error_code ec) {
#ifdef _WIN32
  if (ec.category() == std::system_category()) {
    if (ec.value() == ERROR_DISK_FULL || ec.value() == ERROR_HANDLE_DISK_FULL)
      return "Disk full. Free space or save on another drive.";
    if (ec.value() == ERROR_SHARING_VIOLATION || ec.value() == ERROR_LOCK_VIOLATION)
      return "File in use. Close other programs using it and try again.";
  }
#else
  if (ec.value() == EDQUOT)
    return "Storage quota exceeded. Free space or choose another drive.";
#endif
  if (ec == std::errc::no_space_on_device)
    return "Disk full. Free space or save on another drive.";
  if (ec == std::errc::permission_denied || ec == std::errc::read_only_file_system)
    return "Access denied. Choose a writable folder.";
  if (ec == std::errc::no_such_file_or_directory || ec == std::errc::not_a_directory)
    return "Folder missing. Reconnect the drive or choose another folder.";
  if (ec == std::errc::file_too_large)
    return "File size limit reached. Choose a drive with a larger file limit.";
  return ec.message();
}
[[noreturn]] inline void fail(const fs::path &p, std::error_code ec) {
  throw std::runtime_error("Cannot save " + p.filename().u8string() + ". " +
                           reason(ec));
}
inline void discard(const fs::path &path) {
  std::error_code ec;
  fs::remove(path, ec);
}
inline void stage(const fs::path &path, const fs::path &tmp, const char *data,
                  size_t size) {
  std::error_code ec;
#ifdef _WIN32
  auto error = [] {
    return std::error_code(int(GetLastError()), std::system_category());
  };
  HANDLE h = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW,
                         FILE_ATTRIBUTE_NORMAL, nullptr);
  if (h == INVALID_HANDLE_VALUE)
    fail(path, error());
  while (size) {
    DWORD n = 0;
    if (!WriteFile(h, data, DWORD(std::min<size_t>(size, 1 << 20)), &n, nullptr)) {
      ec = error();
      break;
    }
    if (!n) {
      ec = std::make_error_code(std::errc::io_error);
      break;
    }
    data += n;
    size -= n;
  }
  if (!ec && !FlushFileBuffers(h))
    ec = error();
  if (!CloseHandle(h) && !ec)
    ec = error();
#else
  auto error = [] { return std::error_code(errno, std::generic_category()); };
  int fd = ::open(tmp.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0600);
  if (fd < 0)
    fail(path, error());
  while (size) {
    auto n = ::write(fd, data, std::min<size_t>(size, 1 << 20));
    if (n < 0 && errno == EINTR)
      continue;
    if (n <= 0) {
      ec = n < 0 ? error() : std::make_error_code(std::errc::io_error);
      break;
    }
    data += n;
    size -= size_t(n);
  }
  if (!ec)
    while (::fsync(fd) < 0) {
      if (errno == EINTR)
        continue;
      ec = error();
      break;
    }
  if (::close(fd) < 0 && !ec)
    ec = error();
#endif
  if (ec) {
    discard(tmp);
    fail(path, ec);
  }
}
inline std::error_code replace(const fs::path &from, const fs::path &to) {
#ifdef _WIN32
  if (!MoveFileExW(from.c_str(), to.c_str(),
                   MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
    return {int(GetLastError()), std::system_category()};
#else
  if (::rename(from.c_str(), to.c_str()) != 0)
    return {errno, std::generic_category()};
#endif
  return {};
}
} // namespace storage

// Stage every related file before publishing any. Save flags change only after
// the last rename. No persistent journal, so a power loss can split a batch.
class SaveBatch {
  using Path = std::filesystem::path;
  struct Entry {
    Path target, temp, backup;
    bool staged = false, backed = false, installed = false;
  };
  std::vector<Entry> files;
  std::vector<std::function<void()>> updates;

public:
  SaveBatch() = default;
  SaveBatch(const SaveBatch &) = delete;
  SaveBatch &operator=(const SaveBatch &) = delete;
  ~SaveBatch() {
    for (auto &f : files) {
      if (f.staged)
        storage::discard(f.temp);
      if (f.backed)
        storage::discard(f.backup);
    }
  }
  template <class Data> void add(const Path &path, const Data &b) {
    static_assert(sizeof(*b.data()) == 1);
    namespace fs = std::filesystem;
    auto status = fs::symlink_status(path);
    if (fs::exists(status) && !fs::is_regular_file(status))
      throw std::runtime_error("Choose a regular file for " +
                               path.filename().u8string());
    for (const auto &f : files)
      if (f.target == path)
        throw std::runtime_error("Duplicate save destination");
    auto base = path;
    base += "." + std::to_string(std::random_device{}());
    files.push_back({path, Path(base) += ".tmp", Path(base) += ".bak"});
    auto &f = files.back();
    storage::stage(path, f.temp, reinterpret_cast<const char *>(b.data()), b.size());
    f.staged = true;
  }
  void after(std::function<void()> update) { updates.push_back(std::move(update)); }
  void commit() {
    namespace fs = std::filesystem;
    if (files.size() > 1)
      for (auto &f : files) {
        auto status = fs::symlink_status(f.target);
        if (!fs::exists(status))
          continue;
        if (!fs::is_regular_file(status))
          throw std::runtime_error("Save destination changed");
        std::error_code ec;
        fs::create_hard_link(f.target, f.backup, ec);
        if (ec && ec != std::errc::file_exists) {
          fs::copy_file(f.target, f.backup, fs::copy_options::none, ec);
        }
        if (ec)
          storage::fail(f.target, ec);
        f.backed = true;
      }
    for (auto &f : files) {
      auto ec = storage::replace(f.temp, f.target);
      if (ec) {
        bool recovered = true;
        for (auto &prev : files) {
          if (!prev.installed)
            break;
          if (prev.backed) {
            if (storage::replace(prev.backup, prev.target))
              recovered = false;
            prev.backed = false; // Retain the backup if restoration failed.
          } else {
            std::error_code err;
            fs::remove(prev.target, err);
            if (err)
              recovered = false;
          }
        }
        if (!recovered)
          throw std::runtime_error("Save interrupted. Check the mission folder for "
                                   ".bak files before retrying.");
        storage::fail(f.target, ec);
      }
      f.staged = false;
      f.installed = true;
    }
    for (auto &update : updates)
      update();
  }
};

template <class Data>
inline void writeAtomic(const std::filesystem::path &path, const Data &b,
                        SaveBatch *batch = nullptr) {
  if (batch)
    return batch->add(path, b);
  SaveBatch one;
  one.add(path, b);
  one.commit();
}
template <class F> inline void onSaved(SaveBatch *batch, F fn) {
  if (batch)
    batch->after(std::move(fn));
  else
    fn();
}
