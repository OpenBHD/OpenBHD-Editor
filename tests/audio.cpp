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
  if (!SDL_SetHintWithPriority(SDL_HINT_AUDIO_DRIVER, "dummy", SDL_HINT_OVERRIDE) ||
      !SDL_Init(SDL_INIT_AUDIO) || std::string(SDL_GetCurrentAudioDriver()) != "dummy")
    return 1;
  click(28, 55);
  click(142, 55);
  click(670, 53);
  click(28, 55);
  SDL_Delay(90);
  auto key = [&](SDL_Keycode k, bool ctrl = false) {
    SDL_Event e{};
    e.type = SDL_EVENT_KEY_DOWN;
    e.key.key = k;
    e.key.mod = ctrl ? SDL_KMOD_CTRL : SDL_KMOD_NONE;
    a.event(e);
  };
  key(SDLK_SPACE); // stop even when the looping stream queue is empty
  click(670, 53);
  auto enter = [&](int x, int y, const char *value) {
    click(x, y);
    SDL_Event e{};
    e.type = SDL_EVENT_TEXT_INPUT;
    e.text.text = value;
    a.event(e);
    key(SDLK_RETURN);
  };
  click(450, 560);
  assert(a.dirty());
  click(342, 50);
  assert(!a.dirty());
  click(450, 50);
  assert(a.dirty());
  auto broken = dir / "broken.wav";
  auto reject = [&](string reason) {
    try {
      a.open(broken);
      assert(false);
    } catch (const std::runtime_error &error) {
      assert(string(error.what()).find(reason) != string::npos);
    }
    assert(a.dirty());
  };
  reject("missing");
  std::ofstream(broken, std::ios::binary) << raw.substr(0, 12);
  reject("header");
  std::ofstream(broken, std::ios::binary) << raw.substr(0, 56);
  reject("RIFF");
  auto invalid = raw;
  invalid.replace(40, 4, 4, char(255));
  std::ofstream(broken, std::ios::binary) << invalid;
  reject("chunk");
  invalid = raw;
  invalid[40] = 15;
  std::ofstream(broken, std::ios::binary) << invalid;
  reject("frames");
  fs::resize_file(broken, 8 * 1024 * 1024 + 1);
  reject("8 MiB");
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
  assert(faded.size() == 52 && faded.substr(44, 4) == string(4, 0) && faded[50] != 0);
  assert(readFile(dir / "radio-edit.wav") == reversed);
  a.open(source);
  a.draw(canvas, colors[4]);
  auto mission = dir / "test.bms";
  std::ofstream(mission) << "sample";
  a.setMission(mission);
  enter(90, 480, "0.000125");
  enter(263, 480, "0.000375");
  enter(452, 480, "6");
  click(551, 480);
  assert(a.dirty());
  enter(92, 520, "intro_1");
  click(390, 520);
  auto edited = readFile(dir / "voices" / "intro_1.wav");
  assert(!a.dirty() && edited.size() == raw.size() &&
         edited.substr(44, 4) == raw.substr(44, 4));
  assert(edited[48] == 6 && edited[50] == 8 && edited[56] == 7);
  bool blocked = false;
  try {
    click(390, 520);
  } catch (const std::runtime_error &) {
    blocked = true;
  }
  assert(blocked && readFile(dir / "voices" / "intro_1.wav") == edited);
  enter(92, 520, "NUL");
  blocked = false;
  try {
    click(390, 520);
  } catch (const std::runtime_error &) {
    blocked = true;
  }
  assert(blocked && !fs::exists(dir / "voices" / "NUL.wav"));
  key(SDLK_A, true);
  click(771, 521); // whole WAV downmix
  assert(a.dirty());
  click(534, 520); // 24000 Hz
  click(648, 521);
  key(SDLK_S, true);
  auto mono = readFile(dir / "radio-edit-3.wav");
  assert(mono.size() == 44 + 12 * 2 && mono[22] == 1 && uint8_t(mono[24]) == 192 &&
         mono[25] == 93);
  key(SDLK_Z, true);
  key(SDLK_Z, true);
  key(SDLK_S, true);
  assert(readFile(dir / "radio-edit-4.wav") == edited);
  key(SDLK_Y, true);
  key(SDLK_Y, true);
  key(SDLK_S, true);
  assert(readFile(dir / "radio-edit-5.wav") == mono);
  for (int x : {350, 669, 775, 565})
    click(x, 564);
  a.draw(canvas, colors[0]);
  assert(readFile(source) == raw);
  SDL_Quit();
  std::ofstream(source, std::ios::binary) << raw.substr(0, 51);
  try {
    a.open(source);
    return 1;
  } catch (const std::runtime_error &) {
  }
  fs::remove_all(dir);
}
