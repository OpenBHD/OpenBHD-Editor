#include "../src/atomic.hpp"
#include <cassert>
#include <fstream>
#include <iostream>
#ifndef _WIN32
#include <csignal>
#include <sys/resource.h>
#endif
#ifdef INJECT_STORAGE_FAILURES
// Fail only the test executable's explicitly armed file operation.
static bool full, interrupted, flushFailure;
extern "C" ssize_t __real_write(int, const void *, size_t);
extern "C" int __real_fsync(int);
extern "C" ssize_t __wrap_write(int fd, const void *data, size_t n) {
  if (fd > 2 && (full || interrupted)) {
    errno = full ? ENOSPC : EINTR;
    full = interrupted = false;
    return -1;
  }
  return __real_write(fd, data, n);
}
extern "C" int __wrap_fsync(int fd) {
  if (flushFailure) {
    flushFailure = false;
    errno = ENOSPC;
    return -1;
  }
  return __real_fsync(fd);
}
#endif
namespace fs = std::filesystem;

static std::string read(const fs::path &p) {
  std::ifstream in(p, std::ios::binary);
  return std::string(std::istreambuf_iterator<char>(in), {});
}
template <class F> static std::string rejected(F operation) {
  try {
    operation();
  } catch (const std::exception &e) {
    return e.what();
  }
  throw std::runtime_error("Expected write failure");
}
int main() {
  auto root = fs::temp_directory_path() /
              ("obhd-test-" + std::to_string(std::random_device{}()));
  if (!fs::create_directory(root))
    return 1;
  auto a = root / "map.bms", b = root / "map.land", c = root / "map.cine";
  std::string old = "original", next = "updated";
  writeAtomic(a, old);
  writeAtomic(b, old);
  bool updated = false;
  assert(storage::reason(std::make_error_code(std::errc::no_space_on_device))
             .find("Disk full") != std::string::npos);
  assert(rejected([&] {
           writeAtomic(root / "missing" / "name", next);
         }).find("Folder missing") != std::string::npos);
  rejected([&] { writeAtomic(root, next); });
  rejected([&] {
    SaveBatch batch;
    batch.add(a, next);
    batch.add(a, next);
  });
#ifndef _WIN32
#ifdef INJECT_STORAGE_FAILURES
  interrupted = true;
  writeAtomic(a, old);
  assert(!interrupted);
  for (bool onFlush : {false, true}) {
    auto msg = rejected([&] {
      SaveBatch batch;
      batch.add(a, next);
      batch.after([&] { updated = true; });
      full = !onFlush;
      flushFailure = onFlush;
      batch.add(b, next);
      batch.commit();
    });
    assert(msg.find("Disk full") != std::string::npos);
    assert(!updated && read(a) == old && read(b) == old);
  }
#endif
  auto link = root / "link";
  fs::create_symlink(a, link);
  rejected([&] { writeAtomic(link, next); });
  fs::remove(link);
  struct rlimit previous{};
  if (getrlimit(RLIMIT_FSIZE, &previous) == 0 && previous.rlim_cur > 1024) {
    auto signal = std::signal(SIGXFSZ, SIG_IGN);
    struct rlimit limit{1024, previous.rlim_max};
    if (setrlimit(RLIMIT_FSIZE, &limit))
      return 1;
    auto msg = rejected([&] {
      SaveBatch batch;
      batch.add(a, next);
      batch.after([&] { updated = true; });
      batch.add(b, std::string(8192, 'x'));
      batch.commit();
    });
    if (setrlimit(RLIMIT_FSIZE, &previous))
      return 1;
    std::signal(SIGXFSZ, signal);
    assert(msg.find("size limit") != std::string::npos);
  }
#endif
  assert(!updated && read(a) == old && read(b) == old);
  rejected([&] {
    SaveBatch batch;
    batch.add(a, next);
    batch.add(c, next);
    batch.add(b, next);
    batch.after([&] { updated = true; });
    for (auto &item : fs::directory_iterator(root))
      if (item.path().filename().string().find("map.land.") == 0)
        fs::remove(item.path());
    batch.commit();
  });
  assert(!updated && read(a) == old && read(b) == old && !fs::exists(c));
  assert(std::distance(fs::directory_iterator(root), fs::directory_iterator{}) == 2);
  {
    SaveBatch batch;
    batch.add(a, next);
    batch.add(b, next);
    batch.after([&] { updated = true; });
    batch.commit();
  }
  assert(updated && read(a) == next && read(b) == next);
  fs::remove(a);
  fs::remove(b);
  fs::remove(root);
  std::cout << "Short writes, missing folders, multi-file rollback and retry passed\n";
}
