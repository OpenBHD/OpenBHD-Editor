#include "../src/interface.hpp"
#include <cassert>
#include <iostream>

int main(int argc, char **argv) {
  assert(SDL_Init(SDL_INIT_VIDEO));
  {
    Editor app;
    std::vector<unsigned char> b(616 + 176 + 20096 + 16);
    std::copy_n("BMS\x11", 4, b.begin());
    b[168] = 1;
    app.doc.loadBytes(b);
    app.reset();
    Canvas c{1024, 720, std::vector<uint32_t>(1024 * 720)};
    auto draw = [&] { app.draw(c); };
    auto mouse = [&](Uint32 type, int x, int y) {
      SDL_Event ev{};
      ev.type = type;
      if (type == SDL_EVENT_MOUSE_MOTION) {
        ev.motion.x = x;
        ev.motion.y = y;
      } else {
        ev.button.button = SDL_BUTTON_LEFT;
        ev.button.x = x;
        ev.button.y = y;
      }
      app.event(ev);
    };
    auto click = [&](int x, int y) {
      mouse(SDL_EVENT_MOUSE_BUTTON_DOWN, x, y);
      mouse(SDL_EVENT_MOUSE_BUTTON_UP, x, y);
      draw();
    };
    auto key = [&](SDL_Keycode k) {
      SDL_Event ev{};
      ev.type = SDL_EVENT_KEY_DOWN;
      ev.key.key = k;
      app.event(ev);
      draw();
    };
    draw();
    app.action("Heatmaps");
    draw();
    assert(app.atlas.visible() && app.atlas.density(0, 0) == 1);
    auto initial = c.pixels;
    draw();
    assert(initial == c.pixels);
    for (int i = 0; i < 8; i++) {
      key(SDLK_H);
      assert(!app.doc.dirty());
    }
    click(35, 211);
    click(172, 211);
    click(45, 84);
    click(150, 334);
    mouse(SDL_EVENT_MOUSE_BUTTON_DOWN, 628, 364);
    mouse(SDL_EVENT_MOUSE_MOTION, 714, 366);
    mouse(SDL_EVENT_MOUSE_BUTTON_UP, 714, 366);
    draw();
    assert(app.selected() && app.object().x > 10 && app.doc.dirty());
    click(505, 18);
    assert(!app.doc.dirty());
    click(599, 18);
    assert(app.doc.dirty());
    click(20, 333);
    click(323, 104);
    SDL_Event wheel{};
    wheel.type = SDL_EVENT_MOUSE_WHEEL;
    wheel.wheel.y = 1;
    wheel.wheel.mouse_x = 525;
    wheel.wheel.mouse_y = 231;
    app.event(wheel);
    draw();
    click(254, 15);
    click(433, 15);
    key(SDLK_M);
    key(SDLK_ESCAPE);
    assert(!app.atlas.visible());
    app.action("Map editor");
    draw();
    assert(app.atlas.visible());
    key(SDLK_F);
    key(SDLK_RETURN);
    assert(!app.atlas.visible());
  }
  if (argc == 2) {
    Editor app;
    app.loadCampaign(argv[1], "BH01");
    Canvas c{1024, 720, std::vector<uint32_t>(1024 * 720)};
    auto key = [&](SDL_Keycode k) {
      SDL_Event ev{};
      ev.type = SDL_EVENT_KEY_DOWN;
      ev.key.key = k;
      app.event(ev);
      app.draw(c);
    };
    app.action("Benchmark");
    app.draw(c);
    key(SDLK_M);
    key(SDLK_P);
    key(SDLK_T);
    auto report = app.profile.csv();
    assert(report.find("mission,120,") != std::string::npos);
    key(SDLK_ESCAPE);
    app.action("Map editor");
    app.draw(c);
    auto click = [&](int x, int y) {
      SDL_Event e{};
      e.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
      e.button.button = SDL_BUTTON_LEFT;
      e.button.x = x;
      e.button.y = y;
      app.event(e);
      e.type = SDL_EVENT_MOUSE_BUTTON_UP;
      app.event(e);
      app.draw(c);
    };
    click(184, 17);
    assert(app.creating);
    app.newTitle = "Atlas";
    key(SDLK_RETURN);
    assert(app.atlas.visible() && app.doc.objects().size() == 1);
    click(95, 561);
    click(590, 430);
    assert(app.doc.objects().size() == 2);
    click(165, 363);
    click(600, 399);
    assert(app.doc.objects().size() == 3);
  }
  SDL_Quit();
  std::cout << "Atlas selection, object moves, density, fit, zoom and history passed\n";
}
