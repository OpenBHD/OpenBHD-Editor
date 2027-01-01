#include "../src/areas.hpp"
#include "../src/interface.hpp"
#include <cassert>
#include <iostream>

int main() {
  editor::Document doc;
  std::vector<unsigned char> raw(616 + 20096 + 16);
  raw[0] = 'B';
  raw[1] = 'M';
  raw[2] = 'S';
  raw[3] = 17;
  doc.loadBytes(raw);
  View scene;
  scene.focus(15, -20, 0);
  Areas panel;
  panel.open(doc, scene);
  Canvas c{960, 640, std::vector<uint32_t>(960 * 640)};
  auto draw = [&] { panel.draw(c, colors[4], true); };
  auto mouse = [&](int x, int y, bool down = true) {
    SDL_Event e{};
    e.type = down ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
    e.button.button = SDL_BUTTON_LEFT;
    e.button.x = x;
    e.button.y = y;
    return panel.event(e);
  };
  auto text = [&](const char *s) {
    SDL_Event e{};
    e.type = SDL_EVENT_TEXT_INPUT;
    e.text.text = s;
    panel.event(e);
  };
  auto key = [&](SDL_Keycode key, SDL_Keymod mod = 0) {
    SDL_Event e{};
    e.type = SDL_EVENT_KEY_DOWN;
    e.key.key = key;
    e.key.mod = mod;
    return panel.event(e);
  };
  draw();
  assert(!panel.dirty() && !doc.dirty());
  mouse(65, 54);
  assert(panel.dirty());
  mouse(780, 57);
  mouse(326, 91);
  text("-8.25");
  key(SDLK_TAB);
  text("12.5");
  key(SDLK_RETURN, SDL_KMOD_CTRL);
  assert(!panel.dirty() && doc.areas() == 1);
  auto row = doc.area(0);
  assert(row[0] == 1 && row[1] == -540672 && row[2] == 819200 && row[7] == 2);
  assert(row[3] == -25 * 65536 && row[4] == -15 * 65536);
  draw();
  mouse(65, 54);
  mouse(360, 52);
  text("1");
  assert(!panel.commitPending() && panel.dirty() && doc.areas() == 1);
  mouse(360, 52);
  text("2");
  mouse(330, 90);
  text("40000");
  assert(!panel.commitPending());
  mouse(730, 610);
  assert(!panel.dirty() && doc.areas() == 1);
  draw();
  mouse(65, 54);
  draw();
  mouse(445, 306);
  mouse(706, 488, false);
  mouse(865, 614);
  assert(doc.areas() == 2 && !panel.dirty());
  auto second = doc.area(1);
  assert(second[0] == 2 && second[1] < second[2] && second[3] < second[4]);
  assert(second[1] != row[1] && second[7] == 0);
  draw();
  mouse(65, 85);
  mouse(458, 171);
  assert(scene.x == 2.125 && scene.y == -20);
  assert(mouse(937, 15));
  assert(key(SDLK_ESCAPE));
  doc.undo();
  assert(doc.areas() == 1 && doc.area(0) == row);
  doc.undo();
  assert(doc.bytes() == raw);
  panel.open(doc, scene);
  c = {1440, 900, std::vector<uint32_t>(1440 * 900)};
  panel.draw(c, colors[0], false);
  assert(!panel.dirty());
  std::cout << "Area edit, validation, map gestures and undo passed\n";
}
