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
  if (play.visible()) {
    try {
      play.draw(*this);
      return;
    } catch (const std::exception &e) {
      play.close();
      notice=e.what();
      hits.clear();
    }
  }
  side = std::clamp(preferredSide, 252, std::max(252, width - 540));
  view.spacing = grids[gridIndex];
  view.mapCorner = mapCorner;
  if(atlas.visible())return atlas.draw(*this);
  if(routeEditor.visible())return routeEditor.draw(*this);
  if(navigation.visible())return navigation.draw(canvas,p,view,doc);
  if (cinema.visible())
    return cinema.draw(canvas, p, view, doc);
  if (versions.visible())
    return versions.draw(canvas, p);
  if (debugger.visible())
    return debugger.draw(canvas, p);
  if (areaPanel)
    return areas.draw(canvas, p, classic());
  if (toolbarConfig.visible())
    return toolbarConfig.draw(canvas, p, classic());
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
  if (docked())
    rect(panelOrigin(), bar, side - 4, bottom - bar, p.panel);
  int x = menuBar();
  // Reserve the filename first. A compact palette button still exposes its shortcut.
  const string heading = (liveMcp ? string("MCP active    ") : string()) + source;
  const string marker = dirty() ? " *" : "";
  const int right = width - 12 - c->width(marker, true);
  const string palette = "Command palette   " + bindings.label("Command palette");
  const int full = std::max(216, c->width(palette) + 36);
  const int available = right - x - 16;
  if (available >= 80) {
    const int reserve = std::min(c->width(heading, true), 240);
    const int size = available >= full + reserve ? full : 29;
    button(x + 8, 2, size, 23, palette, "Command palette");
    x += size + 8;
  }
  if (right > x + 20) {
    const int left = std::max(x + 8, right - c->width(heading, true));
    label(left, 5, heading, p.accent, true, right - left);
    label(right, 5, marker, p.accent, true);
  }
  toolbar();
  if(loaded() && hasScene)weather.sync(view,game,doc);
  if (loaded() && viewportRight() > viewportLeft() && bottom > bar)
    view.draw(canvas, viewportLeft(), bar, viewportRight() - viewportLeft(), bottom - bar, doc, sel);
  else {
    int cx = (viewportLeft() + viewportRight()) / 2;
    int x = cx - 213, y = (bar + bottom) / 2 - 114;
    label(x, y, "Open", p.accent, true);
    label(x + 224, y, "Create", p.accent, true);
    button(x, y + 30, 202, 36, "Select BHD folder...", "Select BHD folder", game.empty());
    button(x, y + 72, 202, 36, "Campaign missions", "Campaign", !game.empty());
    button(x, y + 114, 202, 36, "Open BMS...", "Open");
    int row = 0;
    for (string item : {"New mission", "New map", "New mod"})
      button(x + 224, y + 30 + 42 * row++, 202, 36, item, item);
    rect(x, y + 170, 426, 1, p.line);
    label(x, y + 185, game.empty() ? "Select the folder containing resource.pff and localres.pff."
                                    : game.u8string(), p.muted, false, 426);
    label(x, y + 210, "You can also drop a game folder or BMS file here.", p.muted);
  }
  if (loaded() && !hasScene) {
    int left = viewportLeft() + 10;
    button(left, bar + 10, 190, 31, "Select BHD folder...", "Select BHD folder", true);
    if (viewportRight() - left > 310)
      label(left + 202, bar + 18, "Markers only", p.text, true);
  }
  if (boxing) {
    int ex = std::clamp(mx, viewportLeft(), viewportRight() - 1);
    int ey = std::clamp(my, bar, bottom - 1);
    int x0 = std::min(ex, downX), y0 = std::min(ey, downY), w = std::abs(ex - downX),
        h = std::abs(ey - downY);
    rect(x0, y0, w, 1, p.accent);
    rect(x0, y0 + h, w, 1, p.accent);
    rect(x0, y0, 1, h, p.accent);
    rect(x0 + w, y0, 1, h, p.accent);
  }
  if (docked())
    sidebar(bottom);
  const string counts = to_string(doc.objects().size()) + " objects     " +
                        to_string(loaded() ? doc.events() : 0) + " events";
  const int statusLeft = std::clamp(c->width(counts) + 32, 200, 280);
  label(10, bottom + 6, counts, p.muted, false, statusLeft - 24);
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
  if (end > statusLeft + 30)
    label(statusLeft, bottom + 6, status, p.muted, false, end - statusLeft - 14);
  if (appearance.visible()) {
    appearance.draw(canvas, savedPalette);
    return;
  }
  if (modManager.visible())
    return modManager.draw(*this);
  if (workspace.visible) return workspace.draw(*this);
  if (missionPanel.open) return drawMissionPanel();
  if (findPanel) {
    drawFind();
    return;
  }
  if (markerDialog)
    return drawMarker();
  if (creating)
    return drawNew();
  paint.draw(*c, p, view, panelRight && docked() ? side : 0);
  sceneTools.draw(*this);
  weather.draw(canvas,p);
  learn.draw(*this);
  if (menu >= 0)
    menus();
}

