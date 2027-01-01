#include "icons.hpp"
#include "interface.hpp"
#include <array>
#include <cstdio>
static string number(double v) {
  char buf[40];
  std::snprintf(buf, sizeof buf, "%.2f", v);
  return buf;
}
void Editor::button(int x, int y, int w, int h, string s, string cmd,
                    bool active, bool enabled, bool flat) {
  if (!flat || active) {
    rect(x, y, w, h, active ? p.accent : p.line);
    rect(x + 1, y + 1, w - 2, h - 2, active ? p.active : p.panel);
    if ((theme == 4 || theme == 5) && !active) {
      rect(x, y, w - 1, 1, theme == 4 ? 0xffffff : 0x65696d);
      rect(x, y, 1, h - 1, theme == 4 ? 0xffffff : 0x65696d);
    }
  }
  bool icon = hasIcon(cmd) && (!flat || cmd == s);
  auto color = !enabled ? p.muted : active ? p.accent : p.text;
  int tw = c->width(s), pad = icon ? 21 : 0;
  int start = flat ? 9 : std::max(4, (w - tw - pad) / 2);
  if (icon)
    drawIcon(*c, cmd, x + start, y + (h - 16) / 2, color);
  if (w > pad + 10)
    label(x + start + pad, y + (h - 16) / 2, s, color, false,
          w - start - pad - 4);
  if (enabled)
    hits.push_back({{x, y, w, h}, [this, cmd] { action(cmd); }});
}
void Editor::draw(Canvas &canvas) {
  c = &canvas;
  width = c->w;
  height = c->h;
  p = appearance.visible() ? appearance.preview() : savedPalette;
  hits.clear();
  if (audio) {
    audio->draw(canvas, p);
    return;
  }
  if (texture) {
    texture->draw(canvas, p);
    return;
  }
  if (modeling) {
    model.draw(canvas, p);
    return;
  }
  if (profile.running()) {
    profile.draw(canvas, p);
    return;
  }
  if (eventPanel) {
    events.draw(canvas, p);
    return;
  }
  if (scripting) {
    script.draw(canvas);
    return;
  }
  if (choosing) {
    campaigns();
    return;
  }
  const int bottom = height - 27;
  rect(0, 0, width, height, p.base);
  rect(0, 30, width, 40, p.panel);
  rect(0, bar, side - 4, bottom - bar, p.panel);
  const string heads[] = {"File",       "Edit", "View",    "Camera",
                          "Appearance", "Help", "Terrain", "Tools"};
  int x = 4, left = 0;
  for (int i = 0; i < 8; i++) {
    int w = c->width(heads[i]) + 24;
    if (menu == i)
      left = x;
    button(x, 1, w, 28, heads[i], "menu" + to_string(i), menu == i, true, true);
    x += w;
  }
  if (width > 1100)
    button(x + 12, 3, 174, 24, "Find command   Ctrl+K", "Find command");
  label(width - 340, 7, source + (dirty() ? " *" : ""), p.accent, true, 350);
  x = 7;
  for (string s : {"Open", "Save", "Undo", "Redo", "Select", "Move", "Rotate",
                   "Height", "Top View", "3D View", "Wireframe", "Focus",
                   "Events", "Script", "Playtest"}) {
    int w = c->width(s) + 17 + (hasIcon(s) ? 21 : 0);
    if (width < 1360 && hasIcon(s) && (width < 1150 || x < 190 || s == "Focus"))
      w = 29;
    bool active =
        s == std::vector<string>{"Select", "Move", "Rotate", "Height"}[mode] ||
        (s == "Top View" && view.top) || (s == "3D View" && !view.top) ||
        (s == "Wireframe" && view.wire);
    bool enabled = s == "Open" || (loaded() && (s != "Undo" || doc.canUndo()) &&
                                   (s != "Redo" || doc.canRedo()));
    button(x, 36, w, 27, s, s, active, enabled);
    x += w + 3;
    if (s == "Save" || s == "Redo" || s == "Height")
      x += 8;
  }
  if (loaded() && width > side + 4 && bottom > bar)
    view.draw(canvas, side, bar, width - side - 3, bottom - bar, doc, sel);
  else {
    int cx = (width + side) / 2;
    label(cx - 85, height / 2 - 60, "OpenBHD Mission Editor", p.text, true);
    button(cx - 90, height / 2 - 20, 180, 34, "Open mission...", "Open", true);
    button(cx - 90, height / 2 + 22, 180, 34, "Open campaign...", "Campaign");
    label(cx - 115, height / 2 + 70, "Drop a BMS file here or press Ctrl+O",
          p.muted);
  }
  if (boxing) {
    int x0 = std::min(mx, downX), y0 = std::min(my, downY),
        w = std::abs(mx - downX), h = std::abs(my - downY);
    rect(x0, y0, w, 1, p.accent);
    rect(x0, y0 + h, w, 1, p.accent);
    rect(x0, y0, 1, h, p.accent);
    rect(x0 + w, y0, 1, h, p.accent);
  }
  label(12, 85, "Grid and display", p.text, true);
  button(10, 111, 106, 26, "Grid", "Grid", view.grid);
  button(122, 111, 108, 26, "Snap 1 m", "Snap", snap);
  button(10, 142, 106, 26, "Markers", "Markers", view.markers);
  button(122, 142, 108, 26, "Ground", "Ground", false, selected() && hasScene);
  label(12, 179, "Show", p.text, true);
  for (int i = 0; i < 4; ++i) {
    string s = std::array<string, 4>{"Vehicles", "Buildings", "Mission markers",
                                     "People"}[i];
    button(10 + i % 2 * 112, 201 + i / 2 * 29, 108, 26, i == 2 ? "Starts" : s,
           s, view.show[i]);
  }
  button(10, 268, 70, 29, "Info", "Info", !list);
  button(83, 268, 74, 29, "Objects", "Objects", list && !library);
  button(160, 268, 70, 29, "Library", "Library", list && library);
  int y = 308;
  if (list) {
    objectList(y, bottom);
  } else if (selected()) {
    auto &o = object();
    label(13, y,
          o.type == 6001    ? "Player start"
          : o.type == 6005  ? "Waypoint"
          : o.model.empty() ? "Object " + to_string(o.type)
                            : o.model,
          p.text, true, 216);
    label(13, y + 22,
          "SSN " + to_string(o.id) + "     Type " + to_string(o.type), p.muted);
    y += 56;
    label(12, y, "Transform", p.text, true);
    y += 24;
    string keys[] = {"East X", "North Y", "Height Z", "Heading",
                     "Team",   "Group",   "Route",    "Waypoint"};
    string values[] = {number(o.x),        number(o.y),
                       number(o.z),        to_string(o.heading),
                       to_string(o.team),  to_string(o.group),
                       to_string(o.route), to_string(o.waypoint)};
    for (int i = 0; i < 8 && y + 25 < bottom - 108; ++i, y += 26) {
      label(13, y + 4, keys[i], p.muted);
      rect(110, y, 120, 25, field == i ? p.active : p.field);
      label(118, y + 4, field == i ? entry + "_" : values[i],
            field == i ? p.accent : p.text, false, 107);
      if (i < 4)
        hits.push_back({{110, y, 120, 25}, [this, i] {
                          field = i;
                          entry.clear();
                        }});
    }
  }
  if (!list) {
    if (group.size() > 1)
      label(12, bottom - 121, to_string(group.size()) + " selected", p.accent,
            true);
    int i = 0;
    for (string s :
         {"Focus", "Objects", "Copy", "Paste", "Duplicate", "Delete"}) {
      button(10 + i % 2 * 112, bottom - 99 + i / 2 * 32, 108, 28, s, s, false,
             s == "Paste" ? doc.canPaste() : selected());
      ++i;
    }
  }
  label(10, bottom + 6,
        to_string(doc.objects().size()) + " objects     " +
            to_string(loaded() ? doc.events() : 0) + " events",
        p.muted);
  label(side + 8, bottom + 6,
        notice.empty() ? "Right drag to orbit     Middle drag to pan     Wheel "
                         "to zoom     F to focus"
                       : notice,
        p.muted, false, width - side - 16);
  if (appearance.visible()) {
    appearance.draw(canvas, savedPalette);
    return;
  }
  if (findPanel) {
    drawFind();
    return;
  }
  if (menu >= 0)
    menus(left);
}

