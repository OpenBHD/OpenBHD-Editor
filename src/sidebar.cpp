#include "atomic.hpp"
#include "catalogue.hpp"
#include "icons.hpp"
#include "interface.hpp"
#include <cstdio>

void Editor::readLayout() {
  if (prefs.empty())
    return;
  int w, g, n;
  bool order, s;
  std::ifstream f(prefs.parent_path() / "layout.txt");
  if (f >> w >> order >> g >> n >> s && w >= 252 && w <= 500 && g >= 0 && g < 9 &&
      n >= 0 && n < 9) {
    preferredSide = w;
    swapSections = order;
    gridIndex = g;
    snapIndex = n;
    snap = s;
  }
}
void Editor::writeLayout() { layoutPending = true; }
void Editor::flushLayout() {
  if (!layoutPending)
    return;
  layoutPending = false;
  if (prefs.empty())
    return;
  try {
    writeAtomic(prefs.parent_path() / "layout.txt",
                to_string(preferredSide) + " " + to_string(swapSections) + " " +
                    to_string(gridIndex) + " " + to_string(snapIndex) + " " +
                    to_string(snap) + "\n");
  } catch (const std::exception &) {
    notice = "Layout changed for this session only";
  }
}

void Editor::frame(int x, int y, int w, int h, bool inset) {
  auto edge = [&](uint32_t a, uint32_t b) {
    rect(x, y, w - 1, 1, a);
    rect(x, y, 1, h - 1, a);
    rect(x, y + h - 1, w, 1, b);
    rect(x + w - 1, y, 1, h, b);
    ++x;
    ++y;
    w -= 2;
    h -= 2;
  };
  if (!classic()) {
    edge(p.line, p.line);
    return;
  }
  bool light = theme == 4;
  uint32_t hi = light ? 0xffffff : 0x60676f, lo = light ? 0x888888 : 0x25282c,
           border = light ? 0x181818 : 0x101214, rule = light ? 0xdddddd : 0x484e56;
  if (inset) {
    edge(lo, hi);
    edge(border, rule);
  } else {
    edge(hi, border);
    edge(rule, lo);
  }
}

