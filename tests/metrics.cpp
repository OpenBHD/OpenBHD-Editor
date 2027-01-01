#include "../src/metrics.hpp"
#include <cassert>
int main() {
  Metrics m;
  for (int i = 0; i <= 50; ++i)
    m.sample(100 + i * 20);
  assert(m.fps() == 50);
  assert(m.text().find("50 FPS") == 0);
  m.sample(1700);
  assert(!m.fps());
  for (int i = 0; i <= 10; ++i)
    m.sample(1700 + i * 50);
  assert(m.fps() == 20);
}