void Editor::campaigns() {
  rect(0, 0, width, height, p.base);
  const int x = width / 2 - 410, y = height / 2 - 300;
  label(x, y, "Black Hawk Down", p.accent, true);
  label(x + 425, y, "Team Sabre", p.accent, true);
  static const char *items[] = {
      "BH00    Weapons Range South",
      "BH01    Marka Breakdown",
      "BH02    Bandit's Crossing",
      "BH03    River Raid",
      "BH04    Gasoline Alley",
      "BH06    Besieged",
      "BH08    Radio Aidid",
      "BH10    Russian Underground",
      "BH11    Shattered Palace",
      "BH13    Diplomatic Immunity",
      "BH14    Shore Patrol",
      "BH15    Irene",
      "BH16    Lost Convoy",
      "BH17    Valiant Soldiers",
      "BH18    Last Stand",
      "BH19    Mogadishu Mile",
      "BH20    Aidid Takedown",
      "TS01    Drug Smuggling Harbor",
      "TS02    Jungle Airfield Takedown",
      "TS03    Jungle Raid",
      "TS04    Attempted Arrest",
      "TS05    Island Villa Assault",
      "TS06    Kharq Island Infiltration",
      "TS07    Kharq Island Oil Terminal",
      "TS08    Doroud Oil Drilling Platform",
      "TS09    Coastal Pipeline Pump Station",
      "TS10    Gachsaran Oil Field",
      "TS11    Rebel Mountain Stronghold",
  };
  int i = 0;
  for (string item : items) {
    button(x + (i >= 17 ? 425 : 0), y + 30 + 31 * (i >= 17 ? i - 17 : i), 395,
           29, item, "load:" + item.substr(0, 4));
    ++i;
  }
  button(x + 425, y + 526, 395, 30, "Cancel", "Cancel");
  hits.back().click = [this] { choosing = false; };
}
