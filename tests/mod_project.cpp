#include "../src/mod_project.hpp"
#include <SDL3/SDL.h>
#include <cassert>
#include <fstream>
#include <iostream>
#include <random>
#include <stdexcept>
using namespace modding;
namespace fs = std::filesystem;
using std::string;
template <class F> void reject(F f) {
  try {
    f();
  } catch (const std::runtime_error &) {
    return;
  }
  throw std::runtime_error("Unexpected successful mod action");
}
static string read(const fs::path &file) {
  std::ifstream in(file, std::ios::binary);
  return string(std::istreambuf_iterator<char>(in), {});
}
int main() {
  if (!available()) {
    reject([] { parse("{}"); });
    return 0;
  }
  auto root = fs::temp_directory_path() /
              ("openbhd-mod-" + std::to_string(std::random_device{}()));
  if (!fs::create_directory(root))
    throw std::runtime_error("Cannot create test folder");
  struct Cleanup {
    fs::path path;
    ~Cleanup() {
      std::error_code ec;
      fs::remove_all(path, ec);
    }
  } cleanup{root};
  auto create = [&](string folder, string stem) {
    auto file = root / folder / (stem + ".bms");
    fs::create_directories(file.parent_path() / "assets");
    std::ofstream(file) << "BMS";
    return file;
  };
  auto main = create("Current", "MyMod"), a = create("A", "A"),
       b = create("B", "other");
  auto dir = main.parent_path();
  assert(load(main).version == "1.0.0");
  reject([&] { parse("{}"); });
  reject([&] { parse(string(65537, ' ')); });
  reject([&] {
    parse(
        R"({"version":"1.2.3","enabled":true,"enabled":false,"dependencies":[],"overrides":[]})");
  });
  Config bad;
  for (auto s : {"", "01.0.0", "1.2", "0.1.2.3", "0.0.-1", "0001.0.0", "1.0.10000"}) {
    bad.version = s;
    reject([&] { save(main, bad); });
  }
  bad = Config{};
  for (auto s :
       {"../a.png", "NUL.png", "con.png", "a/b.png", "..\\a.png", "a.png.exe", ""}) {
    bad.overrides = {{1032, "", s}};
    reject([&] { encode(bad); });
  }
  bad = Config{};
  bad.dependencies = {{"../parent", "1.0.0"}};
  reject([&] { encode(bad); });
  bad.dependencies = {{"same", "1.0.0"}, {"SAME", "1.0.0"}};
  reject([&] { encode(bad); });
  Config current, other, shared;
  current.dependencies = {{"A", "2.0.0"}, {"B", "1.0.0"}};
  save(main, current);
  assert(parse(encode(load(main))).dependencies.size() == 2);
  reject([&] { compile(main, current); });
  save(a, other);
  save(b, shared);
  reject([&] { compile(main, current); });
  other.version = "2.0.0";
  other.enabled = false;
  save(a, other);
  reject([&] { compile(main, current); });
  other.enabled = true;
  other.dependencies = {{"B", "1.0.0"}};
  save(a, other);
  shared.dependencies = {{"Current", "1.0.0"}};
  save(b, shared);
  reject([&] { compile(main, current); });
  shared.dependencies.clear();
  save(b, shared);
  assert(dependencies(main).size() == 2);
  auto compiled = compile(main, current);
  assert(compiled.order.size() == 3 && compiled.order[0].name == "B" &&
         compiled.order[2].name == "Current");
  assert(report(compiled).find("compiledBytes") != string::npos);
  std::ofstream(b.parent_path() / "second.mod.json") << encode(other);
  reject([&] { compile(main, current); });
  fs::remove(b.parent_path() / "second.mod.json");
  current.overrides = {{1032, "", "test.png"}};
  reject([&] { compile(main, current); });
  auto image = dir / "assets" / "test.png";
#ifndef _WIN32
  fs::create_symlink(main, image);
  reject([&] { compile(main, current); });
  fs::remove(image);
  fs::create_directory_symlink(b.parent_path(), root / "linked");
  Config linked;
  linked.dependencies = {{"linked", "1.0.0"}};
  reject([&] { compile(main, linked); });
#endif
#if SDL_VERSION_ATLEAST(3, 4, 0)
  auto surface = SDL_CreateSurface(2, 2, SDL_PIXELFORMAT_RGBA32);
  if (!surface || !SDL_SavePNG(surface, image.string().c_str()))
    throw std::runtime_error(SDL_GetError());
  SDL_DestroySurface(surface);
  assert(assets(main).size() == 1);
  fs::copy_file(image, a.parent_path() / "test.png");
  other.overrides = current.overrides;
  save(a, other);
  auto mapped = compile(main, current, {1034});
  assert(mapped.owners.at(1032) == "Current" && mapped.notes.size() == 2);
  assert(mapped.models.size() >= 12 &&
         string(mapped.models.begin(), mapped.models.begin() + 8) == "BHDMOD01");
#else
  current.overrides.clear();
#endif
  current.enabled = false;
  save(main, current);
  assert(compile(main, current).models.empty());
  reject([&] { package(main, "BH01"); });
  current.enabled = true;
  save(main, current);
  std::ofstream(dir / "MyMod.wac") << "Script";
  std::ofstream(dir / "MyMod.land") << "Land";
  std::ofstream(dir / "secret.pff") << "private test file";
  std::ofstream(dir / "MyMod.cine", std::ios::binary)
      << "BHDCINE1\ncue\t1\t-1\t3\tline.wav\tVoice line\n";
  reject([&] { package(main, "BH01"); });
  fs::create_directory(dir / "voices");
  std::ofstream(dir / "voices" / "line.wav") << "audio";
  std::ofstream(dir / "voices" / "unused.wav") << "unrelated";
  reject([&] { package(main, "../x"); });
  auto path = package(main, "BH01");
  auto zip = read(path);
  assert(zip.substr(0, 4) == "PK\3\4" && zip.substr(zip.size() - 22, 4) == "PK\5\6");
  for (auto name : {"mission.bms", "mission.cine", "mission.wac", "mission.land",
                    "voices/line.wav", "manifest.json", "Play.txt"})
    assert(zip.find(name) != string::npos);
  for (auto name : {"unused.wav", "secret.pff", "private test file", "assets/test.png"})
    assert(zip.find(name) == string::npos);
  reject([&] { package(main, "BH01"); });
  assert(read(path) == zip);
  fs::remove(path);
  assert(read(package(main, "BH01")) == zip);
  std::cout << "Mod manifests, dependency order, overrides and private ZIP passed\n";
}
