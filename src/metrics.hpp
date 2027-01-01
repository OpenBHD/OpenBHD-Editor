#pragma once
#include <cstdint>
#include <string>

// Count only consecutive redraws. An idle editor sleeps in SDL_WaitEvent.
class Metrics {
  uint64_t first = 0, last = 0, lastMemory = 0, bytes = 0;
  unsigned frames = 0, rate = 0;

public:
  void sample(uint64_t now);
  std::string text() const;
  unsigned fps() const { return rate; }
};
