#include "commands.hpp"
#include "interface.hpp"
#include "icons.hpp"
#include "renderer.hpp"
#include <array>

namespace {
using commands::sections;
constexpr int count = int(std::size(sections));
bool checked(const Editor &a, const string &s) {
  auto &v = a.view;
  for(int i=1;i<=3;++i)
    if (s == "Recall position "+to_string(i)) return a.camera.saved(i);
  if (s == "Pop out tools") return a.panelDetached;
  if (s == "Swap Grid and Show")
    return a.swapSections;
  if (s == "Move tools to other side")
    return a.panelRight;
  if (s == "Toggle side panel")
    return !a.panelHidden;
  if (s == "Route lines") return v.routeLines;
  if (s == "Pop out camera") return auxiliaryOpen(PaneKind::Camera);
  if (s == "Pop out map") return auxiliaryOpen(PaneKind::Map);
  if (s == "Grid")
    return v.grid;
  if (s == "Snap")
    return a.snap;
  if (s == "Markers")
    return v.markers;
  if (s == "Wireframe")
    return v.wire;
  if (s == "Minimap")
    return v.minimap;
  if (s == "Dual cameras")
    return v.split && v.dual;
  if (s == "Reverse panes")
    return v.split && v.reverse;
  if (s == "Split view")
    return v.split;
  if (s == "Split horizontally")
    return v.split && v.horizontal;
  if (s == "Split vertically")
    return v.split && !v.horizontal;
  if (s == "Single view")
    return !v.split;
  if (s == "Top View")
    return v.top;
  if (s == "3D View")
    return !v.top;
  if (s == "Vehicles")
    return v.show[0];
  if (s == "Buildings")
    return v.show[1];
  if (s == "Mission markers")
    return v.show[2];
  if (s == "People")
    return v.show[3];
  return s == preview::preference() ||
         (a.theme >= 0 && a.theme < 6 && s == sections[9].commands[a.theme]);
}
} // namespace
int Editor::menuBar() {
  menuHeads.clear();
  int x = 4;
  for (int i = 0; i < count; ++i) {
    string name = sections[i].title;
    int w = c->width(name) + (width < 1150 ? 16 : 24);
    menuHeads.push_back({x, 1, w, 25});
    button(x, 1, w, 25, name, "menu" + to_string(i), menu == i, true, true);
    x += w;
  }
  return x;
}

void Editor::menus() {
  const auto &rows = sections[menu].commands;
  const int gaps = int(std::count(rows.begin(), rows.end(), string{}));
  const int rowHeight = std::min(classic() ? 24 : 28,
                                 (height - 34 - 7 * gaps) / (int(rows.size()) - gaps));
  int w = 256;
  for (auto &s : rows)
    if (!s.empty())
      w = std::max(w, 75 + c->width(s) + c->width(bindings.label(s)));
  const int left = std::min(menuHeads[menu].x, width - w - 3);
  const int h = rowHeight * (int(rows.size()) - gaps) + gaps * 7 + 6;
  rect(left, 26, w, h, p.panel);
  frame(left, 26, w, h, false);
  menuRows.clear();
  int y = 29;
  for (int i = 0; i < int(rows.size()); ++i) {
    const auto &s = rows[i];
    if (s.empty()) {
      menuRows.push_back({});
      rect(left + 32, y + 3, w - 42, 1, p.line);
      if (classic())
        rect(left + 32, y + 4, w - 42, 1, theme == 4 ? 0xffffff : 0x60676f);
      y += 7;
      continue;
    }
    menuRows.push_back({left + 3, y, w - 6, rowHeight});
    bool hot = menuRow == i;
    if (hot)
      rect(left + 3, y, w - 6, rowHeight, theme == 4 ? 0x000080 : p.active);
    const auto ink = hot && theme == 4 ? 0xffffff : p.text;
    const auto accent = hot && theme == 4 ? ink : p.accent;
    const int baseline = y + (rowHeight - 16) / 2;
    if (menu == 9 && i < 6) {
      auto swatch = colors[i];
      rect(left + 10, baseline + 1, 15, 14, swatch.line);
      rect(left + 11, baseline + 2, 13, 12, swatch.panel);
      rect(left + 13, baseline + 5, 9, 6, swatch.accent);
    } else
      drawIcon(*c, s, left + 10, baseline, ink);
    label(left + 34, baseline, s, ink);
    auto shortcut = bindings.label(s);
    if (!shortcut.empty())
      label(left + w - 32 - c->width(shortcut), baseline, shortcut,
            hot ? ink : p.muted);
    if (checked(*this, s))
      drawIcon(*c, "Checked", left + w - 25, baseline, accent);
    y += rowHeight;
  }
}

