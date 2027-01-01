#include "../src/navigation.hpp"
#include <cassert>
#include <fstream>
#include <cmath>
#include <iostream>
using Graph = Navigation::Graph;
using Point = Navigation::Point;
int main(int argc, char **argv) {
  for (int i = 1; i < argc; ++i) {
    std::ifstream f(argv[i], std::ios::binary);
    Navigation::Bytes b(std::istreambuf_iterator<char>(f), {});
    auto g = Graph::decode(b);
    assert(g.encode() == b);
    std::cout << argv[i] << "  " << g.nodes.size() << " nodes\n";
  }
  Graph g;
  auto h = [](double x, double) { return x * .1; };
  auto wall = [](Point a, Point b) { return (a.x < 1) != (b.x < 1); };
  assert(g.generate({}, 4, 2, false, 7, h, wall) == 9);
  for (auto &n : g.nodes) {
    assert(n.meta[2] == 7 && n.x <= 0 && n.count);
    for (int i = 0; i < n.count; ++i)
      assert(g.nodes[n.links[i]].has(int(&n - g.nodes.data())));
  }
  assert(g.generate({}, 4, 2, true, 8, h, wall) == 16);
  g.nodes[0].links[15] = 65494;
  g.zones[7][2] = 4;
  auto b = g.encode();
  assert(Graph::decode(b).encode() == b);
  auto invalid = [](Navigation::Bytes bytes) {
    try {
      Graph::decode(bytes);
      assert(false);
    } catch (const std::runtime_error &) {
    }
  };
  b[27] = 17;
  invalid(b);
  b.pop_back();
  invalid(b);
  invalid({});
  g.nodes[0].count = 0;
  assert(g.repair() > 0);
  assert(g.repair() == 0);
  g.erase(0);
  for (auto &n : g.nodes)
    for (int k = 0; k < n.count; ++k)
      assert(n.links[k] < g.nodes.size());
  assert(g.link(3, true, wall) > 0);
  Navigation model;
  model.load({});
  model.replace(g);
  assert(model.dirty());
  assert(model.undo() && !model.dirty());
  assert(model.redo() && model.dirty());
  auto p = Navigation::rotate({0, 1, 0}, 90, 30);
  assert(std::abs(p.x - std::sqrt(.75)) < 1e-6 && std::abs(p.y) < 1e-6 &&
         std::abs(p.z - .5) < 1e-6);
}
