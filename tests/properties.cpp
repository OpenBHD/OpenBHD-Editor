// Use synthetic scenes only. Pass a failing seed to tests/properties.sh to replay it.
#include "../src/document.hpp"
#include "../src/navigation.hpp"
#include <algorithm>
#include <cmath>
#include <fstream>
#include <iostream>
#include <numeric>
#include <random>
#include <sstream>
#include <stdexcept>

namespace {
using Bytes = Navigation::Bytes;
using Graph = Navigation::Graph;
using Point = Navigation::Point;
using Path = std::filesystem::path;
std::mt19937 gen;
int draw(int a, int b) { return std::uniform_int_distribution<int>(a, b)(gen); }
void require(bool ok, const char *message) {
  if (!ok)
    throw std::logic_error(message);
}
template <class F> void reject(F fn) {
  try {
    fn();
  } catch (const std::runtime_error &) {
    return;
  }
  throw std::logic_error("accepted invalid input");
}
void put(Bytes &b, size_t i, unsigned n, int width = 4) {
  for (int j = 0; j < width; ++j)
    b.at(i + j) = uint8_t(n >> (8 * j));
}
Bytes mission(int count) {
  Bytes b(616 + 176 * count + 20096 + 16);
  put(b, 0, 0x11534d42);
  put(b, 168, count);
  for (int j = 0; j < count; ++j) {
    size_t row = 616 + j * 176;
    put(b, row, 17, 2);
    put(b, row + 8, j + 1, 2);
    for (int k = 16; k <= 24; k += 4)
      put(b, row + k, draw(-655360, 655360));
    put(b, row + 52, draw(0, 359), 2);
    put(b, row + 54, draw(-90, 90), 2);
  }
  return b;
}
void document() {
  auto bytes = mission(draw(2, 32));
  editor::Document d;
  d.loadBytes(bytes);
  editor::Selection selected(d.objects().size());
  std::iota(selected.begin(), selected.end(), 0);
  std::shuffle(selected.begin(), selected.end(), gen);
  selected.resize(draw(2, int(selected.size())));
  auto before = d.objects();
  double dx = draw(-2000, 2000) / 16., dy = draw(-2000, 2000) / 16.,
         dz = draw(-2000, 2000) / 16.;
  int angle = draw(-1440, 1440);
  d.transform(selected, dx, dy, dz, angle);
  auto after = d.bytes();
  std::reverse(selected.begin(), selected.end());
  editor::Document other;
  other.loadBytes(bytes);
  other.transform(selected, dx, dy, dz, angle);
  require(after == other.bytes(), "selection order affected transform");
  auto i = selected[0], j = selected[1];
  auto dist = [&](const auto &rows) {
    return std::hypot(rows[i].x - rows[j].x, rows[i].y - rows[j].y);
  };
  require(std::abs(dist(before) - dist(d.objects())) < .00003,
          "rigid transform changed distance");
  for (auto n : selected)
    require(before[n].pitch == d.objects()[n].pitch &&
                d.objects()[n].z == before[n].z + dz,
            "transform changed pitch or height");
  d.transform(selected, -dx, -dy, -dz, -angle);
  for (auto n : selected)
    require(std::hypot(before[n].x - d.objects()[n].x, before[n].y - d.objects()[n].y) <
                    .00005 &&
                before[n].heading == d.objects()[n].heading,
            "inverse transform drift");
  if (after != bytes) {
    d.undo();
    require(d.bytes() == after, "failed inverse undo");
    d.undo();
    require(d.bytes() == bytes, "failed initial undo");
    d.redo();
    require(d.bytes() == after, "failed redo");
  }
  auto stable = d.bytes();
  reject([&] { d.transform({i, i}, 0, 0, 0); });
  reject([&] { d.transform(selected, NAN, 0, 0); });
  reject([&] { d.transform(selected, 0, 0, INFINITY); });
  reject([&] { d.transform(selected, 0, 0, 0, NAN); });
  reject([&] { d.transform(selected, 65536, 0, 0); });
  bytes.resize(draw(0, int(bytes.size()) - 1));
  reject([&] { d.loadBytes(bytes); });
  require(d.bytes() == stable, "rejected document operation changed data");
}
void graph() {
  Graph g;
  int count = draw(2, 72);
  g.nodes.resize(count);
  for (auto &n : g.nodes) {
    n.x = draw(-99, 99);
    n.y = draw(-99, 99);
    n.z = draw(-3, 3);
    for (auto &m : n.meta)
      m = uint8_t(gen());
    for (auto &i : n.links)
      i = uint16_t(gen());
  }
  for (auto &zone : g.zones)
    for (auto &m : zone)
      m = uint8_t(gen());
  auto translated = g;
  for (auto &n : translated.nodes) {
    n.x -= 1024;
    n.y += 2048;
  }
  double range = draw(4, 60);
  g.link(range, true);
  translated.link(range, true);
  for (int i = 0; i < count; ++i) {
    auto &n = g.nodes[i];
    require(n.links == translated.nodes[i].links &&
                n.count == translated.nodes[i].count,
            "translation affected neighbors");
    require(n.count <= 10 && !n.has(i), "unexpected node degree or self link");
    for (int k = 0; k < n.count; ++k)
      require(g.nodes.at(n.links[k]).has(i), "asymmetric automatic connection");
  }
  require(!g.repair(), "repair not idempotent");
  auto malformed = g;
  malformed.nodes[0].count = 1;
  malformed.nodes[0].links[0] = uint16_t(count);
  reject([&] { malformed.encode(); });
  malformed.nodes[0].links[0] = 0xff55;
  auto opaque = malformed.encode();
  require(Graph::decode(opaque).encode() == opaque, "opaque link lost");
  put(opaque, 28, count, 2);
  reject([&] { Graph::decode(opaque); });
  auto encoded = g.encode();
  require(Graph::decode(encoded).encode() == encoded, "AIN byte drift");
  for (int i = 0; i < 12; ++i) {
    auto bytes = encoded;
    size_t offset = draw(0, int(bytes.size()) - 1);
    bytes[offset] ^= uint8_t(1u << draw(0, 7));
    try {
      auto decoded = Graph::decode(bytes);
      require(decoded.encode() == bytes, "mutated AIN drift");
      decoded.repair();
      decoded.erase(draw(0, count - 1));
      decoded.encode();
    } catch (const std::runtime_error &) {
    }
  }
  encoded.resize(draw(0, int(encoded.size()) - 1));
  reject([&] { Graph::decode(encoded); });
  g.erase(draw(0, count - 1));
  for (int i = 0; i < count - 1; ++i)
    for (int k = 0; k < g.nodes[i].count; ++k)
      require(g.nodes.at(g.nodes[i].links[k]).has(i), "delete damaged links");
  Navigation nav;
  nav.replace(g);
  require(nav.dirty() && nav.undo() && !nav.dirty() && nav.redo(),
          "navigation history drift");
  auto stable = nav.graph().encode();
  g.nodes.front().x = NAN;
  reject([&] { nav.replace(g); });
  require(nav.graph().encode() == stable, "invalid node committed");
}
View scene() {
  uint32_t header[] = {0x31444842, 1, 0, 0, 1, 1, 0, 0, 1, 1};
  std::string raw(reinterpret_cast<char *>(header), sizeof header);
  for (int i = 0; i < 1024 * 1024; ++i)
    raw.append("\0\4", 2);
  raw.resize(raw.size() + 4 * 1024 * 1024);
  uint32_t shape[] = {17, 3};
  float triangle[] = {-4, 0,  0, 0, 0, -1, 1, 1, 4, 0,  0, 0,
                      0,  -1, 1, 1, 0, 0,  5, 0, 0, -1, 1, 1};
  raw.append(reinterpret_cast<char *>(shape), sizeof shape);
  raw.append(reinterpret_cast<char *>(triangle), sizeof triangle);
  std::istringstream input(raw);
  View v;
  v.loadStream(input);
  return v;
}
void wall() {
  auto v = scene();
  editor::Document d;
  auto b = mission(1);
  put(b, 632, 0);
  put(b, 636, 0);
  put(b, 640, 4 * 65536);
  put(b, 668, 0);
  Navigation nav;
  Graph g;
  g.nodes.resize(2);
  g.nodes[0].y = -2;
  g.nodes[1].y = 2;
  g.nodes[0].z = g.nodes[1].z = 4;
  nav.replace(g);
  d.loadBytes(b);
  require(nav.link(v, d, 5, true) == 0, "edge crossed a wall");
  put(b, 668, 90, 2);
  put(b, 632, 3 * 65536);
  d.loadBytes(b);
  require(nav.link(v, d, 5, true) == 1, "edge incorrectly blocked");
  put(b, 632, 0);
  put(b, 668, 0, 2);
  put(b, 670, 90, 2);
  d.loadBytes(b);
  require(nav.link(v, d, 5, true) == 1, "pitch ignored");
  editor::Document empty;
  empty.loadBytes(mission(0));
  empty.replaceArea(0, {1, -4 * 65536, 4 * 65536, -2 * 65536, 2 * 65536, 0, 0, 0});
  Navigation zone;
  require(zone.fill(v, empty, 0, 2, 8) == 15, "mission area fill ignored bounds");
  empty.replaceArea(0,
                    {1, -4 * 65536, 4 * 65536, -2 * 65536, 2 * 65536, 0, 2 * 65536, 2});
  require(zone.fill(v, empty, 0, 1, 8) == 0, "mission area fill ignored height");
  v.setWater(6);
  require(nav.link(v, d, 5, true) == 0, "edge through water");
}
void terrain(const Path &dir) {
  auto v = scene();
  auto file = dir / "paint.bms", sidecar = dir / "paint.land";
  for (int k = 0; k < 80; ++k) {
    int x = draw(-32000, 32000), y = draw(-32000, 32000);
    auto before = v.landBytes();
    require(v.brush(x, y, draw(1, 6), draw(1, 10)), "fresh brush did not apply");
    require(v.ground(x, y) > 4 && v.ground(x + 512, y) == 4,
            "terrain edit leaked to repeated sector");
    auto after = v.landBytes();
    require(v.undoLand() && v.landBytes() == before, "terrain history undo drift");
    require(v.redoLand() && v.landBytes() == after, "terrain history redo drift");
    require(v.setWater(15) && v.ground(x, y) == 15, "water level ignored");
    require(v.undoLand() && v.landBytes() == after, "water undo drift");
    reject([&] { v.brush(x, y, NAN, 1); });
    reject([&] { v.setWater(INFINITY); });
    require(v.landBytes() == after, "invalid terrain edit changed cells");
  }
  v.saveLand(file);
  auto stable = v.landBytes();
  auto w = scene();
  w.loadLand(file);
  require(w.landBytes() == stable, "terrain round trip drift");
  for (int k = 0; k < 12; ++k) {
    std::ofstream out(sidecar, std::ios::binary | std::ios::trunc);
    out.write(reinterpret_cast<const char *>(stable.data()),
              stable.size() - 1 - k * 12);
    out.close();
    reject([&] { w.loadLand(file); });
    require(w.landBytes() == stable, "malformed terrain replaced existing data");
  }
  std::filesystem::remove(sidecar);
}
} // namespace
int main(int argc, char **argv) {
  auto temp = (argc > 1 ? Path(argv[1]) : std::filesystem::temp_directory_path()) /
              ("bhd-properties-" + std::to_string(std::random_device{}()));
  require(std::filesystem::create_directory(temp),
          "could not create private test directory");
  unsigned first = argc > 2 ? unsigned(std::stoul(argv[2])) : 1949;
  for (unsigned i = 0; i < (argc > 2 ? 1u : 6u); ++i) {
    unsigned seed = first + i;
    std::cout << "Property checks, seed " << seed << std::endl;
    gen.seed(seed);
    wall();
    terrain(temp);
    for (int k = 0; k < 64; ++k) {
      graph();
      document();
    }
  }
  std::filesystem::remove(temp);
}
