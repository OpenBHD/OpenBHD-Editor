#include "areas.hpp"
#include "icons.hpp"
#include "interface.hpp"
#include <charconv>
#include <set>

namespace {
constexpr double unit = 65536.;
constexpr int sidebar = 215, rowH = 28;
enum Action {
  Close = 10,
  New,
  Revert,
  Apply,
  Focus,
  Center,
  Fit,
  Grid,
  Markers,
  Rectangle,
  Boundary,
  Volume,
  Select
};
const char *kind(int k) {
  switch (k) {
  case 0:
    return "Rectangle";
  case 1:
    return "Boundary";
  case 2:
    return "Volume";
  default:
    return "Unknown";
  }
}
int32_t fixedPoint(double x) {
  return int32_t(
      std::clamp(std::round(x * unit), double(INT32_MIN), double(INT32_MAX)));
}
string meters(int32_t x) {
  char buf[40];
  // Five decimal places suffice to round-trip signed 16.16 metres.
  auto r = std::to_chars(buf, buf + sizeof buf, x / unit,
                         std::chars_format::fixed, 5);
  string text(buf, r.ptr);
  while (text.back() == '0')
    text.pop_back();
  if (text.back() == '.')
    text.pop_back();
  return text;
}
void box(Canvas &c, SDL_Rect r, uint32_t color) {
  int l = std::max(0, r.x), right = std::min(c.w, r.x + r.w);
  if (right <= l)
    return;
  for (int y = std::max(0, r.y); y < std::min(c.h, r.y + r.h); ++y)
    std::fill_n(c.pixels.begin() + size_t(y) * c.w + l, right - l, color);
}
} // namespace

