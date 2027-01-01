#include "model.hpp"
#include <algorithm>
#include <cmath>
#include <stdexcept>
namespace model {
namespace {
Vec unit(Vec n) {
  double length = std::hypot(n.x, n.y, n.z);
  if (!(length > 1e-12))
    throw std::runtime_error("Degenerate triangle");
  return n * (1. / length);
}
Vec normal(Vec a, Vec b, Vec c) {
  auto u = b - a, v = c - a;
  return unit({u.y * v.z - u.z * v.y, u.z * v.x - u.x * v.z, u.x * v.y - u.y * v.x});
}
void triangle(Mesh &mesh, Vec a, Vec b, Vec c) {
  auto n = normal(a, b, c);
  mesh.corners.insert(mesh.corners.end(),
                      {{a, n, 0, 0, true}, {b, n, 1, 0, true}, {c, n, 1, 1, true}});
}
void quad(Mesh &mesh, Vec a, Vec b, Vec c, Vec d) {
  triangle(mesh, a, b, c);
  triangle(mesh, a, c, d);
  auto &v = mesh.corners;
  v[v.size() - 2].v = 1;
  v.back().u = 0;
}
void primitive(Mesh &mesh, Operation op) {
  // New parts align with the current positive X bound.
  auto offset = mesh.center;
  double size = mesh.corners.empty() ? 1. : mesh.extent * .32;
  if (!mesh.corners.empty()) {
    for (auto &v : mesh.corners)
      offset.x = std::max(offset.x, v.p.x);
    offset.x += size * .5;
  }
  auto p = [&](double x, double y, double z) {
    return offset + Vec{x, y, z} * (.5 * size);
  };
  if (op == Plane) {
    quad(mesh, p(-1, -1, 0), p(1, -1, 0), p(1, 1, 0), p(-1, 1, 0));
    return;
  }
  constexpr double pi = 3.141592653589793;
  if (op == Sphere) {
    auto vertex = [&](int i, int j) {
      double u = i / 24., v = j / 12., a = u * 2 * pi, b = (v - .5) * pi;
      Vec n{std::cos(a) * std::cos(b), std::sin(a) * std::cos(b), std::sin(b)};
      return Corner{offset + n * (size * .5), n, u, v, true};
    };
    for (int i = 0; i < 24; ++i)
      for (int j = 0; j < 12; ++j) {
        auto a = vertex(i, j), b = vertex(i + 1, j), c = vertex(i + 1, j + 1),
             d = vertex(i, j + 1);
        if (j)
          mesh.corners.insert(mesh.corners.end(), {a, b, c});
        if (j < 11)
          mesh.corners.insert(mesh.corners.end(), {a, c, d});
      }
    return;
  }
  int count = op == Cube ? 4 : 24;
  auto edge = [&](int i, double z) {
    if (op == Cube)
      return p(i % 4 < 2 ? 1 : -1, i % 4 == 1 || i % 4 == 2 ? 1 : -1, z);
    double a = i * 2 * pi / count;
    return p(std::cos(a), std::sin(a), z);
  };
  for (int i = 0; i < count; ++i) {
    quad(mesh, edge(i, -1), edge(i + 1, -1), edge(i + 1, 1), edge(i, 1));
    if (op == Cylinder) {
      triangle(mesh, p(0, 0, 1), edge(i, 1), edge(i + 1, 1));
      triangle(mesh, p(0, 0, -1), edge(i + 1, -1), edge(i, -1));
    }
  }
  if (op == Cube) {
    quad(mesh, edge(0, 1), edge(1, 1), edge(2, 1), edge(3, 1));
    quad(mesh, edge(3, -1), edge(2, -1), edge(1, -1), edge(0, -1));
  }
}
} // namespace
void bounds(Mesh &mesh) {
  if (mesh.corners.empty())
    throw std::runtime_error("A mesh needs at least one triangle");
  if (mesh.corners.size() > 300000)
    throw std::runtime_error("Limit of 100,000 triangles reached");
  Vec lo = mesh.corners.front().p, hi = lo;
  mesh.uv = false;
  for (auto &v : mesh.corners) {
    mesh.uv |= v.uv;
    auto a = v.p;
    if (!(std::abs(a.x) <= 100000 && std::abs(a.y) <= 100000 &&
          std::abs(a.z) <= 100000))
      throw std::runtime_error("Coordinates exceed model limits");
    lo = {std::min(lo.x, a.x), std::min(lo.y, a.y), std::min(lo.z, a.z)};
    hi = {std::max(hi.x, a.x), std::max(hi.y, a.y), std::max(hi.z, a.z)};
  }
  auto s = hi - lo;
  mesh.center = (hi + lo) * .5;
  mesh.extent = std::max(.0001, std::hypot(s.x, s.y, s.z));
}
Mesh changed(const Mesh &source, int face, Operation op) {
  Mesh mesh = source;
  auto &points = mesh.corners;
  if (op <= Sphere)
    primitive(mesh, op);
  else {
    if (face < 0 || size_t(face) >= points.size() / 3)
      throw std::runtime_error("Select a triangle in the viewport first.");
    auto it = points.begin() + 3 * face;
    auto a = it[0], b = it[1], c = it[2];
    if (op == Erase)
      points.erase(it, it + 3);
    if (op == Reverse) {
      std::swap(it[1], it[2]);
      for (int i = 0; i < 3; ++i)
        it[i].n = it[i].n * (-1);
    }
    if (op == Extrude) {
      auto n = normal(a.p, b.p, c.p), d = n * (mesh.extent * .06);
      for (int i = 0; i < 3; ++i) {
        it[i].p = it[i].p + d;
        it[i].n = n;
      }
      quad(mesh, a.p, b.p, b.p + d, a.p + d);
      quad(mesh, b.p, c.p, c.p + d, b.p + d);
      quad(mesh, c.p, a.p, a.p + d, c.p + d);
    }
    if (op == Subdivide) {
      auto mid = [](Corner a, Corner b) {
        return Corner{(a.p + b.p) * .5, unit(a.n + b.n), (a.u + b.u) * .5,
                      (a.v + b.v) * .5, a.uv && b.uv};
      };
      auto d = mid(a, b), e = mid(b, c), f = mid(c, a);
      it[0] = d;
      it[1] = e;
      it[2] = f;
      points.insert(points.end(), {a, d, f, b, e, d, c, f, e});
    }
  }
  bounds(mesh);
  return mesh;
}
} // namespace model
void ModelViewer::create() {
  ModelViewer fresh;
  fresh.imported = model::changed({}, -1, model::Cube);
  fresh.name = "New model";
  fresh.extent = fresh.imported.extent;
  fresh.tab = 1;
  fresh.edit.revision = ++fresh.serial;
  *this = std::move(fresh);
}
void ModelViewer::changeMesh(model::Operation op) {
  try {
    if (parts && op > model::Sphere)
      return;
    auto next = std::make_shared<model::Mesh>(model::changed(geometry(), face, op));
    std::vector<uint8_t> added;
    if (op <= model::Sphere) {
      added.resize(next->corners.size() / 3);
      std::fill(added.begin() + geometry().corners.size() / 3, added.end(), 1);
    }
    remember();
    if (op <= model::Sphere)
      face = int(geometry().corners.size() / 3);
    if (op == model::Erase)
      face = -1;
    edit.geometry = next;
    extent = next->extent;
    faces.clear();
    if (op <= model::Sphere) {
      parts = true;
      part.swap(added);
      measurePart();
    }
  } catch (const std::runtime_error &e) {
    status = e.what();
  }
}

#include "model_parts.inl"
