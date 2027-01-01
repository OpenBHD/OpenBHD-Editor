#include "../src/model.hpp"
#include "../src/interface.hpp"
#include <cassert>
#include <fstream>
#include <iostream>
#include <random>
#include <sstream>

static void importedModel() {
  namespace fs = std::filesystem;
  auto folder = fs::temp_directory_path() /
                ("openbhd-obj-" + std::to_string(std::random_device{}()));
  if (!fs::create_directory(folder))
    throw std::runtime_error("Cannot create test directory");
  auto input = folder / "test.obj", target = folder / "export.obj";
  auto save = [&](const std::string &text) {
    std::ofstream(input, std::ios::binary) << text;
  };
  ModelViewer m;
  auto reject = [&](const std::string &text) {
    save(text);
    try {
      m.importObj(input);
    } catch (const std::runtime_error &) {
      return;
    }
    throw std::runtime_error("Invalid OBJ accepted");
  };
  const std::string points = "v 0 0 0\nv 1 0 0\nv 1 1 0\nv .5 .25 0\nv 0 1 0\n";
  reject(points + "f 1 2 6\n");
  reject(points + "f -6 -2 -1\n");
  reject(points + "f 1 1 1\n");
  reject(points + "f 1 2/1 3\n");
  reject(points + "vn 0 0 0\nf 1 2 3\n");
  reject("# OpenBHD key 201 0 0 0 0 1\n" + points + "f 1 2 3\n");
  save(points + "s 1\nf 1 2 3 4 5\n");
  model::Edit edit;
  auto mesh = model::readObj(input, edit);
  assert(mesh.corners.size() == 9 && !mesh.uv);
  for (auto &v : mesh.corners)
    assert(v.n.z == 1);
  save(points + "mtllib never-follow-this.mtl\nvt 0 0\nvt 1 0\nvt 1 1\nvn 0 0 2\nf "
                "-5/1/1 -4/2/1 -3/3/1\n");
  m.importObj(input);
  Canvas c{960, 640, std::vector<uint32_t>(960 * 640)};
  m.draw(c, colors[0]);
  auto key = [&](SDL_Keycode code, SDL_Keymod mod = 0) {
    SDL_Event e{};
    e.type = SDL_EVENT_KEY_DOWN;
    e.key.key = code;
    e.key.mod = mod;
    return m.event(e);
  };
  auto click = [&](int x, int y) {
    SDL_Event e{};
    e.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
    e.button.button = SDL_BUTTON_LEFT;
    e.button.x = x;
    e.button.y = y;
    m.event(e);
    e.type = SDL_EVENT_MOUSE_BUTTON_UP;
    m.event(e);
  };
  key(SDLK_T);
  key(SDLK_U);
  m.draw(c, colors[0]);
  assert(std::count(c.pixels.begin(), c.pixels.end(), 0x436f8bu) > 100);
  key(SDLK_I);
  m.draw(c, colors[0]);
  assert(std::count(c.pixels.begin(), c.pixels.end(), 0x8080ffu) > 100);
  click(876, 145);
  assert(m.dirty());
  key(SDLK_Z, SDL_KMOD_CTRL);
  assert(!m.dirty());
  key(SDLK_Y, SDL_KMOD_CTRL);
  key(SDLK_K);
  click(364, 584);
  click(932, 395);
  key(SDLK_SPACE);
  assert(m.playing());
  m.tick();
  key(SDLK_SPACE);
  assert(!m.playing());
  assert(key(SDLK_S, SDL_KMOD_CTRL) == ModelViewer::Request::Save);
  m.exportObj(target);
  assert(!m.dirty());
  auto out = model::readObj(target, edit);
  assert(out.corners.size() == 3 && out.uv && out.corners[0].p.x == 1);
  assert(out.corners[0].n.z == 1 && out.corners[1].u == 1 && out.corners[1].v == 1);
  assert(edit.keys.size() == 2 && model::sample(edit, 50)[3] == 2.5);
  assert(key(SDLK_ESCAPE) == ModelViewer::Request::Close);
  assert(key(SDLK_O, SDL_KMOD_CTRL) == ModelViewer::Request::Open);
  fs::remove(input);
  fs::remove(target);
  fs::remove(folder);
  std::cout << "OBJ normals, UVs, winding, concave faces, transforms and keyframe "
               "round trip passed\n";
}
int main() {
  importedModel();
  View view;
  editor::Document doc;
  ModelViewer model;
  try {
    model.open(view, doc, 0);
    return 1;
  } catch (const std::runtime_error &) {
  }
  std::vector<unsigned char> b(616 + 176 + 20096 + 16);
  b[0] = 'B';
  b[1] = 'M';
  b[2] = 'S';
  b[3] = 17;
  b[164] = 1;
  b[616] = 9;
  doc.loadBytes(b);
  std::stringstream input;
  auto add = [&](const auto &n) {
    input.write(reinterpret_cast<const char *>(&n), sizeof(n));
  };
  for (int n : {0x31444842, 1, 0, 0, 0, 0, 0, 1, 1, 0})
    add(n);
  input << std::string(6 * 1024 * 1024, 0);
  for (int i = 0; i < 16384; ++i)
    add(0xff224488u);
  add(9);
  add(3);
  for (float point : {-1.f, 1.f, 0.f}) {
    add(point);
    add(0.f);
    add(point == 0 ? 1.f : -1.f);
    for (float f : {0.f, 0.f, 0.f, 0.f, 1.f})
      add(f);
  }
  view.loadStream(input);
  model.open(view, doc, 0);
  Canvas c{960, 640, std::vector<uint32_t>(960 * 640)};
  model.draw(c, colors[0]);
  auto count = [&] { return std::count(c.pixels.begin(), c.pixels.end(), 0x884422u); };
  auto n = count();
  assert(n > 192 * 192);
  SDL_Event e{};
  e.type = SDL_EVENT_MOUSE_WHEEL;
  e.wheel.y = 1;
  model.event(e);
  model.draw(c, colors[0]);
  assert(count() > n);
  e.type = SDL_EVENT_KEY_DOWN;
  e.key.key = SDLK_T;
  model.event(e);
  model.draw(c, colors[0]);
  assert(count() > 200000 && !doc.dirty());
}