void Areas::open(editor::Document &d, View &v) {
  *this = Areas{};
  doc = &d;
  scene = &v;
  map.data = v.data;
  map.land = v.land;
  map.groundMaterial = v.groundMaterial;
  map.water = v.water;
  map.spacing = v.spacing;
  map.top = true;
  map.markers = false;
  load(0);
}
void Areas::center(bool reset) {
  double x = scene->x, y = scene->y;
  double z = scene->ground(x, y);
  row[1] = fixedPoint(x - 5);
  row[2] = fixedPoint(x + 5);
  row[3] = fixedPoint(y - 5);
  row[4] = fixedPoint(y + 5);
  if (reset || row[7] == 2) {
    row[5] = fixedPoint(z - 1);
    row[6] = fixedPoint(z + 4);
  }
  fit();
}
void Areas::fit() {
  double x = (double(row[1]) + row[2]) / (2 * unit);
  double y = (double(row[3]) + row[4]) / (2 * unit);
  map.focus(x, y, map.ground(x, y));
  double extent =
      std::max(double(row[2]) - row[1], double(row[4]) - row[3]) / unit;
  map.distance = std::clamp(extent * 1.45, 24., 500.);
}
void Areas::load(int i) {
  index = i;
  field = -1;
  adding = false;
  input.clear();
  status.clear();
  if (index < doc->areas()) {
    row = doc->area(i);
    first = std::clamp(first, i - visible + 1, i);
    fit();
  } else {
    std::set<int> used;
    for (int n = 0; n < doc->areas(); ++n)
      used.insert(doc->area(n)[0]);
    row = {};
    row[0] = 1;
    while (used.count(row[0]))
      ++row[0];
    center(true);
  }
  original = row;
}
void Areas::choose(int i) {
  if (dirty()) {
    status = "Apply your changes or revert before switching areas.";
    return;
  }
  if (i == doc->areas() && i >= 255) {
    status = "This mission has reached the 255 area limit.";
    return;
  }
  load(i);
  adding = i == doc->areas();
}
bool Areas::finish() {
  if (!input.empty() && field >= 0) {
    const char *end = input.data() + input.size();
    if (field == 0) {
      int n = 0;
      auto r = std::from_chars(input.data(), end, n);
      if (r.ec != std::errc{} || r.ptr != end || n < 1) {
        status = "Enter a positive whole area number.";
        return false;
      }
      row[0] = n;
    } else {
      double x = 0;
      auto r = std::from_chars(input.data(), end, x, std::chars_format::fixed);
      if (r.ec != std::errc{} || r.ptr != end ||
          !(x >= -32768 && std::round(x * unit) <= INT32_MAX)) {
        status = "Enter metres from -32768 to 32767.99998.";
        return false;
      }
      row[field] = fixedPoint(x);
    }
    status.clear();
  }
  field = -1;
  input.clear();
  return true;
}
bool Areas::commitPending() {
  if (!finish())
    return false;
  if (!dirty())
    return true;
  try {
    doc->replaceArea(index, row);
    load(index);
    status = "Area applied. Save the mission to keep it.";
    return true;
  } catch (const std::exception &e) {
    status = e.what();
    return false;
  }
}
void Areas::drawMap(Canvas &c, const Palette &p) {
  const auto &r = viewport;
  if (r.w <= 0 || r.h <= 0)
    return;
  map.draw(c, r.x, r.y, r.w, r.h, *doc, -1);
  double scale = .81 * r.h / map.distance;
  auto east = [&](int32_t n) {
    return r.x + r.w * .5 + (n / unit - map.x) * scale;
  };
  auto north = [&](int32_t n) {
    return r.y + r.h * .5 - (n / unit - map.y) * scale;
  };
  auto clip = [&](double n, int min, int max) {
    return int(std::clamp(n, double(min), double(max)));
  };
  int left = clip(east(row[1]), r.x, r.x + r.w);
  int right = clip(east(row[2]), r.x, r.x + r.w);
  int top = clip(north(row[4]), r.y, r.y + r.h);
  int bottom = clip(north(row[3]), r.y, r.y + r.h);
  if (left >= right || top >= bottom)
    return;
  // Mark only real edges, never the edge of a clipped viewport.
  for (int y = top; y < bottom; ++y)
    for (int x = left; x < right; ++x) {
      auto &pixel = c.pixels[size_t(y) * c.w + x];
      pixel = ((pixel & 0xfefefe) >> 1) + ((pixel & 0xfcfcfc) >> 2) +
              ((pixel & 0xf8f8f8) >> 3) + ((p.accent & 0xf8f8f8) >> 3);
    }
  for (double x : {east(row[1]), east(row[2])})
    if (x >= r.x && x < r.x + r.w - 1)
      box(c, {int(x), top, 2, bottom - top}, p.accent);
  for (double y : {north(row[3]), north(row[4])})
    if (y >= r.y && y < r.y + r.h - 1)
      box(c, {left, int(y), right - left, 2}, p.accent);
}

