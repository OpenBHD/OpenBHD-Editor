#include "../src/interface.hpp"
#include <cassert>
#include <iostream>

int main(int argc, char **argv) {
  assert(argc == 2);
  assert(SDL_Init(SDL_INIT_VIDEO));
  auto prefs = fs::path(argv[1]) / "appearance.txt";
  Appearance a;
  Palette p = colors[0];
  int theme = 0;
  Canvas c{960, 640, std::vector<uint32_t>(960 * 640)};
  auto open = [&] {
    a.open(theme, p, prefs);
    a.draw(c, p);
  };
  auto click = [&](int x, int y) {
    SDL_Event e{};
    e.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
    e.button.button = SDL_BUTTON_LEFT;
    e.button.x = x + (c.w - 516) / 2;
    e.button.y = y + (c.h - 462) / 2;
    assert(a.event(e, theme, p));
  };
  auto key = [&](SDL_Keycode k) {
    SDL_Event e{};
    e.type = SDL_EVENT_KEY_DOWN;
    e.key.key = k;
    assert(a.event(e, theme, p));
  };
  auto paste = [&](int n) {
    string data =
        "{\"name\":\"Night " + std::to_string(n) +
        "\",\"surface\":\"#191c20\",\"field\":\"#101010\",\"accent\":\"#86edc" +
        std::to_string(n) + "\"}";
    assert(SDL_SetClipboardText(data.c_str()));
    click(30, 341);
  };
  for (int i = 0; i < 8; i++) {
    open();
    paste(i);
    key(SDLK_RETURN);
    assert(!a.visible() && theme == 6 && p.accent == 0x86edc0u + i);
  }
  open();
  paste(8);
  key(SDLK_RETURN);
  assert(a.visible());
  key(SDLK_ESCAPE);
  assert(p.accent == 0x86edc7);
  open();
  key(SDLK_RIGHT);
  assert(a.preview().accent == 0x86edc0);
  key(SDLK_LEFT);
  assert(a.preview().accent == 0x86edc7);
  click(150, 150);
  assert(a.preview().accent == 0x86edc1);
  click(178, 344);
  char *data = SDL_GetClipboardText();
  assert(data && string(data).find("Night 1") != string::npos);
  SDL_free(data);
  key(SDLK_DELETE);
  key(SDLK_ESCAPE);
  open();
  click(150, 150);
  assert(a.preview().accent == 0x86edc1);
  click(166, 428);
  click(420, 429);
  assert(theme == 0);
  open();
  click(150, 150);
  assert(a.preview().accent == 0x86edc2);
  key(SDLK_RETURN);
  assert(a.load(theme, prefs).accent == 0x86edc2);
  open();
  key(SDLK_DELETE);
  key(SDLK_RETURN);
  open();
  paste(8);
  key(SDLK_RETURN);
  assert(!a.visible() && a.load(theme, prefs).accent == 0x86edc8);
  open();
  assert(SDL_SetClipboardText("{\"accent\":\"#111111\"}"));
  click(30, 341);
  assert(a.preview().accent == 0x86edc8);
  key(SDLK_ESCAPE);
  SDL_Quit();
  std::cout
      << "Appearance library, preview, persistence, import and export passed\n";
}
