#include "../src/interface.hpp"
#ifdef OPENBHD_ENGINE
#include "routes.hpp"
#endif
#include <cassert>
#include <iostream>
using editor::Property;
template <class F> void reject(F fn) {
  try {
    fn();
    assert(false);
  } catch (const std::exception &) {
  }
}
int main() {
  assert(SDL_Init(SDL_INIT_VIDEO));
  {
    Editor e;
    auto &d = e.doc;
    std::vector<unsigned char> b(616 + 176 * 4 + 20096 + 16);
    std::copy_n("BMS\x11", 4, b.begin());
    b[164] = 1;
    b[172] = 3;
    auto put = [&](int i, int value) {
      b[i] = value & 255;
      b[i + 1] = value >> 8;
    };
    put(616, 6284);
    b[624] = 19;
    b[616 + 72] = 4;
    b[616 + 73] = 1;
    for (int j = 1; j <= 3; j++) {
      int i = 616 + 176 * j;
      put(i, 6005);
      b[i + 8] = j;
      b[i + 73] = 1;
      b[i + 74] = j - 1;
      put(i + 18, (j - 2) * 10);
      put(i + 22, 5);
      put(i + 28, 3);
    }
    b[616 + 176 * 4 + 136] = 1;
#ifdef OPENBHD_ENGINE
    // A private BMS checks the actual event dispatcher, including delay units.
    {
      auto data = b;
      data.insert(data.begin() + 616 + 4 * 176, 176, 0);
      data[172] = 4;
      data[616 + 4 * 176] = 6001 & 255;
      data[617 + 4 * 176] = 6001 >> 8;
      data[624 + 4 * 176] = 120;
      std::copy_n("h_apache", 8, data.begin() + 616 + 109);
      editor::Document trial;
      trial.loadBytes(std::move(data));
      editor::EventData launch;
      launch.flags = 2;
      launch.actions.push_back({0, 23, 0, 19, 40, -1, -1, 0});
      trial.replaceEventData(0, launch);
      trial.arrivalSpeed(1, false, 19, 24, 3);
      auto mission = bhd::parse(trial.bytes(), "BH01");
      bhd::EventRuntime events(mission);
      bhd::RouteRuntime routes(mission);
      bhd::Player player(mission.start);
      int stopped = 0;
      bool running = false, resumed = false;
      for (int i = 0; i < 600; i++) {
        routes.step(1. / 60, player, events);
        if (routes.speed(0) == 40)
          running = true;
        if (running && routes.speed(0) == 0)
          ++stopped;
        if (routes.speed(0) == 24) {
          resumed = true;
          break;
        }
      }
      assert(running && resumed && stopped == 180);
    }
#endif
    d.loadBytes(b);
    e.reset();
    auto original = d.bytes();
    d.arrivalSpeed(2, true, 4, 41, 8);
    assert(d.events() == 2);
    auto start = d.eventData(0), end = d.eventData(1);
    assert((start.triggers.at(0) == editor::Record{0, 1, 7, 4, 1, 1, -1, 0}));
    assert((start.actions.at(0) == editor::Record{0, 11, 0, 4, 0, -1, -1, 0}));
    assert(end.delay == 8 * 4194304 && end.actions.at(0)[4] == 41);
    reject([&] { d.arrivalSpeed(2, true, 4, 20); });
    d.undo();
    assert(d.bytes() == original);
    reject([&] { d.arrivalSpeed(0, true, 4, 30); });
    reject([&] { d.arrivalSpeed(1, false, 19, 0, 1); });
    reject([&] { d.arrivalSpeed(1, false, 19, 20, 512); });
    reject([&] { d.routeSettings(3, -1, true); });
    d.routeSettings(2, 13, true);
    assert(d.routeLoops(1) && d.property(2, Property::Radius) == 13);
    d.undo();
    assert(d.bytes() == original);
    View v;
    v.top = true;
    Canvas c{1024, 720, std::vector<uint32_t>(1024 * 720)};
    auto render = [&] {
      v.draw(c, 0, 0, c.w, c.h, d, 1);
      return c.pixels;
    };
    auto pixels = render();
    v.routeLines = false;
    auto plain = render();
    assert(plain != pixels);
    v.routeLines = true;
    assert(render() == pixels);
    d.routeSettings(1, 3, true);
    assert(render() != pixels);
    d.undo();
    auto draw = [&] { e.draw(c); };
    auto click = [&](int x, int y) {
      SDL_Event ev{};
      ev.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
      ev.button.button = SDL_BUTTON_LEFT;
      ev.button.x = x;
      ev.button.y = y;
      e.event(ev);
      draw();
    };
    auto key = [&](SDL_Keycode code) {
      SDL_Event ev{};
      ev.type = SDL_EVENT_KEY_DOWN;
      ev.key.key = code;
      e.event(ev);
      draw();
    };
    draw();
    e.action("Waypoints");
    draw();
    assert(e.routeEditor.visible() && e.sel == 1);
    key(SDLK_DOWN);
    assert(e.sel == 2);
    click(279, 395);
    assert(d.property(2, Property::Radius) == 4);
    click(35, 425);
    assert(d.routeLoops(1));
    click(280, 526);
    click(280, 526);
    click(46, 648);
    assert(d.events() == 2);
    assert(d.eventData(0).actions.at(0)[1] == 23);
    click(210, 12);
    assert(!d.events());
    click(330, 12);
    click(512, 365);
    assert(d.objects().size() == 5);
    key(SDLK_ESCAPE);
    click(410, 12);
    click(620, 310);
    click(690, 15);
    assert(d.objects().size() == 4);
    click(990 + 13, 13);
    assert(!e.routeEditor.visible());
  }
  SDL_Quit();
  std::cout << "Route overlays, waypoint editing, wait and resume checks passed\n";
}
