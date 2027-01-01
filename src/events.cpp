#include "events.hpp"
#include "interface.hpp"
#include <charconv>
#include <iomanip>
#include <sstream>
namespace {
struct Pattern {
  const char *name;
  editor::Record words;
};
const std::vector<Pattern> presets[] = {
    {{"Player in area", {0, 2, 10, 10000, 1, -1, -1, 0}},
     {"Blue team in area", {0, 1, 10, 1, 1, -1, -1, 0}},
     {"Object destroyed", {0, 2, 4, 1, -1, -1, -1, 0}},
     {"Group eliminated", {0, 1, 4, 2, -1, -1, -1, 0}},
     {"Event triggered", {0, 3, 0, 0, -1, -1, -1, 0}}},
    {{"Show objective", {0, 35, 0, 1, 1, -1, -1, 0}},
     {"Complete objective", {0, 14, 0, 1, -1, -1, -1, 0}},
     {"Fail objective", {0, 15, 0, 1, -1, -1, -1, 0}},
     {"Trigger effect", {0, 27, 0, 1, -1, -1, -1, 0}},
     {"Blue wins", {0, 8, 0, -1, -1, -1, -1, 0}},
     {"Red wins", {0, 9, 0, -1, -1, -1, -1, 0}},
     {"Move SSN to group", {0, 25, 0, 1, 2, -1, -1, 0}},
     {"Merge groups", {0, 17, 0, 2, 1, -1, -1, 0}}}};
string description(int kind, const editor::Record &r) {
  if (!kind && r[2] == 10 && r[1] == 2 && r[3] != 10000)
    return "Object in area";
  if (!kind && r[2] == 10 && r[1] == 1 && r[3] != 1)
    return "Group in area";
  for (auto &p : presets[kind])
    if (r[1] == p.words[1] && r[2] == p.words[2])
      return p.name;
  return "Custom";
}
constexpr double tick = 4194304.;
string seconds(uint32_t n) {
  std::ostringstream s;
  s << std::setprecision(9) << n / tick;
  return s.str();
}
} // namespace
void Events::open(editor::Document &d) {
  doc = &d;
  modified = false;
  hits.clear();
  first = 0;
  kind = preset = 0;
  select(0);
}
void Events::select(int i) {
  if (modified) {
    status = "Apply changes or revert first.";
    return;
  }
  index = i;
  rule = i == doc->events() ? editor::EventData{} : doc->eventData(i);
  scroll = 0;
  field = -1;
  status.clear();
  first = std::max(0, std::min(i, std::max(first, i - visible + 1)));
}
bool Events::finish() {
  if (field < 0)
    return true;
  if (!input.empty()) {
    auto end = input.data() + input.size();
    if (field < 2) {
      double v = 0;
      auto parsed = std::from_chars(input.data(), end, v);
      if (parsed.ec != std::errc{} || parsed.ptr != end ||
          !(v >= 0 && v * tick <= UINT32_MAX)) {
        status =
            "Time must be between 0 and 1024 seconds (exclusive upper limit).";
        return false;
      }
      (field ? rule.interval : rule.delay) = uint32_t(std::round(v * tick));
    } else {
      int32_t v = 0;
      auto parsed = std::from_chars(input.data(), end, v);
      if (parsed.ec != std::errc{} || parsed.ptr != end) {
        status = "Enter a signed 32-bit integer.";
        return false;
      }
      records().at((field - 2) / 8)[(field - 2) % 8] = v;
    }
    modified = true;
  }
  field = -1;
  input.clear();
  status.clear();
  return true;
}
void Events::apply() {
  if (!finish())
    return;
  try {
    doc->replaceEventData(index, rule);
    modified = false;
    status = "Applied. Save the mission to keep these edits.";
  } catch (const std::exception &e) {
    status = e.what();
  }
}
void Events::draw(Canvas &c, const Palette &p) {
  hits.clear();
  auto box = [&](int x, int y, int w, int h, uint32_t color) {
    for (int j = std::max(y, 0); j < std::min(y + h, c.h); j++) {
      int l = std::max(0, x), r = std::min(c.w, x + w);
      if (r > l)
        std::fill_n(c.pixels.begin() + size_t(j) * c.w + l, r - l, color);
    }
  };
  auto btn = [&](int x, int y, int w, string text, bool active,
                 std::function<void()> fn) {
    box(x, y, w, 26, active ? p.accent : p.line);
    box(x + 1, y + 1, w - 2, 24, active ? p.active : p.field);
    if (c.width(text) > w - 8) {
      while (!text.empty() && c.width(text + "...") > w - 8)
        text.pop_back();
      text += "...";
    }
    c.text(x + 4, y + 5, text, active ? p.accent : p.text);
    hits.push_back({{x, y, w, 26}, std::move(fn)});
  };
  box(0, 0, c.w, c.h, p.panel);
  c.text(12, 12, "Mission events    " + to_string(doc->events()), p.text, true);
  btn(12, 42, 170, "New event", index == doc->events(),
      [this] { select(doc->events()); });
  visible = std::max(1, (c.h - 130) / 28);
  for (int n = first; n < doc->events() && n < first + visible; ++n)
    btn(12, 74 + (n - first) * 28, 170, "Event " + to_string(n), n == index,
        [this, n] { select(n); });
  c.text(200, 12, "Event " + to_string(index) + (modified ? " *" : ""),
         p.accent, true);
  auto edit = [&](int x, int y, int w, string s, int code) {
    btn(x, y, w, field == code && !input.empty() ? input + "_" : s,
        field == code, [this, code] {
          field = code;
          input.clear();
        });
  };
  const char *modes[] = {"Once", "Repeat", "Startup"};
  btn(200, 42, 132, rule.flags < 3 ? modes[rule.flags] : "Custom flags", false,
      [this] {
        rule.flags = rule.flags < 2 ? rule.flags + 1 : 0;
        modified = true;
      });
  c.text(345, 47, "Delay (s)", p.muted);
  edit(413, 42, 120, seconds(rule.delay), 0);
  c.text(550, 47, "Interval (s)", p.muted);
  edit(635, 42, 120, seconds(rule.interval), 1);
  for (int k : {0, 1})
    btn(200 + 130 * k, 88, 126,
        string(k ? "Actions  " : "Triggers  ") +
            to_string(k ? rule.actions.size() : rule.triggers.size()),
        k == kind, [this, k] {
          kind = k;
          scroll = preset = 0;
        });
  btn(476, 88, 180, presets[kind][preset].name, false,
      [this] { preset = (preset + 1) % int(presets[kind].size()); });
  btn(662, 88, 84, "Add", false, [this] {
    if (records().size() >= 255) {
      status = "Record limit reached.";
      return;
    }
    records().push_back(presets[kind][preset].words);
    modified = true;
    scroll = std::max(0, int(records().size()) - rows);
  });
  c.text(200, 126,
         "Click the schedule or template to cycle. Select a word and type its "
         "new value.",
         p.muted);
  int cell = std::max(44, (c.w - 456) / 8);
  for (int i = 0; i < 8; i++)
    c.text(343 + i * cell, 151, "W" + to_string(i + 1), p.muted);
  rows = std::max(1, (c.h - 252) / 30);
  auto &list = records();
  scroll = std::clamp(scroll, 0, std::max(0, int(list.size()) - rows));
  for (int i = scroll; i < int(list.size()) && i < scroll + rows; i++) {
    int y = 176 + (i - scroll) * 30;
    c.text(200, y + 5, description(kind, list[i]), p.text);
    for (int j = 0; j < 8; j++)
      edit(340 + j * cell, y, cell - 3, to_string(list[i][j]), 2 + 8 * i + j);
    if (i)
      btn(c.w - 112, y, 34, "Up", false, [this, i] {
        std::swap(records()[i], records()[i - 1]);
        modified = true;
      });
    btn(c.w - 74, y, 64, "Remove", false, [this, i] {
      records().erase(records().begin() + i);
      modified = true;
    });
  }
  if (field >= 2)
    c.text(200, c.h - 73,
           "Word " + to_string((field - 2) % 8 + 1) + "    " +
               to_string(list.at((field - 2) / 8)[(field - 2) % 8]) + "    " +
               input,
           p.accent);
  c.text(12, c.h - 36,
         status.empty()
             ? "Esc closes the event editor. Use the mouse wheel to browse."
             : status,
         p.muted);
  btn(c.w - 214, c.h - 43, 96, "Revert", false, [this] {
    modified = false;
    select(index);
  });
  btn(c.w - 110, c.h - 43, 96, "Apply", modified, [this] { apply(); });
}
void Events::event(const SDL_Event &e) {
  if (e.type == SDL_EVENT_TEXT_INPUT && field >= 0 && e.text.text) {
    string s = e.text.text;
    if (input.size() + s.size() <= 20 &&
        s.find_first_not_of("-0123456789.") == string::npos)
      input += s;
  }
  if (e.type == SDL_EVENT_KEY_DOWN) {
    if (e.key.key == SDLK_RETURN) {
      if (e.key.mod & SDL_KMOD_CTRL)
        apply();
      else
        finish();
    }
    if (e.key.key == SDLK_BACKSPACE && !input.empty())
      input.pop_back();
  }
  if (e.type == SDL_EVENT_MOUSE_WHEEL) {
    auto &offset = e.wheel.mouse_x < 190 ? first : scroll;
    int max = e.wheel.mouse_x < 190 ? doc->events() - visible
                                    : int(records().size()) - rows;
    offset = std::clamp(offset + (e.wheel.y > 0 ? -3 : 3), 0, std::max(0, max));
  }
  if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN &&
      e.button.button == SDL_BUTTON_LEFT) {
    SDL_Point pt{int(e.button.x), int(e.button.y)};
    for (auto &hit : hits)
      if (SDL_PointInRect(&pt, &hit.r)) {
        if (finish()) {
          hit.fn();
          hits.clear();
        }
        break;
      }
  }
}
