#include "../src/interface.hpp"
#include <cassert>
#include <iostream>

// A synthetic object partition with more distinct pieces than one panel page.
static void fixture(editor::Document &doc) {
  constexpr int count = 8;
  std::vector<unsigned char> b(616 + count * 176 + 20096 + 16);
  b[0] = 'B';
  b[1] = 'M';
  b[2] = 'S';
  b[3] = 17;
  b[168] = count;
  for (int i = 0; i < count; i++) {
    auto offset = 616 + i * 176;
    b[offset] = i + 1;
    b[offset + 8] = i + 1;
    b[offset + 18] = 2 * i;
    string alias = "Fence" + to_string(i);
    std::copy(alias.begin(), alias.end(), b.begin() + offset + 109);
  }
  doc.loadBytes(std::move(b));
}

int main(int argc, char **argv) {
  assert(argc == 2);
  Editor app;
  Canvas c{960, 640, std::vector<uint32_t>(960 * 640)};
  app.c = &c;
  app.width = c.w;
  app.height = c.h;
  fixture(app.doc);
  app.templates = std::make_unique<editor::Document>();
  fixture(*app.templates);
  app.view.top = true;
  app.view.draw(c, app.side, app.bar, c.w - app.side - 3, c.h - app.bar - 27,
                app.doc, -1);
  auto &tools = app.sceneTools;
  int left = c.w - 354, top = 80;
  auto draw = [&] { tools.draw(app); };
  auto input = [&](SDL_Event e) { return tools.event(e, app); };
  auto mouse = [&](int x, int y, int button = SDL_BUTTON_LEFT) {
    draw();
    SDL_Event e{};
    e.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
    e.button.button = button;
    e.button.x = x;
    e.button.y = y;
    return input(e);
  };
  auto click = [&](int x, int y) { assert(mouse(left + x, top + y)); };
  auto key = [&](SDL_Keycode code) {
    SDL_Event e{};
    e.type = SDL_EVENT_KEY_DOWN;
    e.key.key = code;
    return input(e);
  };
  auto type = [&](const string &value) {
    SDL_Event e{};
    e.type = SDL_EVENT_TEXT_INPUT;
    e.text.text = value.c_str();
    assert(input(e));
  };
  auto enter = [&](int x, int y, const string &s) {
    click(x, y);
    type(s);
    assert(key(SDLK_RETURN));
  };
  auto wheel = [&](int x, int y, int amount) {
    SDL_Event e{};
    e.type = SDL_EVENT_MOUSE_WHEEL;
    e.wheel.mouse_x = x;
    e.wheel.mouse_y = y;
    e.wheel.y = amount;
    return input(e);
  };
  draw();
  assert(!mouse(301, 300));
  tools.open(app);
  assert(tools.visible());
  click(22, 328);
  assert(!app.doc.dirty());
  assert(!mouse(30, 35) && !wheel(50, 100, -3));
  assert(mouse(left + 20, top + 92, SDL_BUTTON_RIGHT));
  app.sel = 0;
  tools.open(app);
  assert(!key(SDLK_SPACE));
  assert(wheel(left + 80, top + 93, 1));
  click(190, 150);
  type("88");
  assert(key(SDLK_ESCAPE));
  click(114, 326);
  assert(app.doc.objects().size() == 9 && app.object().x == 2);
  app.doc.undo();
  app.group = {0, 1};
  app.sel = 0;
  enter(180, 150, "--");
  click(19, 323);
  assert(app.notice == "Enter a number in each field" && !app.doc.dirty());
  click(180, 150);
  assert(key(SDLK_BACKSPACE));
  type("X3.5");
  assert(key(SDLK_KP_ENTER));
  enter(180, 183, "-1");
  enter(180, 216, "2");
  enter(180, 248, "90");
  enter(180, 278, "1.5");
  click(24, 326);
  assert(app.doc.dirty() && app.object().z == 2 && app.object().heading == 90);
  assert(app.doc.objects()[1].x == app.object().x);
  click(241, 326);
  click(152, 50);
  draw();
  for (int i = 0; i < 7; i++) {
    enter(100, 81, "Farm" + to_string(i));
    click(251, 82);
    assert(app.compounds.names().size() == size_t(i + 1));
  }
  assert(app.compounds.dirty());
  auto file = fs::path(argv[1]) / "test.bms";
  app.compounds.save(file);
  app.compounds.load(file);
  assert(app.compounds.names().size() == 7);
  click(302, 120);
  click(304, 220);
  assert(wheel(left + 40, top + 130, 3));
  click(30, 121);
  enter(102, 252, "4");
  click(35, 325);
  assert(mouse(406, 350));
  assert(app.group.size() == 2 && app.doc.objects().size() == 10 &&
         app.object().z == 4);
  click(191, 329);
  assert(app.compounds.names().size() == 6);
  click(239, 47);
  enter(101, 83, "NO match");
  draw();
  click(108, 81);
  assert(key(SDLK_BACKSPACE));
  type("FENCE2Z");
  assert(key(SDLK_BACKSPACE));
  assert(key(SDLK_RETURN));
  click(42, 120);
  enter(119, 255, "0");
  enter(242, 255, "15");
  click(37, 329);
  assert(mouse(329, 300));
  assert(mouse(329, 300));
  assert(app.notice.find("different point") != string::npos);
  assert(mouse(510, 300));
  draw();
  click(120, 329);
  assert(mouse(499, 350));
  assert(key(SDLK_BACKSPACE));
  assert(mouse(506, 300));
  enter(103, 250, "2");
  assert(mouse(506, 405));
  click(251, 326);
  assert(app.notice.find("Placed ") == 0 && app.group.size() > 1);
  for (auto i : app.group)
    assert(app.doc.objects()[i].type == 3);
  click(36, 326);
  assert(mouse(343, 305));
  assert(key(SDLK_ESCAPE));
  assert(tools.visible());
  click(35, 328);
  assert(!mouse(22, 134));
  assert(!mouse(431, 314));
  click(38, 13);
  SDL_Event e{};
  e.type = SDL_EVENT_MOUSE_MOTION;
  e.motion.x = 501;
  e.motion.y = 140;
  assert(input(e));
  e.type = SDL_EVENT_MOUSE_BUTTON_UP;
  assert(input(e));
  left = 463;
  top = 127;
  click(36, 12);
  e.type = SDL_EVENT_WINDOW_FOCUS_LOST;
  assert(!input(e));
  click(320, 11);
  assert(!tools.visible());
  tools.open(app);
  assert(key(SDLK_ESCAPE) && !tools.visible());
  std::cout << "Scene tools transform, compound library, line placement and "
               "panel input passed\n";
}
