#include "toolbar.hpp"
#include "atomic.hpp"
#include "icons.hpp"
#include "interface.hpp"
#include <set>

namespace {
enum Action {
  Close,
  Apply,
  Reset,
  Up,
  Down,
  First,
  Last,
  Toggle,
  Compact,
  Earlier,
  Later
};
constexpr int limit = 28, row = 25;
constexpr const char *defaults[] = {
    "Open",    "Save",    "Undo",     "Redo",    "Select",    "Move",
    "Rotate",  "Height",  "Top View", "3D View", "Wireframe", "Focus",
    "Markers", "Minimap", "Events",   "Script",  "Play in viewport"};
constexpr const char *extra[] = {"Playtest", "Play fullscreen", "Mod manager", "New",
                                 "Campaign",
                                 "Save as",
                                 "Local history",
                                 "General information",
                                 "Validate mission",
                                 "Find",
                                 "Copy",
                                 "Paste",
                                 "Duplicate",
                                 "Delete",
                                 "Command palette",
                                 "Grid",
                                 "Snap",
                                 "Split view",
                                 "Mission map",
                                 "Return to camera",
                                 "North up",
                                 "Pop out map",
                                 "Pop out camera",
                                 "Place marker",
                                 "Library",
                                 "Areas",
                                 "Navigation",
                                 "Graphics and weather",
                                 "Terrain brush",
                                 "Scene tools",
                                 "Cinematics",
                                 "Dialogue",
                                 "Mission debugger",
                                 "Benchmark",
                                 "Model viewer",
                                 "New model",
                                 "Import model",
                                 "Sound editor",
                                 "Texture editor",
                                 "Controls",
                                 "Tutorials", "Map editor", "Heatmaps", "Waypoints",
                                 "Route lines", "Animation editor", "New texture", "Pop out tools",
                                 "Dual cameras", "Swap cameras", "Customize layout"};
} // namespace
Toolbar::Config::Config() {
  for (auto s : defaults)
    items.push_back({s, true});
  for (auto s : extra)
    items.push_back({s, false});
}
int Toolbar::Config::count() const {
  return int(std::count_if(items.begin(), items.end(),
                           [](const Item &item) { return item.shown; }));
}
void Toolbar::load(const fs::path &settings) {
  *this = Toolbar{};
  if (settings.empty())
    return;
  file = settings.parent_path() / "toolbar.txt";
  std::error_code ec;
  if (!fs::is_regular_file(fs::symlink_status(file, ec)) ||
      fs::file_size(file, ec) > 4096)
    return;
  std::ifstream input(file, std::ios::binary);
  string header, line;
  if (!std::getline(input, header) ||
      (header != "BHDToolbar1 compact" && header != "BHDToolbar1 auto"))
    return;
  Config next;
  next.items.clear();
  next.compact = header == "BHDToolbar1 compact";
  std::set<string> names;
  while (std::getline(input, line)) {
    if (line.size() < 3 || (line[0] != '+' && line[0] != '-') || line[1] != ' ')
      return;
    auto name = line.substr(2);
    if(name=="Find command")name="Command palette";
    if (!names.insert(name).second)
      return;
    auto found = std::find_if(saved.items.begin(), saved.items.end(),
                              [&](const Item &item) { return item.name == name; });
    if (found == saved.items.end())
      return;
    next.items.push_back({name, line[0] == '+'});
  }
  if (!input.eof() || !next.count() || next.count() > limit)
    return;
  for (auto &item : saved.items)
    if (!names.count(item.name))
      next.items.push_back({item.name, false});
  saved = std::move(next);
}
void Toolbar::open() {
  opened = true;
  draft = saved;
  scroll = selected = 0;
  drag = -1;
  message.clear();
  hits.clear();
  list = {};
}
void Toolbar::select(int i) {
  selected = std::clamp(i, 0, int(draft.items.size()) - 1);
  scroll = std::clamp(scroll, selected - rows + 1, selected);
  message.clear();
}
void Toolbar::reorder(int i) {
  int old = selected;
  select(i);
  if (old == selected)
    return;
  auto &items = draft.items;
  auto chosen = std::move(items[old]);
  items.erase(items.begin() + old);
  items.insert(items.begin() + selected, std::move(chosen));
}
void Toolbar::command(int cmd) {
  drag = -1;
  message.clear();
  switch (cmd) {
  case Close:
    opened = false;
    break;
  case Reset:
    draft = Config{};
    select(0);
    break;
  case Up:
    reorder(selected - 1);
    break;
  case Down:
    reorder(selected + 1);
    break;
  case First:
    reorder(0);
    break;
  case Last:
    reorder(int(draft.items.size()) - 1);
    break;
  case Earlier:
    select(selected - rows);
    break;
  case Later:
    select(selected + rows);
    break;
  case Compact:
    draft.compact = !draft.compact;
    break;
  case Toggle: {
    auto &item = draft.items[selected];
    if (item.shown && draft.count() == 1)
      message = "Keep at least one command visible.";
    else if (!item.shown && draft.count() >= limit)
      message = "Hide a command first. The toolbar holds 28 commands.";
    else
      item.shown = !item.shown;
    break;
  }
  case Apply: {
    auto text = string(draft.compact ? "BHDToolbar1 compact\n" : "BHDToolbar1 auto\n");
    for (auto &item : draft.items)
      text += (item.shown ? "+ " : "- ") + item.name + "\n";
    try {
      if (file.empty())
        throw std::runtime_error("Missing settings folder");
      writeAtomic(file, text);
    } catch (const std::exception &) {
      message = "Cannot save toolbar settings. Check your settings folder.";
      return;
    }
    saved = draft;
    opened = false;
    break;
  }
  }
}
void Toolbar::event(const SDL_Event &e) {
  if (!opened)
    return;
  if (e.type == SDL_EVENT_KEY_DOWN) {
    auto key = e.key.key;
    int end = int(draft.items.size()) - 1;
    if (key == SDLK_UP || key == SDLK_DOWN || key == SDLK_HOME || key == SDLK_END) {
      int i = key == SDLK_HOME  ? 0
              : key == SDLK_END ? end
                                : selected + (key == SDLK_UP ? -1 : 1);
      if (e.key.mod & SDL_KMOD_CTRL)
        reorder(i);
      else
        select(i);
    } else if (key == SDLK_PAGEUP || key == SDLK_PAGEDOWN)
      command(key == SDLK_PAGEUP ? Earlier : Later);
    else if (key == SDLK_ESCAPE)
      command(Close);
    else if (key == SDLK_RETURN || key == SDLK_KP_ENTER)
      command(Apply);
    else if (!e.key.repeat && key == SDLK_SPACE)
      command(Toggle);
  }
  if (e.type == SDL_EVENT_MOUSE_WHEEL && e.wheel.y) {
    scroll = std::clamp(scroll + (e.wheel.y > 0 ? -3 : 3), 0,
                        std::max(0, int(draft.items.size()) - rows));
    select(std::clamp(selected, scroll, scroll + rows - 1));
  }
  if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN && e.button.button == SDL_BUTTON_LEFT) {
    SDL_Point pt{int(e.button.x), int(e.button.y)};
    if (SDL_PointInRect(&pt, &list)) {
      if (pt.x >= list.x + list.w - 10) {
        drag = -2;
        scroll =
            std::clamp((pt.y - list.y) * int(draft.items.size()) / list.h - rows / 2, 0,
                       int(draft.items.size()) - rows);
        return select(std::clamp(selected, scroll, scroll + rows - 1));
      }
      int i = scroll + (pt.y - list.y) / row;
      if (i >= int(draft.items.size()))
        return;
      select(i);
      if (pt.x < list.x + 31 || e.button.clicks == 2)
        return command(Toggle);
      drag = selected;
      dragY = pt.y;
    } else
      for (auto &hit : hits)
        if (SDL_PointInRect(&pt, &hit.box))
          return command(hit.action);
  }
  if (e.type == SDL_EVENT_MOUSE_MOTION && drag == -2 &&
      (e.motion.state & SDL_BUTTON_LMASK)) {
    int y = std::clamp(int(e.motion.y) - list.y, 0, list.h);
    scroll = std::clamp(y * int(draft.items.size()) / list.h - rows / 2, 0,
                        int(draft.items.size()) - rows);
    select(std::clamp(selected, scroll, scroll + rows - 1));
  }
  if (e.type == SDL_EVENT_MOUSE_MOTION && drag >= 0 &&
      (e.motion.state & SDL_BUTTON_LMASK) && std::abs(int(e.motion.y) - dragY) > 4) {
    int y = int(e.motion.y);
    reorder(scroll + std::clamp(y < list.y ? -1 : (y - list.y) / row, -1, rows));
    dragY = y;
  }
  if (e.type == SDL_EVENT_MOUSE_BUTTON_UP || e.type == SDL_EVENT_WINDOW_FOCUS_LOST)
    drag = -1;
}
std::vector<Toolbar::Slot> Toolbar::slots(Canvas &canvas) const {
  std::vector<Slot> result;
  result.reserve(limit);
  int total = 47;
  bool separator = false;
  for (auto &item : saved.items)
    if (item.shown) {
      int w = saved.compact ? 29 : canvas.width(item.name) + 36;
      result.push_back({item.name, 0, w, separator});
      total += w + 2 + (separator ? 8 : 0);
      separator = item.name == "Save" || item.name == "Redo" || item.name == "Height" ||
                  item.name == "Minimap";
    }
  auto compress = [&](Slot &slot) {
    if (total <= canvas.w)
      return;
    total -= slot.w - 29;
    slot.w = 29;
  };
  // Navigation modes and Playtest retain labels longest.
  for (auto &slot : result)
    if (slot.name != "Select" && slot.name != "Move" && slot.name != "Rotate" &&
        slot.name != "Height" && slot.name != "Playtest" && slot.name != "Play in viewport")
      compress(slot);
  for (auto it = result.rbegin(); it != result.rend(); ++it)
    compress(*it);
  int x = 6;
  for (auto &slot : result) {
    if (slot.divider)
      x += 8;
    slot.x = x;
    x += slot.w + 2;
  }
  return result;
}

