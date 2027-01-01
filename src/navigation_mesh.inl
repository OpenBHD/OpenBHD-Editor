// Included by view.cpp to share the installed preview meshes without an export.
#include "navigation.hpp"
#ifdef OPENBHD_ENGINE
#include "actors.hpp"
#endif
std::vector<Navigation::Face> Navigation::mesh(const View &v,
                                               const editor::Document &doc,
                                               Point center, double reach, bool human) {
  std::vector<Face> out;
  if (!v.data)
    return out;
  auto emit = [&](const std::vector<Vertex> &vertices, Point origin, double heading,
                  double pitch) {
    const double cs = std::cos(heading * rad), sn = std::sin(heading * rad),
                 cp = std::cos(pitch * rad), sp = std::sin(pitch * rad);
    auto world = [&](const Vertex &a) {
      double forward = a.y * cp - a.z * sp;
      return Point{origin.x + cs * a.x + sn * forward,
                   origin.y + cs * forward - sn * a.x, origin.z + a.y * sp + a.z * cp};
    };
    for (size_t k = 2; k < vertices.size(); k += 3) {
      auto a = world(vertices[k - 2]), b = world(vertices[k - 1]),
           c = world(vertices[k]);
      if (std::min({a.x, b.x, c.x}) > center.x + reach ||
          std::max({a.x, b.x, c.x}) < center.x - reach ||
          std::min({a.y, b.y, c.y}) > center.y + reach ||
          std::max({a.y, b.y, c.y}) < center.y - reach)
        continue;
      if (out.size() >= 1200000)
        throw std::runtime_error("Narrow the navigation area to process fewer faces");
      out.push_back({a, b, c});
    }
  };
  if (human) {
    for (auto &[type, vertices] : v.data->meshes) {
#ifdef OPENBHD_ENGINE
      auto name = bhd::actorModel(type);
      if (name.empty() || name == "croc")
        continue;
#else
      if (type != 1667 && type != 1744 && type != 1745 && type != 1696 && type != 6277)
        continue;
#endif
      emit(vertices, center, 0, 0);
      break;
    }
    return out;
  }
  for (auto &o : doc.objects()) {
    if (o.partition != 1)
      continue;
    auto shape = v.data->meshes.find(o.type);
    if (shape == v.data->meshes.end())
      continue;
    double span = reach + v.data->radius.at(o.type);
    if (std::abs(o.x - center.x) > span || std::abs(o.y - center.y) > span)
      continue;
    emit(shape->second, {o.x, o.y, o.z}, o.heading, o.pitch);
  }
  return out;
}
