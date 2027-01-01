#include "bindings.hpp"
#include "commands.hpp"
#include "atomic.hpp"
#include "icons.hpp"
#include "interface.hpp"
#include <iomanip>
#include <sstream>

namespace {
constexpr double rates[] = {.25, .5, .75, 1., 1.25, 1.5, 2., 3., 4.};
bool supported(SDL_Keycode key) {
  return (key >= SDLK_A && key <= SDLK_Z) || (key >= SDLK_0 && key <= SDLK_9) ||
         (key >= SDLK_F1 && key <= SDLK_F12) || (key >= SDLK_HOME && key <= SDLK_UP) ||
         key == SDLK_DELETE || key == SDLK_MINUS || key == SDLK_EQUALS ||
         key == SDLK_COMMA || key == SDLK_PERIOD;
}
} // namespace
const std::vector<Bindings::Item> Bindings::items = [] {
  std::vector<Item> entries = {{"Forward", {SDLK_W}, true},
                               {"Back", {SDLK_S}, true},
                               {"Left", {SDLK_A}, true},
                               {"Right", {SDLK_D}, true},
                               {"Descend", {SDLK_Q}, true},
                               {"Climb", {SDLK_E}, true},
                               {"Open", {SDLK_O, true}},
                               {"Save", {SDLK_S, true}},
                               {"Save as", {SDLK_S, true, true}},
                               {"Undo", {SDLK_Z, true}},
                               {"Redo", {SDLK_Y, true}},
                               {"Duplicate", {SDLK_D, true}},
                               {"Copy", {SDLK_C, true}},
                               {"Paste", {SDLK_V, true}},
                               {"Paste at view center", {SDLK_V, true, true}},
                               {"Command palette", {SDLK_K, true}},
                               {"Find", {SDLK_F, true}},
                               {"Delete", {SDLK_DELETE}},
                               {"Ground", {}},
                               {"Focus", {SDLK_F}},
                               {"Top View", {}},
                               {"3D View", {}},
                               {"Wireframe", {}},
                               {"Grid", {SDLK_G}},
                               {"Snap", {}},
                               {"Select", {}},
                               {"Move", {}},
                               {"Rotate", {}},
                               {"Height", {}},
                               {"Library", {}},
                               {"Events", {}},
                               {"Script", {SDLK_E, true}},
                               {"Playtest", {SDLK_F5}},
                               {"Play in viewport", {SDLK_F7}},
                               {"Play fullscreen", {SDLK_F7, false, true}},
                               {"Campaign", {}},
                               {"Mission map", {}},
                               {"Minimap", {}},
                               {"Split view", {}},
                               {"Return to camera", {}},
                               {"Save position 1", {SDLK_1, true}},
                               {"Save position 2", {SDLK_2, true}},
                               {"Save position 3", {SDLK_3, true}},
                               {"Recall position 1", {SDLK_1}},
                               {"Recall position 2", {SDLK_2}},
                               {"Recall position 3", {SDLK_3}},
                               {"Model viewer", {}},
                               {"Sound editor", {}},
                               {"Texture editor", {}},
                               {"Benchmark", {}},
                               {"Controls", {}},
                               {"Exit", {SDLK_Q, true}}};
  for (const auto &section : commands::sections) {
    for (const auto &name : section.commands) {
      if (name.empty() || name == "Exit")
        continue;
      if (std::none_of(entries.begin(), entries.end(),
                       [&](auto &item) { return item.name == name; }))
        entries.insert(entries.end() - 1, Item{name, {}});
    }
  }
  return entries;
}();

