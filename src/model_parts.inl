// OBJ splits corners at UV and normal seams. Match complete shared edges in
// position space, so touching at a single point does not merge two parts.
void ModelViewer::selectPart() {
  part.clear();
  if (!parts || face < 0)
    return;
  const auto &v = geometry().corners;
  int count = int(v.size() / 3);
  std::vector<int> parent(count, -1);
  auto root = [&](int i) {
    while (parent[i] >= 0)
      i = parent[i];
    return i;
  };
  using Point = std::array<int64_t, 3>;
  auto point = [](model::Vec p) -> Point {
    return {std::llround(p.x * 1e8), std::llround(p.y * 1e8), std::llround(p.z * 1e8)};
  };
  std::map<std::pair<Point, Point>, int> edges;
  for (int i = 0; i < count; ++i)
    for (int j = 0; j < 3; ++j) {
      auto a = point(v[3 * i + j].p), b = point(v[3 * i + (j + 1) % 3].p);
      if (a == b)
        continue;
      if (b < a)
        std::swap(a, b);
      auto [it, fresh] = edges.emplace(std::make_pair(a, b), i);
      if (fresh)
        continue;
      int first = root(i), second = root(it->second);
      if (first == second)
        continue;
      if (parent[first] > parent[second])
        std::swap(first, second);
      parent[first] += parent[second];
      parent[second] = first;
    }
  int selectedRoot = root(face);
  part.resize(count);
  for (int i = 0; i < count; ++i)
    part[i] = root(i) == selectedRoot;
  measurePart();
}
void ModelViewer::measurePart() {
  auto &v = geometry().corners;
  auto lo = v[3 * face].p, hi = lo;
  for (size_t i = 0; i < v.size(); ++i)
    if (part[i / 3]) {
      auto a = v[i].p;
      lo = {std::min(lo.x, a.x), std::min(lo.y, a.y), std::min(lo.z, a.z)};
      hi = {std::max(hi.x, a.x), std::max(hi.y, a.y), std::max(hi.z, a.z)};
    }
  auto center = (hi + lo) * .5, span = hi - lo;
  dimensions = {center.x, center.y, center.z, span.x, span.y, span.z};
}
bool ModelViewer::editPart(int op, double amount) {
  try {
    if (part.empty())
      throw std::runtime_error("Select a part in the viewport first.");
    const auto &source = geometry().corners;
    size_t n = 3 * size_t(std::count(part.begin(), part.end(), uint8_t(1)));
    if (op == 9 && source.size() + n > 300000)
      throw std::runtime_error("Duplicate would exceed 100,000 triangles.");
    auto next = std::make_shared<model::Mesh>();
    auto &v = next->corners;
    v.reserve(source.size() + (op == 9 ? n : 0));
    if (op == 9)
      v = source;
    double scale[] = {1, 1, 1}, move[] = {0, 0, 0};
    auto pose = model::neutral;
    if (op < 3)
      move[op] = amount - dimensions[op];
    else if (op < 6) {
      if (dimensions[op] < 1e-8 || amount < .0001)
        throw std::runtime_error("Resize a non-flat axis to at least 0.0001 metre.");
      scale[op - 3] = amount / dimensions[op];
    } else if (op < 9)
      pose[op == 8 ? 3 : op - 1] = amount;
    else if (op == 9)
      move[0] = dimensions[3] + std::max(.01, dimensions[3] * .1);
    model::Edit local;
    model::Transform turn(local, {}, pose);
    model::Vec center{dimensions[0], dimensions[1], dimensions[2]};
    for (size_t i = 0; i < source.size(); ++i) {
      auto vertex = source[i];
      if (part[i / 3]) {
        if (op == 10)
          continue;
        auto p = vertex.p - center;
        vertex.p = center +
                   turn.rotate({p.x * scale[0], p.y * scale[1], p.z * scale[2]}) +
                   model::Vec{move[0], move[1], move[2]};
        auto normal = vertex.n;
        vertex.n = model::unit(turn.rotate(
            {normal.x / scale[0], normal.y / scale[1], normal.z / scale[2]}));
      } else if (op == 9)
        continue;
      v.push_back(vertex);
    }
    model::bounds(*next);
    std::vector<uint8_t> copy;
    if (op == 9) {
      copy.resize(v.size() / 3);
      std::fill(copy.begin() + source.size() / 3, copy.end(), 1);
    }
    remember();
    if (op == 9) {
      face = int(source.size() / 3);
      part.swap(copy);
    }
    edit.geometry = next;
    extent = next->extent;
    faces.clear();
    if (op == 10) {
      face = -1;
      part.clear();
    } else
      measurePart();
    return true;
  } catch (const std::runtime_error &e) {
    status = e.what();
    return false;
  }
}
