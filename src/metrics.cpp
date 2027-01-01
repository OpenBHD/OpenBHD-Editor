#include "metrics.hpp"
#include <cstdio>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <psapi.h>
#elif defined(__linux__)
#include <unistd.h>
#endif
namespace {
uint64_t resident() {
#ifdef _WIN32
  PROCESS_MEMORY_COUNTERS counters{};
  if (GetProcessMemoryInfo(GetCurrentProcess(), &counters, sizeof counters))
    return counters.WorkingSetSize;
#elif defined(__linux__)
  // procfs is kernel memory. No profiling log or physical disk access.
  if (auto f = std::fopen("/proc/self/statm", "r")) {
    unsigned long pages = 0;
    auto ok = std::fscanf(f, "%*s %lu", &pages);
    std::fclose(f);
    auto size = sysconf(_SC_PAGESIZE);
    if (ok == 1 && size > 0)
      return uint64_t(pages) * size;
  }
#endif
  return 0;
}
} // namespace
void Metrics::sample(uint64_t now) {
  if (!lastMemory || now - lastMemory >= 1000) {
    lastMemory = now;
    bytes = resident();
  }
  if (!last || now - last > 500) {
    first = now;
    frames = rate = 0;
  } else {
    ++frames;
    auto elapsed = now - first;
    if (elapsed >= 250) {
      rate = unsigned((1000ULL * frames + elapsed / 2) / elapsed);
      first = now;
      frames = 0;
    }
  }
  last = now;
}
std::string Metrics::text() const {
  return (rate ? std::to_string(rate) : "--") + " FPS     " +
         (bytes ? std::to_string((bytes + 524288) / 1048576) : "--") + " MiB";
}
