#include "../src/texture.hpp"
#include "../src/interface.hpp"
#include <cassert>
#include <iostream>

using Bytes = std::vector<unsigned char>;
void writeFile(const fs::path &file, const Bytes &b) {
  std::ofstream stream(file, std::ios::binary);
  stream.write(reinterpret_cast<const char *>(b.data()), b.size());
  assert(stream);
}
Bytes readFile(const fs::path &file) {
  std::ifstream stream(file, std::ios::binary);
  return Bytes(std::istreambuf_iterator<char>(stream), {});
}

int main(int argc, char **argv) {
  assert(argc == 2);
  fs::path dir = argv[1];
  TexturePanel t;
  Canvas c{961, 641, std::vector<uint32_t>(961 * 641)};
  auto click = [&](int x, int y, int btn = SDL_BUTTON_LEFT) {
    SDL_Event e{};
    e.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
    e.button.button = btn;
    e.button.x = x;
    e.button.y = y;
    t.event(e);
    e.type = SDL_EVENT_MOUSE_BUTTON_UP;
    t.event(e);
  };
  auto key = [&](SDL_Keycode k) {
    SDL_Event e{};
    e.type = SDL_EVENT_KEY_DOWN;
    e.key.mod = SDL_KMOD_CTRL;
    e.key.key = k;
    t.event(e);
  };
  for (bool bmp : {false, true}) {
    string ext = bmp ? ".bmp" : ".tga";
    auto path = dir / ("test" + ext);
    size_t base = bmp ? 54 : 18, stride = bmp ? 24 : 28;
    Bytes b(base + stride * 7 + 5);
    if (bmp) {
      b[0] = 'B';
      b[1] = 'M';
      b[2] = b.size();
      b[10] = 54;
      b[14] = 40;
      b[18] = 7;
      b[22] = 7;
      b[26] = 1;
      b[28] = 24;
    } else {
      b[2] = 2;
      b[12] = 7;
      b[14] = 7;
      b[16] = 32;
      b[17] = 56;
    }
    b.back() = 237;
    // Top left on a bottom-up BMP or top-right origin TGA.
    size_t at = base + (bmp ? 6 * stride : 6 * 4);
    if (!bmp)
      b[at + 3] = 151;
    writeFile(path, b);
    t.open(path);
    t.draw(c, colors[0]);
    click(25, 234);
    click(25, 234);
    click(72, 86);
    SDL_Event e{};
    e.type = SDL_EVENT_TEXT_INPUT;
    e.text.text = "12abEF";
    t.event(e);
    click(485, 222);
    assert(t.dirty());
    key(SDLK_Z);
    assert(!t.dirty());
    key(SDLK_Y);
    assert(t.dirty());
    writeFile(dir / ("test-edit1" + ext), {73});
    t.save();
    assert(!t.dirty());
    assert(readFile(path) == b);
    assert(readFile(dir / ("test-edit1" + ext)) == Bytes{73});
    b[at] = 0xef;
    b[at + 1] = 0xab;
    b[at + 2] = 0x12;
    assert(readFile(dir / ("test-edit2" + ext)) == b);
    click(485, 222, SDL_BUTTON_RIGHT);
    click(485, 222);
    assert(!t.dirty());
    key(SDLK_Z);
    assert(t.dirty());
    key(SDLK_Y);
    assert(!t.dirty());
    if (!bmp) {
      click(26, 270);
      click(485, 222);
      t.save();
      b[at + 3] = 255;
      assert(readFile(dir / ("test-edit3" + ext)) == b);
    }
    b.resize(base);
    writeFile(dir / "bad", b);
    bool rejected = false;
    try {
      t.open(dir / "bad");
    } catch (const std::runtime_error &) {
      rejected = true;
    }
    assert(rejected);
  }
  std::cout << "Texture brush, orientation, padding, alpha, copy and history "
               "passed\n";
}
