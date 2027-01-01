#include "../src/interface.hpp"
#include "../src/weather.hpp"
#include <cassert>
#include <set>
#include <iostream>

int main(int argc, char **argv) {
  editor::Document doc;
  std::vector<unsigned char> bytes(616 + 20096 + 16);
  bytes[0] = 'B';
  bytes[1] = 'M';
  bytes[2] = 'S';
  bytes[3] = 17;
  std::copy_n("Day1", 4, bytes.begin() + 220);
  doc.loadBytes(bytes);
  assert(doc.environment() == "day1" && doc.fogDistance() == 0);
  doc.setEnvironment("day1", 500);
  assert(doc.bytes()[220] == 'D' && doc.bytes()[158] == 244 && doc.bytes()[159] == 1);
  doc.undo();
  assert(doc.bytes() == bytes);
  doc.redo();
  assert(doc.fogDistance() == 500);
  doc.setEnvironment("night5", 65535);
  auto old = doc.bytes();
  for (size_t i = 0; i < old.size(); ++i)
    if ((i < 158 || i >= 160) && (i < 220 || i >= 236))
      assert(old[i] == bytes[i]);
  for (int fog : {-1, 1, 65536}) {
    try {
      doc.setEnvironment(fog == 1 ? "../x" : "day2", fog);
      assert(false);
    } catch (const std::runtime_error &) {
    }
    assert(doc.bytes() == old);
  }
  doc.loadBytes(bytes);
  auto game = argc > 1 ? fs::path(argv[1]) : fs::path{};
  WeatherPanel panel;
  View v;
  v.pitch = 5;
  Canvas c{960, 640, std::vector<uint32_t>(960 * 640)};
  auto draw = [&] { v.draw(c, 0, 0, c.w, c.h, doc, -1); };
  panel.open(v, game, doc);
  draw();
  auto before = c.pixels;
  panel.draw(c, colors[0]);
  string notice;
  auto click = [&](int dx, int dy) {
    SDL_Event e{};
    e.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
    e.button.button = SDL_BUTTON_LEFT;
    e.button.x = c.w - 350 + dx;
    e.button.y = 88 + dy;
    bool handled = panel.event(e, v, doc, notice);
    assert(handled);
  };
  auto key = [&](SDL_Keycode code) {
    SDL_Event e{};
    e.type = SDL_EVENT_KEY_DOWN;
    e.key.key = code;
    bool handled = panel.event(e, v, doc, notice);
    assert(handled);
  };
  click(21, 355);
  draw();
#ifdef OPENBHD_ENGINE
  if (!game.empty())
    assert(c.pixels != before);
#endif
  click(21, 355);
  draw();
  assert(c.pixels == before);
  click(88, 215);
  click(123, 260);
  key(SDLK_4);
  key(SDLK_5);
  key(SDLK_0);
  assert(doc.bytes() == bytes);
  key(SDLK_UP);
  key(SDLK_BACKSPACE);
  key(SDLK_DOWN);
  SDL_Event wheel{};
  wheel.type = SDL_EVENT_MOUSE_WHEEL;
  wheel.wheel.mouse_x = c.w - 350 + 150;
  wheel.wheel.mouse_y = 88 + 260;
  wheel.wheel.y = 1;
  bool accepted = panel.event(wheel, v, doc, notice);
  assert(accepted);
  key(SDLK_RETURN);
  assert(doc.environment() == "night1" && doc.fogDistance() == 54);
  doc.undo();
  panel.open(v, game, doc);
  click(88, 215);
  click(89, 260);
  click(237, 260);
  key(SDLK_ESCAPE);
  assert(!panel.visible() && doc.bytes() == bytes);
  draw();
  assert(c.pixels == before);
  panel.open(v, game, doc);
  click(88, 215);
  click(202, 263);
  click(251, 355);
  assert(!panel.visible() && doc.environment() == "night1" && doc.fogDistance() == 10);
  doc.undo();
  panel.sync(v, game, doc);
  draw();
  assert(c.pixels == before && doc.bytes() == bytes);
#ifdef OPENBHD_ENGINE
  if (!game.empty()) {
    std::set<uint32_t> skies;
    for (const auto &name : editor::Document::environments()) {
      WeatherPanel::preview(v, game, name, 0);
      draw();
      skies.insert(c.pixels[120]);
      if (argc > 2 && name == "dawn5") {
        doc.setEnvironment(name, 0);
        panel.open(v, game, doc);
        panel.draw(c, colors[0]);
        std::ofstream(argv[2], std::ios::binary)
            .write(reinterpret_cast<const char *>(c.pixels.data()),
                   c.pixels.size() * 4);
        key(SDLK_ESCAPE);
      }
    }
    std::cout << skies.size() << " distinct sky samples from "
              << editor::Document::environments().size() << " environments\n";
    assert(skies.size() == editor::Document::environments().size());
  }
#endif
  std::cout << "Weather tests passed\n";
}
