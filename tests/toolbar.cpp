#include "../src/interface.hpp"
#include "../src/icons.hpp"
#include <cassert>
#include <iostream>
#include <random>

int main() {
  auto folder = fs::temp_directory_path() /
                ("openbhd-toolbar-" + to_string(std::random_device{}()));
  if (!fs::create_directory(folder))
    throw std::runtime_error("Toolbar test setup failed");
  struct Cleanup {
    fs::path p;
    ~Cleanup() {
      std::error_code ec;
      fs::remove_all(p, ec);
    }
  } cleanup{folder};
  auto pref = folder / "appearance.txt";
  auto file = folder / "toolbar.txt";
  Canvas c{960, 640, std::vector<uint32_t>(960 * 640)};
  Toolbar t;
  t.load(pref);
  auto slots = [&] {
    auto values = t.slots(c);
    int edge = 4;
    for (auto &item : values) {
      assert(item.x >= edge && item.w >= 29 && hasIcon(item.name));
      edge = item.x + item.w;
    }
    assert(edge < c.w - 35);
    return values;
  };
  auto key = [&](SDL_Keycode code, bool ctrl = false) {
    SDL_Event e{};
    e.type = SDL_EVENT_KEY_DOWN;
    e.key.key = code;
    e.key.mod = ctrl ? SDL_KMOD_CTRL : 0;
    t.event(e);
  };
  auto click = [&](int x, int y, int dy = 0) {
    SDL_Event e{};
    e.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
    e.button.button = SDL_BUTTON_LEFT;
    e.button.x = x;
    e.button.y = y;
    t.event(e);
    if (dy) {
      e.type = SDL_EVENT_MOUSE_MOTION;
      e.motion.state = SDL_BUTTON_LMASK;
      e.motion.y = y + dy;
      t.event(e);
    }
    e.type = SDL_EVENT_MOUSE_BUTTON_UP;
    t.event(e);
  };
  assert(!t.visible() && slots().size() == 17);
  t.open();
  for (int theme : {0, 4, 5})
    t.draw(c, colors[theme], theme >= 4);
  click(260, 104, 53);
  key(SDLK_RETURN);
  t.load(pref);
  assert(slots()[0].name == "Save" && slots()[2].name == "Open");
  t.open();
  t.draw(c, colors[0], false);
  click(198, 104);
  click(680, 278);
  key(SDLK_RETURN);
  t.load(pref);
  assert(slots().size() == 16 && slots()[0].name == "Undo");
  for (auto &item : slots())
    assert(item.w == 29);
  t.open();
  key(SDLK_DOWN, true);
  key(SDLK_DOWN);
  key(SDLK_HOME, true);
  key(SDLK_SPACE);
  key(SDLK_ESCAPE);
  assert(!t.visible() && slots()[0].name == "Undo");
  t.open();
  t.draw(c, colors[4], true);
  click(665, 308);
  key(SDLK_RETURN);
  t.load(pref);
  assert(slots().size() == 17 && slots()[0].name == "Open");
  t.open();
  t.draw(c, colors[0], false);
  key(SDLK_END);
  for (int i = 0; i < 12; ++i) {
    key(SDLK_SPACE);
    key(SDLK_UP);
  }
  t.draw(c, colors[5], true);
  key(SDLK_RETURN);
  for (int w : {960, 1024, 1150, 1280, 1366, 1440, 1920}) {
    c.w = w;
    assert(slots().size() == 28);
  }
  c.w = 960;
  t.open();
  t.draw(c, colors[5], true);
  click(588, 100, 386);
  c = {1920, 1080, std::vector<uint32_t>(1920 * 1080)};
  t.draw(c, colors[4], true);
  assert(slots().size() == 28);
  key(SDLK_HOME);
  key(SDLK_PAGEDOWN);
  key(SDLK_PAGEUP);
  c = {960, 640, std::vector<uint32_t>(960 * 640)};
  t.draw(c, colors[0], false);
  click(726, 593);
  assert(!t.visible() && slots().size() == 28);
  std::ifstream persisted(file);
  string row;
  std::getline(persisted, row);
  while (std::getline(persisted, row))
    assert(row.size() > 2 && hasIcon(row.substr(2)));
  std::ofstream(file) << "BHDToolbar1 auto\n+ Open\n+ Open\n";
  t.load(pref);
  assert(slots().size() == 17);
  std::ofstream(file) << "BHDToolbar1 auto\n+ Exit\n";
  t.load(pref);
  assert(slots().size() == 17);
  std::ofstream(file) << "BHDToolbar1 auto\n+ Open\n";
  t.load(pref);
  t.open();
  key(SDLK_SPACE);
  key(SDLK_RETURN);
  assert(slots().size() == 1);
  fs::remove(file);
  fs::create_directory(file);
  t.open();
  key(SDLK_RETURN);
  assert(t.visible());
  t.draw(c, colors[0], false);
  key(SDLK_ESCAPE);
  assert(!t.visible());
  std::cout << "Toolbar editing, persistence, resizing and validation passed\n";
}