void Editor::campaigns() {
  rect(0, 0, width, height, p.base);
  constexpr int column = 398, gap = 24, total = 2 * column + gap;
  const int row = std::clamp((height - 136) / 17, 28, 32);
  const int x = (width - total) / 2, y = (height - (17 * row + 116)) / 2;
  const bool creatingProject = pickerKind.rfind("New", 0) == 0;
  drawIcon(*c, creatingProject ? pickerKind : "Campaign", x, y + 3, p.accent);
  label(x + 24, y + 3, creatingProject ? pickerKind + "    Choose terrain" : "Open campaign mission",
        p.text, true);
  rect(x, y + 29, total, 1, p.line);
  label(x, y + 40, "Black Hawk Down", p.accent, true);
  label(x + column + gap, y + 40, expansion ? "Team Sabre" : "Team Sabre is not installed",
        p.accent, true);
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
  for (int i = 0; i < (expansion ? 28 : 17); ++i) {
    const string item = items[i];
    const int left = x + (i >= 17 ? column + gap : 0);
    const int top = y + 64 + row * (i >= 17 ? i - 17 : i);
    const int baseline = top + (row - 19) / 2;
    const bool hot = mx >= left && mx < left + column && my >= top && my < top + row - 3;
    button(left, top, column, row - 3, "", "load:" + item.substr(0, 4), hot);
    label(left + 12, baseline, item.substr(0, 4), hot ? p.accent : p.muted, true);
    rect(left + 66, top + 5, 1, row - 13, p.line);
    label(left + 80, baseline, item.substr(8), p.text, false, column - 88);
  }
  const int footer = y + 64 + 17 * row;
  rect(x, footer + 9, total, 1, p.line);
  auto dir = pendingGame.filename();
  if (dir.empty() || dir == ".")
    dir = pendingGame.parent_path().filename();
  label(x, footer + 26, "Game folder", p.muted);
  label(x + 100, footer + 26, dir.u8string(), p.text, false, total - 440);
  button(x + total - 322, footer + 19, 200, 30, "Change BHD folder...", "Select BHD folder");
  hits.back().click = [] { requestCampaign(); };
  button(x + total - 112, footer + 19, 112, 30, "Cancel", "Cancel");
  hits.back().click = [this] { choosing = false; };
}

void Editor::toolbar() {
  constexpr const char *modes[] = {"Select", "Move", "Rotate", "Height"};
  for (const auto &slot : toolbarConfig.slots(*c)) {
    const auto &s = slot.name;
    if (slot.divider)
      rect(slot.x - 5, 35, 1, 22, p.line);
    bool active = (mode >= 0 && mode < 4 && s == modes[mode]) ||
                  (s == "Top View" && view.top) || (s == "3D View" && !view.top) ||
                  (s == "Wireframe" && view.wire) || (s == "Markers" && view.markers) ||
                  (s == "Minimap" && view.minimap) || (s == "Grid" && view.grid) ||
                  (s == "Dual cameras" && view.split && view.dual) || (s == "Route lines" && view.routeLines) || (s == "Snap" && snap) || (s == "Split view" && view.split);
    bool independent = s == "New" || s == "Open" || s == "Campaign" || s == "Controls" ||
                       s == "New model" || s == "Import model" || s == "Command palette" || s == "New texture" || s == "Animation editor" ||
                       s == "Sound editor" || s == "Texture editor" || s == "Tutorials";
    bool enabled = independent ||
                   (loaded() && (s != "Undo" || doc.canUndo()) &&
                    (s != "Redo" || doc.canRedo()) && (s != "New" || templates) &&
                    (s != "Model viewer" || selected()));
    button(slot.x, 32, slot.w, 28, s, s, active, enabled);
  }
  button(width - 35, 32, 29, 28, "", "Customize toolbar");
}
