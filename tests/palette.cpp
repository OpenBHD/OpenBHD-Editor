#include "../src/interface.hpp"
#include "../src/commands.hpp"
#include <cassert>
#include <iostream>
#include <random>
int main() {
  assert(SDL_Init(SDL_INIT_VIDEO));
  auto root =
      fs::temp_directory_path() / ("palette-" + to_string(std::random_device{}()));
  assert(fs::create_directory(root));
  {
    Editor app;
    app.prefs = root / "appearance.txt";
    std::ofstream(root / "keyboard.txt")
        << "keys1 3 3\n\"Find command\" " << SDLK_K << " 1 0\n";
    app.bindings.load(app.prefs);
    Canvas c{960, 640, std::vector<uint32_t>(960 * 640)};
    auto key = [&](SDL_Keycode k, SDL_Keymod m = 0) {
      SDL_Event e{};
      e.type = SDL_EVENT_KEY_DOWN;
      e.key.key = k;
      e.key.mod = m;
      app.event(e);
    };
    auto find = [&](const char *q) {
      app.action("Command palette");
      SDL_Event e{};
      e.type = SDL_EVENT_TEXT_INPUT;
      e.text.text = q;
      app.event(e);
      app.draw(c);
      return app.matches.empty() ? string{} : app.matches.front();
    };
    app.draw(c);
    key(SDLK_K, SDL_KMOD_CTRL);
    assert(app.findPanel);
    assert(find("profiler") == "Benchmark");
    assert(find("hold") == "Waypoints");
    assert(find("heat map") == "Heatmaps");
    assert(find("ctrl+f") == "Find");
    assert(find("pbr") == "Texture editor");
    assert(find("camera dual") == "Dual cameras");
    assert(find("qzqzqz").empty());
    key(SDLK_RETURN);
    assert(app.findPanel);
    key(SDLK_BACKSPACE, SDL_KMOD_CTRL);
    key(SDLK_END);
    assert(app.match == int(app.matches.size()) - 1);
    key(SDLK_HOME);
    key(SDLK_PAGEDOWN);
    assert(app.match == 10);
    key(SDLK_PAGEUP);
    assert(!app.match);
    key(SDLK_ESCAPE);
    assert(find("maritime") == "Maritime");
    key(SDLK_RETURN);
    assert(app.theme == 1 && !app.findPanel);
    assert(find("") == "Maritime");
    assert(find("Waypoints") == "Waypoints");
    key(SDLK_TAB);
    assert(app.bindings.visible() && !app.findPanel);
    app.draw(c);
    key(SDLK_RETURN);
    key(SDLK_F12);
    key(SDLK_RETURN, SDL_KMOD_CTRL);
    assert(!app.bindings.visible() && app.bindings.label("Waypoints") == "F12");
    app.bindings.load(app.prefs);
    assert(app.bindings.label("Waypoints") == "F12");
    assert(find("f12") == "Waypoints");
  }
  fs::remove(root / "keyboard.txt");
  fs::remove(root / "appearance.txt");
  fs::remove(root);
  SDL_Quit();
  std::cout << "Palette search, shortcut migration, recent commands and reassignment "
               "passed\n";
}
