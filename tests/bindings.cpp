#include "../src/bindings.hpp"
#include "../src/interface.hpp"
#include <cassert>
#include <iostream>

int main(int argc, char **argv) {
  assert(argc == 2);
  auto path = fs::path(argv[1]) / "prefs";
  Bindings b;
  b.load(path);
  Canvas c{960, 640, std::vector<uint32_t>(960 * 640)};
  View v;
  CameraTools camera;
  auto press = [&](SDL_Keycode code, SDL_Keymod mod = 0) {
    SDL_Event e{};
    e.type = SDL_EVENT_KEY_DOWN;
    e.key.key = code;
    e.key.mod = mod;
    b.event(e);
  };
  auto command = [&](SDL_Keycode code, SDL_Keymod mod = 0) {
    SDL_KeyboardEvent e{};
    e.key = code;
    e.mod = mod;
    return b.command(e, v, camera);
  };
  auto click = [&](int x, int y) {
    b.draw(c, colors[4]);
    SDL_Event e{};
    e.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
    e.button.button = SDL_BUTTON_LEFT;
    e.button.x = x;
    e.button.y = y;
    b.event(e);
  };
  assert(command(SDLK_S, SDL_KMOD_CTRL) == "Save");
  assert(command(SDLK_V, SDL_KMOD_CTRL | SDL_KMOD_SHIFT) ==
         "Paste at view center");
  b.open();
  b.draw(c, colors[0]);
  press(SDLK_RETURN);
  press(SDLK_G);
  press(SDLK_RETURN, SDL_KMOD_CTRL);
  assert(b.visible());
  press(SDLK_RETURN);
  press(SDLK_T);
  click(750, 71);
  click(415, 71);
  press(SDLK_RETURN, SDL_KMOD_CTRL);
  assert(!b.visible() && b.look() == 1.25);
  Bindings reload;
  reload.load(path);
  assert(reload.label("Forward") == "T" && reload.look() == 1.25);
  command(SDLK_W);
  assert(v.x == 0 && v.y == 0);
  command(SDLK_T);
  assert(std::abs(v.x - .625) < .001);
  command(SDLK_T, SDL_KMOD_SHIFT);
  assert(std::abs(v.x - 3.125) < .001);
  b.open();
  press(SDLK_HOME);
  for (int i = 0; i < 6; ++i)
    press(SDLK_DOWN);
  press(SDLK_RETURN);
  press(SDLK_T, SDL_KMOD_SHIFT);
  press(SDLK_RETURN, SDL_KMOD_CTRL);
  assert(b.visible());
  press(SDLK_RETURN);
  press(SDLK_I, SDL_KMOD_CTRL);
  press(SDLK_RETURN, SDL_KMOD_CTRL);
  assert(!b.visible());
  assert(command(SDLK_O, SDL_KMOD_CTRL).empty());
  assert(command(SDLK_I, SDL_KMOD_CTRL) == "Open");
  b.open();
  press(SDLK_END);
  press(SDLK_RETURN);
  press(SDLK_BACKSPACE);
  press(SDLK_ESCAPE);
  assert(command(SDLK_Q, SDL_KMOD_CTRL) == "Exit");
  b.open();
  click(200, 592);
  click(750, 592);
  assert(!b.visible());
  assert(command(SDLK_O, SDL_KMOD_CTRL) == "Open");
  assert(b.label("Forward") == "W");
  std::ofstream(path.parent_path() / "keyboard.txt")
      << "keys1 4 4\n\"Forward\" 0 0 0\n";
  b.load(path);
  assert(b.look() == 1. && b.label("Forward") == "W");
  // Profiles saved before the playtest commands could already use F7.
  std::ofstream(path.parent_path() / "keyboard.txt")
      << "keys1 4 4\n\"Benchmark\" " << SDLK_F7 << " 0 0\n";
  b.load(path);
  assert(command(SDLK_F7) == "Benchmark" && b.look() == 1.25);
  assert(b.label("Play in viewport").empty());
  assert(command(SDLK_F7, SDL_KMOD_SHIFT) == "Play fullscreen");
  std::ofstream(path.parent_path() / "keyboard.txt")
      << "keys1 4 4\n\"Benchmark\" " << SDLK_F7 << " 0 0\n"
      << "\"Play in viewport\" " << SDLK_F7 << " 0 0\n";
  b.load(path);
  assert(command(SDLK_F7) == "Play in viewport" && b.look() == 1.);
  std::cout
      << "Shortcut capture, conflicts, camera, persistence and reset passed\n";
}
