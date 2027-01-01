#include "navigation.hpp"
#include "atomic.hpp"
#ifdef OPENBHD_ENGINE
#include "runtime.hpp"
#endif
#include <algorithm>
#include <cmath>
#include <fstream>
#include <map>
#include <queue>
#include <set>

namespace {
using Point = Navigation::Point;
using Node = Navigation::Node;
using Bytes = Navigation::Bytes;
constexpr size_t limit = 32767, footer = 4 + 256 * 12;
void check(bool valid, const char *message = "Invalid NAI2 navigation graph") {
  if (!valid)
    throw std::runtime_error(message);
}
bool validPoint(Point p) {
  auto ok = [](double v) { return v >= -32768. && v <= 32767.9999847412109375; };
  return ok(p.x) && ok(p.y) && ok(p.z);
}
double distance2(Point a, Point b) {
  double x = a.x - b.x, y = a.y - b.y, z = a.z - b.z;
  return x * x + y * y + z * z;
}
void removeAt(Node &n, int i) {
  for (int k = i + 1; k < n.count; ++k)
    n.links[k - 1] = n.links[k];
  n.links[--n.count] = 0;
}
void remember(std::deque<Bytes> &d, Bytes b) {
  while (d.size() >= 16)
    d.pop_front();
  d.push_back(std::move(b));
}
using Cell = std::pair<int, int>;
struct Index {
  double size;
  std::map<Cell, std::vector<int>> cells;
  explicit Index(double size) : size(size) {}
  Cell cell(Point p) const {
    check(validPoint(p), "Invalid navigation position");
    return {int(std::floor(p.x / size)), int(std::floor(p.y / size))};
  }
  void add(Point p, int i) {
    auto &v = cells[cell(p)];
    check(v.size() < 512, "Too many overlapping nodes");
    v.push_back(i);
  }
  template <class F> void nearPoint(Point p, F f) const {
    auto [x, y] = cell(p);
    for (int a = x - 1; a <= x + 1; ++a)
      for (int b = y - 1; b <= y + 1; ++b) {
        auto it = cells.find({a, b});
        if (it != cells.end())
          for (int i : it->second)
            f(i);
      }
  }
};
} // namespace

