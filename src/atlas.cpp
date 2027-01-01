#include "atlas.hpp"
#include "interface.hpp"
#include "icons.hpp"
#include <cmath>
#include <cstdio>
#include <map>

namespace {
constexpr const char *layers[] = {"Terrain", "All objects", "People",    "Vehicles",
                                  "Scenery", "Waypoints",   "Elevation", "Slope"};
constexpr uint32_t colorsByType[] = {0x84dfff, 0xe7e1c4, 0xffbf44, 0x9aed9e};
constexpr int inset = 232;
uint32_t mix(uint32_t a, uint32_t b, double t) {
  uint32_t result = 0;
  for (int s : {0, 8, 16})
    result |= uint32_t(std::round(((a >> s) & 255) * (1 - t) + ((b >> s) & 255) * t))
              << s;
  return result;
}
uint32_t heat(double f) {
  constexpr uint32_t ramp[] = {0x312e7e, 0x1979ac, 0x29b693, 0xffcf55, 0xeb472d};
  double v = std::clamp(f, 0., 1.) * 4;
  int k = std::min(int(v), 3);
  return mix(ramp[k], ramp[k + 1], v - k);
}
std::string number(double x) {
  char s[48];
  std::snprintf(s, sizeof s, "%.1f", x);
  return s;
}
bool include(int layer, const editor::Object &o) {
  return layer == 1 || (layer == 2 && o.partition == 3) ||
         (layer == 3 && o.partition == 0) || (layer == 4 && o.partition == 1) ||
         (layer == 5 && o.type == 6005);
}
} // namespace
double Atlas::scale() const { return span / std::max(1, std::min(area.w, area.h)); }
std::pair<double, double> Atlas::world(SDL_Point p) const {
  return {east + (p.x - area.x - area.w / 2) * scale(),
          north - (p.y - area.y - area.h / 2) * scale()};
}
SDL_Point Atlas::screen(double x, double y) const {
  return {area.x + area.w / 2 +
              int(std::clamp(std::round((x - east) / scale()), -1e6, 1e6)),
          area.y + area.h / 2 -
              int(std::clamp(std::round((y - north) / scale()), -1e6, 1e6))};
}
void Atlas::fit(const Editor &e) {
  double x0 = 1e9, y0 = x0, x1 = -x0, y1 = -x0;
  for (const auto &o : e.doc.objects()) {
    x0 = std::min(x0, o.x);
    y0 = std::min(y0, o.y);
    x1 = std::max(x1, o.x);
    y1 = std::max(y1, o.y);
  }
  if (x0 <= x1) {
    east = (x0 + x1) / 2;
    north = (y0 + y1) / 2;
    span = std::clamp(std::max(x1 - x0, y1 - y0) * 1.08 + 60., 100., 100000.);
  } else {
    east = e.view.x;
    north = e.view.y;
    span = 500;
  }
  invalidate();
}
void Atlas::open(Editor &e, bool showHeat) {
  e.applyField();
  close();
  active = true;
  layer = showHeat ? 1 : 0;
  markers = !showHeat;
  fit(e);
  std::map<int, size_t> unique;
  if (e.templates) {
    const auto &lib = e.librarySource().objects();
    for (size_t i = 0; i < lib.size(); i++)
      if (lib[i].partition != 2)
        unique.emplace(lib[i].type, i);
    for (auto &entry : unique)
      types.push_back(entry.second);
  }
  e.hits.clear();
}
int Atlas::density(double x, double y) const {
  auto it = counts.find({int(std::floor(x / cell)), int(std::floor(y / cell))});
  return it == counts.end() ? 0 : it->second;
}
void Atlas::rebuild(const Editor &e) {
  counts.clear();
  peak = 0;
  for (const auto &o : e.doc.objects())
    if (include(layer, o)) {
      int n = ++counts[{int(std::floor(o.x / cell)), int(std::floor(o.y / cell))}];
      peak = std::max(peak, n);
    }
  terrain.resize(size_t(area.w) * area.h);
  const int step = std::max(2, std::max(area.w, area.h) / 560);
  for (int j = 0; j < area.h; j += step)
    for (int i = 0; i < area.w; i += step) {
      auto [x, y] = world({area.x + i, area.y + j});
      int a = int(std::round(x)), b = int(std::round(y));
      double h = e.view.ground(a, b);
      double dx = e.view.ground(a + 1, b) - h, dy = e.view.ground(a, b + 1) - h;
      uint32_t shade = h <= e.view.water ? 0x365765 : e.view.groundColor(a, b);
      shade = mix(shade, 0x11191c, std::clamp(.26 + .3 * (dx + dy), .04, .65));
      if (layer == 6)
        shade = heat((h - e.view.water) / 120.);
      if (layer == 7)
        shade = heat(std::atan(std::hypot(dx, dy)) / .7853981634);
      if (layer >= 1 && layer <= 5) {
        int n = density(x, y);
        shade = n ? mix(shade, heat(std::sqrt(double(n) / peak)), .86)
                  : mix(shade, 0x10181a, .48);
      }
      for (int row = j; row < std::min(j + step, area.h); ++row)
        std::fill_n(terrain.data() + row * area.w + i, std::min(step, area.w - i),
                    shade);
    }
  refresh = false;
}
void Atlas::focus(Editor &e) {
  if (e.selected())
    e.focus();
  else
    e.view.focus(east, north, e.view.ground(east, north));
  close();
}
void Atlas::draw(Editor &e) {
  auto &c = *e.c;
  auto &p = e.p;
  e.hits.clear();
  e.hints.clear();
  e.rect(0, 0, c.w, c.h, p.panel);
  if (c.w <= inset + 30 || c.h <= 100) {
    area = {};
    return;
  }
  SDL_Rect next{inset, 39, c.w - inset, c.h - 69};
  if (next.w != area.w || next.h != area.h)
    invalidate();
  area = next;
  if (refresh)
    rebuild(e);
  for (int y = 0; y < area.h; ++y)
    std::copy_n(terrain.data() + y * area.w, area.w,
                c.pixels.data() + size_t(y + area.y) * c.w + area.x);
  auto inside = [&](SDL_Point pos, int margin) {
    return pos.x >= area.x + margin && pos.y >= area.y + margin &&
           pos.x < c.w - margin && pos.y < c.h - 30 - margin;
  };
  auto line = [&](SDL_Point a, SDL_Point b, uint32_t color) {
    int n = std::min(8000, std::max(std::abs(a.x - b.x), std::abs(a.y - b.y)));
    for (int i = 0; i < n; i++) {
      SDL_Point pt{a.x + int(double(i) * (b.x - a.x) / n),
                   a.y + int(double(i) * (b.y - a.y) / n)};
      if (inside(pt, 2))
        e.rect(pt.x, pt.y, 2, 2, color);
    }
  };
  auto &objs = e.doc.objects();
  if (markers || layer == 5) {
    std::map<int, std::vector<const editor::Object *>> paths;
    for (const auto &o : objs)
      if (o.type == 6005 && o.route)
        paths[o.route].push_back(&o);
    for (auto &[id, path] : paths) {
      if (path.size() < 2)
        continue;
      std::stable_sort(path.begin(), path.end(),
                       [](auto a, auto b) { return a->waypoint < b->waypoint; });
      if (id >= 1 && id <= 124 && e.doc.routeLoops(id))
        path.push_back(path.front());
      for (size_t i = 1; i < path.size(); ++i) {
        auto a = screen(path[i - 1]->x, path[i - 1]->y),
             b = screen(path[i]->x, path[i]->y);
        uint32_t ink = id == route ? 0xffcd51 : 0xd6c7a5;
        line(a, b, ink);
        double dx = b.x - a.x, dy = b.y - a.y, d = std::hypot(dx, dy);
        if (d > 15) {
          SDL_Point mid{(a.x + b.x) / 2, (a.y + b.y) / 2};
          for (int sign : {-1, 1})
            line(mid,
                 {mid.x - int((8 * dx + sign * 4 * dy) / d),
                  mid.y - int((8 * dy - sign * 4 * dx) / d)},
                 ink);
        }
      }
    }
  }
  auto mark = [&](int idx, bool selected) {
    const auto &o = objs[idx];
    auto pos = screen(o.x, o.y);
    if (!inside(pos, 6))
      return;
    int r = selected ? 4 : o.partition == 1 ? 1 : 2;
    e.rect(pos.x - r - 1, pos.y - r - 1, 2 * r + 3, 2 * r + 3, 0x172123);
    e.rect(pos.x - r, pos.y - r, 2 * r + 1, 2 * r + 1,
           selected ? 0xffffff : colorsByType[o.partition]);
  };
  if (markers)
    for (size_t i = 0; i < objs.size(); ++i)
      mark(int(i), false);
  if (e.selected())
    mark(e.sel, true);
  if (dragging && inside(cursor, 8)) {
    e.rect(cursor.x - 6, cursor.y, 13, 1, p.accent);
    e.rect(cursor.x, cursor.y - 6, 1, 13, p.accent);
  }
  auto btn = [&](int x, int y, int w, string name, string icon, auto f, bool on = false,
                 bool enabled = true) {
    e.button(x, y, w, 26, name, icon, on, enabled);
    if (enabled)
      e.hits.back().click = f;
  };
  e.rect(0, 0, c.w, 36, p.active);
  drawIcon(c, "Mission map", 11, 10, p.accent);
  e.label(35, 10, "Map editor", p.accent, true);
  btn(
      136, 5, 86, "New", "New",
      [this, &e] {
        e.action("New");
        message = e.notice;
      },
      false, bool(e.templates));
  btn(inset, 5, 74, "Fit", "Focus", [this, &e] { fit(e); });
  btn(inset + 79, 5, 28, "", "Decrease", [this] {
    span = std::min(100000., span * 1.25);
    invalidate();
  });
  btn(inset + 111, 5, 28, "", "Increase", [this] {
    span = std::max(20., span * .8);
    invalidate();
  });
  btn(
      inset + 145, 5, 97, "Markers", "Markers", [this] { markers = !markers; },
      markers);
  for (int i = 0; i < 2; ++i) {
    string name = i ? "Redo" : "Undo";
    btn(
        inset + 248 + 89 * i, 5, 85, name, name,
        [this, &e, name] {
          e.action(name);
          invalidate();
        },
        false, i ? e.doc.canRedo() : e.doc.canUndo());
  }
  btn(c.w - 162, 5, 121, "Go to 3D", "3D View", [this, &e] {
    e.view.top = false;
    focus(e);
  });
  btn(c.w - 34, 5, 27, "", "Close", [this] { close(); });
  e.label(12, 49, "Map layer", p.text, true);
  for (int i = 0; i < 8; i++)
    btn(
        10 + (i % 2) * 106, 74 + (i / 2) * 30, 103, layers[i], "",
        [this, i] {
          layer = i;
          markers = i == 0;
          invalidate();
        },
        layer == i);
  bool bins = layer >= 1 && layer <= 5;
  for (int i = 0; i < 3; i++) {
    int n = i == 0 ? 10 : i == 1 ? 25 : 50;
    btn(
        10 + i * 71, 200, 67, to_string(n) + " m", "",
        [this, n] {
          cell = n;
          invalidate();
        },
        bins && cell == n, bins);
  }
  if (layer) {
    for (int i = 0; i < 206; i++)
      e.rect(11 + i, 238, 1, 9, heat(i / 205.));
    e.label(11, 254, layer == 6 ? "Water level" : layer == 7 ? "Flat" : "Low", p.muted);
    string caption = layer == 6   ? "120 m above water"
                     : layer == 7 ? "45 deg or steeper"
                                  : to_string(peak) + " in one cell";
    e.label(218 - c.width(caption), 254, caption, p.text);
  } else
    e.label(11, 244, "North up", p.muted);
  e.rect(10, 283, 210, 1, p.line);
  e.label(11, 295, "Edit mission", p.text, true);
  constexpr const char *tools[] = {"Select", "Move", "Stamp", "Waypoint"};
  constexpr const char *icons[] = {"Select", "Move", "Duplicate", "Place marker"};
  for (int i = 0; i < 4; ++i)
    btn(
        10 + (i % 2) * 106, 321 + (i / 2) * 30, 103, tools[i], icons[i],
        [this, i] {
          mode = Mode(i);
          markers = true;
          message.clear();
        },
        mode == i);
  btn(10, 385, 28, "", "Decrease", [this] { route = std::max(1, route - 1); });
  btn(192, 385, 28, "", "Increase", [this] { route = std::min(124, route + 1); });
  e.label(75, 390, "Route " + to_string(route), p.text);
  e.label(12, 429, "Selection", p.text, true);
  if (e.selected()) {
    const auto &o = objs[e.sel];
    e.label(12, 454, "SSN " + to_string(o.id) + "    Type " + to_string(o.type), p.text,
            false, 206);
    e.label(12, 476, "East " + number(o.x), p.muted);
    e.label(12, 498, "North " + number(o.y), p.muted);
    e.label(12, 520, "Height " + number(o.z), p.muted);
  } else
    e.label(12, 454, "None", p.muted);
  if (!types.empty()) {
    btn(10, 550, 28, "", "Decrease", [this] {
      item = (item + int(types.size()) - 1) % int(types.size());
      mode = Library;
      markers = true;
    });
    btn(192, 550, 28, "", "Increase", [this] {
      item = (item + 1) % int(types.size());
      mode = Library;
      markers = true;
    });
    auto &src = e.librarySource().objects()[types[item]];
    btn(
        41, 550, 148, "Type " + to_string(src.type), "Library",
        [this] {
          mode = Library;
          markers = true;
        },
        mode == Library);
  }
  if (c.h >= 660) {
    e.label(12, c.h - 78, "Wheel to zoom", p.muted);
    e.label(12, c.h - 57, "Middle drag to pan", p.muted);
  }
  if (SDL_PointInRect(&cursor, &area)) {
    auto [x, y] = world(cursor);
    e.label(12, c.h - 23, "E " + number(x) + "   N " + number(y), p.text, false, 210);
    if (bins)
      e.label(inset, c.h - 23, to_string(density(x, y)) + " in cell", p.accent, true);
  }
  constexpr const char *hints[] = {
      "Click an object or drag the map. Double-click the ground to visit.",
      "Drag one object. Its height above ground stays the same.",
      "Click to duplicate the selected object.",
      "Click to append a waypoint to this route.",
      "Click to place this type. Scroll over the type to browse."};
  e.label(inset + 96, c.h - 23, message.empty() ? hints[mode] : message,
          message.empty() ? p.muted : p.accent, false, c.w - inset - 105);
  if (e.creating)
    e.drawNew();
}
void Atlas::event(Editor &e, const SDL_Event &ev) {
  try {
    input(e, ev);
  } catch (const std::exception &ex) {
    message = ex.what();
    dragging = pan = false;
  }
}
void Atlas::input(Editor &e, const SDL_Event &ev) {
  if (e.creating) {
    e.newEvent(ev);
    if (!active && !e.creating)
      open(e);
    return;
  }
  if (ev.type == SDL_EVENT_WINDOW_FOCUS_LOST) {
    pan = dragging = false;
    return;
  }
  if (ev.type == SDL_EVENT_KEY_DOWN) {
    auto k = ev.key.key;
    if (k == SDLK_ESCAPE) {
      if (pan || dragging)
        pan = dragging = false;
      else
        close();
      return;
    }
    if ((ev.key.mod & SDL_KMOD_CTRL) && (k == SDLK_Z || k == SDLK_Y)) {
      e.action(k == SDLK_Z ? "Undo" : "Redo");
      invalidate();
      pan = dragging = false;
    } else if (k == SDLK_F)
      fit(e);
    else if (k == SDLK_RETURN)
      focus(e);
    else if (k == SDLK_M)
      markers = !markers;
    else if (k == SDLK_H) {
      layer = (layer + 1) % 8;
      markers = layer == 0;
      invalidate();
    } else if (k == SDLK_LEFTBRACKET)
      route = std::max(route - 1, 1);
    else if (k == SDLK_RIGHTBRACKET)
      route = std::min(route + 1, 124);
    return;
  }
  if (ev.type == SDL_EVENT_MOUSE_MOTION) {
    cursor = {int(ev.motion.x), int(ev.motion.y)};
    if (pan) {
      east = std::clamp(startX + (down.x - cursor.x) * scale(), -100000., 100000.);
      north = std::clamp(startY + (cursor.y - down.y) * scale(), -100000., 100000.);
      invalidate();
    }
    return;
  }
  if (ev.type == SDL_EVENT_MOUSE_WHEEL && !pan && !dragging) {
    cursor = {int(ev.wheel.mouse_x), int(ev.wheel.mouse_y)};
    if (!SDL_PointInRect(&cursor, &area)) {
      if (!types.empty() && cursor.x >= 10 && cursor.x < 220 && cursor.y >= 550 &&
          cursor.y < 576) {
        item =
            (item + (ev.wheel.y < 0 ? 1 : -1) + int(types.size())) % int(types.size());
        mode = Library;
        markers = true;
      }
      return;
    }
    auto a = world(cursor);
    span = std::clamp(span * std::pow(.8, ev.wheel.y), 20., 100000.);
    auto b = world(cursor);
    east += a.first - b.first;
    north += a.second - b.second;
    invalidate();
    return;
  }
  if (ev.type != SDL_EVENT_MOUSE_BUTTON_DOWN && ev.type != SDL_EVENT_MOUSE_BUTTON_UP)
    return;
  cursor = {int(ev.button.x), int(ev.button.y)};
  auto [x, y] = world(cursor);
  x = e.snapped(x);
  y = e.snapped(y);
  auto ground = e.view.ground(x, y);
  if (ev.type == SDL_EVENT_MOUSE_BUTTON_UP) {
    bool move = dragging && e.selected() && ev.button.button == SDL_BUTTON_LEFT &&
                SDL_PointInRect(&cursor, &area);
    dragging = pan = false;
    if (move && (std::abs(cursor.x - down.x) > 2 || std::abs(cursor.y - down.y) > 2)) {
      auto o = e.object();
      e.doc.edit(e.sel, x, y, o.z + ground - e.view.ground(o.x, o.y), o.heading);
      invalidate();
    }
    return;
  }
  if (pan || dragging)
    return;
  message.clear();
  if (ev.button.button == SDL_BUTTON_LEFT)
    for (auto &hit : e.hits)
      if (SDL_PointInRect(&cursor, &hit.box)) {
        hit.click();
        return;
      }
  if (!SDL_PointInRect(&cursor, &area))
    return;
  down = cursor;
  auto beginPan = [&] {
    startX = east;
    startY = north;
    pan = true;
  };
  if (ev.button.button == SDL_BUTTON_MIDDLE || ev.button.button == SDL_BUTTON_RIGHT) {
    beginPan();
    return;
  }
  if (ev.button.button != SDL_BUTTON_LEFT)
    return;
  if (mode == Waypoint) {
    editor::Marker m;
    m.kind = editor::Marker::Waypoint;
    m.route = route;
    m.loop = e.doc.routeLoops(route);
    e.insertMarker(m, x, y, ground);
    invalidate();
    return;
  }
  if (mode == Library && !types.empty()) {
    auto added = e.doc.insertFrom(e.librarySource(), types[item], x, y, ground);
    e.select(int(added), false);
    invalidate();
    return;
  }
  if (mode == Stamp) {
    if (!e.selected()) {
      message = "Select an object before stamping.";
      return;
    }
    auto o = e.object();
    auto added = e.doc.duplicate({size_t(e.sel)}, x - o.x, y - o.y,
                                 ground - e.view.ground(o.x, o.y));
    e.select(int(added.front()), false);
    invalidate();
    return;
  }
  int best = 64, index = -1;
  if (markers)
    for (size_t i = 0; i < e.doc.objects().size(); ++i) {
      const auto &o = e.doc.objects()[i];
      auto p = screen(o.x, o.y);
      int dx = std::abs(p.x - cursor.x), dy = std::abs(p.y - cursor.y);
      if (dx < 8 && dy < 8 && dx * dx + dy * dy < best) {
        index = int(i);
        best = dx * dx + dy * dy;
      }
    }
  e.select(index, false);
  if (ev.button.clicks > 1) {
    if (index < 0)
      e.view.focus(x, y, ground);
    else
      e.focus();
    close();
    return;
  }
  if (index < 0)
    beginPan();
  else {
    dragging = mode == Move;
    auto &o = e.object();
    if (o.type == 6005 && o.route >= 1 && o.route <= 124)
      route = o.route;
  }
}
