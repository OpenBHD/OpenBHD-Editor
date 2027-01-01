#include "../src/script.hpp"
#include <cassert>
#include <fstream>
#include <random>
int main() {
  namespace fs = std::filesystem;
  if (!SDL_Init(SDL_INIT_VIDEO))
    return 1;
  auto dir = fs::temp_directory_path() /
             ("wac-" + std::to_string(std::random_device{}()));
  if (!fs::create_directory(dir))
    return 1;
  auto path = dir / "demo.WAC";
  std::ofstream(path, std::ios::binary) << "ABC\r\nDEF";
  Script s;
  s.open(dir / "demo.wac");
  auto key = [&](SDL_Keycode k, SDL_Keymod mod = 0) {
    SDL_Event e{};
    e.type = SDL_EVENT_KEY_DOWN;
    e.key.key = k;
    e.key.mod = mod;
    s.event(e);
  };
  key(SDLK_DOWN, SDL_KMOD_SHIFT);
  key(SDLK_C, SDL_KMOD_CTRL);
  key(SDLK_END, SDL_KMOD_CTRL);
  key(SDLK_V, SDL_KMOD_CTRL);
  assert(s.dirty());
  key(SDLK_Z, SDL_KMOD_CTRL);
  assert(!s.dirty());
  key(SDLK_Y, SDL_KMOD_CTRL);
  key(SDLK_S, SDL_KMOD_CTRL);
  assert(!s.dirty());
  std::ifstream file(path, std::ios::binary);
  std::string value((std::istreambuf_iterator<char>(file)), {});
  assert(value == "ABC\r\nDEFABC\r\n");
  file.close();
  SDL_Event text{};
  text.type = SDL_EVENT_TEXT_INPUT;
  text.text.text = "hello";
  s.event(text);
  assert(s.dirty());
  Canvas c{960, 640, std::vector<uint32_t>(960 * 640)};
  s.draw(c);
  fs::remove(path);
  fs::remove(dir);
  SDL_Quit();
}
