#include "appearance.hpp"
#include "atomic.hpp"
#include "interface.hpp"
#include <cstdio>
#include <iomanip>
#include <sstream>

namespace {
const char *const names[] = {"Graphite",  "Maritime",      "Woodland",
                             "Limestone", "Classic light", "Classic dark"};
const char *const keys[] = {"name", "surface", "field", "accent"};
string hexColor(uint32_t value) {
  char out[10];
  std::snprintf(out, sizeof out, "%06X", unsigned(value) & 0xffffff);
  return out;
}
double light(uint32_t rgb) {
  auto linear = [](uint32_t v) {
    double f = (v & 255) / 255.;
    return f <= .04045 ? f / 12.92 : std::pow((f + .055) / 1.055, 2.4);
  };
  return .2126 * linear(rgb >> 16) + .7152 * linear(rgb >> 8) +
         .0722 * linear(rgb);
}
double ratio(uint32_t a, uint32_t b) {
  double x = light(a) + .05, y = light(b) + .05;
  return std::max(x, y) / std::min(x, y);
}
uint32_t blend(uint32_t a, uint32_t b, int pct) {
  auto channel = [&](int s) {
    return ((((a >> s) & 255) * (100 - pct) + ((b >> s) & 255) * pct) / 100)
           << s;
  };
  return channel(16) | channel(8) | channel(0);
}
bool isHex(const string &s) {
  return s.find_first_not_of("0123456789abcdefABCDEF") == string::npos;
}
uint32_t color(const string &s) { return uint32_t(std::stoul(s, nullptr, 16)); }
} // namespace
void Appearance::choose(int index) {
  slot = -1;
  choice = index;
  focus = -1;
  status.clear();
  const auto p = colors[index];
  values = {names[index], hexColor(p.panel), hexColor(p.field),
            hexColor(p.accent)};
}
bool Appearance::valid() const {
  if (values[0].empty() || values[0].size() > 32 ||
      values[0].find_first_not_of(' ') == string::npos)
    return false;
  for (unsigned char ch : values[0])
    if (ch < 32 || ch == 127)
      return false;
  for (int i = 1; i < 4; i++)
    if (values[i].size() != 6 || !isHex(values[i]))
      return false;
  auto surface = color(values[1]), field = color(values[2]),
       accent = color(values[3]);
  uint32_t text = light(surface) < .18 ? 0xf2f4f6 : 0x161b21;
  return ratio(surface, text) >= 4.5 && ratio(field, text) >= 4.5 &&
         ratio(surface, accent) >= 3;
}
Palette Appearance::preview() const {
  if (choice < 6)
    return colors[choice];
  if (!valid())
    return colors[0];
  auto s = color(values[1]), f = color(values[2]), a = color(values[3]);
  uint32_t t = light(s) < .18 ? 0xf2f4f6 : 0x161b21;
  return {f, s, f, t, blend(s, t, 72), a, blend(s, t, 16), blend(s, a, 20)};
}
string Appearance::json() const {
  std::ostringstream out;
  out << "{";
  for (int i = 0; i < 4; ++i)
    out << (i ? ", " : "") << std::quoted(keys[i]) << ": "
        << std::quoted((i ? "#" : "") + values[i]);
  return out.str() + "}\n";
}
// Bounded, flat JSON object with four named string fields.
bool Appearance::parse(const string &data) {
  if (data.size() > 4096)
    return false;
  auto draft = values;
  std::istringstream in(data);
  auto take = [&](char c) { return (in >> std::ws).get() == c; };
  auto literal = [&](string &out) {
    if ((in >> std::ws).peek() != '"')
      return false;
    return bool(in >> std::quoted(out));
  };
  if (!take('{'))
    return false;
  unsigned seen = 0;
  for (int i = 0; i < 4; ++i) {
    string k, v;
    if ((i && !take(',')) || !literal(k) || !take(':') || !literal(v))
      return false;
    unsigned index = 0;
    while (index < 4 && k != keys[index])
      ++index;
    if (index >= 4 || (seen & (1u << index)))
      return false;
    seen |= 1u << index;
    if (index && (v.empty() || v.front() != '#'))
      return false;
    draft[index] = v.substr(index ? 1 : 0);
  }
  if (!take('}') || !(in >> std::ws).eof())
    return false;
  std::swap(values, draft);
  if (!valid()) {
    std::swap(values, draft);
    return false;
  }
  choice = 6;
  slot = -1;
  focus = -1;
  return true;
}
void Appearance::select(int i) {
  if (i < 0 || i >= int(saved.size()))
    return;
  slot = i;
  choice = 6;
  focus = -1;
  values = saved[i];
  status.clear();
}
void Appearance::remove() {
  if (slot < 0)
    return;
  saved.erase(saved.begin() + slot);
  changed = true;
  choose(0);
  status = "Theme removed. Apply to keep the change.";
}
// Commit the library and its current selection in one file.
void Appearance::store() {
  if (file.empty())
    throw std::runtime_error("No settings directory");
  string data = std::to_string(slot) + "\n";
  Appearance encoder;
  for (const auto &item : saved) {
    encoder.values = item;
    data += encoder.json();
  }
  writeAtomic(file, data);
}
Palette Appearance::load(int theme, const fs::path &prefs) {
  changed = false;
  saved.clear();
  file =
      prefs.empty() ? fs::path{} : prefs.parent_path() / "custom-themes.jsonl";
  int last = 0;
  std::error_code ec;
  auto source = file;
  if (!prefs.empty() && !fs::exists(file, ec))
    source = prefs.parent_path() / "custom-theme.json";
  if (!prefs.empty() && fs::is_regular_file(fs::symlink_status(source, ec)) &&
      fs::file_size(source, ec) <= 32780) {
    std::ifstream f(source, std::ios::binary);
    if (source == file)
      f >> last;
    string row;
    while (saved.size() < 8 && std::getline(f, row)) {
      if (parse(row))
        saved.push_back(values);
    }
  }
  choose(theme >= 0 && theme < 6 ? theme : 0);
  if (theme == 6 && !saved.empty())
    select(std::clamp(last, 0, int(saved.size()) - 1));
  return preview();
}
void Appearance::open(int theme, const Palette &current,
                      const fs::path &prefs) {
  load(theme, prefs);
  if (theme == 6 && choice != 6) {
    choice = 6;
    values = {"Custom", hexColor(current.panel), hexColor(current.field),
              hexColor(current.accent)};
  }
  active = true;
}
void Appearance::draw(Canvas &c, Palette &) {
  x = (c.w - 516) / 2;
  y = (c.h - 462) / 2;
  auto p = preview();
  auto box = [&](int a, int b, int w, int h, uint32_t rgb) {
    for (int row = std::max(0, y + b); row < std::min(c.h, y + b + h); ++row) {
      int first = std::max(0, x + a), end = std::min(c.w, x + a + w);
      if (first < end)
        std::fill_n(c.pixels.begin() + size_t(row) * c.w + first, end - first,
                    rgb);
    }
  };
  auto button = [&](int a, int b, int w, const string &text, bool on) {
    box(a, b, w, 29, on ? p.accent : p.line);
    box(a + 1, b + 1, w - 2, 27, on ? p.active : p.panel);
    c.text(x + a + (w - c.width(text)) / 2, y + b + 6, text,
           on ? p.accent : p.text);
  };
  box(0, 0, 516, 462, p.line);
  box(1, 1, 514, 460, p.panel);
  box(1, 1, 514, 32, p.field);
  c.text(x + 14, y + 8, "Appearance", p.text, true);
  c.text(x + 489, y + 8, "×", p.text, true);
  for (int i = 0; i < 6; i++) {
    int a = 16 + (i % 3) * 163, b = 45 + (i / 3) * 37;
    button(a, b, 157, names[i], choice == i);
    box(a + 6, b + 7, 5, 15, colors[i].accent);
  }
  c.text(x + 16, y + 120, "Saved themes", p.text, true);
  c.text(x + 143, y + 120, "Left and right to select, Delete to remove",
         p.muted);
  for (int i = 0; i < 8; i++) {
    int a = 16 + 122 * (i % 4), b = 145 + 34 * (i / 4);
    if (i >= int(saved.size())) {
      box(a, b, 116, 29, p.field);
      c.text(x + a + 53, y + b + 6, std::to_string(i + 1), p.muted);
      continue;
    }
    auto label = saved[i][0];
    while (!label.empty() && c.width(label) > 84) {
      auto pos = label.size() - 1;
      while (pos && (uint8_t(label[pos]) & 192) == 128)
        --pos;
      label.erase(pos);
    }
    button(a, b, 116, label, slot == i);
    box(a + 6, b + 7, 5, 15, color(saved[i][3]));
  }
  c.text(x + 16, y + 217, "Custom theme", p.text, true);
  for (int i = 0; i < 4; i++) {
    int a = 16 + (i % 2) * 246, b = 243 + (i / 2) * 39;
    string label = keys[i];
    label[0] = char(label[0] - 32);
    c.text(x + a, y + b + 5, label, p.muted);
    box(a + 64, b, 172, 28, focus == i ? p.accent : p.line);
    box(a + 65, b + 1, 170, 26, p.field);
    auto value = (i ? "#" : "") + values[i] + (focus == i ? "_" : "");
    while (!value.empty() && c.width(value) > 150)
      value.erase(0, 1);
    c.text(x + a + 71, y + b + 5, value, p.text);
    if (i && values[i].size() == 6 && isHex(values[i]))
      box(a + 209, b + 5, 19, 18, color(values[i]));
  }
  button(16, 328, 142, "Paste theme JSON", false);
  button(166, 328, 142, "Copy theme JSON", false);
  c.text(x + 16, y + 373,
         status.empty()
             ? "Use six hex digits per color. Changes preview immediately."
             : status,
         p.muted);
  button(16, 414, 113, "New copy", false);
  if (slot >= 0)
    button(136, 414, 110, "Remove", false);
  button(298, 414, 97, "Cancel", false);
  button(403, 414, 97, "Apply", true);
}
bool Appearance::event(const SDL_Event &e, int &theme, Palette &current) {
  if (!active)
    return false;
  auto apply = [&]() {
    if (choice == 6) {
      if (!valid()) {
        status = "Check the name, colors and text contrast.";
        return;
      }
      if (slot < 0 && saved.size() >= 8) {
        status = "Remove a saved theme to make room.";
        return;
      }
      for (int i = 0; i < int(saved.size()); ++i)
        if (slot != i && values[0] == saved[i][0]) {
          status = "Choose a different theme name.";
          return;
        }
    }
    if (choice == 6 || changed) {
      try {
        auto draft = *this;
        if (choice == 6) {
          if (slot < 0) {
            draft.slot = int(saved.size());
            draft.saved.push_back(values);
          } else
            draft.saved[slot] = values;
        }
        draft.store();
      } catch (const std::exception &) {
        status = "Cannot save the custom theme.";
        return;
      }
    }
    current = preview();
    theme = choice;
    active = false;
  };
  if (e.type == SDL_EVENT_KEY_DOWN) {
    switch (e.key.key) {
    case SDLK_ESCAPE:
      active = false;
      break;
    case SDLK_RETURN:
      apply();
      break;
    case SDLK_LEFT:
    case SDLK_RIGHT:
      if (!saved.empty()) {
        int n = int(saved.size());
        if (slot < 0)
          select(e.key.key == SDLK_LEFT ? n - 1 : 0);
        else
          select((slot + (e.key.key == SDLK_LEFT ? n - 1 : 1)) % n);
      }
      break;
    case SDLK_DELETE:
      if (focus < 0 && !e.key.repeat)
        remove();
      break;
    case SDLK_TAB:
      focus = (focus + 1) % 4;
      replace = true;
      break;
    case SDLK_BACKSPACE:
      if (focus >= 0 && !values[focus].empty()) {
        auto &s = values[focus];
        auto pos = s.size() - 1;
        while (pos && (uint8_t(s[pos]) & 192) == 128)
          --pos;
        s.erase(pos);
        choice = 6;
        replace = false;
        status.clear();
      }
      break;
    }
  }
  if (e.type == SDL_EVENT_TEXT_INPUT && focus >= 0 && e.text.text) {
    string part = e.text.text;
    auto &s = values[focus];
    if ((!focus || isHex(part)) &&
        (replace ? 0 : s.size()) + part.size() <= (focus ? 6u : 32u)) {
      if (replace)
        s.clear();
      s += part;
      replace = false;
      choice = 6;
      status.clear();
    }
  }
  if (e.type != SDL_EVENT_MOUSE_BUTTON_DOWN ||
      e.button.button != SDL_BUTTON_LEFT)
    return true;
  int a = int(e.button.x) - x, b = int(e.button.y) - y;
  auto hit = [&](int l, int t, int w) {
    return a >= l && a < l + w && b >= t && b < t + 29;
  };
  focus = -1;
  if (hit(478, 2, 35) || hit(298, 414, 97))
    active = false;
  if (hit(403, 414, 97))
    apply();
  for (int i = 0; i < 6; i++)
    if (hit(16 + (i % 3) * 163, 45 + (i / 3) * 37, 157))
      choose(i);
  for (int i = 0; i < 4; i++)
    if (hit(80 + (i % 2) * 246, 243 + (i / 2) * 39, 172)) {
      focus = i;
      replace = true;
      status = "Type a replacement value.";
    }
  if (hit(166, 328, 142))
    status = valid() && SDL_SetClipboardText(json().c_str())
                 ? "Theme copied."
                 : "Check your colors and clipboard.";
  if (hit(16, 328, 142)) {
    char *s = SDL_GetClipboardText();
    bool ok = s && SDL_strlen(s) <= 4096 && parse(s);
    SDL_free(s);
    status = ok ? "Theme imported. Apply to save."
                : "Copy a valid theme JSON object first.";
  }
  for (int i = 0; i < int(saved.size()); i++)
    if (hit(16 + 122 * (i % 4), 145 + 34 * (i / 4), 116))
      select(i);
  if (hit(16, 414, 113)) {
    slot = -1;
    choice = 6;
    focus = 0;
    replace = true;
    values[0] = "Custom " + std::to_string(saved.size() + 1);
    status = "Type a name for the copy.";
  }
  if (hit(136, 414, 110))
    remove();
  return true;
}
