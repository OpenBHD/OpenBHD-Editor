#pragma once
class SaveBatch;
#include "platform.hpp"
#include "view.hpp"
#include <array>
#include <deque>
#include <filesystem>
#include <functional>
#include <string>

struct Palette;
class Navigation {
public:
  struct Point {
    double x = 0, y = 0, z = 0;
  };
  struct Node : Point {
    // Keep unused slots intact. A few retail graphs have nonzero padding and scan data.
    std::array<uint8_t, 7> meta{0, 0, 0, 36, 0, 0, 0};
    uint8_t count = 0;
    std::array<uint16_t, 16> links{};
    bool has(int) const;
  };
  using Bytes = std::vector<uint8_t>;
  using Path = std::filesystem::path;
  using Blocked = std::function<bool(Point, Point)>;
  using Elevation = std::function<double(double, double)>;
  struct Graph {
    std::vector<Node> nodes;
    std::array<std::array<uint8_t, 12>, 256> zones{};
    Bytes encode() const;
    static Graph decode(const Bytes &);
    void erase(size_t);
    bool connect(size_t, size_t);
    void unlink(size_t, size_t);
    int repair();
    int link(double range, bool rebuild, const Blocked &blocked = {}, size_t first = 0);
    int generate(Point origin, double radius, double spacing, bool rectangular,
                 uint8_t zone, const Elevation &, const Blocked &blocked = {});
  };
  const Graph &graph() const { return state; }
  void replace(Graph);
  bool undo();
  bool redo();
  void load(const Path &mission, const Path &game = {}, const std::string &code = {});
  void save(const Path &mission, SaveBatch *batch = nullptr);
  bool dirty() const { return changed; }
  bool commitPending(const editor::Document &);
  bool visible() const { return shown; }
  void open(View &, const editor::Document &);
  void draw(Canvas &, const Palette &, View &, const editor::Document &);
  void event(const SDL_Event &, View &, const editor::Document &);
  int generate(const View &, const editor::Document &, Point, double, double, bool,
               uint8_t);
  int fill(const View &, const editor::Document &, int index, double step,
           uint8_t zoneId);
  int link(const View &, const editor::Document &, double, bool);
  static Point rotate(Point, double heading, double pitch);

private:
  Graph state;
  Bytes saved;
  std::deque<Bytes> past, future;
  bool shown = false, changed = false;
  Path source;
  View camera;
  int selected = -1, zone = 0, field = -1, areaIndex = 0;
  bool nodesOnly = false, lens = false, entities = true, collision = false,
       human = false, edges = true;
  double range = 6, radius = 30, spacing = 4;
  std::string entry, message;
  std::vector<std::pair<SDL_Rect, int>> hits;
  std::vector<SDL_Point> points;
  struct Face {
    Point a, b, c;
  };
  static std::vector<Face> mesh(const View &, const editor::Document &, Point, double,
                                bool);
  static Blocked obstacles(const View &, const editor::Document &, Point, double);
  void action(int, const editor::Document &);
  void focus();
};
