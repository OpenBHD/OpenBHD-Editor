// Compiled with the scene loader so the raw vertex stream stays private to
// View.
#include "model.hpp"
void ModelViewer::open(View &view, const editor::Document &doc, int sel) {
  if (sel < 0 || size_t(sel) >= doc.objects().size())
    throw std::runtime_error("Select an object first");
  const auto &object = doc.objects()[sel];
  if (!view.data || !view.data->meshes.count(object.type) ||
      view.data->meshes.at(object.type).empty())
    throw std::runtime_error(
        "No mesh for this selection. Select a model in a campaign scene.");
  const auto &vertices = view.data->meshes.at(object.type);
  *this = ModelViewer{};
  scene = view.data;
  type = object.type;
  name = object.model.empty() ? "Object" : object.model;
  triangles = vertices.size() / 3;
  double x0 = 1e6, x1 = -1e6, y0 = x0, y1 = x1, z0 = x0, z1 = x1;
  std::array<bool, 1024> used{};
  for (auto &v : vertices) {
    x0 = std::min(x0, double(v.x));
    x1 = std::max(x1, double(v.x));
    y0 = std::min(y0, double(v.y));
    y1 = std::max(y1, double(v.y));
    z0 = std::min(z0, double(v.z));
    z1 = std::max(z1, double(v.z));
    if (v.texture >= 0 && !used[int(v.texture)]) {
      tiles.push_back(int(v.texture));
      used[int(v.texture)] = true;
    }
  }
  cx = (x0 + x1) * .5;
  cy = (y0 + y1) * .5;
  cz = (z0 + z1) * .5;
  extent = std::max(.0001, std::hypot(x1 - x0, y1 - y0, z1 - z0));
}
uint32_t ModelViewer::pixel(int x, int y) const {
  return scene->atlas[tiles[selected] * 16384 + y * 128 + x];
}
void ModelViewer::mesh(Canvas &out, int x, int y, int w, int h,
                       uint32_t accent) {
  depth.assign(size_t(w) * h, 1e8f);
  const auto &verts = scene->meshes.at(type);
  double s = std::sin(yaw * rad), c = std::cos(yaw * rad);
  double t = std::sin(pitch * rad), l = std::cos(pitch * rad);
  double k = .91 * std::min(w, h) * zoom / extent;
  auto transform = [&](const Vertex &v) {
    double dx = v.x - cx, dy = v.y - cy, dz = v.z - cz, b = s * dx + c * dy;
    return Screen{float(w * .5 + k * (dx * c - dy * s)),
                  float(h * .5 - k * (b * t + dz * l)), float(b * l - t * dz),
                  v.u, v.v};
  };
  for (size_t i = 0; i < verts.size(); i += 3) {
    auto &v = verts[i];
    int tile = v.texture < 0 ? -1 : int(v.texture);
    if (solo && !tiles.empty() && tile != tiles[selected])
      continue;
    auto a = transform(v), b = transform(verts[i + 1]),
         q = transform(verts[i + 2]);
    float ax = b.x - a.x, ay = b.y - a.y, bx = q.x - a.x, by = q.y - a.y;
    float area = ax * by - ay * bx;
    if (std::abs(area) < 1e-5f)
      continue;
    int x0 = std::max(0, int(std::ceil(std::min({a.x, b.x, q.x}))));
    int y0 = std::max(0, int(std::ceil(std::min({a.y, b.y, q.y}))));
    int x1 = std::min(w - 1, int(std::max({a.x, b.x, q.x})));
    int y1 = std::min(h - 1, int(std::max({a.y, b.y, q.y})));
    for (int j = y0; j <= y1; ++j)
      for (int n = x0; n <= x1; ++n) {
        float u = ((n - a.x) * by - (j - a.y) * bx) / area;
        float r = ((j - a.y) * ax - (n - a.x) * ay) / area;
        float m = 1 - u - r;
        if (std::min({m, u, r}) < 0)
          continue;
        float d = m * a.d + u * b.d + r * q.d;
        auto &old = depth[size_t(j) * w + n];
        if (d >= old)
          continue;
        Color color = Color(v.color);
        if (tile >= 0) {
          auto tex = [](float f) {
            return int((f - std::floor(f)) * 128) & 127;
          };
          color = scene->atlas[tile * 16384 + tex(m * a.u + u * b.u + r * q.u) +
                               128 * tex(m * a.v + u * b.v + r * q.v)];
          if (!color)
            continue;
        }
        old = d;
        if (!flat)
          color = tint(0, color, v.light);
        if (wire && std::min({u, m, r}) < .03f)
          color = accent;
        out.pixels[size_t(j + y) * out.w + x + n] = color;
      }
  }
}
