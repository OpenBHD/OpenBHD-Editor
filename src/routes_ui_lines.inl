// Clip in screen space before stepping along a segment. Offscreen coordinates
// can be far larger than the map or the render target.
namespace {
struct RoutePoint {
  double x, y;
};
template <class Pixel>
void routeArrow(RoutePoint a, RoutePoint b, int width, int height, uint32_t color,
                Pixel pixel) {
  double x = b.x - a.x, y = b.y - a.y;
  double lo = 0, hi = 1;
  auto clip = [&](double start, double step, double extent) {
    if (!step)
      return start >= 0 && start < extent;
    double l = -start / step, r = (extent - 1 - start) / step;
    lo = std::max(lo, std::min(l, r));
    hi = std::min(hi, std::max(l, r));
    return lo <= hi;
  };
  if (!std::isfinite(x) || !std::isfinite(y) || !clip(a.x, x, width) ||
      !clip(a.y, y, height))
    return;
  auto plot = [&](int u, int v, uint32_t c) {
    if (u >= 0 && u < width && v >= 0 && v < height)
      pixel(u, v, c);
  };
  auto line = [&](double u, double v, double dx, double dy, bool outline) {
    int n = std::max(1, int(std::ceil(std::max(std::abs(dx), std::abs(dy)))));
    for (int i = 0; i <= n; ++i) {
      int px = int(std::round(u + dx * i / n)), py = int(std::round(v + dy * i / n));
      if (outline) {
        for (int j = -1; j <= 1; j++)
          for (int k = -1; k <= 1; k++)
            plot(px + j, py + k, 0x242722);
      } else
        plot(px, py, color);
    }
  };
  double len = std::hypot(x, y);
  if (len < 1)
    return;
  double tip = (lo + hi) * .5;
  for (bool outline : {true, false}) {
    line(a.x + x * lo, a.y + y * lo, x * (hi - lo), y * (hi - lo), outline);
    if (len * (hi - lo) > 22) {
      for (int sign : {1, -1})
        line(a.x + x * tip, a.y + y * tip, (-7 * x + sign * 4 * y) / len,
             (-7 * y - sign * 4 * x) / len, outline);
    }
  }
}
template <class Project, class Pixel>
void drawRoutes(const editor::Document &doc, int selected, bool all, int width,
                int height, Project project, Pixel pixel) {
  auto &rows = doc.objects();
  int selectedRoute = size_t(selected) < rows.size() ? rows[selected].route : 0;
  std::array<std::vector<const editor::Object *>, 125> lists;
  for (auto &o : rows)
    if (o.type == 6005 && o.partition == 2 && o.route > 0 && o.route < 125 &&
        (all || o.route == selectedRoute))
      lists[o.route].push_back(&o);
  // Draw the active route last where several convoys share a road.
  for (int pass = 1; pass <= 125; ++pass) {
    if (pass == selectedRoute && pass != 125)
      continue;
    int r = pass == 125 ? selectedRoute : pass;
    if (r <= 0 || r >= 125)
      continue;
    auto &list = lists[r];
    if (list.size() < 2 || list.size() > 32)
      continue;
    std::stable_sort(list.begin(), list.end(),
                     [](auto a, auto b) { return a->waypoint < b->waypoint; });
    bool loop = doc.routeClosed(r);
    for (size_t i = 1; i < list.size() + size_t(loop); i++) {
      RoutePoint a, b;
      if (project(*list[i - 1], a) && project(*list[i % list.size()], b))
        routeArrow(a, b, width, height, r == selectedRoute ? 0xffc349 : 0x77dfed,
                   pixel);
    }
  }
}
} // namespace