Bindings::Config::Config() {
  for (auto &item : items)
    keys.push_back(item.initial);
}
std::string Bindings::Chord::text() const {
  if (!key)
    return "";
  return std::string(ctrl ? "Ctrl+" : "") + (shift ? "Shift+" : "") +
         SDL_GetKeyName(key);
}
std::string Bindings::Config::conflict() const {
  for (size_t i = 0; i < keys.size(); ++i) {
    auto a = keys[i];
    if (!a.key)
      continue;
    for (size_t j = 0; j < i; ++j) {
      auto b = keys[j];
      if (a.key == b.key && a.ctrl == b.ctrl &&
          (a.shift == b.shift || items[i].movement || items[j].movement))
        return a.text() + " conflicts with " + items[j].name + " and " + items[i].name +
               ".";
    }
  }
  return {};
}
std::string Bindings::Config::encode() const {
  std::ostringstream stream;
  stream << "keys1 " << fly << ' ' << look << '\n';
  for (size_t i = 0; i < keys.size(); ++i) {
    auto a = keys[i];
    stream << std::quoted(items[i].name) << ' ' << a.key << ' ' << a.ctrl << ' '
           << a.shift << '\n';
  }
  return stream.str();
}
void Bindings::load(const std::filesystem::path &appearance) {
  current = Config{};
  file.clear();
  if (appearance.empty())
    return;
  file = appearance.parent_path() / "keyboard.txt";
  std::error_code ec;
  if (!fs::is_regular_file(file, ec) || fs::file_size(file, ec) > 16384)
    return;
  std::ifstream stream(file);
  Config next;
  string tag;
  if (!(stream >> tag >> next.fly >> next.look) || tag != "keys1" || next.fly < 0 ||
      next.fly >= int(std::size(rates)) || next.look < 0 ||
      next.look >= int(std::size(rates)))
    return;
  std::vector<bool> seen(items.size());
  while ((stream >> std::ws).peek() != EOF) {
    Chord a;
    if (!(stream >> std::quoted(tag) >> a.key >> a.ctrl >> a.shift) ||
        (a.key ? !supported(a.key) : a.ctrl || a.shift))
      return;
    if (tag == "Find command")
      tag = "Command palette";
    for (size_t i = 0; i < items.size(); ++i)
      if (items[i].name == tag) {
        if (seen[i] || (items[i].movement && (!a.key || a.ctrl || a.shift)))
          return;
        seen[i] = true;
        next.keys[i] = a;
      }
  }
  // A saved shortcut takes precedence over a newly introduced default.
  for (size_t i = 0; i < items.size(); ++i) {
    auto a = next.keys[i];
    if (seen[i] || !a.key || items[i].movement)
      continue;
    for (size_t j = 0; j < items.size(); ++j) {
      auto b = next.keys[j];
      if (seen[j] && a.key == b.key && a.ctrl == b.ctrl &&
          (a.shift == b.shift || items[j].movement)) {
        next.keys[i] = {};
        break;
      }
    }
  }
  if (stream.eof() && next.conflict().empty())
    current = std::move(next);
}
double Bindings::look() const { return rates[current.look]; }
std::string Bindings::label(const string &cmd) const {
  for (size_t i = 0; i < items.size(); ++i)
    if (items[i].name == cmd)
      return current.keys[i].text();
  return {};
}
std::string Bindings::command(const SDL_KeyboardEvent &key, View &view,
                              CameraTools &camera) const {
  if (!key.key || (key.mod & SDL_KMOD_ALT))
    return {};
  bool ctrl = key.mod & (SDL_KMOD_CTRL | SDL_KMOD_GUI),
       shift = key.mod & SDL_KMOD_SHIFT;
  for (size_t i = 0; i < items.size(); ++i) {
    auto a = current.keys[i];
    if (a.key != key.key || a.ctrl != ctrl)
      continue;
    if (items[i].movement) {
      auto move = key;
      move.key = items[i].initial.key;
      const double x = view.x, y = view.y, z = view.z, dist = view.distance;
      camera.key(move, view);
      double scale = rates[current.fly];
      view.x = x + (view.x - x) * scale;
      view.y = y + (view.y - y) * scale;
      view.z = z + (view.z - z) * scale;
      if (view.top)
        view.distance = std::clamp(dist + (view.distance - dist) * scale, 3., 500.);
      return {};
    }
    if (a.shift == shift && !key.repeat)
      return items[i].name;
  }
  return {};
}
void Bindings::open(const std::string &command) {
  draft = current;
  visible_ = true;
  capture = -1;
  selected = scroll = 0;
  for (size_t i = 0; i < items.size(); ++i)
    if (items[i].name == command) {
      selected = int(i);
      break;
    }
  hits.clear();
  message.clear();
}
void Bindings::apply() {
  if (capture >= 0 || !draft.conflict().empty())
    return;
  try {
    writeAtomic(file, draft.encode());
  } catch (const std::exception &) {
    message = "Cannot save keyboard preferences. Check the settings folder.";
    return;
  }
  current = draft;
  visible_ = false;
}
void Bindings::select(int pos) {
  selected = std::clamp(pos, 0, int(items.size()) - 1);
  scroll = std::clamp(scroll, selected - rows + 1, selected);
  scroll = std::clamp(scroll, 0, std::max(0, int(items.size()) - rows));
}

