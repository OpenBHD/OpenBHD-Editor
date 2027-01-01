#include "navigation.hpp"
#include "interface.hpp"
#include "icons.hpp"
#include <charconv>
#include <cstdio>

namespace {
constexpr int left = 302, top = 36;
enum Action {
  Close,
  Top,
  Orbit,
  Wire,
  Entities,
  Collision,
  Lens,
  Human,
  Edges,
  New,
  Delete,
  Focus,
  Undo,
  Redo,
  Previous,
  Next,
  Filter,
  Takedown,
  Assign,
  Fill,
  Seed,
  Area,
  Link,
  Rebuild,
  Repair,
  Commit,
  Index = 50,
  X,
  Y,
  Z,
  Control,
  Meta13,
  Zone,
  Radius,
  Meta16,
  Meta17,
  Meta18,
  Active,
  Reach,
  Step,
  AreaIndex,
  Range
};
string fmt(double n) {
  char text[32];
  std::snprintf(text, sizeof text, "%.4f", n);
  string s = text;
  while (s.back() == '0')
    s.pop_back();
  if (s.back() == '.')
    s.pop_back();
  return s;
}
} // namespace
void Navigation::open(View &view, const editor::Document &) {
  camera = {};
  camera.data = view.data;
  camera.land = view.land;
  camera.water = view.water;
  camera.groundMaterial = view.groundMaterial;
  camera.focus(view.x, view.y, view.z);
  camera.top = true;
  camera.distance = std::clamp(view.distance, 55., 180.);
  camera.pitch = 38;
  camera.markers = false;
  shown = true;
  field = -1;
  selected = -1;
  message.clear();
  hits.clear();
  points.clear();
  double nearest = 1e30;
  for (size_t i = 0; i < state.nodes.size(); ++i) {
    auto &n = state.nodes[i];
    double d = std::hypot(n.x - view.x, n.y - view.y);
    if (d < nearest) {
      selected = int(i);
      nearest = d;
    }
  }
  if (selected >= 0) {
    zone = state.nodes[selected].meta[2];
    focus();
  }
}
void Navigation::focus() {
  if (size_t(selected) >= state.nodes.size())
    return;
  auto &n = state.nodes[selected];
  camera.focus(n.x, n.y, n.z);
}
bool Navigation::commitPending(const editor::Document &doc) {
  try {
    if (field >= 0)
      action(Commit, doc);
    return true;
  } catch (const std::exception &ex) {
    message = ex.what();
    return false;
  }
}
void Navigation::action(int id, const editor::Document &doc) {
  bool valid = size_t(selected) < state.nodes.size();
  if (id == Close) {
    if (!commitPending(doc))
      return;
    shown = false;
    camera = {};
    field = -1;
    points.clear();
    return;
  }
  if (field >= 0) {
    if (!entry.empty()) {
      double value = 0;
      auto end = entry.data() + entry.size();
      auto parsed = std::from_chars(entry.data(), end, value);
      if (parsed.ec != std::errc{} || parsed.ptr != end || !std::isfinite(value))
        throw std::runtime_error("Enter a number or press Esc to cancel");
      auto number = [&](double lo, double hi, bool whole = false) {
        if (value < lo || value > hi || (whole && value != std::round(value)))
          throw std::runtime_error("Use " + string(whole ? "whole numbers " : "") +
                                   "from " + fmt(lo) + " to " + fmt(hi));
        return value;
      };
      if (field == Index) {
        selected = int(number(0, double(state.nodes.size()) - 1, true));
        focus();
      } else if (field == Active)
        zone = int(number(0, 255, true));
      else if (field == Reach)
        radius = number(1, 512);
      else if (field == Step)
        spacing = number(1, 32);
      else if (field == AreaIndex)
        areaIndex = int(number(0, doc.areas() - 1, true));
      else if (field == Range)
        range = number(.5, 100);
      else if (valid) {
        auto g = state;
        auto &n = g.nodes[selected];
        if (field == X)
          n.x = number(-32768, 32767.99998);
        else if (field == Y)
          n.y = number(-32768, 32767.99998);
        else if (field == Z)
          n.z = number(-32768, 32767.99998);
        else if (field == Radius)
          n.meta[3] = uint8_t(std::round(number(0, 15.9375) * 16));
        else
          n.meta.at(field - Control) = uint8_t(number(0, 255, true));
        replace(std::move(g));
      }
    }
    field = -1;
  }
  message.clear();
  if (id >= Index) {
    field = id;
    entry.clear();
    return;
  }
  switch (id) {
  case Top:
    camera.top = true;
    break;
  case Orbit:
    camera.top = false;
    break;
  case Wire:
    camera.wire = !camera.wire;
    break;
  case Entities:
    entities = !entities;
    break;
  case Collision:
    collision = !collision;
    break;
  case Lens:
    lens = !lens;
    break;
  case Human:
    human = !human;
    break;
  case Edges:
    edges = !edges;
    break;
  case Filter:
    nodesOnly = !nodesOnly;
    break;
  case Focus:
    focus();
    break;
  case Previous:
  case Next:
    if (!state.nodes.empty()) {
      int count = int(state.nodes.size());
      for (int k = 1; k <= count; ++k) {
        int i = (selected + count + (id == Next ? k : -k)) % count;
        if (i >= 0 && (!nodesOnly || state.nodes[i].meta[2] == zone)) {
          selected = i;
          focus();
          break;
        }
      }
    }
    break;
  case New: {
    auto g = state;
    Node n;
    n.x = camera.x;
    n.y = camera.y;
    n.z = camera.ground(n.x, n.y);
    n.meta[2] = uint8_t(zone);
    g.nodes.push_back(n);
    replace(std::move(g));
    selected = int(state.nodes.size()) - 1;
    break;
  }
  case Delete:
    if (valid) {
      auto g = state;
      g.erase(selected);
      replace(std::move(g));
      selected = -1;
    }
    break;
  case Undo:
    if (undo())
      selected = -1;
    break;
  case Redo:
    if (redo())
      selected = -1;
    break;
  case Takedown: {
    auto g = state;
    g.zones[zone][0] ^= 2;
    replace(std::move(g));
    break;
  }
  case Assign:
    if (valid) {
      auto g = state;
      g.nodes[selected].meta[2] = uint8_t(zone);
      replace(std::move(g));
    }
    break;
  case Seed:
  case Fill:
  case Area: {
    int n = id == Fill ? fill(camera, doc, areaIndex, spacing, uint8_t(zone))
                       : generate(camera, doc, {camera.x, camera.y, camera.z}, radius,
                                  spacing, id == Area, uint8_t(zone));
    message = to_string(n) + " nodes added to zone " + to_string(zone);
    if (n) {
      selected = int(state.nodes.size()) - n;
      if (id == Fill)
        focus();
    }
    break;
  }
  case Rebuild:
  case Link:
    message = to_string(link(camera, doc, range, id == Rebuild)) + " pairs connected";
    break;
  case Repair: {
    auto g = state;
    message = to_string(g.repair()) + " return links added";
    replace(std::move(g));
    break;
  }
  default:
    break;
  }
}
void Navigation::event(const SDL_Event &e, View &, const editor::Document &doc) {
  try {
    if (e.type == SDL_EVENT_TEXT_INPUT && field >= 0) {
      for (const char *s = e.text.text; *s && entry.size() < 14; ++s)
        if ((*s >= '0' && *s <= '9') || *s == '-' || *s == '.')
          entry += *s;
    } else if (e.type == SDL_EVENT_KEY_DOWN) {
      auto key = e.key.key;
      if (key == SDLK_ESCAPE) {
        if (field >= 0) {
          field = -1;
          message.clear();
        } else
          action(Close, doc);
      } else if (field >= 0) {
        if (key == SDLK_RETURN || key == SDLK_KP_ENTER)
          action(Commit, doc);
        else if (key == SDLK_BACKSPACE && !entry.empty())
          entry.pop_back();
      } else if (e.key.mod & SDL_KMOD_CTRL) {
        if (key == SDLK_Z)
          action(e.key.mod & SDL_KMOD_SHIFT ? Redo : Undo, doc);
        if (key == SDLK_Y)
          action(Redo, doc);
      } else if (key == SDLK_DELETE)
        action(Delete, doc);
      else if (key == SDLK_INSERT)
        action(New, doc);
      else if (key == SDLK_F)
        action(Focus, doc);
      else if (key == SDLK_TAB)
        camera.top = !camera.top;
    } else if (e.type == SDL_EVENT_MOUSE_WHEEL) {
      camera.distance =
          std::clamp(camera.distance * std::pow(.84, e.wheel.y), 3., 800.);
    } else if (e.type == SDL_EVENT_MOUSE_MOTION) {
      double dx = e.motion.xrel, dy = e.motion.yrel;
      if (e.motion.state & SDL_BUTTON_MMASK ||
          (camera.top && (e.motion.state & SDL_BUTTON_RMASK))) {
        auto [x0, y0] = camera.point(left + camera.w / 2, top + camera.h / 2);
        auto [x1, y1] =
            camera.point(left + camera.w / 2 + int(dx), top + camera.h / 2 + int(dy));
        double x = std::clamp(camera.x + x0 - x1, -32768., 32767.),
               y = std::clamp(camera.y + y0 - y1, -32768., 32767.);
        camera.focus(x, y, camera.ground(x, y));
      } else if (e.motion.state & SDL_BUTTON_RMASK) {
        camera.yaw = std::fmod(camera.yaw + dx * .4, 360.);
        camera.pitch = std::clamp(camera.pitch + dy * .4, 4., 88.);
      }
    } else if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN &&
               e.button.button == SDL_BUTTON_LEFT) {
      SDL_Point p{int(e.button.x), int(e.button.y)};
      for (auto &[box, id] : hits)
        if (SDL_PointInRect(&p, &box))
          return action(id, doc);
      action(Commit, doc);
      if (p.x < left || p.y < top || p.y >= top + camera.h)
        return;
      int hit = -1;
      double distance = 10;
      for (size_t i = 0; i < points.size(); ++i)
        if (points[i].x >= left) {
          double d = std::hypot(points[i].x - p.x, points[i].y - p.y);
          if (d < distance) {
            distance = d;
            hit = int(i);
          }
        }
      auto mod = SDL_GetModState();
      if (hit >= 0 && selected >= 0 && selected != hit && (mod & SDL_KMOD_CTRL)) {
        auto g = state;
        if (g.nodes.at(selected).has(hit))
          g.unlink(selected, hit);
        else if (!g.connect(selected, hit))
          message = "Link capacity reached";
        replace(std::move(g));
      } else if (mod & SDL_KMOD_SHIFT) {
        auto [x, y] = camera.point(p.x, p.y);
        camera.focus(x, y, camera.ground(x, y));
        if (selected >= 0 && mod & SDL_KMOD_ALT) {
          auto g = state;
          static_cast<Point &>(g.nodes.at(selected)) = {x, y, camera.z};
          replace(std::move(g));
        } else
          action(New, doc);
      } else {
        selected = hit;
        if (hit >= 0 && e.button.clicks >= 2)
          focus();
      }
    }
  } catch (const std::exception &ex) {
    message = ex.what();
  }
}

