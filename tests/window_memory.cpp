#include "../src/window_memory.hpp"
#include <cassert>
#include <iostream>

int main() {
  auto root = std::filesystem::temp_directory_path() /
              ("monitors-" + std::to_string(std::random_device{}()));
  assert(std::filesystem::create_directory(root));
  auto path = root / "windows.txt";
  windows::Memory memory;
  memory.load(path);
  for (int i = 0; i < 4; ++i) {
    auto &s = memory.slots[i];
    s = {880 + i,        600 + i, -1700 + i, 184 + i, {-1920, 0, 1920, 1080},
         "Screen \"2\"", i == 2,  i > 0};
    auto r = s.fit(s.monitor, 480, 320, 4096);
    assert(r.x == s.x && r.y == s.y && r.w == s.width && r.h == s.height);
    auto small = s.fit({0, 0, 800, 600}, 480, 320, 4096);
    assert(small.x == 0 && small.y == 0 && small.w == 800 && small.h == 600);
  }
  memory.save();
  auto stamp = std::filesystem::last_write_time(path);
  windows::Memory copy;
  copy.load(path);
  assert(copy.encode() == memory.encode());
  copy.save();
  assert(std::filesystem::last_write_time(path) == stamp);
  for (auto bad :
       {"windows1\n123", "windows1\n99999999 2 3 4 5 6 7 8 0 1 test", "old-version"}) {
    std::ofstream(path) << bad;
    copy.load(path);
    assert(!copy.slots[1].open && copy.slots[0].width == 0);
  }
  std::mt19937 rng(614);
  for (int i = 0; i < 10000; ++i) {
    auto s = memory.slots[i % 4];
    s.x = int(rng() % 32768) - 16384;
    s.y = int(rng() % 32768) - 16384;
    SDL_Rect target{int(rng() % 8000) - 4000, int(rng() % 4000) - 2000,
                    480 + int(rng() % 7200), 320 + int(rng() % 4000)};
    auto r = s.fit(target, 480, 320, 4096);
    assert(r.x >= target.x && r.y >= target.y && r.x + r.w <= target.x + target.w &&
           r.y + r.h <= target.y + target.h);
  }
  std::filesystem::remove(path);
  std::filesystem::remove(root);
  std::cout << "Monitor layout, missing displays, bounded restore and unchanged "
               "profiles passed\n";
}