void Areas::draw(Canvas &c, const Palette &p, bool classic) {
  hits.clear();
  box(c, {0, 0, c.w, c.h}, p.panel);
  box(c, {0, 0, c.w, 32}, classic ? p.active : p.base);
  c.text(12, 8, "Mission areas    " + to_string(doc->areas()), p.text, true);
  c.text(sidebar + 14, 8,
         (index == doc->areas() ? "New area" : "Area " + to_string(row[0])) +
             (dirty() ? " *" : ""),
         p.accent, true);
  auto button = [&](int x, int y, int w, int code, string text,
                    bool active = false, string icon = "",
                    bool enabled = true) {
    bool field = code >= 0 && code <= 6;
    box(c, {x, y, w, 26}, active ? p.accent : p.line);
    box(c, {x + 1, y + 1, w - 2, 24},
        active             ? p.active
        : field && enabled ? p.field
                           : p.panel);
    if (classic && !active) {
      auto edge = (p.panel > 0x808080 ? 0xffffffu : 0x707578u);
      box(c, {x + (field ? 1 : 0), y + (field ? 25 : 0), w - 1, 1}, edge);
      box(c, {x + (field ? w - 1 : 0), y + (field ? 1 : 0), 1, 25}, edge);
    }
    auto ink = !enabled ? p.muted : active ? p.accent : p.text;
    int pad = icon.empty() ? 0 : text.empty() ? 16 : 21;
    int start = field || code >= Select
                    ? 7
                    : std::max(4, (w - c.width(text) - pad) / 2);
    if (pad)
      drawIcon(c, icon, x + start, y + 5, ink);
    int available = w - start - pad - 4;
    while (!text.empty() && c.width(text) > available) {
      if (field)
        text.erase(0, 1);
      else
        text.pop_back();
    }
    c.text(x + start + pad, y + 5, text, ink);
    if (enabled)
      hits.push_back({{x, y, w, 26}, code});
  };
  button(c.w - 32, 3, 26, Close, "", false, "Close");
  box(c, {sidebar, 32, 1, c.h - 32}, p.line);
  button(10, 44, sidebar - 21, New, "New area", index == doc->areas(), "New");
  visible = std::max(1, (c.h - 132) / rowH);
  first = std::clamp(first, 0, std::max(0, doc->areas() - visible));
  for (int n = first; n < doc->areas() && n < first + visible; ++n) {
    auto record = doc->area(n);
    button(10, 78 + (n - first) * rowH, sidebar - 21, Select + n,
           to_string(record[0]) + "    " + kind(record[7]), n == index);
  }
  int x = sidebar + 14;
  auto edit = [&](int i, int l, int t, int w) {
    bool active = field == i;
    string value = i == 0 ? to_string(row[0]) : meters(row[i]);
    if (active)
      value = input.empty() ? value + "_" : input + "_";
    button(l, t, w, i, value, active, "", i < 5 || row[7] == 2);
  };
  c.text(x, 50, "Area number", p.text);
  edit(0, x + 98, 44, 122);
  button(x + 235, 44, 112, Rectangle, "Rectangle", row[7] == 0);
  button(x + 352, 44, 165, Boundary, "Mission boundary", row[7] == 1);
  button(x + 522, 44, 99, Volume, "Volume", row[7] == 2);
  for (int i = 0; i < 3; i++) {
    int a = x + i * 219;
    c.text(a, 83, string(1, "XYZ"[i]) + " min (m)", p.muted);
    c.text(a, 126, string(1, "XYZ"[i]) + " max (m)", p.muted);
    edit(1 + 2 * i, a + 82, 78, 120);
    edit(2 + 2 * i, a + 82, 121, 120);
  }
  button(x, 160, 166, Center, "Use camera center", false, "Top View");
  button(x + 171, 160, 130, Focus, "Focus scene", false, "Focus");
  button(x + 306, 160, 112, Fit, "Fit bounds");
  button(x + 423, 160, 84, Grid, "Grid", map.grid, "Grid");
  button(x + 512, 160, 109, Markers, "Markers", map.markers, "Markers");
  c.text(x, 196,
         "Only volumes check height. Renumbering an area leaves event "
         "references unchanged.",
         p.muted);
  viewport = {x, 221, c.w - x - 14, c.h - 308};
  drawMap(c, p);
  c.text(x, c.h - 78,
         "Drag to set bounds. Middle drag pans the map. Use the wheel to zoom.",
         p.muted);
  box(c, {0, c.h - 55, c.w, 55}, p.base);
  c.text(12, c.h - 35,
         status.empty()
             ? "Tab moves between fields. Ctrl+Enter applies edits. Esc closes."
             : status,
         p.text);
  button(c.w - 253, c.h - 41, 113, Revert, "Revert", false, "Undo");
  button(c.w - 134, c.h - 41, 120, Apply, "Apply", true, "Validate");
}

