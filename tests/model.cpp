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
  reject("# OpenBHD clip 3601 25\n" + points + "f 1 2 3\n");
  reject("# OpenBHD clip 40 0\n" + points + "f 1 2 3\n");
  reject("# OpenBHD key 1 0 0 0 0 1 0 0 4\n" + points + "f 1 2 3\n");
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
  key(SDLK_HOME);
  click(210, 545);
  assert(model::sample(m.assetEdit(), 25)[3] == .78125);
  click(210, 545);
  assert(model::sample(m.assetEdit(), 99)[3] == 0);
  click(540, 544);
  click(675, 544);
  key(SDLK_END);
  click(934, 455);
  click(934, 489);
  key(SDLK_C, SDL_KMOD_CTRL);
  key(SDLK_LEFT, SDL_KMOD_CTRL);
  key(SDLK_HOME);
  key(SDLK_RIGHT);
  key(SDLK_V, SDL_KMOD_CTRL);
  m.exportObj(target);
  model::readObj(target, edit);
  assert(edit.fps == 21 && edit.end == 210 && edit.keys.count(209) &&
         !edit.keys.count(210));
  assert(edit.keys.at(1)[5] == 5 && edit.keys.at(1)[6] == 5 && edit.curve(0) == 2);
  auto pose = model::neutral;
  pose[5] = 90;
  model::Edit stable;
  model::Transform turn(stable, {}, pose);
  assert(std::abs(turn.rotate({0, 1, 0}).z - 1) < 1e-9);
  auto enter = [&](int x, int y, const char *value) {
    click(x, y);
    SDL_Event event{};
    event.type = SDL_EVENT_TEXT_INPUT;
    event.text.text = value;
    m.event(event);
    key(SDLK_RETURN);
  };
  enter(887, 394, "360");
  assert(m.assetEdit().keys.at(1)[3] == 360);
  enter(480, 542, "205");
  assert(m.assetEdit().end == 210);
  key(SDLK_ESCAPE);
  enter(480, 542, "3600");
  enter(611, 542, "60");
  assert(m.assetEdit().end == 3600 && m.assetEdit().fps == 60);
  m.draw(c, colors[4]);
  assert(key(SDLK_ESCAPE) == ModelViewer::Request::Close);
  assert(key(SDLK_O, SDL_KMOD_CTRL) == ModelViewer::Request::Open);
  m.importFile(folder);
  key(SDLK_PAGEDOWN);
  m.exportObj(target);
  assert(model::readObj(target, edit).corners[0].p.x == 0);
  // Navigating a folder must not discard unsaved changes.
  key(SDLK_K);
  key(SDLK_PAGEUP);
  assert(m.dirty());
  auto cube = model::changed({}, -1, model::Cube);
  assert(cube.corners.size() == 36);
  assert(model::changed({}, -1, model::Plane).corners.size() == 6);
  assert(model::changed({}, -1, model::Sphere).corners.size() == 528 * 3);
  assert(model::changed({}, -1, model::Cylinder).corners.size() == 96 * 3);
  auto flipped = model::changed(cube, 0, model::Reverse);
  assert(flipped.corners[0].n.x == -cube.corners[0].n.x);
  auto divided = model::changed(cube, 0, model::Subdivide);
  assert(divided.corners.size() == 45 && divided.uv);
  m.create();
  m.draw(c, colors[0]);
  click(780, 369);
  m.draw(c, colors[0]);
  assert(m.assetMesh().corners.size() == 36 + 96 * 3);
  enter(30, 590, "4");
  assert(m.assetMesh().corners[0].p.x == .5);
  key(SDLK_DELETE);
  assert(m.assetMesh().corners.size() == 36);
  m.create();
  m.draw(c, colors[0]);
  click(364, 305);
  click(903, 308);
  m.draw(c, colors[0]);
  key(SDLK_DELETE);
  assert(m.assetMesh().corners.size() == 36);
  key(SDLK_D, SDL_KMOD_CTRL);
  assert(m.assetMesh().corners.size() == 72);
  m.draw(c, colors[0]);
  enter(30, 590, "3");
  enter(270, 590, "2");
  assert(m.assetMesh().corners[36].p.x == 4);
  enter(660, 590, "90");
  auto &point = m.assetMesh().corners[36];
  assert(std::abs(point.p.x - 3.5) < 1e-8 && std::abs(point.n.y - 1) < 1e-8 &&
         point.uv);
  assert(m.assetMesh().corners[0].p.x == .5);
  key(SDLK_DELETE);
  assert(m.assetMesh().corners.size() == 36);
  key(SDLK_Z, SDL_KMOD_CTRL);
  assert(m.assetMesh().corners.size() == 72);
  m.create();
  m.draw(c, colors[0]);
  click(364, 305);
  click(774, 444);
  m.exportObj(target);
  assert(model::readObj(target, edit).corners.size() == 54);
  key(SDLK_DELETE);
  m.exportObj(target);
  assert(model::readObj(target, edit).corners.size() == 51);
  key(SDLK_Z, SDL_KMOD_CTRL);
  m.draw(c, colors[1]);
  click(914, 275);
  m.draw(c, colors[1]);
  auto original = c.pixels;
  click(766, 493);
  m.draw(c, colors[1]);
  assert(c.pixels != original);
  m.exportObj(target);
  assert(model::readObj(target, edit).corners.size() == 54 && edit.material[4] == .94);
  auto image = folder / "base.tga";
  std::vector<unsigned char> tga(18 + 3, 0);
  tga[2] = 2;
  tga[12] = tga[14] = 1;
  tga[16] = 24;
  tga[20] = 255;
  std::ofstream(image, std::ios::binary)
      .write(reinterpret_cast<const char *>(tga.data()), tga.size());
  m.importFile(image);
  key(SDLK_U);
  m.draw(c, colors[0]);
  assert(std::count(c.pixels.begin(), c.pixels.end(), 0xff0000u) > 100);
  for (auto type : {"normal.tga", "roughness.tga", "metalness.tga"}) {
    fs::rename(image, folder / type);
    image = folder / type;
    m.importFile(image);
    m.draw(c, colors[0]);
  }
  click(800, 561);
  m.draw(c, colors[0]);
  assert(std::count(c.pixels.begin(), c.pixels.end(), 0xff0000u) < 100);
  fs::remove(image);
  m.importFile(target);
  m.draw(c, colors[0]);
  assert(!m.dirty());
