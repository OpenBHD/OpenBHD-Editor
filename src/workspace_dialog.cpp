#include "interface.hpp"
#include "icons.hpp"
namespace {
constexpr int width = 462, height = 538;
constexpr const char *names[] = {"Tool panel", "Panel width", "First section",
                                 "Grid",       "Show",        "Second view",
                                 "Split",      "First pane",  "First pane size",
                                 "Minimap",    "Corner",      "Minimap size"};
constexpr const char *corners[] = {"Top right", "Bottom right", "Bottom left",
                                   "Top left"};
constexpr int rows = int(std::size(names));
int offset(int i) { return 42 + 29 * i + (i >= 5 ? 10 : 0) + (i >= 9 ? 10 : 0); }
} // namespace
void WorkspaceDialog::open(Editor &e) {
  e.applyField();
  e.drag = e.pan = e.rotate = e.splitting = e.resizing = e.searching = e.boxing = false;
  previous = Workspace(e);
  draft = saved;
  visible = true;
  dragging = false;
  row = 0;
  x = (e.width - width) / 2;
  y = (e.height - height) / 2;
  message = e.panelDetached ? "Dock the tools to see panel changes." : "";
  e.hits.clear();
}
void WorkspaceDialog::cancel(Editor &e) {
  previous.apply(e);
  visible = dragging = false;
}
void WorkspaceDialog::apply(Editor &e) {
  saved = draft;
  visible = dragging = false;
  e.writeLayout();
  e.flushLayout();
  if (e.layoutPending)
    e.notice = "Layout changed for this session only";
}
void WorkspaceDialog::step(Editor &e, int i, int dir) {
  Workspace s(e);
  row = i;
  switch (i) {
  case 0: {
    int side = ((s.hidden ? 2 : int(s.right)) + dir + 3) % 3;
    s.hidden = side == 2;
    s.right = side == 1;
    break;
  }
  case 1:
    s.width = std::clamp(s.width + dir * 8, 252, 500);
    break;
  case 2:
    s.swap = !s.swap;
    break;
  case 3:
    s.gridFold = !s.gridFold;
    break;
  case 4:
    s.showFold = !s.showFold;
    break;
  case 5: {
    int mode = ((s.split ? 1 + int(s.dual) : 0) + dir + 3) % 3;
    s.split = mode != 0;
    s.dual = mode == 2;
    break;
  }
  case 6:
    s.horizontal = !s.horizontal;
    break;
  case 7:
    s.reverse = !s.reverse;
    break;
  case 8:
    s.ratio = std::clamp(std::round(s.ratio * 100) + dir * 5., 10., 90.) / 100.;
    break;
  case 9:
    s.mini = !s.mini;
    break;
  case 10:
    s.corner = (s.corner + dir + 4) % 4;
    break;
  case 11:
    s.miniSize = std::clamp(s.miniSize + dir * 12, 96, 360);
    break;
  }
  s.apply(e);
}
void WorkspaceDialog::draw(Editor &e) {
  x = std::clamp(x, 0, std::max(0, e.width - width));
  y = std::clamp(y, 0, std::max(0, e.height - height));
  e.hits.clear();
  e.hints.clear();
  auto &p = e.p;
  auto btn = [&](int u, int v, int w, string text, string icon, auto fn,
                 bool on = false, bool enabled = true) {
    e.button(x + u, y + v, w, 25, text, icon, on, enabled);
    if (enabled)
      e.hits.back().click = fn;
  };
  e.rect(x, y, width, height, p.panel);
  e.frame(x, y, width, height, false);
  e.rect(x + 4, y + 4, width - 8, 27, p.active);
  drawIcon(*e.c, "Customize layout", x + 11, y + 9, p.accent);
  e.label(x + 35, y + 9, "Customize layout", p.accent, true);
  btn(width - 30, 5, 24, "", "Close", [this, &e] { cancel(e); });
  Workspace s(e);
  string vals[] = {s.hidden  ? "Hidden"
                   : s.right ? "Right"
                             : "Left",
                   to_string(s.width) + " px",
                   s.swap ? "Show" : "Grid",
                   s.gridFold ? "Collapsed" : "Expanded",
                   s.showFold ? "Collapsed" : "Expanded",
                   !s.split ? "Off"
                   : s.dual ? "Camera B"
                            : "Mission map",
                   s.horizontal ? "Stacked" : "Side by side",
                   s.reverse ? "Second view" : "Main view",
                   to_string(int(std::round(s.ratio * 100))) + "%",
                   s.mini ? "Visible" : "Hidden",
                   corners[s.corner],
                   to_string(s.miniSize) + " px"};
  for (int i = 0; i < rows; ++i) {
    int v = offset(i);
    if (i == 5 || i == 9)
      e.rect(x + 16, y + v - 8, width - 32, 1, p.muted);
    e.label(x + 18, y + v + 4, names[i], row == i ? p.accent : p.text, row == i);
    btn(200, v, 27, "", "Decrease", [this, &e, i] { step(e, i, -1); });
    btn(230, v, 185, vals[i], "", [this, &e, i] { step(e, i, 1); }, row == i);
    btn(418, v, 27, "", "Increase", [this, &e, i] { step(e, i, 1); });
  }
  e.rect(x + 16, y + 412, width - 32, 1, p.muted);
  e.label(x + 18, y + 428, "Preset", p.text, true);
  for (int i = 0; i < 3; ++i)
    btn(
        85 + i * 38, 423, 35, to_string(i + 1), "",
        [this, i] {
          slot = i;
          message.clear();
        },
        slot == i);
  btn(
      209, 423, 108, "Load", "Open",
      [this, &e] {
        if (draft[slot])
          draft[slot]->apply(e);
        message.clear();
      },
      false, draft[slot].has_value());
  btn(322, 423, 123, "Store", "Save", [this, &e] {
    draft[slot] = Workspace(e);
    message = "Apply to save preset " + to_string(slot + 1) + ".";
  });
  e.label(x + 18, y + 460,
          message.empty() ? (draft[slot] ? "Preset " + to_string(slot + 1) + " saved"
                                         : "Empty preset")
                          : message,
          p.muted, false, width - 36);
  btn(17, 494, 105, "Reset", "Reset layout", [&e] { Workspace{}.apply(e); });
  btn(235, 494, 102, "Apply", "Checked", [this, &e] { apply(e); }, true);
  btn(343, 494, 102, "Cancel", "Cancel", [this, &e] { cancel(e); });
}
void WorkspaceDialog::event(Editor &e, const SDL_Event &ev) {
  if (ev.type == SDL_EVENT_KEY_DOWN) {
    auto k = ev.key.key;
    if (k == SDLK_ESCAPE)
      return cancel(e);
    if (k == SDLK_RETURN)
      return apply(e);
    if (k == SDLK_LEFT || k == SDLK_RIGHT)
      return step(e, row, k == SDLK_LEFT ? -1 : 1);
    if (k == SDLK_UP || k == SDLK_DOWN || k == SDLK_TAB)
      row = (row + rows +
             ((k == SDLK_UP || (k == SDLK_TAB && (ev.key.mod & SDL_KMOD_SHIFT))) ? -1
                                                                                 : 1)) %
            rows;
    return;
  }
  if (ev.type == SDL_EVENT_WINDOW_FOCUS_LOST || ev.type == SDL_EVENT_MOUSE_BUTTON_UP)
    dragging = false;
  if (ev.type == SDL_EVENT_MOUSE_MOTION && dragging) {
    x = int(ev.motion.x) - dx;
    y = int(ev.motion.y) - dy;
  }
  if (ev.type != SDL_EVENT_MOUSE_BUTTON_DOWN || ev.button.button != SDL_BUTTON_LEFT)
    return;
  SDL_Point pt{int(ev.button.x), int(ev.button.y)};
  for (auto &hit : e.hits)
    if (SDL_PointInRect(&pt, &hit.box)) {
      hit.click();
      return;
    }
  dx = pt.x - x;
  dy = pt.y - y;
  dragging = dy >= 4 && dy < 31 && dx >= 4 && dx < width - 30;
}
