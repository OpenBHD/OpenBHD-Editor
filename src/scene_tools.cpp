#include "scene_tools.hpp"
#include "catalogue.hpp"
#include "icons.hpp"
#include "interface.hpp"
#include <charconv>
#include <set>

namespace {
enum Button {
  Close = 20,
  MoveSelection,
  Clone,
  Store,
  Place,
  Remove,
  Draw,
  Back,
  Build,
  Previous,
  Next,
  Reset,
  Tab = 40,
  Entry = 50,
  Saved = 70,
  Piece = 110
};
string folded(string s) {
  for (char &c : s)
    if (c >= 'A' && c <= 'Z')
      c += 32;
  return s;
}
} // namespace
void SceneTools::open(Editor &app) {
  active = true;
  app.placing = app.field = -1;
  app.brushMode = 0;
  app.searching = false;
  if (app.selected() && app.object().partition == 1) {
    const auto &all = app.librarySource().objects();
    auto it = std::find_if(all.begin(), all.end(), [&](auto &o) {
      return o.type == app.object().type && o.partition == 1;
    });
    if (it != all.end())
      model = it->type;
  }
}
void SceneTools::close() {
  active = moving = false;
  tool = Selection;
  field = -1;
  points.clear();
}
double SceneTools::number(int i) const {
  auto &s = values[i];
  double value = 0;
  auto end = s.data() + s.size();
  auto result = std::from_chars(s.data(), end, value);
  if (result.ec != std::errc{} || result.ptr != end || !std::isfinite(value))
    throw std::runtime_error("Enter a number in each field");
  return value;
}
editor::Path SceneTools::samples(Editor &app) const {
  auto placements =
      editor::Compounds::sample(points, number(Spacing), number(Angle));
  for (auto &p : placements)
    p.z = app.view.ground(p.x, p.y);
  return placements;
}
void SceneTools::execute(int action, Editor &app) {
  field = -1;
  app.notice.clear();
  if (action >= Piece) {
    model = action - Piece;
    return;
  }
  if (action >= Saved) {
    compound = app.compounds.names().at(action - Saved);
    tool = Selection;
    return;
  }
  if (action >= Entry) {
    field = action - Entry;
    oldValue = values[field];
    replacing = true;
    return;
  }
  if (action >= Tab) {
    page = action - Tab;
    tool = Selection;
    listStart = 0;
    return;
  }
  auto selected = app.group;
  if (selected.empty() && app.selected())
    selected.push_back(size_t(app.sel));
  switch (action) {
  case Close:
    close();
    return;
  case MoveSelection:
  case Clone: {
    editor::Placement p{number(East), number(North), number(Lift)};
    if (action == Clone && !p.x && !p.y && !p.z && !number(Turn) &&
        number(Scale) == 1)
      p.x = 2;
    app.group = editor::Compounds::transform(app.doc, selected, p, number(Turn),
                                             number(Scale), action == Clone);
    app.sel = int(app.group.front());
    break;
  }
  case Reset:
    for (int i = East; i <= Scale; ++i)
      values[i] = i == Scale ? "1" : "0";
    break;
  case Store: {
    app.compounds.store(values[Name], app.doc, selected);
    compound = values[Name];
    values[Name].clear();
    auto names = app.compounds.names();
    listStart =
        int(std::find(names.begin(), names.end(), compound) - names.begin());
    tool = Selection;
    app.notice =
        "Stored " + compound + ". Save the mission to keep this compound.";
    break;
  }
  case Place:
    tool = tool == Stamp ? Selection : Stamp;
    break;
  case Remove:
    app.compounds.remove(compound);
    compound.clear();
    tool = Selection;
    break;
  case Draw:
    tool = tool == Line ? Selection : Line;
    break;
  case Back:
    if (!points.empty())
      points.pop_back();
    break;
  case Build: {
    auto &all = app.librarySource().objects();
    auto found = std::find_if(all.begin(), all.end(), [&](auto &o) {
      return o.partition == 1 && o.type == model;
    });
    if (found == all.end())
      throw std::runtime_error("Select a static model again");
    app.group = editor::Compounds::placeLine(
        app.doc, found - all.begin(), samples(app), &app.librarySource());
    app.sel = int(app.group.front());
    app.notice = "Placed " + to_string(app.group.size()) + " pieces";
    points.clear();
    tool = Selection;
    break;
  }
  case Previous:
    listStart = std::max(0, listStart - 5);
    break;
  case Next:
    listStart += 5;
    break;
  }
  app.title();
}
void SceneTools::place(Editor &app, int x, int y) {
  auto point = app.view.point(x, y);
  double a = app.snapped(point.first), b = app.snapped(point.second);
  editor::Placement anchor{a, b, app.view.ground(a, b)};
  if (tool == Stamp) {
    anchor.z += number(Lift);
    app.group = app.compounds.stamp(app.doc, compound, anchor, number(Turn),
                                    number(Scale));
    app.sel = int(app.group.front());
    app.title();
    tool = Selection;
  } else {
    if (points.size() >= 128)
      throw std::runtime_error("A line supports up to 128 control points");
    if (!points.empty() &&
        std::hypot(points.back().x - a, points.back().y - b) < .001)
      throw std::runtime_error("Choose a different point for this bend");
    points.push_back(anchor);
  }
}
void SceneTools::draw(Editor &app) {
  if (!active)
    return;
  int edge = app.panelRight && app.docked() ? app.viewportRight() : app.width;
  left = left < 0 ? edge - width - 16 : std::clamp(left, 0, std::max(0, edge - width));
  top = std::clamp(top, app.bar, app.height - height - 27);
  hits.clear();
  auto &p = app.p;
  string note;
  bool valid = false;
  if (page == 2) {
    auto dot = [&](const editor::Placement &point, int r, uint32_t color) {
      int px = 0, py = 0;
      if (!app.view.project(point.x, point.y, point.z, px, py))
        return;
      app.rect(px - r - 1, py - r - 1, r * 2 + 3, r * 2 + 3, 0x121212);
      app.rect(px - r, py - r, r * 2 + 1, r * 2 + 1, color);
    };
    if (points.size() > 1) {
      try {
        auto line = samples(app);
        for (auto &pt : line)
          dot(pt, 2, 0x55bcff);
        note = to_string(line.size()) + " pieces along " +
               to_string(points.size()) + " points";
        valid = true;
      } catch (const std::exception &e) {
        note = e.what();
      }
    } else
      note = tool == Line ? "Click the ground to mark successive bends."
                          : "Select a static model and choose Draw.";
    for (auto &pt : points)
      dot(pt, 4, 0xffce46);
  }
  auto text = [&](int x, int y, string s, int w = 310, bool bold = false) {
    app.label(left + x, top + y, s, p.text, bold, w);
  };
  auto button = [&](int x, int y, int w, string s, int id, bool on = false,
                    bool enabled = true, string icon = "") {
    int xx = left + x, yy = top + y;
    app.rect(xx, yy, w, 25, on ? p.active : p.panel);
    app.frame(xx, yy, w, 25, on);
    auto color = !enabled ? p.muted : on ? p.accent : p.text;
    bool pict = hasIcon(icon);
    int pad = pict && s.size() ? 21 : 0;
    int start = xx + std::max(4, (w - app.c->width(s) - pad) / 2);
    if (pict)
      drawIcon(*app.c, icon, s.empty() ? xx + (w - 16) / 2 : start, yy + 4,
               color);
    if (!s.empty())
      app.label(start + pad, yy + 4, s, color, false, w - pad - 8);
    if (enabled)
      hits.push_back({{xx, yy, w, 25}, id});
  };
  auto input = [&](int x, int y, int w, int i) {
    int xx = x + left, yy = y + top;
    app.rect(xx, yy, w, 25, field == i ? p.active : p.field);
    app.frame(xx, yy, w, 25, true);
    auto value = values[i] + (field == i ? "_" : "");
    while (!value.empty() && app.c->width(value) > w - 12)
      value.erase(value.begin());
    app.label(xx + 6, yy + 4, value, field == i ? p.accent : p.text);
    hits.push_back({{xx, yy, w, 25}, Entry + i});
  };
  app.rect(left, top, width, height, p.panel);
  app.frame(left, top, width, height, false);
  app.rect(left + 3, top + 3, width - 6, 28, p.active);
  text(10, 9, "Scene tools", 235, true);
  button(width - 30, 4, 25, "", Close, false, true, "Close");
  button(10, 41, 97, "Transform", Tab, page == 0);
  button(109, 41, 109, "Compounds", Tab + 1, page == 1);
  button(220, 41, 108, "Roads & fences", Tab + 2, page == 2);
  if (page == 0) {
    int n = app.group.empty() ? int(app.selected()) : int(app.group.size());
    text(14, 83, to_string(n) + " selected", 300, true);
    text(14, 110, "Ctrl+click to toggle. Shift+drag to select.");
    const char *labels[] = {"East (m)", "North (m)", "Lift (m)",
                            "Turn (degrees)", "Scale spacing"};
    for (int i = East; i <= Scale; ++i) {
      text(14, 147 + i * 32, labels[i], 152);
      input(173, 143 + i * 32, 150, i);
    }
    button(14, 318, 92, "Apply", MoveSelection, false, n, "Move");
    button(110, 318, 121, "Duplicate", Clone, false, n, "Duplicate");
    button(235, 318, 88, "Reset", Reset);
    text(14, 365, "Turn rotates around the group center.");
    return;
  }
  if (page == 1) {
    text(14, 81, "Name", 67);
    input(84, 77, 158, Name);
    button(246, 77, 78, "Store", Store, false,
           !values[Name].empty() && app.selected());
  } else {
    text(14, 81, "Filter", 67);
    input(84, 77, 240, Filter);
  }
  std::vector<std::pair<int, string>> rows;
  if (page == 1) {
    for (auto &name : app.compounds.names())
      rows.push_back({Saved + int(rows.size()), name});
  } else {
    std::set<int> types;
    auto &library = app.librarySource().objects();
    auto term = folded(values[Filter]);
    for (int i = 0; i < int(library.size()); ++i) {
      auto &o = library[i];
      if (o.partition != 1)
        continue;
      auto name = editor::modelName(o);
      if (name.rfind("Type ", 0) != 0)
        name = to_string(o.type) + "    " + name;
      if (folded(name + " " + o.model).find(term) != string::npos &&
          types.insert(o.type).second)
        rows.push_back({Piece + o.type, name});
    }
  }
  listStart = std::clamp(listStart, 0, std::max(0, int(rows.size()) - 5));
  app.rect(left + 13, top + 110, 278, 126, p.field);
  app.frame(left + 13, top + 110, 278, 126, true);
  if (rows.empty())
    text(23, 122, page == 1 ? "No stored compounds" : "No matching models",
         260);
  for (int i = listStart; i < std::min(listStart + 5, int(rows.size())); ++i) {
    auto &row = rows[i];
    int y = top + 113 + 24 * (i - listStart);
    bool chosen =
        page == 1 ? compound == row.second : row.first == Piece + model;
    if (chosen)
      app.rect(left + 16, y, 272, 23, p.active);
    app.label(left + 23, y + 3, row.second, chosen ? p.accent : p.text, false,
              258);
    hits.push_back({{left + 16, y, 272, 23}, row.first});
  }
  button(296, 110, 28, "-", Previous, false, listStart > 0);
  button(296, 211, 28, "+", Next, false, listStart + 5 < int(rows.size()));
  if (page == 1) {
    text(14, 248, "Lift (m)");
    input(94, 244, 72, Lift);
    text(174, 248, "Scale");
    input(236, 244, 88, Scale);
    text(14, 279, "Turn");
    input(94, 275, 72, Turn);
    button(14, 315, 149, "Place", Place, tool == Stamp, !compound.empty(),
           "Paste");
    button(168, 315, 156, "Remove", Remove, false, !compound.empty(), "Delete");
    note = tool == Stamp ? "Click the ground to place the compound."
                         : "Save the mission to keep the library.";
  } else {
    text(14, 249, "Spacing");
    input(91, 245, 68, Spacing);
    text(168, 249, "Angle");
    input(235, 245, 89, Angle);
    auto &all = app.librarySource().objects();
    auto found = std::find_if(all.begin(), all.end(), [&](auto &o) {
      return o.partition == 1 && o.type == model;
    });
    bool chosen = found != all.end();
    text(14, 280,
         chosen ? "Piece " + to_string(found->type) + "    " +
                      editor::modelName(*found)
                : "No piece selected");
    button(14, 315, 89, "Draw", Draw, tool == Line, chosen);
    button(108, 315, 88, "Back", Back, false, !points.empty(), "Undo");
    button(201, 315, 123, "Place line", Build, false, chosen && valid);
  }
  text(14, 357, note);
  text(14, 379, "Esc cancels placement or closes this panel.");
}
bool SceneTools::handle(const SDL_Event &e, Editor &app) {
  if (!active)
    return false;
  if (moving && e.type == SDL_EVENT_MOUSE_MOTION) {
    left = std::max(0, int(e.motion.x) - dx);
    top = int(e.motion.y) - dy;
    return true;
  }
  if (moving && e.type == SDL_EVENT_MOUSE_BUTTON_UP) {
    moving = false;
    return true;
  }
  if (e.type == SDL_EVENT_WINDOW_FOCUS_LOST)
    moving = false;
  if (e.type == SDL_EVENT_TEXT_INPUT && field >= 0) {
    auto &value = values[field];
    for (char c : string(e.text.text)) {
      bool digit = c >= '0' && c <= '9';
      bool name = digit || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                  c == '_' || c == '-';
      if (!(field >= Name ? name || (field == Filter && c == ' ')
                          : digit || c == '-' || c == '.'))
        continue;
      if (replacing)
        value.clear();
      replacing = false;
      if (value.size() < (field >= Name ? 48u : 12u))
        value += c;
    }
    if (field == Filter)
      listStart = 0;
    return true;
  }
  if (e.type == SDL_EVENT_KEY_DOWN) {
    auto key = e.key.key;
    if (field >= 0) {
      auto &s = values[field];
      if (key == SDLK_BACKSPACE) {
        if (replacing)
          s.clear();
        else if (!s.empty())
          s.pop_back();
        replacing = false;
      }
      if (key == SDLK_ESCAPE) {
        s = oldValue;
        field = -1;
      }
      if (key == SDLK_RETURN || key == SDLK_KP_ENTER)
        field = -1;
      return true;
    }
    if (key == SDLK_ESCAPE) {
      if (tool != Selection || !points.empty()) {
        tool = Selection;
        points.clear();
      } else
        close();
      return true;
    }
    if (tool == Line && key == SDLK_BACKSPACE) {
      execute(Back, app);
      return true;
    }
    return false;
  }
  if (e.type == SDL_EVENT_MOUSE_WHEEL) {
    int x = int(e.wheel.mouse_x) - left, y = int(e.wheel.mouse_y) - top;
    if (x < 0 || x >= width || y < 0 || y >= height)
      return false;
    if (page != 0)
      listStart = std::max(0, listStart - int(e.wheel.y));
    return true;
  }
  if (e.type != SDL_EVENT_MOUSE_BUTTON_DOWN)
    return false;
  SDL_Point pt{int(e.button.x), int(e.button.y)};
  SDL_Rect bounds{left, top, width, height};
  field = -1;
  if (SDL_PointInRect(&pt, &bounds)) {
    if (e.button.button != SDL_BUTTON_LEFT)
      return true;
    app.applyField();
    app.searching = false;
    for (auto hit : hits)
      if (SDL_PointInRect(&pt, &hit.box)) {
        execute(hit.action, app);
        return true;
      }
    if (pt.y < top + 32) {
      dx = pt.x - left;
      dy = pt.y - top;
      moving = true;
    }
    return true;
  }
  if (e.button.button == SDL_BUTTON_LEFT && app.inViewport(pt.x,pt.y) && tool != Selection &&
      !app.view.inMap(pt.x, pt.y)) {
    place(app, pt.x, pt.y);
    return true;
  }
  if (e.button.button == SDL_BUTTON_LEFT && !app.inViewport(pt.x,pt.y))
    tool = Selection;
  return false;
}
bool SceneTools::event(const SDL_Event &e, Editor &app) {
  try {
    return handle(e, app);
  } catch (const std::exception &error) {
    app.notice = error.what();
    return true;
  }
}
