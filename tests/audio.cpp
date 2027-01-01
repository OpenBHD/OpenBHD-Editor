#include "../src/audio.hpp"
#include "../src/interface.hpp"
#include <cassert>
#include <random>
static string readFile(const fs::path &path) {
  std::ifstream input(path, std::ios::binary);
  return {std::istreambuf_iterator<char>(input), {}};
}
int main() {
  auto dir = fs::temp_directory_path() /
             ("openbhd-audio-" + to_string(std::random_device{}()));
  if (!fs::create_directory(dir))
    return 1;
  auto source = dir / "radio.wav";
  string raw = "RIFF";
  auto put = [&](int i, int n = 4) {
    while (n--) {
      raw += char(i & 255);
      i >>= 8;
    }
  };
  put(52);
  raw += "WAVEfmt ";
  put(16);
  put(1, 2);
  put(2, 2);
  put(8000);
  put(32000);
  put(4, 2);
  put(16, 2);
  raw += "data";
  put(16);
  for (int i = 1; i <= 8; ++i)
    put(i, 2);
  std::ofstream(source, std::ios::binary) << raw;
  AudioPanel a;
  a.open(source);
  Canvas canvas{960, 640, std::vector<uint32_t>(960 * 640)};
  a.draw(canvas, colors[0]);
  auto click = [&](int x, int y) {
    SDL_Event e{};
    e.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
    e.button.button = SDL_BUTTON_LEFT;
    e.button.x = x;
    e.button.y = y;
    a.event(e);
  };
  if (!SDL_SetHintWithPriority(SDL_HINT_AUDIO_DRIVER, "dummy",
                               SDL_HINT_OVERRIDE) ||
      !SDL_Init(SDL_INIT_AUDIO) ||
      std::string(SDL_GetCurrentAudioDriver()) != "dummy")
    return 1;
  click(28, 55);
  click(142, 55);
  SDL_Quit();
  click(450, 560);
  assert(a.dirty());
  click(342, 50);
  assert(!a.dirty());
  click(450, 50);
  assert(a.dirty());
  a.save();
  assert(!a.dirty() && readFile(source) == raw);
  auto reversed = readFile(dir / "radio-edit.wav");
  assert(reversed.substr(44, 4) == raw.substr(56, 4) &&
         reversed.substr(56, 4) == raw.substr(44, 4));
  click(16, 170);
  SDL_Event e{};
  e.type = SDL_EVENT_MOUSE_MOTION;
  e.motion.x = 480;
  a.event(e);
  click(30, 560);
  click(132, 560);
  click(240, 560);
  a.save();
  auto faded = readFile(dir / "radio-edit-2.wav");
  assert(faded.size() == 52 && faded.substr(44, 4) == string(4, 0) &&
         faded[50] != 0);
  assert(readFile(dir / "radio-edit.wav") == reversed);
  std::ofstream(source, std::ios::binary) << raw.substr(0, 51);
  try {
    a.open(source);
    return 1;
  } catch (const std::runtime_error &) {
  }
  fs::remove_all(dir);
}
