// Included inside the private MCP implementation. The schema bounds every list
// before expansion. The mesh budget applies across all copies, not per part.
namespace recipe {
using model::Mesh;
using model::Vec;
template <class Number> Json schema(Number number) {
  auto tuple = [](int n, const Json &range) {
    return Json{{"type", "array"}, {"minItems", n}, {"maxItems", n}, {"items", range}};
  };
  auto xyz = tuple(3, number(-100000, 100000, "number"));
  auto unit = number(0, 1, "number");
  Json props = {
      {"shape",
       {{"type", "string"},
        {"enum", {"box", "plane", "sphere", "cylinder", "cone", "lathe"}}}},
      {"size", tuple(3, {{"type", "number"}, {"minimum", .001}, {"maximum", 10000}})},
      {"position", xyz},
      {"rotation", xyz},
      {"step", xyz},
      {"orbit", number(-360, 360, "number")},
      {"count", number(1, 256)},
      {"segments", number(3, 96)},
      {"profile",
       {{"type", "array"},
        {"minItems", 2},
        {"maxItems", 64},
        {"items", tuple(2, unit)}}},
      {"uv", tuple(4, unit)}};
  Json part = {{"type", "object"},
               {"properties", props},
               {"additionalProperties", false},
               {"required", {"shape"}}};
  return {{"type", "array"}, {"minItems", 1}, {"maxItems", 256}, {"items", part}};
}

// Revolve a radius-height profile around Z. Each profile span has its own
// normal for sharp shoulders. Adjacent sectors share smooth radial normals.
Mesh revolve(const Json &part, const string &shape) {
  int n = part.value("segments", 24);
  using Profile = std::vector<std::array<double, 2>>;
  Profile path;
  if (shape == "lathe")
    path = part.at("profile").get<Profile>();
  else if (shape == "cone")
    path = {{0, 0}, {1, 0}, {0, 1}};
  else
    path = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
  Mesh m;
  for (size_t j = 1; j < path.size(); ++j) {
    auto [r0, z0] = path[j - 1];
    auto [r1, z1] = path[j];
    double dr = (r1 - r0) * .5, dz = z1 - z0, length = std::hypot(dr, dz);
    if (length < 1.e-6 || (!r0 && !r1))
      throw std::runtime_error("Invalid lathe segment");
    auto vertex = [&](int i, size_t k) {
      auto [r, z] = path[k];
      double a = (i % n) * 6.283185307179586 / n, c = std::cos(a), s = std::sin(a);
      return model::Corner{{.5 * r * c, .5 * r * s, z - .5},
                           {dz * c / length, dz * s / length, -dr / length},
                           double(i) / n,
                           double(k) / (path.size() - 1),
                           true};
    };
    for (int i = 0; i < n; i++) {
      auto a = vertex(i, j - 1), b = vertex(i + 1, j - 1), c = vertex(i + 1, j),
           d = vertex(i, j);
      if (r0)
        m.corners.insert(m.corners.end(), {a, b, c});
      if (r1)
        m.corners.insert(m.corners.end(), {a, c, d});
    }
  }
  return m;
}
Mesh compose(const Json &parts, size_t &instances) {
  Mesh out;
  const model::Edit identity;
  for (const auto &part : parts) {
    string shape = part.at("shape");
    auto xyz = [&](const char *key, Vec fallback = Vec{}) {
      if (!part.contains(key))
        return fallback;
      const auto &v = part.at(key);
      return Vec{v.at(0), v.at(1), v.at(2)};
    };
    auto size = xyz("size", {1, 1, 1}), position = xyz("position"),
         rotation = xyz("rotation"), step = xyz("step");
    auto uv = part.value("uv", std::array<double, 4>{0, 0, 1, 1});
    int count = part.value("count", 1);
    double orbit = part.value("orbit", 0.);
    bool round = shape == "cylinder" || shape == "cone" || shape == "lathe";
    if ((shape == "lathe") != part.contains("profile") ||
        (!round && part.contains("segments")) || uv[0] >= uv[2] || uv[1] >= uv[3] ||
        (count > 1 && !orbit && !step.x && !step.y && !step.z))
      throw std::runtime_error("Invalid part options");
    auto mesh = round ? revolve(part, shape)
                      : model::changed({}, -1,
                                       shape == "plane"    ? model::Plane
                                       : shape == "sphere" ? model::Sphere
                                                           : model::Cube);
    instances += count;
    if (instances > 4096 || out.corners.size() + mesh.corners.size() * count > 300000)
      throw std::runtime_error("Model recipe over budget");
    model::Transform local(identity, {},
                           {0, 0, 0, rotation.z, 1, rotation.x, rotation.y});
    for (auto &v : mesh.corners) {
      v.p = local.rotate({v.p.x * size.x, v.p.y * size.y, v.p.z * size.z}) + position;
      Vec n{v.n.x / size.x, v.n.y / size.y, v.n.z / size.z};
      v.n = local.rotate(n * (1. / std::hypot(n.x, n.y, n.z)));
      v.u = uv[0] + v.u * (uv[2] - uv[0]);
      v.v = uv[1] + v.v * (uv[3] - uv[1]);
    }
    for (int i = 0; i < count; i++) {
      model::Transform spin(identity, {}, {0, 0, 0, i * orbit, 1});
      for (auto v : mesh.corners) {
        v.p = spin.rotate(v.p) + step * i;
        v.n = spin.rotate(v.n);
        out.corners.push_back(v);
      }
    }
  }
  model::bounds(out);
  return out;
}
} // namespace recipe
