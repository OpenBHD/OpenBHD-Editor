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
  fs::path root = argv[1];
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
  t.create(root / "fresh", 64);
  assert(!fs::exists(root / "fresh.tga") && t.dirty());
  t.draw(c, colors[0]);
  click(50, 386);
  t.draw(c, colors[0]);
  click(68, 559);
  t.save();
  auto baseTexture = readFile(root / "fresh.tga");
  assert(baseTexture.size() == 18 + 128 * 128 * 4 && baseTexture[18] == 0x49 &&
         baseTexture[21] == 255);
  click(689, 16);
  click(173, 576);
  click(372, 20);
  t.draw(c, colors[0]);
  click(40, 481);
  auto folder = root / "fresh-pbr1";
  auto metal = readFile(folder / "metalness.tga"), orm = readFile(folder / "orm.tga");
  assert(metal.at(18) == 13 && orm.at(18) == 13 && orm.at(20) == 255);
  assert(orm.at(19) == readFile(folder / "roughness.tga").at(18));
  assert(readFile(folder / "albedo.tga").at(18) == 0x49);
  assert(readFile(folder / "height.tga").at(18) > 0);
  // Manual channel strokes must survive color changes without altering albedo.
  click(804, 16); // Roughness
  click(491, 16); // Brush
  click(18, 126); // zero
  click(584, 325);
  t.draw(c, colors[0]);
  assert(t.dirty() && c.pixels[325 * c.w + 584] == 0);
  key(SDLK_Z);
  assert(!t.dirty());
  key(SDLK_Y);
  assert(t.dirty());
  click(382, 16);  // Metalness
  click(171, 126); // full
  click(584, 325);
  click(382, 16); // Height
  click(75, 126); // 40%
  click(584, 325);
  t.save();
  assert(!t.dirty());
  const auto second = root / "fresh-pbr2";
  auto center = 18 + 3 * (64 * 128 + 64);
  assert(readFile(second / "metalness.tga").at(center) == 255);
  assert(readFile(second / "height.tga").at(center) == 102);
  assert(readFile(second / "roughness.tga").at(center) == 0);
  auto packed = readFile(second / "orm.tga");
  assert(packed.at(center) == 255 && packed.at(center + 1) == 0);
  assert(readFile(second / "albedo.tga") == readFile(folder / "albedo.tga"));
  assert(readFile(second / "normal.tga") != readFile(folder / "normal.tga"));
  click(136, 233); // Erase
  click(584, 325);
  t.save();
  assert(readFile(root / "fresh-pbr3" / "height.tga") ==
         readFile(folder / "height.tga"));
  bool exists = false;
  try {
    t.create(root / "fresh.tga");
  } catch (const std::runtime_error &) {
    exists = true;
  }
  assert(exists && readFile(root / "fresh.tga") == baseTexture);
  for (bool bmp : {false, true}) {
    auto dir = root / (bmp ? "bmp" : "tga");
    fs::create_directory(dir);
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
    // Failed imports must preserve the current stroke and undo history.
    const auto candidate = dir / ("broken" + ext);
    auto reject = [&](const fs::path &file, string reason) {
      try {
        t.open(file);
        assert(false);
      } catch (const std::runtime_error &error) {
        assert(string(error.what()).find(reason) != string::npos);
      }
      assert(t.dirty());
    };
    auto invalid = b;
    if (bmp)
      invalid[2] = 54; // declared size excludes all pixels
    else
      invalid[17] |= 7; // 15 alpha bits in a four-byte pixel
    writeFile(candidate, invalid);
    reject(candidate, bmp ? "BMP" : "alpha");
    invalid = b;
    invalid.resize(base + stride * 7 - 1);
    writeFile(candidate, invalid);
    reject(candidate, "truncated");
    writeFile(candidate, {1, 2, 3});
    reject(candidate, "header");
    fs::resize_file(candidate, 80 * 1024 * 1024 + 1);
    reject(candidate, "80 MiB");
    fs::remove(candidate);
    reject(candidate, "missing");
    reject(dir, "regular");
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
    // Derive maps from a pending paint stroke. Keep the source orientation
    // and the previous export intact across repeated material exports.
    click(110, 125); // white
    click(485, 222);
    assert(t.dirty());
    auto first = dir / "test-pbr2";
    fs::create_directory(dir / "test-pbr1");
    writeFile(dir / "test-pbr1" / "normal.tga", {1, 2, 3});
    click(680, 15);
    t.draw(c, colors[4]);
    auto pixel = [&](int x, int y) {
      return c.pixels[size_t(222 + 32 * y) * c.w + 485 + 32 * x];
    };
    assert(pixel(3, 3) == 0x8080ff);
    assert((pixel(1, 0) >> 16) > 128);
    assert(((pixel(0, 1) >> 8) & 255) < 128);
    click(42, 482);
    assert(t.dirty());
    auto normal = readFile(first / "normal.tga");
    auto rough = readFile(first / "roughness.tga");
    assert(normal.size() == 18 + 7 * 7 * 3 && rough.size() == normal.size());
    assert(normal[2] == 2 && normal[12] == 7 && normal[14] == 7 && normal[16] == 24 &&
           normal[17] == 32);
    assert(normal[23] > 128 && normal[40] < 128);
    assert(rough[18] < rough[21] && rough[18] == rough[19] && rough[19] == rough[20]);
    click(38, 192);
    key(SDLK_S);
    auto second = dir / "test-pbr3";
    auto flipped = readFile(second / "normal.tga");
    assert(flipped[40] > 128 && flipped[23] == normal[23]);
    assert(readFile(first / "normal.tga") == normal);
    assert((readFile(dir / "test-pbr1" / "normal.tga") == Bytes{1, 2, 3}));
    click(803, 16);
    t.draw(c, colors[0]);
    assert(pixel(0, 0) == rough[18] * 0x010101u);
    click(25, 124);
    t.draw(c, colors[0]);
    assert(pixel(0, 0) > pixel(1, 0));
    click(34, 156);
    for (int i = 0; i < (bmp ? 4 : 5); i++) {
      click(60, 93);
      t.draw(c, colors[0]);
    }
    click(865, 17);
    for (int y : {260, 319, 379, 441}) {
      click(169, y);
      t.draw(c, colors[0]);
      click(24, y);
    }
    e.type = SDL_EVENT_MOUSE_WHEEL;
    e.wheel.mouse_x = 485;
    e.wheel.mouse_y = 222;
    e.wheel.y = 1;
    t.event(e);
    t.draw(c, colors[0]);
    e.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
    e.button.button = SDL_BUTTON_MIDDLE;
    e.button.x = 500;
    e.button.y = 300;
    t.event(e);
    e.type = SDL_EVENT_MOUSE_MOTION;
    e.motion.xrel = 40;
    e.motion.yrel = -25;
    t.event(e);
    e.type = SDL_EVENT_WINDOW_FOCUS_LOST;
    t.event(e);
    click(38, 519);
    click(574, 17);
    key(SDLK_Z);
    assert(!t.dirty());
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
  std::cout << "Texture brush, orientation, alpha, undo and material exports "
               "passed\n";
}