using P = editor::Property;
static P propertyAt(int field, bool start) {
  const std::array<P, 12> properties = {start ? P::Stance : P::Team,
                                        P::Group,
                                        P::Route,
                                        P::Waypoint,
                                        P::Radius,
                                        P::Alert,
                                        P::Fov,
                                        P::AttackDistance,
                                        P::Advancement,
                                        P::Attributes,
                                        P::RemoveIfMore,
                                        P::RemoveIfLess};
  return properties.at(field - 4);
}
void Editor::editProperty(double v) {
  doc.editProperty(sel, propertyAt(field, object().type == 6001), v);
}
void Editor::changePage(int page) {
  propertyPage = page;
  field = -1;
  entry.clear();
}
void Editor::sidebar(int bottom) {
  const int right = side - 14, half = (right - 10) / 2;
  rect(side - 5, bar, 1, bottom - bar, p.line);
  for (int y = bottom / 2 - 15; y < bottom / 2 + 16; y += 5)
    rect(side - 4, y, 3, 2, p.muted);
  auto groupBox = [&](int y, string title) {
    int gap = c->width(title, true) + 10;
    rect(8, y, 9, 1, p.line);
    rect(17 + gap, y, right - 15 - gap, 1, p.line);
    rect(8, y, 1, 73, p.line);
    rect(right + 2, y, 1, 73, p.line);
    rect(8, y + 73, right - 5, 1, p.line);
    label(22, y - 8, title, p.text, true);
  };
  auto toggle = [&](int x, int y, string name, string cmd, bool on) {
    rect(x, y + 4, 15, 15, p.field);
    frame(x, y + 4, 15, 15, true);
    if (on)
      drawIcon(*c, "Checked", x, y + 3, p.accent);
    label(x + 21, y + 3, name, p.text, false, half - 24);
    SDL_Rect box{x, y, half - 5, 23};
    learn.target(cmd, box);
    hits.push_back({box, [this, cmd] { action(cmd); }});
  };
  int a = bar + 15, b = a + 89;
  if (swapSections)
    std::swap(a, b);
  groupBox(a, "Grid");
  groupBox(b, "Show");
  toggle(17, a + 12, "View", "Grid", view.grid);
  toggle(17, a + 40, "Snap", "Snap", snap);
  for (int i = 0; i < 2; ++i) {
    int y = a + 11 + 28 * i;
    string value = i ? (snapIndex == 0   ? "0.25"
                        : snapIndex == 1 ? "0.5"
                                         : to_string(int(snaps[snapIndex])))
                     : to_string(grids[gridIndex]);
    label(right - 111, y + 4, value + " m", p.text);
    for (int j = 0; j < 2; ++j) {
      int x = right - 54 + j * 25;
      string cmd = j ? "Increase" : "Decrease";
      bool enabled = (i ? snapIndex : gridIndex) != (j ? 8 : 0);
      button(x, y, 24, 24, "", cmd, false, enabled);
      if (enabled)
        hits.back().click = [this, i, j] {
          (i ? snapIndex : gridIndex) += j ? 1 : -1;
          if (i)
            snap = true;
          else
            view.grid = true;
          writeLayout();
        };
    }
  }
  toggle(17, b + 12, "Vehicles", "Vehicles", view.show[0]);
  toggle(17 + half, b + 12, "Buildings", "Buildings", view.show[1]);
  toggle(17, b + 40, "Starts", "Mission markers", view.show[2]);
  toggle(17 + half, b + 40, "People", "People", view.show[3]);
  int y = bar + 181, third = (right - 14) / 3;
  button(10, y, third, 26, "Info", "Info", !list);
  button(12 + third, y, third, 26, "Objects", "Objects", list && !library);
  button(14 + 2 * third, y, third, 26, "Library", "Library", list && library);
  y += 34;
  if (list) {
    objectList(y, bottom);
    return;
  }
  if (selected()) {
    const auto &o = object();
    label(12, y, editor::modelName(o), p.text, true, right - 14);
    label(12, y + 19, "SSN " + to_string(o.id) + "     Type " + to_string(o.type),
          p.muted);
    y += 43;
    button(10, y, half - 1, 25, "Object", "Object fields", propertyPage == 0);
    button(11 + half, y, half - 1, 25, "Behavior", "Behavior fields",
           propertyPage == 1);
    y += 29;
    const char *names[] = {"East X",
                           "North Y",
                           "Height Z",
                           "Heading",
                           o.type == 6001 ? "Stance" : "Team",
                           "Group",
                           "Route",
                           "Waypoint",
                           "Radius",
                           "Alert",
                           "Field of view",
                           "Attack range",
                           "Advance",
                           "Flags",
                           "Max players",
                           "Min players"};
    int h = std::clamp((bottom - y - 93) / 8, 20, 29);
    for (int i = propertyPage * 8; i < propertyPage * 8 + 8; ++i, y += h) {
      char value[50];
      if (i < 3)
        std::snprintf(value, sizeof value, "%.2f", i == 0 ? o.x : i == 1 ? o.y : o.z);
      string text = i < 3 ? value
                    : i == 3
                        ? to_string(o.heading)
                        : to_string(doc.property(sel, propertyAt(i, o.type == 6001)));
      label(13, y + (h - 16) / 2, names[i], p.muted);
      int x = half + 1, w = right - x;
      rect(x, y, w, h - 1, field == i ? p.active : p.field);
      frame(x, y, w, h - 1, true);
      label(x + 6, y + (h - 16) / 2, field == i ? entry + "_" : text,
            field == i ? p.accent : p.text, false, w - 10);
      hits.push_back({{x, y, w, h - 1}, [this, i] {
                        field = i;
                        entry.clear();
                      }});
    }
  }
  int i = 0;
  for (string s : {"Focus", "Ground", "Copy", "Paste", "Duplicate", "Delete"}) {
    button(10 + i % 2 * (half + 1), bottom - 87 + i / 2 * 29, half - 1, 26, s, s, false,
           s == "Paste" ? doc.canPaste() : selected() && (s != "Ground" || hasScene));
    ++i;
  }
}

void Editor::loadSettings(bool welcome) {
  if (char *dir = SDL_GetPrefPath("OpenBHD", "Editor")) {
    prefs = fs::u8path(dir) / "appearance.txt";
    SDL_free(dir);
    int n;
    if (std::ifstream(prefs) >> n && n >= 0 && n <= 6)
      theme = n;
  }
  readLayout();
  if (!prefs.empty()) {
    std::ifstream input(prefs.parent_path() / "campaign-root.txt", std::ios::binary);
    std::string dir;
    if (input && std::getline(input, dir) && dir.size() < 32768) {
      auto path = fs::u8path(dir);
      std::error_code ec;
      if (path.is_absolute() && fs::is_directory(path, ec))
        game = rememberedGame = path;
    }
  }
  bindings.load(prefs);
  learn.start(prefs, welcome);
  savedPalette = appearance.load(theme, prefs);
}
