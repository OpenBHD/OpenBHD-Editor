#include "../src/interface.hpp"
#include "../src/icons.hpp"
#include <cassert>
#include <iostream>

int main() {
  assert(SDL_Init(SDL_INIT_VIDEO));
  {
    Editor app;
    std::vector<unsigned char> bytes(616 + 176 + 20096 + 16);
    std::copy_n("BMS\x11", 4, bytes.begin());
    bytes[172] = 1;
    bytes[616] = 6001 & 255;
    bytes[617] = 6001 >> 8;
    bytes[136] = 5;
    app.doc.loadBytes(bytes);
    app.reset();
    Canvas c{960, 640, std::vector<uint32_t>(960 * 640)};
    auto draw = [&] { app.draw(c); };
    auto key = [&](SDL_Keycode k, SDL_Keymod mods = SDL_KMOD_NONE) {
      SDL_Event e{};
      e.type = SDL_EVENT_KEY_DOWN;
      e.key.key = k;
      e.key.mod = mods;
      app.event(e);
    };
    auto mouse = [&](SDL_Rect r, bool click) {
      SDL_Event e{};
      if (click) {
        e.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
        e.button.button = SDL_BUTTON_LEFT;
        e.button.x = r.x + 4;
        e.button.y = r.y + 4;
      } else {
        e.type = SDL_EVENT_MOUSE_MOTION;
        e.motion.x = r.x + 4;
        e.motion.y = r.y + 4;
      }
      app.event(e);
    };
    auto type = [&](const char *s) {
      SDL_Event e{};
      e.type = SDL_EVENT_TEXT_INPUT;
      e.text.text = s;
      app.event(e);
    };
    draw();
    assert(app.menuHeads.size() == 11);
    const auto source = app.source;
    app.source = std::string(96, 'W') + ".bms";
    app.liveMcp = true;
    for (int w : {960, 1024, 1149, 1150, 1280, 1366, 1600}) {
      for (bool right : {false, true}) {
        app.panelRight = right;
        app.preferredSide = right ? w : 252;
        c = {w, 640, std::vector<uint32_t>(w * 640)};
        draw();
        for (const auto &hit : app.hits) {
          auto box = hit.box;
          assert(box.x >= 0 && box.y >= 0 && box.x + box.w <= w &&
                 box.y + box.h <= c.h - 27);
          for (const auto &other : app.hits)
            if (&hit != &other)
              assert(!SDL_HasRectIntersection(&box, &other.box));
        }
      }
    }
    app.panelRight = app.liveMcp = false;
    app.preferredSide = 260;
    app.source = source;
    c = {960, 640, std::vector<uint32_t>(960 * 640)};
    draw();
    for (int i = 0; i < 6; ++i) {
      app.theme = i;
      app.savedPalette = colors[i];
      key(SDLK_F, SDL_KMOD_ALT);
      for (int j = 0; j < 11; ++j) {
        draw();
        assert(app.menu == j && app.menuRow == 0);
        int last = 0;
        for (auto rect : app.menuRows) {
          if (!rect.h)
            continue;
          assert(rect.y >= last && rect.x >= 0 && rect.x + rect.w <= c.w);
          last = rect.y + rect.h;
        }
        assert(last < c.h);
        key(SDLK_UP);
        assert(app.menuRow == int(app.menuRows.size()) - 1);
        key(SDLK_DOWN);
        assert(app.menuRow == 0);
        key(SDLK_END);
        key(SDLK_HOME);
        assert(app.menuRow == 0);
        key(SDLK_RIGHT);
      }
      key(SDLK_ESCAPE);
    }
    auto original = app.doc.bytes();
    app.group = {0};
    mouse(app.menuHeads.front(), true);
    draw();
    mouse(app.menuHeads[2], false);
    draw();
    assert(app.menu == 2);
    mouse(app.menuRows[4], false);
    assert(app.menuRow == 4);
    bool grid = app.view.grid;
    mouse(app.menuRows[4], true);
    assert(app.menu < 0 && app.view.grid != grid);
    key(SDLK_V, SDL_KMOD_ALT);
    draw();
    mouse({490, 420, 1, 1}, true);
    assert(app.menu < 0 && app.group.size() == 1);
    key(SDLK_E, SDL_KMOD_ALT);
    key(SDLK_DOWN);
    key(SDLK_DOWN);
    assert(app.menuRow == 3);
    key(SDLK_ESCAPE);
    assert(app.group.size() == 1);
    key(SDLK_M, SDL_KMOD_ALT);
    key(SDLK_RETURN);
    draw();
    assert(app.missionPanel.open);
    type("Port");
    key(SDLK_BACKSPACE);
    type("t patrol");
    key(SDLK_TAB);
    key(SDLK_SPACE);
    draw();
    key(SDLK_END);
    key(SDLK_RETURN);
    draw();
    key(SDLK_TAB);
    type("120");
    key(SDLK_TAB);
    type("1");
    key(SDLK_RETURN);
    draw();
    assert(app.missionPanel.open && !app.missionPanel.error.empty() &&
           app.doc.bytes() == original);
    key(SDLK_A, SDL_KMOD_CTRL);
    type("0.25");
    key(SDLK_TAB);
    key(SDLK_SPACE);
    draw();
    auto popup = app.missionPanel.popup;
    popup.y += 24;
    mouse(popup, false);
    mouse(popup, true);
    key(SDLK_TAB);
    type("3");
    key(SDLK_TAB);
    type("4");
    key(SDLK_RETURN);
    auto data = app.doc.settings();
    assert(!app.missionPanel.open && data.saves == 3 && data.zoom == .25 &&
           data.reverse && data.starts == 4);
    assert(data.environment == app.doc.environments().back() && data.fog == 120 &&
           data.title == "Port patrol");
    assert(app.doc.bytes()[136] == 37);
    app.action("Validate mission");
    draw();
    assert(app.missionPanel.review);
    key(SDLK_RETURN);
    app.doc.undo();
    assert(app.doc.bytes() == original && !app.doc.canUndo());
    app.action("General information");
    draw();
    key(SDLK_ESCAPE);
    assert(!app.missionPanel.open && app.doc.bytes() == original);
    app.action("Find command");
    for (auto &name : app.matches)
      if (!hasIcon(name))
        assert(std::find_if(colors, colors + 6, [&](auto &palette) {
                 auto index = &palette - colors;
                 return name ==
                        std::array<string, 6>{"Graphite",      "Maritime",
                                              "Woodland",      "Limestone",
                                              "Classic light", "Classic dark"}[index];
               }) != colors + 6);
  }
  SDL_Quit();
  std::cout
      << "Menu navigation, panel capture, header settings and atomic undo passed\n";
}