Navigation::Graph Navigation::Graph::decode(const Bytes &b) {
  size_t pos = 0;
  auto read = [&](int n) {
    uint32_t v = 0;
    for (int i = 0; i < n; ++i)
      v |= uint32_t(b[pos++]) << (8 * i);
    return v;
  };
  check(b.size() >= 8 + footer && read(4) == 0x3249414e);
  size_t count = read(4);
  check(count <= limit && b.size() == 8 + 52 * count + footer);
  Graph g;
  g.nodes.resize(count);
  for (auto &n : g.nodes) {
    n.x = int32_t(read(4)) / 65536.;
    n.y = int32_t(read(4)) / 65536.;
    n.z = int32_t(read(4)) / 65536.;
    for (auto &m : n.meta)
      m = read(1);
    n.count = read(1);
    check(n.count <= 16);
    for (auto &i : n.links)
      i = read(2);
    // Nine TS entries are high-bit words. Preserve them without dereferencing.
    for (int k = 0; k < n.count; ++k)
      check(n.links[k] < count || n.links[k] >= 0x8000, "AIN contains a missing node");
  }
  check(read(4) == 256);
  for (auto &z : g.zones)
    for (auto &i : z)
      i = read(1);
  return g;
}
Navigation::Bytes Navigation::Graph::encode() const {
  check(nodes.size() <= limit, "Navigation graph is full");
  Bytes b;
  b.reserve(8 + 52 * nodes.size() + footer);
  auto put = [&](uint32_t v, int count) {
    while (count--) {
      b.push_back(uint8_t(v));
      v >>= 8;
    }
  };
  put(0x3249414e, 4);
  put(uint32_t(nodes.size()), 4);
  for (auto &n : nodes) {
    check(n.count <= 16 && validPoint(n));
    for (int k = 0; k < n.count; ++k)
      check(n.links[k] < nodes.size() || n.links[k] >= 0x8000,
            "AIN contains a missing node");
    for (double k : {n.x, n.y, n.z})
      put(uint32_t(int32_t(std::round(k * 65536.))), 4);
    for (auto m : n.meta)
      b.push_back(m);
    b.push_back(n.count);
    for (auto i : n.links)
      put(i, 2);
  }
  put(256, 4);
  for (auto &z : zones)
    b.insert(b.end(), z.begin(), z.end());
  return b;
}
bool Navigation::Node::has(int id) const {
  return std::find(links.begin(), links.begin() + count, id) != links.begin() + count;
}
void Navigation::Graph::erase(size_t i) {
  check(i < nodes.size(), "Unknown node");
  nodes.erase(nodes.begin() + i);
  for (auto &n : nodes)
    for (int k = n.count - 1; k >= 0; --k) {
      auto &v = n.links[k];
      if (v == i)
        removeAt(n, k);
      else if (v > i && v <= nodes.size())
        --v;
    }
}
bool Navigation::Graph::connect(size_t i, size_t j) {
  check(i < nodes.size() && j < nodes.size() && i != j, "Select two different nodes");
  auto &a = nodes[i];
  auto &b = nodes[j];
  bool x = !a.has(int(j)), y = !b.has(int(i));
  if ((x && a.count == 16) || (y && b.count == 16))
    return false;
  if (x)
    a.links[a.count++] = uint16_t(j);
  if (y)
    b.links[b.count++] = uint16_t(i);
  return x || y;
}
void Navigation::Graph::unlink(size_t i, size_t j) {
  check(i < nodes.size() && j < nodes.size());
  for (size_t a : {i, j})
    for (int k = nodes[a].count - 1; k >= 0; --k)
      if (nodes[a].links[k] == (a == i ? j : i))
        removeAt(nodes[a], k);
}
int Navigation::Graph::repair() {
  int result = 0;
  for (size_t i = 0; i < nodes.size(); ++i) {
    auto &n = nodes[i];
    for (int k = 0; k < n.count; ++k) {
      size_t j = n.links[k];
      if (j < nodes.size() && j != i)
        result += connect(i, j);
    }
  }
  return result;
}
int Navigation::Graph::link(double range, bool rebuild, const Blocked &blocked,
                            size_t first) {
  check(range >= .5 && range <= 100, "Use a link distance from 0.5 to 100 metres");
  Index index(range);
  for (size_t i = 0; i < nodes.size(); ++i) {
    auto &n = nodes[i];
    index.add(n, int(i));
    if (rebuild) {
      std::fill_n(n.links.begin(), n.count, 0);
      n.count = 0;
    }
  }
  int result = 0, budget = 2000000;
  std::vector<std::pair<double, int>> candidates;
  for (size_t i = first; i < nodes.size(); ++i) {
    auto &n = nodes[i];
    candidates.clear();
    index.nearPoint(n, [&](int j) {
      if (size_t(j) == i)
        return;
      check(--budget >= 0, "Reduce link range for this dense graph");
      double d = distance2(n, nodes[j]);
      if (d > 1e-6 && d <= range * range &&
          std::abs(n.z - nodes[j].z) <= .55 * std::sqrt(d))
        candidates.emplace_back(d, j);
    });
    std::sort(candidates.begin(), candidates.end());
    for (auto [d, j] : candidates) {
      if (n.count >= 10)
        break;
      if (nodes[j].count >= 10 || n.has(j) || (blocked && blocked(n, nodes[j])))
        continue;
      result += connect(i, j);
    }
  }
  return result;
}
int Navigation::Graph::generate(Point origin, double radius, double spacing,
                                bool rectangular, uint8_t zone, const Elevation &height,
                                const Blocked &blocked) {
  check(validPoint(origin) && spacing >= 1 && spacing <= 32 && radius >= spacing &&
            radius <= 512 && radius / spacing <= 45 && bool(height),
        "Use 1 to 32 m spacing and a reach of 1 to 45 steps (512 m max)");
  const int steps = int(radius / spacing);
  size_t first = nodes.size();
  Index index(spacing);
  for (size_t i = 0; i < first; ++i)
    index.add(nodes[i], int(i));
  auto at = [&](int a, int b) {
    Point p{origin.x + a * spacing, origin.y + b * spacing, 0};
    p.z = height(p.x, p.y);
    check(validPoint(p));
    return p;
  };
  std::queue<Cell> pending;
  std::set<Cell> seen;
  if (rectangular) {
    for (int a = -steps; a <= steps; ++a)
      for (int b = -steps; b <= steps; ++b)
        pending.push({a, b});
  } else
    pending.push({0, 0});
  while (!pending.empty()) {
    auto [a, b] = pending.front();
    pending.pop();
    if (!seen.emplace(a, b).second)
      continue;
    Point p = at(a, b);
    if (blocked && blocked(p, p))
      continue;
    bool taken = false;
    index.nearPoint(
        p, [&](int j) { taken |= distance2(p, nodes[j]) < spacing * spacing * .49; });
    if (!taken) {
      check(nodes.size() < limit, "Navigation graph is full");
      Node n;
      static_cast<Point &>(n) = p;
      n.meta[2] = zone;
      n.meta[3] = uint8_t(std::clamp(std::round(spacing * 8), 1., 255.));
      index.add(p, int(nodes.size()));
      nodes.push_back(n);
    }
    if (!rectangular)
      for (auto [u, v] :
           {Cell{a + 1, b}, Cell{a - 1, b}, Cell{a, b + 1}, Cell{a, b - 1}}) {
        if ((u * u + v * v) * spacing * spacing > radius * radius || seen.count({u, v}))
          continue;
        auto q = at(u, v);
        if (std::abs(q.z - p.z) <= spacing * .6 && (!blocked || !blocked(p, q)))
          pending.push({u, v});
      }
  }
  link(spacing * 1.46, false, blocked, first);
  return int(nodes.size() - first);
}
Navigation::Point Navigation::rotate(Point p, double heading, double pitch) {
  constexpr double r = .017453292519943295;
  double y = p.y * std::cos(pitch * r) - p.z * std::sin(pitch * r);
  return {p.x * std::cos(heading * r) + y * std::sin(heading * r),
          y * std::cos(heading * r) - p.x * std::sin(heading * r),
          p.y * std::sin(pitch * r) + p.z * std::cos(pitch * r)};
}
void Navigation::replace(Graph g) {
  auto b = g.encode(), old = state.encode();
  if (saved.empty())
    saved = old;
  if (b == old)
    return;
  auto next = Graph::decode(b);
  remember(past, std::move(old));
  future.clear();
  state = std::move(next);
  changed = b != saved;
}
bool Navigation::undo() {
  if (past.empty())
    return false;
  auto next = Graph::decode(past.back());
  remember(future, state.encode());
  state = std::move(next);
  changed = past.back() != saved;
  past.pop_back();
  return true;
}
bool Navigation::redo() {
  if (future.empty())
    return false;
  auto next = Graph::decode(future.back());
  remember(past, state.encode());
  state = std::move(next);
  changed = future.back() != saved;
  future.pop_back();
  return true;
}
void Navigation::load(const Path &mission, const Path &game, const std::string &code) {
  namespace fs = std::filesystem;
  Navigation n;
  Bytes b;
  auto file = Path(mission).replace_extension(".ain");
  if (!mission.empty() && fs::exists(fs::symlink_status(file))) {
    check(fs::is_regular_file(fs::symlink_status(file)), "Invalid AIN file");
    const auto size = fs::file_size(file);
    check(size >= 8 + footer && size <= 8 + 52 * limit + footer, "Invalid AIN file");
    b.resize(size);
    std::ifstream f(file, std::ios::binary);
    check(!b.empty() && bool(f.read(reinterpret_cast<char *>(b.data()), b.size())),
          "Cannot read AIN file");
    n.source = file;
  }
#ifdef OPENBHD_ENGINE
  else if (!game.empty() && code.size() == 4 &&
           (code.substr(0, 2) == "BH" || code.substr(0, 2) == "TS") &&
           code.find_first_not_of("0123456789", 2) == std::string::npos) {
    bool ts = code.substr(0, 2) == "TS";
    auto name = (ts ? "tsbhd_" : "spbhd_") + code.substr(2) + ".ain";
    try {
      b = bhd::member(game / (ts ? "EXP1.PFF" : "localres.pff"), name);
    } catch (const std::runtime_error &e) {
      if (std::string(e.what()) != "Missing archive member " + name)
        throw;
    }
  }
#else
  (void)game;
  (void)code;
#endif
  if (!b.empty())
    n.state = Graph::decode(b);
  n.saved = n.state.encode();
  *this = std::move(n);
}
void Navigation::save(const Path &mission, SaveBatch *batch) {
  check(!mission.empty(), "Save the mission before navigation");
  auto file = Path(mission).replace_extension(".ain");
  if (!changed && (file == source || (source.empty() && state.nodes.empty())))
    return;
  check(file != mission &&
            (mission.extension() == ".bms" || mission.extension() == ".BMS"),
        "Choose a BMS mission");
  if (file != source)
    check(!std::filesystem::exists(std::filesystem::symlink_status(file)),
          "Choose a new mission name to avoid replacing navigation");
  auto b = state.encode();
  writeAtomic(file, b, batch);
  onSaved(batch, [this, data = std::move(b), file]() mutable {
    saved = std::move(data);
    changed = false;
    source.swap(file);
  });
}
