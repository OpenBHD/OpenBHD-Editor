#include "icons.hpp"
#include "interface.hpp"
#include "renderer.hpp"
#include <array>
#include <cstdio>
void Editor::button(int x, int y, int w, int h, string s, string cmd, bool active,
                    bool enabled, bool flat) {
  SDL_Rect box{x, y, w, h};
  learn.target(cmd, box);
  if (!flat || active) {
    rect(x, y, w, h,
         active ? (classic() ? (theme == 4 ? 0xe1e1e1 : 0x535d68) : p.active)
                : p.panel);
    frame(x, y, w, h, active);
    if (active && !classic())
      rect(x + 1, y + h - 3, w - 2, 2, p.accent);
  }
  bool icon = hasIcon(cmd) && (!flat || cmd == s);
  auto color = !enabled ? p.muted : active ? p.accent : p.text;
  int tw = c->width(s), pad = icon ? 21 : 0;
  bool compact = icon && (w <= pad + 10 || s.empty());
  if (compact)
    hints.push_back({box, cmd});
  int start = compact ? (w - 16) / 2 : flat ? 9 : std::max(4, (w - tw - pad) / 2);
  if (icon)
    drawIcon(*c, cmd, x + start, y + (h - 16) / 2, color);
  if (!compact && w > pad + 10)
    label(x + start + pad, y + (h - 16) / 2, s, color, false, w - start - pad - 4);
  if (enabled)
    hits.push_back({{x, y, w, h}, [this, cmd] { action(cmd); }});
}
void Editor::draw(Canvas &canvas) {
  c = &canvas;
  width = c->w;
  height = c->h;
  p = appearance.visible() ? appearance.preview() : savedPalette;
  hits.clear();
  hints.clear();
  side = std::clamp(preferredSide, 252, std::max(252, width - 540));
  view.spacing = grids[gridIndex];
  if(navigation.visible())return navigation.draw(canvas,p,view,doc);
  if (cinema.visible())
    return cinema.draw(canvas, p, view, doc);
  if (versions.visible())
    return versions.draw(canvas, p);
  if (debugger.visible())
    return debugger.draw(canvas, p);
  if (areaPanel)
    return areas.draw(canvas, p, classic());
  if (bindings.visible())
    return bindings.draw(canvas, p);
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
  rect(0, 27, width, bar - 28, p.panel);
  rect(0, bar, side - 4, bottom - bar, p.panel);
  const string heads[] = {"File",       "Edit", "View",    "Camera",
                          "Appearance", "Help", "Terrain", "Tools"};
  int x = 4, left = 0;
  for (int i = 0; i < 8; i++) {
    int w = c->width(heads[i]) + 24;
    if (menu == i)
      left = x;
    button(x, 1, w, 25, heads[i], "menu" + to_string(i), menu == i, true, true);
    x += w;
  }
  if (width - x > 320) {
    button(x + 8, 2, 196, 23, "Find command   " + bindings.label("Find command"),
           "Find command");
    x += 212;
  }
  const string heading =
      (liveMcp ? string("MCP active    ") : string()) + source + (dirty() ? " *" : "");
  label(std::max(x + 6, width - 12 - c->width(heading, true)), 5, heading, p.accent,
        true, width - x - 18);
  toolbar();
  if(loaded() && hasScene)weather.sync(view,game,doc);
  if (loaded() && width > side + 4 && bottom > bar)
    view.draw(canvas, side, bar, width - side - 3, bottom - bar, doc, sel);
  else {
    int cx = (width + side) / 2;
    label(cx - 85, height / 2 - 60, "OpenBHD Mission Editor", p.text, true);
    button(cx - 90, height / 2 - 20, 180, 34, "Open mission...", "Open", true);
    button(cx - 90, height / 2 + 22, 180, 34, "Open campaign...", "Campaign");
    label(cx - 115, height / 2 + 70, "Drop a BMS file here or press Ctrl+O", p.muted);
  }
  if (boxing) {
    int x0 = std::min(mx, downX), y0 = std::min(my, downY), w = std::abs(mx - downX),
        h = std::abs(my - downY);
    rect(x0, y0, w, 1, p.accent);
    rect(x0, y0 + h, w, 1, p.accent);
    rect(x0, y0, 1, h, p.accent);
    rect(x0 + w, y0, 1, h, p.accent);
  }
  sidebar(bottom);
  label(10, bottom + 6,
        to_string(doc.objects().size()) + " objects     " +
            to_string(loaded() ? doc.events() : 0) + " events",
        p.muted);
  string status = notice;
  if (!hover.empty())
    status = hover + "    " + bindings.label(hover);
  else if (resizing)
    status = "Inspector width  " + to_string(side) + " px";
  else if (status.empty() && group.size() > 1)
    status = to_string(group.size()) + " objects selected";
  else if (status.empty())
    status = "Right drag to orbit     Middle drag to pan     Wheel to zoom";
  metrics.sample(SDL_GetTicks());
  string renderer = metrics.text() + "     " + preview::status();
  int end = width - 27 - c->width(renderer);
  for(int r=0;r<3;++r)
    for(int k=0;k<=r;++k){
      int x=width-6-5*k,y=height-6-5*(r-k);
      rect(x+1,y+1,2,2,p.field);
      rect(x,y,2,2,p.muted);
    }
  label(end, bottom + 6, renderer, p.muted);
  label(side + 8, bottom + 6, status, p.muted, false, end - side - 20);
  if (appearance.visible()) {
    appearance.draw(canvas, savedPalette);
    return;
  }
  if (findPanel) {
    drawFind();
    return;
  }
  if (markerDialog)
    return drawMarker();
  if (creating)
    return drawNew();
  paint.draw(*c, p, view);
  sceneTools.draw(*this);
  weather.draw(canvas,p);
  learn.draw(*this);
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
    button(x + (i >= 17 ? 425 : 0), y + 30 + 31 * (i >= 17 ? i - 17 : i), 395, 29, item,
           "load:" + item.substr(0, 4));
    ++i;
  }
  button(x + 425, y + 526, 395, 30, "Cancel", "Cancel");
  hits.back().click = [this] { choosing = false; };
}

void Editor::toolbar() {
  static const std::array<string, 17> names = {
      "Open",    "Save",    "Undo",     "Redo",    "Select",    "Move",
      "Rotate",  "Height",  "Top View", "3D View", "Wireframe", "Focus",
      "Markers", "Minimap", "Events",   "Script",  "Playtest"};
  std::array<int, names.size()> widths;
  int total = 48;
  for (size_t i = 0; i < names.size(); ++i) {
    widths[i] = c->width(names[i]) + 36;
    total += widths[i] + 2;
  }
  for (int i : {0, 1, 2, 3, 11, 12, 13, 10, 8, 9, 14, 15, 5, 6, 7, 4, 16}) {
    if (total <= width)
      break;
    total -= widths[i] - 29;
    widths[i] = 29;
  }
  int x = 6;
  for (int i = 0; i < int(names.size()); ++i) {
    auto &s = names[i];
    bool active = i == 4 + mode || (i == 8 && view.top) || (i == 9 && !view.top) ||
                  (i == 10 && view.wire) || (i == 12 && view.markers) ||
                  (i == 13 && view.minimap);
    bool enabled =
        !i || (loaded() && (i != 2 || doc.canUndo()) && (i != 3 || doc.canRedo()));
    button(x, 32, widths[i], 28, s, s, active, enabled);
    x += widths[i] + 2;
    if (i == 1 || i == 3 || i == 7 || i == 13) {
      rect(x + 3, 35, 1, 22, p.line);
      x += 8;
    }
  }
}
