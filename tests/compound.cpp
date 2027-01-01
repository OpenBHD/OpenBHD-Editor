#include "../src/compound.hpp"
#include <cassert>
#include <cmath>
#include <fstream>
#include <iostream>
#include <stdexcept>
using namespace editor;
namespace fs = std::filesystem;

template <class F> void rejects(F fn) {
  try {
    fn();
  } catch (const std::runtime_error &) {
    return;
  }
  throw std::runtime_error("Invalid compound operation accepted");
}

int main(int argc, char **argv) {
  assert(argc == 2);
  auto mission = fs::path(argv[1]) / "sample.bms";
  auto copy = mission.parent_path() / "copy.bms";
  std::vector<unsigned char> b(616 + 3 * 176 + 20096 + 16);
  b[0] = 'B';
  b[1] = 'M';
  b[2] = 'S';
  b[3] = 17;
  for (int i = 0; i < 3; ++i) {
    b[164 + i * 4] = 1;
    b[616 + i * 176] = i + 1;
    b[616 + i * 176 + 8] = i + 1;
  }
  b[616 + 176 + 18] = 2;
  b[616 + 176 + 26] = 3;
  b[616 + 176 + 52] = 45;
  b[616 + 176 + 72] = 18;
  b[616 + 176 + 73] = 6;
  b[616 + 176 + 174] = 240;
  b[616 + 352] = 113;
  b[617 + 352] = 23;
  Document doc;
  doc.loadBytes(b);
  doc.copy(0);
  Compounds groups;
  groups.load(mission);
  assert(!groups.dirty());
  rejects([&] { groups.store("../test", doc, {0}); });
  rejects([&] { groups.store("start", doc, {2}); });
  rejects([&] { groups.store("repeated", doc, {0, 0}); });
  groups.store("Farm_02", doc, {1, 0});
  assert(groups.dirty());
  rejects([&] { groups.store("Farm_02", doc, {0}); });
  groups.save(mission);
  assert(!groups.dirty());
  Compounds read;
  read.load(mission);
  assert(read.names() == std::vector<std::string>{"Farm_02"});
  read.save(copy);
  rejects([&] { groups.save(copy); });
  auto rows = read.stamp(doc, "Farm_02", {10, 20, 30}, 90, 2);
  assert(rows.size() == 2 && rows[0] > rows[1]);
  auto first = doc.objects()[rows[0]], second = doc.objects()[rows[1]];
  assert(first.x == 10 && first.y == 18 && first.z == 33 &&
         first.heading == 135);
  assert(second.x == 10 && second.y == 22 && second.z == 30 &&
         second.heading == 90);
  assert(first.id == 9998 && second.id == 9999 && first.group == 18 &&
         first.route == 6);
  assert(doc.bytes()[616 + rows[0] * 176 + 174] == 240);
  doc.undo();
  assert(doc.bytes() == b && !doc.canUndo());
  auto paste = doc.paste();
  assert(doc.objects()[paste].type == 1);
  doc.undo();
  auto path = Compounds::sample({{0, 0, 0}, {0, 3, 6}, {5, 3, 1}}, 2, 15);
  assert(path.size() == 4 && path[1].y == 2 && path[1].z == 4 &&
         path[1].heading == 15);
  assert(path[2].x == 1 && path[2].z == 5 && path[2].heading == 105);
  auto bend = Compounds::sample({{0, 0, 0}, {0, 2, 0}, {2, 2, 0}}, 2);
  assert(bend.size() == 2 && bend[1].x == 0 && bend[1].heading == 90);
  path[3].z = -4.5;
  auto line = Compounds::placeLine(doc, 1, path);
  assert(doc.objects()[line[3]].z == -4.5 && doc.objects()[line[3]].x == 3);
  auto edited = doc.bytes();
  doc.undo();
  assert(doc.bytes() == b && !doc.canUndo());
  doc.redo();
  assert(doc.bytes() == edited);
  doc.undo();
  rejects([&] { Compounds::placeLine(doc, 0, path); });
  rejects([&] { Compounds::placeLine(doc, 2, path); });
  rejects([&] { Compounds::sample({{0, 0, 0}, {0, 0, 2}}, 1); });
  rejects([&] { Compounds::sample({{0, 0, 0}, {1, 1, 2}}, NAN); });
  rejects([&] { Compounds::sample({{0, 0, 0}, {257, 0, 2}}, 1); });
  assert(Compounds::sample({{0, 0, 0}, {256, 0, 2}}, 1).size() == 256);
  path.back().z = INFINITY;
  rejects([&] { Compounds::placeLine(doc, 1, path); });
  rejects([&] { groups.stamp(doc, "Farm_02", {0, 0, 32767}); });
  rejects([&] { groups.stamp(doc, "Farm_02", {0, 0, 0}, 0, 0); });
  assert(doc.bytes() == b && !doc.canUndo());
  Compounds::transform(doc, {0, 1, 2}, {1, 2, 3}, 0, 1, false);
  assert(doc.objects()[2].x == 1 && doc.objects()[1].z == 6);
  doc.undo();
  rejects([&] { Compounds::transform(doc, {0, 1, 2}, {}, 0, 1, true); });
  auto copies = Compounds::transform(doc, {0, 1}, {1, 2, 3}, 90, 2, true);
  assert(doc.objects()[copies[0]].y == 4 && doc.objects()[copies[1]].y == 0);
  doc.undo();
  assert(doc.bytes() == b && !doc.canUndo());
  groups.remove("Farm_02");
  groups.save(mission);
  groups.load(mission);
  assert(groups.names().empty());
  for (int i = 0; i < 32; ++i)
    groups.store(std::to_string(i), doc, {0});
  rejects([&] { groups.store("extra", doc, {1}); });
  auto side = mission.parent_path() / "sample.compounds";
  for (auto bad : {"", "{}extra", "{\"A\":\"bad\"}", "{\"../bad\":\"\"}",
                   "{\"x\":\"AAAA\"}"}) {
    std::ofstream(side) << bad;
    rejects([&] { groups.load(mission); });
    assert(groups.names().size() == 32 && groups.dirty());
  }
  std::cout
      << "Compound persistence, transforms, bends, undo and rejection passed\n";
}
