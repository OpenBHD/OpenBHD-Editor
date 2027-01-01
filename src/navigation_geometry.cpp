#include "navigation.hpp"
#include "document.hpp"
#include <algorithm>
#include <cmath>
#include <map>
#include <set>
#include <stdexcept>

namespace {
using Point = Navigation::Point;
using Cell = std::pair<int, int>;
int bin(double x) { return int(std::floor(x / 4)); }
Point sub(Point a, Point b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
Point cross(Point u, Point v) {
  return {u.y * v.z - u.z * v.y, u.z * v.x - u.x * v.z, u.x * v.y - u.y * v.x};
}
double dot(Point a, Point b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
bool intersects(Point a, Point b, Point x, Point y, Point z) {
  auto dir = sub(b, a), e = sub(y, x), f = sub(z, x), p = cross(dir, f);
  double det = dot(e, p);
  if (std::abs(det) < 1e-9)
    return false;
  auto s = sub(a, x);
  double u = dot(s, p) / det;
  if (u < 0 || u > 1)
    return false;
  auto q = cross(s, e);
  double v = dot(dir, q) / det, t = dot(f, q) / det;
  return v >= 0 && u + v <= 1 && t >= 0 && t <= 1;
}
} // namespace
Navigation::Blocked Navigation::obstacles(const View &v, const editor::Document &doc,
                                          Point center, double radius) {
  auto faces = mesh(v, doc, center, radius, false);
  std::map<Cell, std::vector<int>> bins;
  size_t entries = 0;
  for (size_t i = 0; i < faces.size(); ++i) {
    auto [a, b, c] = faces[i];
    for (int x = bin(std::min({a.x, b.x, c.x})); x <= bin(std::max({a.x, b.x, c.x}));
         ++x)
      for (int y = bin(std::min({a.y, b.y, c.y})); y <= bin(std::max({a.y, b.y, c.y}));
           ++y) {
        if (++entries > 3000000)
          throw std::runtime_error(
              "Narrow the navigation area to reduce collision complexity");
        bins[{x, y}].push_back(int(i));
      }
  }
  return [&v, bins = std::move(bins), faces = std::move(faces),
          budget = 50000000](Point a, Point b) mutable {
    if (v.data) {
      int steps = std::max(1, int(std::ceil(std::hypot(b.x - a.x, b.y - a.y))));
      for (int i = 0; i <= steps; ++i) {
        double t = double(i) / steps,
               h = v.ground(a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t);
        if (h <= v.water || h > a.z + (b.z - a.z) * t + .45)
          return true;
      }
    }
    bool same = a.x == b.x && a.y == b.y;
    for (int x = bin(std::min(a.x, b.x) - .3); x <= bin(std::max(a.x, b.x) + .3); ++x)
      for (int y = bin(std::min(a.y, b.y) - .3); y <= bin(std::max(a.y, b.y) + .3);
           ++y) {
        auto binIt = bins.find({x, y});
        if (binIt == bins.end())
          continue;
        for (int index : binIt->second) {
          if (--budget < 0)
            throw std::runtime_error("Narrow the area or reduce the link distance");
          auto &f = faces[index];
          if (same &&
              intersects({a.x, a.y, a.z + .25}, {a.x, a.y, a.z + 1.75}, f.a, f.b, f.c))
            return true;
          for (double h : {.48, 1.45}) {
            auto hit = [&](double dx, double dy) {
              return intersects({a.x - dx, a.y - dy, a.z + h},
                                {b.x + dx, b.y + dy, b.z + h}, f.a, f.b, f.c);
            };
            if (same ? (hit(.28, 0) || hit(0, .28)) : hit(0, 0))
              return true;
          }
        }
      }
    return false;
  };
}
int Navigation::generate(const View &v, const editor::Document &doc, Point p,
                         double reach, double step, bool rect, uint8_t area) {
  auto g = state;
  if (!(reach >= 1 && reach <= 512 && std::abs(p.x) <= 32768 && std::abs(p.y) <= 32768))
    throw std::runtime_error("Invalid navigation region");
  auto blocked = obstacles(v, doc, p, reach + step * 1.5);
  int n = g.generate(
      p, reach, step, rect, area, [&](double x, double y) { return v.ground(x, y); },
      blocked);
  replace(std::move(g));
  return n;
}
int Navigation::link(const View &v, const editor::Document &doc, double metres,
                     bool rebuild) {
  auto g = state;
  int n = g.link(metres, rebuild, obstacles(v, doc, {}, 32768));
  replace(std::move(g));
  return n;
}

int Navigation::fill(const View &v, const editor::Document &doc, int index, double step,
                     uint8_t zoneId) {
  auto area = doc.area(index);
  if (area[1] > area[2] || area[3] > area[4] || area[7] < 0 || area[7] > 2 ||
      !(step >= 1 && step <= 32))
    throw std::runtime_error("Choose a valid mission area and step size");
  constexpr double unit = 65536.;
  Point p{(double(area[1]) + area[2]) / (2 * unit),
          (double(area[3]) + area[4]) / (2 * unit), 0};
  double reach = std::max({step, (double(area[2]) - area[1]) / (2 * unit),
                           (double(area[4]) - area[3]) / (2 * unit)});
  if (reach > 512 || reach / step > 45)
    throw std::runtime_error("Choose a smaller mission area or increase the step");
  auto blocked = obstacles(v, doc, p, reach + step * 1.5);
  auto outside = [&](Point n) {
    return n.x < area[1] / unit || n.x > area[2] / unit || n.y < area[3] / unit ||
           n.y > area[4] / unit ||
           (area[7] == 2 && (n.z < area[5] / unit || n.z > area[6] / unit));
  };
  auto g = state;
  int count = g.generate(
      p, reach, step, true, zoneId, [&](double x, double y) { return v.ground(x, y); },
      [&](Point a, Point b) { return outside(a) || outside(b) || blocked(a, b); });
  replace(std::move(g));
  return count;
}
