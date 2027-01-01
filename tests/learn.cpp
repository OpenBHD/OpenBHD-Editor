#include "../src/learn.hpp"
#include "../src/interface.hpp"
#include <cassert>
#include <iostream>
int main(int argc, char **argv) {
  assert(argc == 2);
  fs::path prefs = fs::path(argv[1]) / "appearance.txt";
  Learn learn;
  learn.start(prefs, false);
  assert(!learn.visible());
  learn.start(prefs, true);
  assert(learn.modal());
  Canvas c{960, 640, std::vector<uint32_t>(960 * 640)};
  string notice;
  auto click = [&](int x, int y) {
    learn.draw(c, colors[4]);
    SDL_Event e{};
    e.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
    e.button.button = SDL_BUTTON_LEFT;
    e.button.x = x;
    e.button.y = y;
    return learn.event(e, notice);
  };
  auto key = [&](SDL_Keycode code) {
    SDL_Event e{};
    e.type = SDL_EVENT_KEY_DOWN;
    e.key.key = code;
    return learn.event(e, notice);
  };
  assert(click(20, 30) && learn.modal());
  assert(key(SDLK_DOWN) && key(SDLK_RETURN) && !learn.modal());
  assert(!click(20, 30));
  assert(!key(SDLK_ESCAPE));
  assert(click(880, 570));
  assert(click(610, 570));
  assert(!learn.visible());
  learn.start(prefs, true);
  assert(!learn.visible());
  learn.open(false);
  assert(key(SDLK_RETURN));
  assert(click(770, 570));
  for (int i = 0; i < 4; i++) {
    assert(learn.visible());
    assert(click(880, 570));
  }
  assert(!learn.visible() && notice.find("Lesson complete") != string::npos);
  learn.open(true);
  assert(key(SDLK_SPACE) && key(SDLK_ESCAPE));
  learn.start(prefs, true);
  assert(learn.modal());
  for (int i = 0; i < 7; i++) {
    learn.open(false);
    assert(click(400, 200 + 28 * i));
    assert(click(660, 490));
    for (int j = 0; j < 4; j++) {
      assert(learn.visible());
      assert(click(880, 570));
    }
  }
  std::ofstream(prefs.parent_path() / "tutorials.txt") << "1 8 10 0";
  learn.start(prefs, true);
  assert(learn.modal());
  std::cout << "Tutorials, progress, welcome and resume passed\n";
}