#ifdef OPENBHD_ASSIMP
  auto ply = folder / "triangle.PLY";
  std::ofstream(ply)
      << "ply\nformat ascii 1.0\nelement vertex 3\nproperty float x\nproperty float "
         "y\nproperty float z\nelement face 1\nproperty list uchar int "
         "vertex_indices\nend_header\n0 0 0\n1 0 0\n0 1 0\n3 0 1 2\n";
  m.importFile(ply);
  m.exportObj(target);
  assert(model::readObj(target, edit).corners.size() == 3);
  fs::remove(ply);
#ifdef OPENBHD_MCP
  auto glb = folder / "test.glb";
  save("v 0 0 0\nv 1 0 0\nv 1 2 3\nvt .25 .75\nvt .5 .25\nvt .25 .5\nf 1/1 2/2 3/3\n");
  m.importObj(input);
  m.exportObj(glb);
  m.importFile(glb);
  const auto &roundtrip = m.assetMesh().corners;
  assert(roundtrip.size() == 3 && roundtrip[2].p.y == 2 && roundtrip[2].p.z == 3);
  assert(roundtrip[0].uv && roundtrip[0].u == .25 && roundtrip[0].v == .75);
  fs::remove(glb);
#endif
  auto binary = folder / "vertices.bin", gltf = folder / "triangle.gltf";
  float vertices[] = {0, 0, 0, 1, 0, 0, 0, 1, 0};
  std::ofstream(binary, std::ios::binary)
      .write(reinterpret_cast<const char *>(vertices), sizeof(vertices));
  auto source = [&](const char *uri) {
    std::ofstream(gltf)
        << R"({"asset":{"version":"2.0"},"buffers":[{"uri":")" << uri
        << R"(","byteLength":36}],"bufferViews":[{"buffer":0,"byteLength":36}],"accessors":[{"bufferView":0,"componentType":5126,"count":3,"type":"VEC3","max":[1,1,0],"min":[0,0,0]}],"materials":[{"pbrMetallicRoughness":{"metallicFactor":0.75}}],"meshes":[{"primitives":[{"attributes":{"POSITION":0},"material":0}]}],"nodes":[{"mesh":0}],"scenes":[{"nodes":[0]}],"scene":0})";
  };
  source("vertices.bin");
  m.importFile(gltf);
  m.exportObj(target);
  assert(model::readObj(target, edit).corners.size() == 3 && edit.material[4] == .75);
  source(("../" + folder.filename().u8string() + "/vertices.bin").c_str());
  m.create();
  try {
    m.importFile(gltf);
    assert(false);
  } catch (const std::runtime_error &) {
  }
  assert(m.dirty());
  fs::remove(binary);
  fs::remove(gltf);
#endif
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
