#include "../src/auxiliary.hpp"
#include "../src/interface.hpp"
#include <cassert>
#include <iostream>
#include <stdexcept>

namespace {
void fixture(Editor &app) {
  std::vector<unsigned char> b(616 + 176 * 2 + 20096 + 16);
  b[0] = 'B';
  b[1] = 'M';
  b[2] = 'S';
  b[3] = 17;
  b[168] = 2;
  b[616] = 17;
  b[624] = 1;
  b[792] = 18;
  b[800] = 2;
  app.doc.loadBytes(std::move(b));
  app.reset();
}
SDL_Event click(int x, int y, int clicks = 1) {
  SDL_Event e{};
  e.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
  e.button.button = SDL_BUTTON_LEFT;
  e.button.x = x;
  e.button.y = y;
  e.button.clicks = clicks;
  return e;
}
SDL_Event text(const char *s) {
  SDL_Event e{};
  e.type = SDL_EVENT_TEXT_INPUT;
  e.text.text = s;
  return e;
}
SDL_Event key(SDL_Keycode code, SDL_Keymod mod = SDL_KMOD_NONE) {
  SDL_Event e{};
  e.type = SDL_EVENT_KEY_DOWN;
  e.key.key = code;
  e.key.mod = mod;
  return e;
}
void input() {
  Editor app;
  fixture(app);
  Canvas main{960, 640, std::vector<uint32_t>(960 * 640)};
  app.action("Move tools to other side");
  app.draw(main);
  auto pane = makeInspectorPane(app);
  assert(app.panelDetached && !app.docked());
  app.draw(main);
  auto count = app.hits.size();
  int side = app.side;
  Canvas aux{306, 680, std::vector<uint32_t>(306 * 680)};
  auto send = [&](SDL_Event e) {
    pane->draw(aux);
    pane->event(e);
    assert(app.c == &main && app.side == side && app.hits.size() == count);
  };
  send(click(192, 295));
  assert(app.field == 0 && pane->editing());
  send(text("17.25"));
  send(key(SDLK_TAB));
  assert(app.object().x == 17.25 && app.field == 1);
  send(text("222"));
  send(key(SDLK_ESCAPE));
  assert(app.field == -1 && app.object().y == 0);
  send(key(SDLK_Z, SDL_KMOD_CTRL));
  assert(app.object().x == 0);
  send(key(SDLK_Y, SDL_KMOD_CTRL));
  assert(app.object().x == 17.25);
  send(click(140, 194));
  assert(app.list && !app.library);
  send(click(65, 227));
  send(text("#2"));
  send(key(SDLK_RETURN));
  assert(app.query == "#2");
  send(click(88, 305, 2));
  assert(app.sel == 1 && !app.list);
  send(click(257, 195));
  assert(app.library);
  send(click(64, 195));
  assert(!app.list);
  app.missionPanel.open = true;
  send(click(194, 295));
  send(text("11"));
  assert(app.field == -1 && app.object().x == 0);
  app.missionPanel.open = false;
  aux = {252, 570, std::vector<uint32_t>(252 * 570)};
  send(click(28, 34));
  assert(app.view.grid);
  send(click(167, 295));
  send(text("-7"));
  assert(app.field == 0);
  pane.reset();
  assert(app.panelRight && app.docked() && app.entry == "-7");
  app.applyField();
  assert(app.object().x == -7);
}
struct Windows : Editor {
  int step = 0;
  void draw(Canvas &c) override {
    if (!step) {
      fixture(*this);
      action("Pop out tools");
    }
    Editor::draw(c);
    if (!step) {
      int n = 0;
      auto windows = SDL_GetWindows(&n);
      SDL_Window *tools = nullptr;
      for (int i = 0; i < n; ++i)
        if (string(SDL_GetWindowTitle(windows[i])) == "OpenBHD Tools")
          tools = windows[i];
      SDL_free(windows);
      assert(tools && panelDetached && SDL_TextInputActive(tools));
      int w = 0, h = 0;
      SDL_GetWindowSize(tools, &w, &h);
      assert(w >= 252 && w <= 500 && h >= 570);
      auto id = SDL_GetWindowID(tools);
      auto a = click(195, 295);
      a.button.windowID = id;
      auto b = text("99");
      b.text.windowID = id;
      auto d = key(SDLK_RETURN);
      d.key.windowID = id;
      for (auto *e : {&a, &b, &d})
        if (!SDL_PushEvent(e))
          throw std::runtime_error(SDL_GetError());
      ++step;
    } else if (step == 1) {
      assert(object().x == 99 && dirty());
      action("Undo");
      assert(!dirty());
      action("Pop out camera");
      assert(auxiliaryOpen(PaneKind::Camera) && panelDetached);
      action("Pop out map");
      assert(auxiliaryOpen(PaneKind::Map) && auxiliaryOpen(PaneKind::Camera));
      action("Pop out tools");
      assert(!panelDetached && docked() && auxiliaryOpen(PaneKind::Camera));
      action("Pop out tools");
      closeAuxiliary(PaneKind::Camera);
      assert(panelDetached && !auxiliaryOpen(PaneKind::Camera) && auxiliaryOpen(PaneKind::Map));
      action("Dock all windows");
      assert(!auxiliaryOpen() && docked());
      action("Pop out camera");
      action("Pop out map");
      action("Pop out tools");
      action("Reset layout");
      assert(!auxiliaryOpen() && docked());
      ++step;
      SDL_Event quit{};
      quit.type = SDL_EVENT_QUIT;
      if (!SDL_PushEvent(&quit))
        throw std::runtime_error(SDL_GetError());
    }
  }
};
} // namespace
int main() {
  SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "dummy");
  if (!SDL_Init(SDL_INIT_VIDEO))
    throw std::runtime_error(SDL_GetError());
  input();
  SDL_Quit();
  Windows app;
  int result = run(app, "Inspector test");
  assert(!result && app.step == 2 && !auxiliaryOpen());
  std::cout << "Detached inspector editing, selection, search, modal isolation and "
               "reattachment passed\n";
}
