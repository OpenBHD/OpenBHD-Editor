#include "../src/model.hpp"
#include "../src/interface.hpp"
#include <cassert>
#include <sstream>
int main() {
  View view;
  editor::Document doc;
  ModelViewer model;
  try {
    model.open(view, doc, 0);
    return 1;
  } catch (const std::runtime_error &) {
  }
  std::vector<unsigned char> b(616 + 176 + 20096 + 16);
  b[0] = 'B';
  b[1] = 'M';
  b[2] = 'S';
  b[3] = 17;
  b[164] = 1;
  b[616] = 9;
  doc.loadBytes(b);
  std::stringstream input;
  auto add = [&](const auto &n) {
    input.write(reinterpret_cast<const char *>(&n), sizeof(n));
  };
  for (int n : {0x31444842, 1, 0, 0, 0, 0, 0, 1, 1, 0})
    add(n);
  input << std::string(6 * 1024 * 1024, 0);
  for (int i = 0; i < 16384; ++i)
    add(0xff224488u);
  add(9);
  add(3);
  for (float point : {-1.f, 1.f, 0.f}) {
    add(point);
    add(0.f);
    add(point == 0 ? 1.f : -1.f);
    for (float f : {0.f, 0.f, 0.f, 0.f, 1.f})
      add(f);
  }
  view.loadStream(input);
  model.open(view, doc, 0);
  Canvas c{960, 640, std::vector<uint32_t>(960 * 640)};
  model.draw(c, colors[0]);
  auto count = [&] {
    return std::count(c.pixels.begin(), c.pixels.end(), 0x884422u);
  };
  auto n = count();
  assert(n > 192 * 192);
  SDL_Event e{};
  e.type = SDL_EVENT_MOUSE_WHEEL;
  e.wheel.y = 1;
  model.event(e);
  model.draw(c, colors[0]);
  assert(count() > n);
  e.type = SDL_EVENT_KEY_DOWN;
  e.key.key = SDLK_T;
  model.event(e);
  model.draw(c, colors[0]);
  assert(count() > 200000 && !doc.dirty());
}
