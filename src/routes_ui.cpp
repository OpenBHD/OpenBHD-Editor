#include "routes_ui.hpp"
#include "interface.hpp"
#include "icons.hpp"

namespace {
constexpr int panel = 306;
enum { Close, Add, Move, Focus, Loop, Undo, Redo, Target, Order, Clear, Fit };
constexpr const char *orders[] = {"Set speed", "Hold", "Wait and resume"};
} // namespace
void RoutesUI::open(Editor &e) {
  if (!e.loaded())
    return;
  *this = {};
  active = true;
  map = e.view;
  map.split = map.minimap = false;
  map.top = map.show[2] = map.markers = map.routeLines = true;
  map.distance = 140;
  int requested = e.selected() ? e.object().route : 0;
  if (requested > 0 && requested <= 124)
    route = requested;
  else
    for (auto &o : e.doc.objects())
      if (o.type == 6005 && o.route > 0 && o.route <= 124) {
        route = o.route;
        break;
      }
  if (e.selected() && e.object().partition != 2)
    target = e.object().id;
  refresh(e, e.sel);
  if (!points.empty())
    run(e, Fit);
}
void RoutesUI::refresh(Editor &e, int select) {
  points.clear();
  scroll = 0;
  point = -1;
  auto &all = e.doc.objects();
  for (size_t i = 0; i < all.size(); ++i) {
    auto &o = all[i];
    if (o.route != route)
      continue;
    if (o.type == 6005 && o.partition == 2)
      points.push_back(int(i));
    if (o.partition != 2 && !target)
      target = group ? o.group : o.id;
  }
  std::stable_sort(points.begin(), points.end(),
                   [&](int a, int b) { return all[a].waypoint < all[b].waypoint; });
  if (!points.empty())
    choose(e,
           std::find(points.begin(), points.end(), select) != points.end()
               ? select
               : points.front(),
           false);
}
void RoutesUI::choose(Editor &e, int index, bool focus) {
  point = index;
  e.select(point, false);
  auto &o = e.doc.objects().at(point);
  if (focus)
    map.focus(o.x, o.y, o.z);
  int at = int(std::find(points.begin(), points.end(), point) - points.begin());
  scroll = std::clamp(scroll, std::max(0, at - std::max(1, rows) + 1), at);
}
void RoutesUI::adjust(Editor &e, int i, int delta) {
  field = i;
  input.clear();
  status.clear();
  if (i == 0) {
    route = std::clamp(route + delta, 1, 124);
    target = 0;
    refresh(e);
    if (point >= 0)
      run(e, Fit);
  } else if (i == 1 && point >= 0) {
    auto r = e.doc.property(point, editor::Property::Radius);
    e.doc.routeSettings(point, int(std::clamp<int64_t>(r + delta, 0, 65535)),
                        e.doc.routeLoops(route));
  } else if (i == 2)
    target = std::clamp(target + delta, 0, group ? 127 : 65535);
  else if (i == 3)
    mode = (mode + delta + 3) % 3;
  else if (i == 4)
    speed = std::clamp(speed + delta, 1, 300);
  else if (i == 5)
    hold = std::clamp(hold + delta, 1, 511);
  e.title();
}
void RoutesUI::run(Editor &e, int op) {
  status.clear();
  input.clear();
  auto &doc = e.doc;
  if (op == Close) {
    if (point >= 0)
      e.focus();
    *this = {};
    return;
  }
  if (op == Add || op == Move) {
    adding = op == Add && !adding;
    moving = op == Move && !moving;
    return;
  }
  adding = moving = false;
  if (op == Fit && point >= 0) {
    auto &first = doc.objects()[point];
    double l = first.x, r = l, b = first.y, t = b;
    for (int i : points) {
      auto &o = doc.objects()[i];
      l = std::min(o.x, l);
      r = std::max(o.x, r);
      t = std::max(o.y, t);
      b = std::min(o.y, b);
    }
    double x = (l + r) * .5, y = (b + t) * .5;
    map.focus(x, y, map.ground(x, y));
    map.distance = std::clamp(std::max(t - b, (r - l) * std::max(1, e.height - 72) /
                                                  std::max(1, e.width - panel)) *
                                      1.2 +
                                  12,
                              16., 9000.);
  }
  if (op == Focus && point >= 0)
    choose(e, point, true);
  if (op == Loop && point >= 0)
    doc.routeSettings(point, int(doc.property(point, editor::Property::Radius)),
                      !doc.routeLoops(route));
  if (op == Target) {
    group = !group;
    target = 0;
    refresh(e, point);
  }
  if (op == Order && point >= 0) {
    int first = doc.events();
    doc.arrivalSpeed(point, group, target, mode == 1 ? 0 : speed, mode == 2 ? hold : 0);
    status = "Added event " + to_string(first) +
             (mode == 2 ? " and " + to_string(first + 1) : "") + ". Undo to change it.";
  }
  if (op == Undo || op == Redo) {
    if (op == Undo)
      doc.undo();
    else
      doc.redo();
    e.select(-1, false);
    refresh(e, point);
  }
  if (op == Clear && point >= 0) {
    doc.erase(size_t(point));
    e.select(-1, false);
    refresh(e);
    status = "Check event references after removing a waypoint.";
  }
  e.title();
}
void RoutesUI::draw(Editor &e) {
  auto &p = e.p;
  e.hits.clear();
  e.hints.clear();
  int w = e.width, h = e.height;
  e.rect(0, 0, w, h, p.panel);
  e.rect(3, 3, w - 6, 29, p.active);
  drawIcon(*e.c, "Waypoints", 10, 9, p.accent);
  e.label(34, 9, "Waypoints", p.accent, true);
  map.draw(*e.c, panel, 34, w - panel, h - 65, e.doc, point);
  // Give the selected point first pick of the available label space.
  std::vector<SDL_Rect> used;
  auto tag = [&](int i) {
    auto &o = e.doc.objects()[i];
    int x, y;
    if (!map.project(o.x, o.y, o.z, x, y))
      return;
    auto text = to_string(o.waypoint);
    int width = e.c->width(text, true) + 10;
    for (int dx : {10, -width - 10}) {
      SDL_Rect box{x + dx, y - 10, width, 20};
      if (box.x < panel || box.x + width > w || box.y < 34 || box.y + 20 > h - 31)
        continue;
      if (std::any_of(used.begin(), used.end(),
                      [&](auto &r) { return SDL_HasRectIntersection(&r, &box); }))
        continue;
      e.rect(box.x, box.y, width, 20, i == point ? 0xffc349 : 0x191d21);
      e.label(box.x + 5, box.y + 2, text, i == point ? 0x191d21 : 0xffdf88, true);
      used.push_back(box);
      e.hits.push_back({box, [this, &e, i] { choose(e, i, false); }});
      break;
    }
  };
  if (point >= 0)
    tag(point);
  for (auto i : points)
    if (i != point && used.size() < 32)
      tag(i);
  auto btn = [&](int x, int y, int width, string label, string icon, auto callback,
                 bool on = false, bool enabled = true) {
    e.button(x, y, width, 25, label, icon, on, enabled);
    if (enabled)
      e.hits.back().click = callback;
  };
  auto op = [&](int x, int y, int width, string label, string icon, int id,
                bool on = false, bool enabled = true) {
    btn(x, y, width, label, icon, [this, &e, id] { run(e, id); }, on, enabled);
  };
  bool have = point >= 0;
  op(w - 32, 5, 25, "", "Close", Close);
  op(panel + 4, 5, 80, "Add", "Place marker", Add, adding, points.size() < 32);
  op(panel + 88, 5, 81, "Move", "Move", Move, moving, have);
  op(panel + 173, 5, 86, "Focus", "Focus", Focus, false, have);
  op(panel + 263, 5, 83, "Fit", "Top View", Fit, false, have);
  op(panel + 350, 5, 92, "Delete", "Delete", Clear, false, have);
  op(193, 5, 44, "", "Undo", Undo, false, e.doc.canUndo());
  op(241, 5, 44, "", "Redo", Redo, false, e.doc.canRedo());
  auto row = [&](int y, int i, string name, string value, bool enable = true) {
    e.label(12, y + 5, name, field == i ? p.accent : p.text, false, 107);
    btn(123, y, 26, "", "Decrease", [this, &e, i] { adjust(e, i, -1); }, false, enable);
    btn(
        151, y, 116, i == field && !input.empty() ? input + "_" : value, "",
        [this, &e, i] {
          field = i;
          input.clear();
          if (i == 3)
            adjust(e, i, 1);
        },
        i == field, enable);
    btn(269, y, 26, "", "Increase", [this, &e, i] { adjust(e, i, 1); }, false, enable);
  };
  row(42, 0, "Route", to_string(route));
  e.label(13, 79, "Point", p.muted);
  e.label(90, 79, "SSN", p.muted);
  e.label(194, 79, "Radius (m)", p.muted);
  int y = h - 334;
  rows = std::max(1, (y - 108) / 23);
  e.rect(10, 101, 286, rows * 23, p.field);
  e.frame(9, 100, 288, rows * 23 + 2, true);
  if (!have)
    e.label(19, 110, "Choose Add to start this route.", p.muted);
  for (int j = 0; j < rows && scroll + j < int(points.size()); ++j) {
    int i = points[scroll + j], py = 101 + 23 * j;
    auto &o = e.doc.objects()[i];
    if (point == i)
      e.rect(11, py, 284, 23, p.active);
    auto ink = point == i ? p.accent : p.text;
    e.label(18, py + 3, to_string(o.waypoint), ink);
    e.label(90, py + 3, to_string(o.id), ink);
    e.label(194, py + 3, to_string(e.doc.property(i, editor::Property::Radius)), ink);
    e.hits.push_back({{11, py, 284, 23}, [this, &e, i] { choose(e, i, true); }});
  }
  row(y, 1, "Radius (m)",
      have ? to_string(e.doc.property(point, editor::Property::Radius)) : "", have);
  op(11, y + 31, 284, e.doc.routeLoops(route) ? "Loop route" : "Stop at last point", "",
     Loop, e.doc.routeLoops(route), have);
  e.rect(11, y + 66, 284, 1, p.line);
  e.label(12, y + 75, "On arrival", p.text, true);
  op(146, y + 70, 149, group ? "Group" : "Single actor", "", Target, group);
  row(y + 102, 2, group ? "Group ID" : "Actor SSN",
      target ? to_string(target) : "Pick target");
  row(y + 133, 3, "Order", orders[mode]);
  row(y + 164, 4, mode == 2 ? "Resume km/h" : "Speed km/h",
      mode == 1 ? "0" : to_string(speed), mode != 1);
  row(y + 195, 5, "Wait (s)", mode == 2 ? to_string(hold) : "", mode == 2);
  e.label(12, y + 226, "One-time event on first arrival", p.muted);
  op(11, y + 253, 284, mode == 2 ? "Add wait and resume events" : "Add arrival event",
     "Checked", Order, false, have && target > 0);
  e.label(12, h - 48, to_string(points.size()) + " of 32 waypoints", p.muted);
  e.rect(0, h - 30, w, 30, p.base);
  e.label(11, h - 23,
          !status.empty() ? status
          : adding        ? "Click to append points. Esc ends placement."
          : moving ? "Click a new position. Esc cancels."
                   : "Select a waypoint or actor. Middle drag to pan. Type a value and "
                     "press Enter.",
          p.text, false, w - 22);
}
void RoutesUI::event(Editor &e, const SDL_Event &ev) {
  try {
    if (ev.type == SDL_EVENT_KEY_DOWN) {
      auto k = ev.key.key;
      if (k == SDLK_ESCAPE) {
        if (!input.empty() || adding || moving) {
          input.clear();
          adding = moving = false;
          status.clear();
        } else
          run(e, Close);
        return;
      }
      if (ev.key.mod & SDL_KMOD_CTRL) {
        if (k == SDLK_Z || k == SDLK_Y)
          run(e, k == SDLK_Z ? Undo : Redo);
        return;
      }
      if (k == SDLK_TAB) {
        field = (field + ((ev.key.mod & SDL_KMOD_SHIFT) ? 5 : 1)) % 6;
        input.clear();
      }
      if (k == SDLK_LEFT || k == SDLK_RIGHT)
        adjust(e, field, k == SDLK_LEFT ? -1 : 1);
      if (k == SDLK_UP || k == SDLK_DOWN) {
        auto at = std::find(points.begin(), points.end(), point);
        if (k == SDLK_UP && at != points.begin())
          choose(e, *(at - 1), true);
        if (k == SDLK_DOWN && at != points.end() && at + 1 != points.end())
          choose(e, *(at + 1), true);
      }
      if (k == SDLK_BACKSPACE && !input.empty())
        input.pop_back();
      if (k == SDLK_RETURN && !input.empty()) {
        int current[] = {
            route,
            point >= 0 ? int(e.doc.property(point, editor::Property::Radius)) : 0,
            target,
            mode,
            speed,
            hold};
        adjust(e, field, std::stoi(input) - current[field]);
      }
      if (k == SDLK_F)
        run(e, Focus);
      if (k == SDLK_INSERT)
        run(e, Add);
    }
    if (ev.type == SDL_EVENT_TEXT_INPUT && field != 3 && ev.text.text)
      for (const char *p = ev.text.text; *p && input.size() < 5; ++p)
        if (*p >= '0' && *p <= '9')
          input += *p;
    if (ev.type == SDL_EVENT_MOUSE_WHEEL) {
      if (ev.wheel.mouse_x < panel)
        scroll = std::clamp(scroll - int(ev.wheel.y * 3), 0,
                            std::max(0, int(points.size()) - rows));
      else
        map.distance = std::clamp(map.distance * std::pow(.8, ev.wheel.y), 3., 9000.);
    }
    if (ev.type == SDL_EVENT_MOUSE_BUTTON_UP || ev.type == SDL_EVENT_WINDOW_FOCUS_LOST)
      panning = false;
    if (ev.type == SDL_EVENT_MOUSE_MOTION && panning) {
      auto a = map.point(0, 0), b = map.point(int(ev.motion.xrel), int(ev.motion.yrel));
      map.x += a.first - b.first;
      map.y += a.second - b.second;
    }
    if (ev.type != SDL_EVENT_MOUSE_BUTTON_DOWN)
      return;
    SDL_Point pt{int(ev.button.x), int(ev.button.y)};
    if (ev.button.button == SDL_BUTTON_LEFT)
      for (auto &hit : e.hits)
        if (SDL_PointInRect(&pt, &hit.box)) {
          hit.click();
          return;
        }
    if (pt.x < panel || pt.y < 34 || pt.y >= e.height - 31)
      return;
    if (ev.button.button == SDL_BUTTON_MIDDLE)
      panning = true;
    if (ev.button.button != SDL_BUTTON_LEFT)
      return;
    input.clear();
    status.clear();
    if (adding || moving) {
      auto [x, y] = map.point(pt.x, pt.y);
      x = e.snapped(x);
      y = e.snapped(y);
      if (adding) {
        editor::Marker m;
        m.kind = editor::Marker::Waypoint;
        m.route = route;
        m.loop = points.empty() ? false : e.doc.routeLoops(route);
        auto i = e.insertMarker(m, x, y, map.ground(x, y));
        refresh(e, int(i));
        if (points.size() >= 32)
          adding = false;
      } else if (point >= 0) {
        auto &o = e.doc.objects().at(point);
        e.doc.edit(point, x, y, o.z + map.ground(x, y) - map.ground(o.x, o.y),
                   o.heading);
        moving = false;
      }
      e.title();
      return;
    }
    int hit = map.pick(pt.x, pt.y);
    if (hit >= 0 && size_t(hit) < e.doc.objects().size()) {
      auto &o = e.doc.objects()[hit];
      if (o.type == 6005 && o.route > 0 && o.route <= 124) {
        route = o.route;
        refresh(e, hit);
      } else if (o.partition != 2) {
        target = group ? o.group : o.id;
        status = "Selected " + o.model + "   SSN " + to_string(o.id);
      }
    }
  } catch (const std::exception &ex) {
    status = ex.what();
  }
}