namespace {
enum Button {
  Close = -1,
  Save = -2,
  Defaults = -3,
  Slower = -4,
  Faster = -5,
  Less = -6,
  More = -7,
  Prev = -8,
  Next = -9
};
}
void Bindings::draw(Canvas &c, const Palette &p) {
  hits.clear();
  const int w = 680, h = std::min(734, c.h - 30), x = (c.w - w) / 2, y = (c.h - h) / 2;
  const int bottom = y + h;
  auto rect = [&](int a, int b, int width, int height, uint32_t color) {
    for (int j = std::max(b, 0); j < std::min(b + height, c.h); ++j)
      std::fill(c.pixels.begin() + size_t(j) * c.w + std::clamp(a, 0, c.w),
                c.pixels.begin() + size_t(j) * c.w + std::clamp(a + width, 0, c.w), color);
  };
  auto button = [&](int left, int top, int width, string text, int id,
                    bool active = false, bool enabled = true) {
    rect(left, top, width, 24, active ? p.accent : p.line);
    rect(left + 1, top + 1, width - 2, 22, active ? p.active : p.panel);
    auto color = !enabled ? p.muted : active ? p.accent : p.text;
    if (text.empty())
      drawIcon(c, "Close", left + (width - 16) / 2, top + 4, color);
    else
      c.text(left + (width - c.width(text)) / 2, top + 4, text, color);
    if (enabled)
      hits.push_back({{left, top, width, 24}, id});
  };
  rect(x, y, w, h, p.line);
  rect(x + 1, y + 1, w - 2, h - 2, p.panel);
  rect(x + 1, y + 1, w - 2, 33, p.active);
  drawIcon(c, "Controls", x + 10, y + 9, p.accent);
  c.text(x + 34, y + 9, "Editor controls", p.accent, true);
  button(x + w - 31, y + 5, 26, "", Close);
  auto rate = [&](int left, int value, const string &name, int down, int up) {
    c.text(left, y + 51, name, p.text);
    button(left + 155, y + 47, 26, "-", down, false, value > 0);
    string text = to_string(int(rates[value] * 100)) + "%";
    c.text(left + 214 - c.width(text) / 2, y + 51, text, p.text);
    button(left + 247, y + 47, 26, "+", up, false, value + 1 < int(std::size(rates)));
  };
  rate(x + 16, draft.fly, "Fly speed", Slower, Faster);
  rate(x + 352, draft.look, "Look sensitivity", Less, More);
  c.text(x + 16, y + 85, "Keyboard shortcuts", p.text, true);
  c.text(x + 16, y + 107,
         "Choose a shortcut and press a key. Backspace clears a command. Shift "
         "speeds up flight.",
         p.muted);
  rows = std::max(1, (h - 223) / 28);
  select(selected);
  rect(x + 14, y + 131, w - 28, rows * 28 + 2, p.line);
  rect(x + 15, y + 132, w - 30, rows * 28, p.field);
  for (int j = 0; j < rows && j + scroll < int(items.size()); ++j) {
    int i = j + scroll, top = y + 132 + j * 28;
    if (i == selected)
      rect(x + 15, top, w - 53, 28, p.active);
    auto &name = items[i].name;
    if (hasIcon(name))
      drawIcon(c, name, x + 24, top + 6, p.muted);
    c.text(x + 49, top + 6, name, i == selected ? p.accent : p.text);
    auto text = draft.keys[i].text();
    button(x + 342, top + 2, 205,
           capture == i   ? "Press a key..."
           : text.empty() ? "Unassigned"
                          : text,
           2 * i, capture == i);
    button(x + 552, top + 2, 82, "Reset", 2 * i + 1);
  }
  int line = x + w - 38;
  button(line, y + 132, 23, "-", Prev, false, scroll > 0);
  button(line, y + 132 + rows * 28 - 24, 23, "+", Next, false,
         scroll + rows < int(items.size()));
  int track = rows * 28 - 48;
  if (track > 0) {
    rect(line, y + 156, 23, track, p.base);
    rect(line + 2, y + 156 + track * scroll / int(items.size()), 19,
         track * rows / int(items.size()), p.line);
  }
  string issue = draft.conflict();
  c.text(x + 16, bottom - 75, message.empty() ? issue : message, p.accent);
  button(x + 16, bottom - 40, 152, "Reset shortcuts", Defaults);
  button(x + w - 228, bottom - 40, 102, "Cancel", Close);
  button(x + w - 118, bottom - 40, 102, "Apply", Save, true,
         capture < 0 && issue.empty());
}
void Bindings::event(const SDL_Event &e) {
  if (e.type == SDL_EVENT_MOUSE_WHEEL) {
    int delta = int(-e.wheel.y * 3);
    int before = scroll;
    scroll = std::clamp(scroll + delta, 0, std::max(0, int(items.size()) - rows));
    selected += scroll - before;
    capture = -1;
    message.clear();
    return;
  }
  if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN && e.button.button == SDL_BUTTON_LEFT) {
    int oldCapture = capture;
    capture = -1;
    message.clear();
    SDL_Point pt{int(e.button.x), int(e.button.y)};
    for (auto hit : hits)
      if (SDL_PointInRect(&pt, &hit.rect)) {
        switch (hit.id) {
        case Close:
          visible_ = false;
          break;
        case Save:
          apply();
          break;
        case Defaults:
          draft.keys = Config{}.keys;
          break;
        case Slower:
          draft.fly = std::max(0, draft.fly - 1);
          break;
        case Faster:
          draft.fly = std::min(int(std::size(rates)) - 1, draft.fly + 1);
          break;
        case Less:
          draft.look = std::max(0, draft.look - 1);
          break;
        case More:
          draft.look = std::min(int(std::size(rates)) - 1, draft.look + 1);
          break;
        case Prev:
          select(scroll - 1);
          break;
        case Next:
          select(scroll + rows);
          break;
        default:
          select(hit.id / 2);
          if (hit.id % 2)
            draft.keys[selected] = items[selected].initial;
          else if (oldCapture != selected)
            capture = selected;
        }
        return;
      }
    return;
  }
  if (e.type != SDL_EVENT_KEY_DOWN)
    return;
  auto key = e.key.key;
  message.clear();
  if (capture >= 0) {
    if (e.key.repeat)
      return;
    if (key == SDLK_ESCAPE) {
      capture = -1;
      return;
    }
    if (key >= SDLK_LCTRL && key <= SDLK_RGUI)
      return;
    bool movement = items[capture].movement;
    bool ctrl = e.key.mod & (SDL_KMOD_CTRL | SDL_KMOD_GUI),
         shift = e.key.mod & SDL_KMOD_SHIFT;
    if (key == SDLK_BACKSPACE && !movement)
      draft.keys[capture] = {};
    else if (!supported(key) || (e.key.mod & SDL_KMOD_ALT) ||
             (movement && (ctrl || shift))) {
      message = movement ? "Choose a single key for camera movement."
                         : "Choose a letter, number, arrow or function key.";
      return;
    } else
      draft.keys[capture] = {key, ctrl, shift};
    capture = -1;
    return;
  }
  if (key == SDLK_UP)
    select(selected - 1);
  if (key == SDLK_DOWN)
    select(selected + 1);
  if (key == SDLK_PAGEUP)
    select(selected - rows);
  if (key == SDLK_PAGEDOWN)
    select(selected + rows);
  if (key == SDLK_HOME)
    select(0);
  if (key == SDLK_END)
    select(int(items.size()) - 1);
  if (e.key.repeat)
    return;
  if (key == SDLK_ESCAPE)
    visible_ = false;
  if (key == SDLK_RETURN || key == SDLK_KP_ENTER) {
    if (e.key.mod & SDL_KMOD_CTRL)
      apply();
    else
      capture = selected;
  }
}
