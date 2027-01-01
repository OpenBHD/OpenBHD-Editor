#include "../src/interface.hpp"
#include "../src/mod_project.hpp"
#include <cassert>
#include <iostream>

int main(int argc, char **argv) {
  if (!modding::available())
    return 0;
  assert(SDL_Init(SDL_INIT_VIDEO));
  auto dir =
      fs::temp_directory_path() / ("mod-ui-" + to_string(SDL_GetPerformanceCounter()));
  if (!fs::create_directory(dir))
    throw std::runtime_error("Cannot create private test directory");
  {
    Editor app;
    std::vector<unsigned char> data(616 + 176 + 20096 + 16);
    std::copy_n("BMS\x11", 4, data.begin());
    data[168] = 1;
    data[616] = 8;
    data[617] = 4;
    app.doc.loadBytes(data);
    app.reset();
    try {
      app.modManager.open(app);
      assert(false);
    } catch (const std::runtime_error &) {
    }
    for (string name : {"first", "second", "project"}) {
      fs::create_directory(dir / name);
      app.path = dir / name / "harbor.bms";
      app.doc.save(app.path);
      if (name != "project")
        modding::save(app.path, {});
    }
    app.base = "BH01";
    std::ofstream(dir / "project" / "hut.glb") << "bad";
    std::ofstream(dir / "project" / "wall.png") << "bad";
    Canvas c{1024, 720, std::vector<uint32_t>(1024 * 720)};
    auto draw = [&] { app.draw(c); };
    auto click = [&](int x, int y) {
      SDL_Event e{};
      e.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
      e.button.x = x + (c.w - 736) / 2;
      e.button.y = y + (c.h - 584) / 2;
      e.button.button = SDL_BUTTON_LEFT;
      app.event(e);
      draw();
    };
    auto key = [&](SDL_Keycode k) {
      SDL_Event e{};
      e.type = SDL_EVENT_KEY_DOWN;
      e.key.key = k;
      app.event(e);
      draw();
    };
    auto type = [&](const char *text) {
      SDL_Event e{};
      e.type = SDL_EVENT_TEXT_INPUT;
      e.text.text = text;
      app.event(e);
      draw();
    };
    app.action("Classic light");
    app.action("Mod manager");
    draw();
    assert(app.modManager.visible() && !app.dirty());
    click(400, 110);
    click(150, 109);
    click(80, 156);
    click(400, 110);
    click(481, 110);
    click(544, 110);
    click(481, 110);
    click(481, 47);
    type("2.0.0");
    key(SDLK_RETURN);
    assert(app.dirty());
    click(160, 554);
    assert(!fs::exists(dir / "project" / "harbor.mod.json"));
    click(659, 251);
    click(112, 282);
    click(140, 331);
    click(575, 281);
    click(34, 556);
    click(623, 556);
    auto saved = modding::load(app.path);
    assert(saved.version == "2.0.0" && saved.dependencies.size() == 2);
    assert(saved.dependencies[0].name == "second" &&
           saved.dependencies[1].name == "first");
    assert(saved.overrides.size() == 1 && saved.overrides[0].model == "hut.glb");
    assert(!app.dirty());
    click(644, 286);
    click(626, 48);
    assert(app.dirty());
    assert(app.save());
    assert(!modding::load(app.path).enabled);
    click(626, 48);
#if SDL_VERSION_ATLEAST(3, 4, 0)
    auto surface = SDL_CreateSurface(2, 2, SDL_PIXELFORMAT_RGBA32);
    if (!surface ||
        !SDL_SavePNG(surface, (dir / "project" / "wall.png").string().c_str()))
      throw std::runtime_error(SDL_GetError());
    SDL_DestroySurface(surface);
    click(395, 281);
    click(390, 330);
    click(571, 283);
    click(57, 552);
#endif
    if (argc > 1)
      std::ofstream(argv[1], std::ios::binary)
          .write(reinterpret_cast<char *>(c.pixels.data()), c.pixels.size() * 4);
    click(645, 111);
    click(610, 553);
    click(44, 553);
    click(274, 550);
    assert(fs::file_size(dir / "project" / "harbor-2.0.0.zip") > 0);
    click(714, 16);
    assert(!app.modManager.visible());
    app.action("Graphite");
    app.action("Mod manager");
    draw();
    click(109, 110);
    key(SDLK_ESCAPE);
    assert(app.modManager.visible());
    key(SDLK_ESCAPE);
    assert(!app.modManager.visible());
  }
  fs::remove_all(dir);
  SDL_Quit();
  std::cout << "Mod manager checks passed\n";
}
