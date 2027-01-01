#include "icons.hpp"
#include "interface.hpp"
#include "wac.hpp"
#include <charconv>
#ifdef OPENBHD_ENGINE
#include "runtime.hpp"
#endif
using editor::Marker;

size_t Editor::insertMarker(const Marker &m, double x, double y, double z) {
  auto source = &librarySource();
#ifdef OPENBHD_ENGINE
  // Team Sabre maps can lack destination markers. Resolve the real marker
  // records in the installed training map instead of synthesizing defaults.
  editor::Document fallback;
  int type = m.kind == Marker::Waypoint ? 6005 : 6088;
  auto &all = source->objects();
  if (m.kind != Marker::Spawn && !game.empty() &&
      std::none_of(all.begin(), all.end(),
                   [&](auto &o) { return o.type == type && o.partition == 2; })) {
    fallback.loadBytes(bhd::member(game / "localres.pff", "spbhd_00.bms"));
    source = &fallback;
  }
#endif
  auto row = doc.placeMarker(*source, m, x, y, z);
  group.clear();
  placing = -1;
  sel = int(row);
  list = false;
  title();
  return row;
}
void Editor::openMarker() {
  sceneTools.close();
  paint = Paint{};
  markerDialog = true;
  markerPlacing = false;
  markerError.clear();
  marker = Marker{};
  markerField = 0;
  markerReplace = true;
  markerValues = {"1", "4", "", ""};
  brushMode = 0;
  placing = field = -1;
  searching = false;
}
void Editor::armMarker() {
  try {
    auto number = [&](int i, int min, int max) {
      int n = 0;
      auto &s = markerValues[i];
      auto end = s.data() + s.size();
      auto parse = std::from_chars(s.data(), end, n);
      if (parse.ec != std::errc{} || parse.ptr != end || n < min || n > max)
        throw std::runtime_error("Enter a whole number from " + to_string(min) +
                                 " to " + to_string(max));
      return n;
    };
    if (marker.kind == Marker::Spawn)
      marker.slot = number(0, 1, std::min(4, int(doc.starts().size()) + 1));
    if (marker.kind == Marker::Waypoint) {
      marker.route = number(0, 1, 124);
      marker.radius = number(1, 1, 65535);
    }
    if (marker.kind == Marker::Destination) {
      marker.number = number(0, 1, 255);
      for (auto &o : doc.objects())
        if (o.type == 6088 && o.waypoint == marker.number)
          throw std::runtime_error("Destination number already in use");
      marker.effect = wac::latin(markerValues[3].c_str(), "");
      if (marker.effect.size() > 31)
        throw std::runtime_error("Use up to 31 Latin-1 characters");
    }
    if (!markerValues[2].empty())
      marker.heading = number(2, -360, 360);
    markerDialog = false;
    markerPlacing = true;
    notice = "Click the ground to place the marker. Esc cancels.";
  } catch (const std::exception &e) {
    markerError = e.what();
  }
}
void Editor::drawMarker() {
  hits.clear();
  int x = (width - 430) / 2, y = (height - 300) / 2;
  rect(x, y, 430, 300, p.panel);
  frame(x, y, 430, 300, false);
  rect(x + 4, y + 4, 422, 26, p.active);
  drawIcon(*c, "Markers", x + 11, y + 9, p.accent);
  label(x + 35, y + 9, "Place marker", p.accent, true);
  auto btn = [&](int a, int b, int w, string text, string icon, bool active,
                 std::function<void()> call) {
    button(x + a, y + b, w, 24, text, icon, active);
    hits.back().click = std::move(call);
  };
  btn(399, 5, 25, "", "Close", false, [this] { markerDialog = false; });
  for (int i = 0; i < 3; ++i) {
    string name = std::array<string, 3>{"Player start", "Waypoint", "Destination"}[i];
    btn(13 + i * 136, 42, 132, name, "", i == marker.kind, [this, i] {
      marker = Marker{};
      marker.kind = static_cast<Marker::Kind>(i);
      int n = 1;
      if (i == Marker::Destination)
        while (n < 255 &&
               std::any_of(
                   doc.objects().begin(), doc.objects().end(),
                   [&](auto &o) { return o.type == 6088 && o.waypoint == n; }))
          ++n;
      markerValues = {to_string(n), "4", "", ""};
      markerError.clear();
      markerField = 0;
      markerReplace = true;
    });
  }
  auto input = [&](int index, int b, const string &text) {
    label(x + 16, y + b + 4, text, p.text);
    int a = x + 184;
    rect(a, y + b, 229, 25, index == markerField ? p.active : p.field);
    frame(a, y + b, 229, 25, true);
    label(a + 7, y + b + 4, markerValues[index] + (index == markerField ? "_" : ""),
          p.text, false, 214);
    hits.push_back({{a, y + b, 229, 25}, [this, index] {
                      markerField = index;
                      markerReplace = true;
                    }});
  };
  if (marker.kind == Marker::Spawn) {
    input(0, 83, "Player slot");
    auto count = doc.starts().size();
    label(x + 16, y + 121,
          count >= 4 ? "All four slots are in use. Choose a start to move."
                     : "Use slot " + to_string(count + 1) + " to add a player.",
          p.muted);
  } else if (marker.kind == Marker::Waypoint) {
    input(0, 83, "Route");
    input(1, 115, "Arrival radius (m)");
    btn(184, 147, 229, marker.loop ? "Loop route" : "Stop at final waypoint", "",
        marker.loop, [this] { marker.loop = !marker.loop; });
  } else {
    input(0, 83, "Destination number");
    input(3, 115, "Effect name");
  }
  input(2, 180, "Heading (optional)");
  label(x + 15, y + 216,
        markerError.empty() ? "Leave heading blank to keep the original direction."
                            : markerError,
        markerError.empty() ? p.muted : p.accent, false, 400);
  btn(186, 258, 112, "Cancel", "", false, [this] { markerDialog = false; });
  btn(303, 258, 111, "Pick location", "", true, [this] { armMarker(); });
}
void Editor::markerInput(const SDL_Event &e) {
  if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN && e.button.button == SDL_BUTTON_LEFT) {
    SDL_Point pt{int(e.button.x), int(e.button.y)};
    for (auto &hit : hits)
      if (SDL_PointInRect(&pt, &hit.box))
        return hit.click();
  }
  auto &s = markerValues[markerField];
  if (e.type == SDL_EVENT_TEXT_INPUT) {
    string value = e.text.text;
    if (markerField != 3 && value.find_first_not_of("-0123456789") != string::npos)
      return;
    if (markerReplace)
      s.clear();
    markerReplace = false;
    if (s.size() + value.size() <= size_t(markerField == 3 ? 62 : 6))
      s += value;
    return;
  }
  if (e.type != SDL_EVENT_KEY_DOWN)
    return;
  if (e.key.key == SDLK_ESCAPE)
    markerDialog = false;
  if (e.key.key == SDLK_RETURN || e.key.key == SDLK_KP_ENTER)
    return armMarker();
  if (e.key.key == SDLK_TAB) {
    markerField = markerField == 2 ? 0
                  : markerField == 0 && marker.kind != Marker::Spawn
                      ? (marker.kind == Marker::Destination ? 3 : 1)
                      : 2;
    markerReplace = true;
  }
  if (e.key.key == SDLK_BACKSPACE) {
    if (markerReplace)
      s.clear();
    else if (!s.empty()) {
      auto n = s.size() - 1;
      while (n && (s[n] & 0xc0) == 0x80)
        --n;
      s.resize(n);
    }
    markerReplace = false;
  }
}