void Editor::selectMenu(int next, bool keyboard) {
  menu = next >= 0 && next < count ? next : -1;
  menuRow = menu >= 0 && keyboard ? 0 : -1;
  menuRows.clear();
  hover.clear();
  redraw();
}

bool Editor::menuEvent(const SDL_Event &e) {
  if (e.type == SDL_EVENT_KEY_DOWN && (e.key.mod & SDL_KMOD_ALT) &&
      !(e.key.mod & (SDL_KMOD_CTRL | SDL_KMOD_GUI)) && !drag && !rotate && !pan &&
      !boxing && !resizing && !splitting) {
    for (int i = 0; i < count; ++i)
      if (e.key.key == sections[i].key) {
        if (!e.key.repeat) {
          applyField();
          searching = false;
          selectMenu(menu == i ? -1 : i, true);
        }
        return true;
      }
  }
  if (menu < 0)
    return false;
  const auto &rows = sections[menu].commands;
  if (e.type == SDL_EVENT_WINDOW_FOCUS_LOST) {
    selectMenu(-1, false);
    return false;
  }
  if (e.type == SDL_EVENT_KEY_DOWN) {
    int n = int(rows.size());
    switch (e.key.key) {
    case SDLK_ESCAPE:
    case SDLK_TAB:
    case SDLK_LALT:
    case SDLK_RALT:
      selectMenu(-1, false);
      break;
    case SDLK_LEFT:
    case SDLK_RIGHT:
      selectMenu((menu + count + (e.key.key == SDLK_LEFT ? -1 : 1)) % count, true);
      break;
    case SDLK_HOME:
      menuRow = 0;
      break;
    case SDLK_END:
      menuRow = n - 1;
      break;
    case SDLK_DOWN:
    case SDLK_UP: {
      int step = e.key.key == SDLK_UP ? -1 : 1;
      if (menuRow < 0 && step == -1)
        menuRow = 0;
      do {
        menuRow = (menuRow + step + n) % n;
      } while (rows[menuRow].empty());
      break;
    }
    case SDLK_KP_ENTER:
    case SDLK_RETURN:
    case SDLK_SPACE:
      if (!e.key.repeat && menuRow >= 0)
        action(rows[menuRow]);
      break;
    }
    return true;
  }
  if (e.type == SDL_EVENT_MOUSE_MOTION || e.type == SDL_EVENT_MOUSE_BUTTON_DOWN) {
    bool click = e.type == SDL_EVENT_MOUSE_BUTTON_DOWN;
    SDL_Point pt{int(click ? e.button.x : e.motion.x),
                 int(click ? e.button.y : e.motion.y)};
    if (click && e.button.button != SDL_BUTTON_LEFT) {
      selectMenu(-1, false);
      return true;
    }
    for (int i = 0; i < int(menuHeads.size()); ++i)
      if (SDL_PointInRect(&pt, &menuHeads[i])) {
        if (i != menu || click)
          selectMenu(i == menu ? -1 : i, false);
        return true;
      }
    int index = -1;
    for (int i = 0; i < int(menuRows.size()); ++i)
      if (SDL_PointInRect(&pt, &menuRows[i])) {
        index = i;
        break;
      }
    if (click) {
      if (index >= 0)
        action(rows[index]);
      else
        selectMenu(-1, false);
    } else if (menuRow != index) {
      menuRow = index;
      redraw();
    }
    return true;
  }
  return e.type == SDL_EVENT_MOUSE_WHEEL || e.type == SDL_EVENT_TEXT_INPUT ||
         e.type == SDL_EVENT_MOUSE_BUTTON_UP;
}