void Areas::dragTo(int x, int y) {
  if (!drag || viewport.h <= 0 || viewport.w <= 0)
    return;
  x = std::clamp(x, viewport.x, viewport.x + viewport.w - 1);
  y = std::clamp(y, viewport.y, viewport.y + viewport.h - 1);
  auto a = map.point(px, py), b = map.point(x, y);
  if (drag == SDL_BUTTON_MIDDLE) {
    map.x += a.first - b.first;
    map.y += a.second - b.second;
    px = x;
    py = y;
  } else if (std::abs(x - px) >= 2 && std::abs(y - py) >= 2) {
    row[1] = fixedPoint(std::min(a.first, b.first));
    row[2] = fixedPoint(std::max(a.first, b.first));
    row[3] = fixedPoint(std::min(a.second, b.second));
    row[4] = fixedPoint(std::max(a.second, b.second));
    status.clear();
  }
}
bool Areas::event(const SDL_Event &e) {
  if (e.type == SDL_EVENT_WINDOW_FOCUS_LOST)
    drag = 0;
  if (e.type == SDL_EVENT_TEXT_INPUT && field >= 0 && e.text.text) {
    string text = e.text.text;
    if (input.size() + text.size() <= 20 &&
        text.find_first_not_of("-0123456789.") == string::npos)
      input += text;
  }
  if (e.type == SDL_EVENT_KEY_DOWN) {
    auto k = e.key.key;
    if (k == SDLK_ESCAPE)
      return true;
    if (k == SDLK_BACKSPACE && !input.empty())
      input.pop_back();
    if (k == SDLK_TAB) {
      int previous = field, n = row[7] == 2 ? 7 : 5;
      if (finish())
        field =
            previous < 0
                ? 0
                : (previous + n + ((e.key.mod & SDL_KMOD_SHIFT) ? -1 : 1)) % n;
    }
    if (k == SDLK_RETURN || k == SDLK_KP_ENTER) {
      if (e.key.mod & SDL_KMOD_CTRL) {
        if (index == doc->areas())
          adding = true;
        commitPending();
      } else
        finish();
    }
    if (field < 0 && (k == SDLK_UP || k == SDLK_DOWN) && doc->areas())
      choose(std::clamp(index + (k == SDLK_UP ? -1 : 1), 0, doc->areas() - 1));
  }
  if (e.type == SDL_EVENT_MOUSE_WHEEL && e.wheel.y != 0) {
    if (e.wheel.mouse_x < sidebar)
      first = std::clamp(first + (e.wheel.y > 0 ? -3 : 3), 0,
                         std::max(0, doc->areas() - visible));
    else
      map.distance =
          std::clamp(map.distance * std::pow(.85, e.wheel.y), 3., 500.);
  }
  if (e.type == SDL_EVENT_MOUSE_MOTION)
    dragTo(int(e.motion.x), int(e.motion.y));
  if (e.type == SDL_EVENT_MOUSE_BUTTON_UP && e.button.button == drag) {
    dragTo(int(e.button.x), int(e.button.y));
    drag = 0;
  }
  if (e.type != SDL_EVENT_MOUSE_BUTTON_DOWN)
    return false;
  SDL_Point pt{int(e.button.x), int(e.button.y)};
  if (SDL_PointInRect(&pt, &viewport) &&
      (e.button.button == SDL_BUTTON_LEFT ||
       e.button.button == SDL_BUTTON_MIDDLE)) {
    if (finish()) {
      px = pt.x;
      py = pt.y;
      drag = e.button.button;
    }
    return false;
  }
  if (e.button.button != SDL_BUTTON_LEFT)
    return false;
  for (auto &hit : hits) {
    if (!SDL_PointInRect(&pt, &hit.box))
      continue;
    int code = hit.code;
    if (code == Close)
      return true;
    if (code == Revert) {
      load(std::min(index, std::max(0, doc->areas() - 1)));
      break;
    }
    if (!finish())
      break;
    if (code >= Select)
      choose(code - Select);
    else if (code >= Rectangle)
      row[7] = code - Rectangle;
    else if (code == New)
      choose(doc->areas());
    else if (code == Apply) {
      if (index == doc->areas())
        adding = true;
      commitPending();
    } else if (code == Center)
      center(false);
    else if (code == Fit)
      fit();
    else if (code == Markers)
      map.markers = !map.markers;
    else if (code == Grid)
      map.grid = !map.grid;
    else if (code == Focus) {
      fit();
      scene->focus(map.x, map.y, map.z);
      status = "Scene camera centered on the area.";
    } else
      field = code;
    break;
  }
  return false;
}