void Navigation::draw(Canvas &c, const Palette &p, View &,
                      const editor::Document &doc) {
  hits.clear();
  auto box = [&](int x, int y, int w, int h, uint32_t color) {
    for (int j = std::max(0, y); j < std::min(c.h, y + h); ++j)
      std::fill(c.pixels.begin() + size_t(j) * c.w + std::clamp(x, 0, c.w),
                c.pixels.begin() + size_t(j) * c.w + std::clamp(x + w, 0, c.w), color);
  };
  auto button = [&](int x, int y, int w, string name, int id, bool active = false,
                    bool enabled = true) {
    box(x, y, w, 25, active ? p.accent : p.line);
    box(x + 1, y + 1, w - 2, 23, active ? p.active : p.panel);
    auto color = !enabled ? p.muted : active ? p.accent : p.text;
    if (id == Close)
      drawIcon(c, "Close", x + 6, y + 4, color);
    else
      c.text(x + (w - c.width(name)) / 2, y + 4, name, color);
    if (enabled)
      hits.push_back({{x, y, w, 25}, id});
  };
  auto input = [&](int x, int y, int w, string label, int id, double value,
                   bool enabled = true) {
    c.text(x, y + 3, label, enabled ? p.text : p.muted);
    x += w - 70;
    box(x, y, 70, 23, field == id ? p.active : p.field);
    string text = field == id ? entry + "_" : enabled ? fmt(value) : "";
    while (c.width(text) > 64 && !text.empty())
      text.erase(0, 1);
    c.text(x + 65 - c.width(text), y + 3, text, field == id ? p.accent : p.text);
    if (enabled)
      hits.push_back({{x, y, 70, 23}, id});
  };
  auto section = [&](int y, string s) {
    c.text(10, y, s, p.text, true);
    int x = 20 + c.width(s, true);
    box(x, y + 8, left - x - 10, 1, p.line);
  };
  box(0, 0, c.w, c.h, p.panel);
  box(0, 0, c.w, top, p.active);
  c.text(11, 9, changed ? "AI navigation *" : "AI navigation", p.accent, true);
  c.text(159, 9, to_string(state.nodes.size()) + " nodes", p.text);
  button(left, 5, 53, "Top", Top, camera.top);
  button(left + 56, 5, 54, "Orbit", Orbit, !camera.top);
  button(left + 113, 5, 55, "Wire", Wire, camera.wire);
  button(left + 171, 5, 74, "Entities", Entities, entities);
  button(left + 248, 5, 80, "Collision", Collision, collision);
  button(left + 331, 5, 60, "Links", Edges, edges);
  button(left + 394, 5, 100, "Node focus", Lens, lens);
  button(left + 497, 5, 76, "Human", Human, human);
  button(c.w - 34, 5, 28, "", Close);
  bool valid = size_t(selected) < state.nodes.size();
  Node n = valid ? state.nodes[selected] : Node{};
  input(10, 45, 133, "Node", Index, selected, !state.nodes.empty());
  button(151, 44, 68, "Prev", Previous);
  button(223, 44, 68, "Next", Next);
  input(10, 75, 133, "East", X, n.x, valid);
  input(153, 75, 138, "North", Y, n.y, valid);
  input(10, 103, 133, "Height", Z, n.z, valid);
  button(153, 102, 138, "Centre on node", Focus, false, valid);
  input(10, 131, 133, "Control", Control, n.meta[0], valid);
  input(153, 131, 138, "Radius m", Radius, n.meta[3] / 16., valid);
  input(10, 159, 133, "Zone", Zone, n.meta[2], valid);
  input(153, 159, 138, "Meta 13", Meta13, n.meta[1], valid);
  input(10, 187, 133, "Meta 16", Meta16, n.meta[4], valid);
  input(153, 187, 138, "Meta 17", Meta17, n.meta[5], valid);
  input(10, 215, 133, "Meta 18", Meta18, n.meta[6], valid);
  c.text(153, 218, valid ? to_string(n.count) + " links" : "Select a node", p.muted);
  button(10, 245, 137, "Add at centre", New);
  button(151, 245, 140, "Delete", Delete, false, valid);
  int count = 0;
  for (auto &node : state.nodes)
    count += node.meta[2] == zone;
  section(282, "Zones");
  input(10, 305, 133, "Active", Active, zone);
  c.text(153, 308, to_string(count) + " nodes", p.muted);
  button(10, 335, 80, "Assign", Assign, false, valid);
  button(94, 335, 88, "Isolate", Filter, nodesOnly);
  button(186, 335, 105, "Takedown", Takedown, state.zones[zone][0] & 2);
  section(373, "Generate nodes");
  input(10, 396, 133, "Step m", Step, spacing);
  input(153, 396, 138, "Reach m", Reach, radius);
  button(10, 426, 137, "From seed", Seed);
  button(151, 426, 140, "Fill square", Area);
  input(10, 456, 133, "Area #", AreaIndex, areaIndex, doc.areas() > 0);
  button(151, 455, 140, "Fill mission area", Fill, false, doc.areas() > 0);
  section(489, "Connections");
  input(10, 511, 133, "Max m", Range, range);
  button(151, 510, 140, "Link by distance", Link);
  button(10, 541, 137, "Rebuild links", Rebuild);
  button(151, 541, 140, "Fix one-way", Repair);
  button(10, 575, 137, "Undo", Undo, false, !past.empty());
  button(151, 575, 140, "Redo", Redo, false, !future.empty());
  c.text(10, 610, "Save mission to write the AIN file.", p.muted);
  for (bool &show : camera.show)
    show = entities;
  camera.draw(c, left, top, c.w - left, c.h - top - 62, doc, -1);
  int pixelsLeft = 16000000;
  auto line = [&](SDL_Point a, SDL_Point b, uint32_t color) {
    int dx = b.x - a.x, dy = b.y - a.y, d = std::max(std::abs(dx), std::abs(dy));
    if (d > pixelsLeft)
      return;
    pixelsLeft -= d;
    for (int i = 0; i < d; ++i)
      c.pixels[(a.y + int(int64_t(dy) * i / d)) * c.w + a.x +
               int(int64_t(dx) * i / d)] = color;
  };
  Point target = valid ? Point(n) : Point{camera.x, camera.y, camera.z};
  auto project = [&](Point q, SDL_Point &r) {
    return camera.project(q.x, q.y, q.z, r.x, r.y);
  };
  string status = message;
  auto drawMesh = [&](bool person) {
    auto faces = mesh(camera, doc, target,
                      person ? 4. : std::clamp(camera.distance * .7, 8., 80.), person);
    if (person && faces.empty())
      status = "No installed human mesh in this scene";
    uint32_t color = person ? 0xffcc83 : 0x47beea;
    for (auto &f : faces) {
      SDL_Point a, b, d;
      if (project(f.a, a) && project(f.b, b) && project(f.c, d)) {
        line(a, b, color);
        line(b, d, color);
        line(d, a, color);
      }
    }
  };
  try {
    if (collision)
      drawMesh(false);

  } catch (const std::exception &ex) {
    status = ex.what();
  }
  if (lens) {
    SDL_Point q{left + camera.w / 2, top + camera.h / 2};
    project(target, q);
    int r = std::min(camera.w, camera.h) / 4;
    for (int y = top; y < top + camera.h; ++y)
      for (int x = left; x < c.w; ++x) {
        auto &pixel = c.pixels[y * c.w + x];
        int dx = x - q.x, dy = y - q.y;
        int dist = dx * dx + dy * dy;
        if (dist < r * r) {
          int scale = 128 + 127 * dist / (r * r);
          pixel = (((pixel & 0xff00ff) * scale >> 8) & 0xff00ff) |
                  (((pixel & 0x00ff00) * scale >> 8) & 0x00ff00);
        }
      }
  }
  if (human)
    try {
      drawMesh(true);
    } catch (const std::exception &ex) {
      status = ex.what();
    }
  pixelsLeft = 12000000;
  points.assign(state.nodes.size(), {-1, -1});
  for (size_t i = 0; i < points.size(); ++i) {
    auto &node = state.nodes[i];
    if (nodesOnly && node.meta[2] != zone)
      continue;
    project(node, points[i]);
  }
  if (edges)
    for (size_t i = 0; i < points.size(); ++i) {
      auto &node = state.nodes[i];
      if (points[i].x < left)
        continue;
      for (int k = 0; k < node.count; ++k) {
        size_t j = node.links[k];
        if (j >= points.size() || points[j].x < left)
          continue;
        bool both = state.nodes[j].has(int(i));
        if (both && j < i)
          continue;
        line(points[i], points[j],
             int(i) == selected || int(j) == selected ? 0xffcd4c
             : both                                   ? 0x73d4de
                                                      : 0xee745d);
      }
    }
  for (size_t i = 0; i < points.size(); ++i) {
    auto [x, y] = points[i];
    if (x < left + 4 || y < top + 4)
      continue;
    int s = selected == int(i) ? 4 : 2;
    box(x - s - 1, y - s - 1, s * 2 + 3, s * 2 + 3, 0x102328);
    box(x - s, y - s, s * 2 + 1, s * 2 + 1,
        selected == int(i)               ? 0xffca55
        : state.nodes[i].meta[2] == zone ? 0x69ffb2
                                         : 0xb3bccd);
  }
  int cx = left + camera.w / 2, cy = top + camera.h / 2;
  for (int s : {-11, 6}) {
    box(cx + s, cy, 6, 1, 0xffffff);
    box(cx, cy + s, 1, 6, 0xffffff);
  }
  box(left, c.h - 62, c.w - left, 62, p.field);
  if (status.empty())
    status = "Centre   " + fmt(camera.x) + " E     " + fmt(camera.y) + " N     " +
             fmt(camera.z) + " m";
  while (!status.empty() && c.width(status) > camera.w - 24)
    status.pop_back();
  c.text(left + 12, c.h - 52, status, message.empty() ? p.text : p.accent);
  c.text(left + 12, c.h - 28,
         "Shift click to add    Ctrl click to link    Middle drag to pan    Right drag "
         "to orbit    Wheel to zoom",
         p.muted);
}