void Toolbar::draw(Canvas &c, const Palette &p, bool classic) {
  hits.clear();
  std::fill(c.pixels.begin(), c.pixels.end(), p.base);
  if (c.w < 640 || c.h < 430)
    return;
  int w = 626, h = std::min(728, c.h - 32), x = (c.w - w) / 2, y = (c.h - h) / 2,
      right = x + w, bottom = y + h;
  auto box = [&](int a, int b, int width, int height, uint32_t color) {
    for (int j = b; j < b + height; ++j)
      std::fill_n(c.pixels.begin() + size_t(j) * c.w + a, width, color);
  };
  auto border = [&](int a, int b, int width, int height, bool inset = false) {
    uint32_t hi = p.line, lo = p.line;
    if (classic) {
      hi = p.text == 0 ? 0xffffff : 0x677079;
      lo = p.text == 0 ? 0x353535 : 0x151719;
    }
    if (inset)
      std::swap(hi, lo);
    box(a, b, width, 1, hi);
    box(a, b, 1, height, hi);
    box(a, b + height - 1, width, 1, lo);
    box(a + width - 1, b, 1, height, lo);
  };
  auto active = classic && p.text == 0 ? p.accent : p.active;
  auto ink = classic ? 0xffffff : p.accent;
  auto button = [&](int a, int b, int width, string label, int id, bool enabled = true,
                    bool chosen = false) {
    box(a, b, width, 26, chosen ? active : p.panel);
    border(a, b, width, 26, chosen);
    auto fg = chosen ? ink : enabled ? p.text : p.muted;
    if (id == Close && label.empty())
      drawIcon(c, "Close", a + (width - 16) / 2, b + 5, fg);
    else
      c.text(a + (width - c.width(label)) / 2, b + 5, label, fg);
    if (enabled)
      hits.push_back({{a, b, width, 26}, id});
  };
  box(x, y, w, h, p.panel);
  border(x, y, w, h);
  box(x + 3, y + 3, w - 6, 32, active);
  drawIcon(c, "Customize toolbar", x + 11, y + 11, ink);
  c.text(x + 36, y + 11, "Customize toolbar", ink, true);
  button(right - 32, y + 6, 26, "", Close);
  c.text(x + 16, y + 46,
         "Check commands to show them. Drag rows to change their order.", p.text);
  int top = y + 76;
  rows = (h - 165) / row;
  scroll = std::clamp(scroll, std::max(0, selected - rows + 1),
                      std::min(selected, int(draft.items.size()) - rows));
  list = {x + 16, top, 412, rows * row};
  box(list.x, list.y, list.w, list.h, p.field);
  border(list.x - 1, list.y - 1, list.w + 2, list.h + 2, true);
  int number = 0;
  for (int i = 0; i < scroll + rows && i < int(draft.items.size()); ++i) {
    auto &item = draft.items[i];
    if (item.shown)
      ++number;
    if (i < scroll)
      continue;
    int py = list.y + (i - scroll) * row;
    bool current = i == selected;
    auto fg = current ? ink : p.text;
    if (current)
      box(list.x, py, list.w - 10, row, active);
    box(list.x + 8, py + 5, 15, 15, p.field);
    border(list.x + 8, py + 5, 15, 15, true);
    if (item.shown)
      drawIcon(c, "Checked", list.x + 8, py + 4, p.accent);
    drawIcon(c, item.name, list.x + 34, py + 4, fg);
    c.text(list.x + 60, py + 4, item.name, fg, current);
    if (item.shown)
      c.text(list.x + 392 - c.width(to_string(number)), py + 4, to_string(number),
             current ? ink : p.muted);
  }
  int n = int(draft.items.size());
  int travel = list.h - std::max(18, list.h * rows / n);
  box(list.x + list.w - 10, top, 10, list.h, p.panel);
  box(list.x + list.w - 9, top + scroll * travel / (n - rows), 8, list.h - travel,
      p.muted);
  int left = x + 446;
  c.text(left, top + 1, to_string(draft.count()) + " shown   (28 max)", p.text, true);
  button(left, top + 28, 164,
         draft.items[selected].shown ? "Hide command" : "Show command", Toggle);
  button(left, top + 70, 164, "Move up", Up, selected > 0);
  button(left, top + 101, 164, "Move down", Down, selected + 1 < n);
  button(left, top + 132, 79, "First", First, selected > 0);
  button(left + 85, top + 132, 79, "Last", Last, selected + 1 < n);
  button(left, top + 177, 164, "Icons only", Compact, true, draft.compact);
  button(left, top + 208, 164, "Reset toolbar", Reset);
  if (rows >= 14) {
    c.text(left, top + 259, "Keyboard", p.text, true);
    c.text(left, top + 282, "Space toggles a row.", p.muted);
    c.text(left, top + 302, "Ctrl+Up or Ctrl+Down", p.muted);
    c.text(left, top + 320, "moves a row.", p.muted);
  }
  int by = bottom - 40;
  button(x + 16, by, 85, "Page up", Earlier, scroll > 0);
  button(x + 107, by, 85, "Page down", Later, scroll + rows < n);
  button(right - 202, by, 90, "OK", Apply, true, true);
  button(right - 106, by, 90, "Cancel", Close);
  c.text(x + 16, by - 29,
         message.empty() ? "Labels hide automatically when space is limited." : message,
         p.muted);
}
