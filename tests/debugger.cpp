#include "../src/debugger.hpp"
#include "../src/interface.hpp"
#include <cassert>
#include <iostream>
#ifdef OPENBHD_ENGINE
#include "events.hpp"
#endif
int main(int argc, char **argv) {
  Debugger debug;
  assert(!debug.visible() && !debug.playing() && !debug.ticks());
  debug.close();
#ifdef OPENBHD_ENGINE
  if (argc < 2)
    return 0;
  fs::path game = argv[1];
  editor::Document doc;
  doc.loadBytes(bhd::member(game / "localres.pff", "spbhd_01.bms"));
  auto bytes = bhd::member(game / "localres.pff", "spbhd_01.wac");
  debug.open(game, "BH01", doc, string(bytes.begin(), bytes.end()), {});
  Canvas c{960, 640, std::vector<uint32_t>(960 * 640)};
  auto draw = [&] { debug.draw(c, colors[4]); };
  auto key = [&](SDL_Keycode key) {
    SDL_Event e{};
    e.type = SDL_EVENT_KEY_DOWN;
    e.key.key = key;
    debug.event(e);
  };
  auto click = [&](int x, int y) {
    SDL_Event e{};
    e.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
    e.button.button = SDL_BUTTON_LEFT;
    e.button.x = x;
    e.button.y = y;
    debug.event(e);
  };
  auto type = [&](const char *s) {
    SDL_Event e{};
    e.type = SDL_EVENT_TEXT_INPUT;
    e.text.text = s;
    debug.event(e);
  };
  draw();
  click(120, 401);
  type("5");
  click(185, 401);
  for (int i = 0; i < 4; i++)
    key(SDLK_DOWN);
  key(SDLK_F9);
  for (int i = 4; i < 35; i++)
    key(SDLK_DOWN);
  click(452, 42);
  type("150");
  click(520, 45);
  draw();
  assert(debug.ticks() == 100 && !debug.playing());
  if (argc == 3) {
    std::ofstream output(fs::path(argv[2]) / "debug.raw", std::ios::binary);
    output.write(reinterpret_cast<const char *>(c.pixels.data()),
                 c.pixels.size() * 4);
  }
  key(SDLK_F10);
  assert(debug.ticks() == 101);
  click(110, 45);
  assert(debug.ticks() == 0);
  key(SDLK_SPACE);
  assert(debug.playing());
  SDL_Delay(56);
  debug.tick();
  assert(debug.ticks() > 0);
  key(SDLK_SPACE);
  assert(!debug.playing());
  key(SDLK_ESCAPE);
  assert(!debug.visible() && !doc.dirty());
  std::cout << "Mission debugger, event breakpoint and playback passed\n";
#else
  (void)argc;
  (void)argv;
#endif
}
