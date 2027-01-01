#include "debugger.hpp"
#include "atomic.hpp"
#include "icons.hpp"
#include "interface.hpp"
#include "simulation.hpp"
#include <cstdio>

namespace {
using editor::Record;
string seconds(double d) {
  char txt[32];
  std::snprintf(txt, sizeof(txt), "%.2f", d);
  return txt;
}
string position(double x, double y, double z) {
  return seconds(x) + "    " + seconds(y) + "    " + seconds(z);
}
string describe(const Record &r, bool action) {
  int kind = r[1], op = r[2];
  auto target = to_string(r[3]), value = to_string(r[4]);
  auto unknown = to_string(kind) + "." + to_string(op) + " (" + target + ", " +
                 value + ")";
  if (action) {
    switch (kind) {
    case 1:
    case 19: {
      auto who = (kind == 1 ? "group " : "SSN ") + target;
      return r[4] ? "Send " + who + " to route " + value
                  : "Clear route for " + who;
    }
    case 3:
      if (op == 29 || op == 30)
        return "Group " + target + (op == 29 ? " combat" : " patrol") +
               " speed " + value;
      break;
    case 5:
      if (op >= 1 && op <= 5) {
        const char *ops[] = {" = ", " += ", " -= ", " += ", " -= "};
        return "Variable " + target + ops[op - 1] + (op < 4 ? value : "1");
      }
      break;
    case 7:
      return "Dialogue " + target;
    case 8:
      return "Blue wins";
    case 9:
      return "Red wins";
    case 14:
      return "Complete objective " + target;
    case 15:
      return "Fail objective " + target;
    case 17:
    case 25:
      if (!op)
        return string(kind == 17 ? "Move group " : "Move SSN ") + target +
               " to group " + value;
      break;
    case 27:
      return "Effect " + target;
    case 34:
      return "Reset event " + target;
    case 35:
    case 36:
      return string(r[4] ? "Show " : "Hide ") +
             (kind == 35 ? "objective " : "loss condition ") + target;
    case 40:
      return r[3] ? "Show waypoints" : "Hide waypoints";
    }
    return "Action " + unknown;
  }
  string prefix = r[0] & 1 ? "NOT " : "";
  if (kind == 3)
    return prefix + "Event " + target + " fired";
  if (kind == 4 && op >= 1 && op <= 5) {
    const char *ops[] = {" = ", " < ", " > ", " <= ", " >= "};
    return prefix + "Variable " + target + ops[op - 1] + value;
  }
  if (kind == 7 && op == 36)
    return prefix + "Outside mission boundary for " + target + " s";
  if (kind == 7 && op == 37)
    return prefix + "Satchel in area " + target;
  if (kind == 1 || kind == 2) {
    string who = prefix + (kind == 1 ? "Group " : "SSN ") + target + " ";
    switch (op) {
    case 1:
      return who + "sees group " + value;
    case 2:
      return who + "targets group " + value;
    case 4:
      return who + "dead";
    case 5:
      return who + "has a survivor";
    case 6:
      return who + "lost at least " + value + (kind == 1 ? " members" : " HP");
    case 7:
      return who + "visited route " + value + " point " + to_string(r[5]);
    case 9:
      return who + "all alive";
    case 10:
      return who + "in area " + value;
    case 12:
      return who + (kind == 1 ? "survivors" : "health") + " >= " + value;
    case 13:
      return who + "hit group " + value;
    case 16:
      return who + "sees SSN " + value;
    case 17:
      return who + "hit SSN " + value;
    }
  }
  return prefix + "Condition " + unknown;
}
string phase(const Simulation::Event &e) {
  if (!e.implemented)
    return "Unsupported";
  if (e.triggered)
    return "Fired";
  if (e.latched)
    return "Pending";
  return "Waiting";
}
string ids(const std::array<bool, 8> &mask) {
  string out;
  for (int i = 0; i < 8; ++i)
    if (mask[i])
      out += (out.empty() ? "" : ", ") + to_string(i + 1);
  return out.empty() ? "None" : out;
}
} // namespace
struct Debugger::Panel {
  Simulation sim;
  editor::Document doc;
  fs::path game;
  string code, script, notice;
  std::vector<uint8_t> land;
  bool playing = false, closed = false;
  int start = 1, starts = 1, count = 20, speed = 1, focus = -1, stop = -1,
      ssn = 0;
  int field = 0, eventsTop = 0, logTop = -1, detailTop = 0, frameTick = -1;
  int right = 0, history = 0, inspect = 0, eventRows = 0, logRows = 0,
      detailRows = 0;
  uint64_t last = 0;
  string entry;
  std::vector<uint32_t> frame;
  std::vector<Hit> hits;

  void restart() {
    playing = false;
    sim.begin(game, code, doc, script, land, start);
    frameTick = -1;
    logTop = -1;
    detailTop = 0;
    notice.clear();
  }
  void step(int n) {
    const auto &state = sim.step(n, stop);
    notice.clear();
    logTop = -1;
    if (state.hit || state.ended || state.tick >= 72000)
      playing = false;
    if (state.hit)
      notice = "Breakpoint hit. Event " + to_string(stop) + " fired at " +
               seconds(state.seconds) + " s.";
    else if (state.ended || state.tick >= 72000)
      notice = state.health <= 0 ? "Player died."
               : state.tick >= 72000
                   ? "Time limit reached."
                   : "Mission ended. Result " + to_string(state.result);
  }
  void play() {
    if (!playing && (sim.state().ended || sim.state().tick >= 72000))
      return;
    playing = !playing;
    last = SDL_GetTicks();
    notice.clear();
    field = 0;
  }
  void select(int index) {
    if (index < 0 || index >= doc.events())
      return;
    focus = index;
    detailTop = 0;
    eventsTop =
        std::clamp(eventsTop, std::max(0, focus - eventRows + 1), focus);
  }
  void finish() {
    if (!field)
      return;
    int n = entry.empty() ? 0 : std::stoi(entry);
    if (field == 1) {
      if (n < 1 || n > 600)
        throw std::runtime_error("Enter a tick count between 1 and 600.");
      count = n;
    } else {
      if (n < 1 || n > 65535 ||
          std::count_if(doc.objects().begin(), doc.objects().end(),
                        [n](const auto &o) { return o.id == n; }) != 1 ||
          !sim.watch(n))
        throw std::runtime_error("Enter a unique actor SSN.");
      ssn = n;
    }
    field = 0;
    notice.clear();
  }
  void capture() {
#if SDL_VERSION_ATLEAST(3, 4, 0)
    if (frameTick != sim.state().tick)
      refresh();
    std::unique_ptr<char, decltype(&SDL_free)> dir(
        SDL_GetPrefPath("OpenBHD", "Editor"), SDL_free);
    if (!dir)
      throw std::runtime_error("Cannot locate editor data folder.");
    auto path = fs::u8path(dir.get()) / "captures";
    fs::create_directories(path);
    auto file = path / (code + "-tick-" + to_string(frameTick) + "-" +
                        to_string(SDL_GetTicks()) + ".png");
    if (fs::exists(file))
      throw std::runtime_error("Frame already exists.");
    std::vector<unsigned char> bytes(4 * 1024 * 1024);
    std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)> image(
        SDL_CreateSurfaceFrom(960, 540, SDL_PIXELFORMAT_ARGB8888, frame.data(),
                              960 * 4),
        SDL_DestroySurface);
    std::unique_ptr<SDL_IOStream, decltype(&SDL_CloseIO)> io(
        SDL_IOFromMem(bytes.data(), bytes.size()), SDL_CloseIO);
    if (!image || !io || !SDL_SavePNG_IO(image.get(), io.get(), false))
      throw std::runtime_error("Cannot capture frame.");
    auto n = SDL_TellIO(io.get());
    if (n <= 0 || size_t(n) > bytes.size())
      throw std::runtime_error("Invalid image size.");
    bytes.resize(size_t(n));
    writeAtomic(file, bytes);
    notice = "Saved " + file.u8string();
#endif
  }
  void refresh() {
    frame = sim.capture(960, 540);
    if (frame.size() != 960 * 540)
      throw std::runtime_error("Missing camera image.");
    frameTick = sim.state().tick;
  }
  void input(const SDL_Event &e);
  void render(Canvas &c, const Palette &p);
};
void Debugger::open(const fs::path &game, const string &code,
                    const editor::Document &doc, const string &script,
                    const std::vector<uint8_t> &land) {
  if (game.empty() || code.empty())
    throw std::runtime_error("Open a campaign map before debugging.");
  auto next = std::make_shared<Panel>();
  next->game = game;
  next->code = code;
  next->doc.loadBytes(doc.bytes());
  next->script = script;
  next->land = land;
  next->starts = std::clamp(int(doc.starts().size()), 1, 4);
  next->focus = doc.events() ? 0 : -1;
  next->restart();
  panel = std::move(next);
}
bool Debugger::playing() const { return panel && panel->playing; }
int Debugger::ticks() const { return panel ? panel->sim.state().tick : 0; }
void Debugger::tick() {
  if (!playing())
    return;
  auto now = SDL_GetTicks();
  int n = int(std::min<uint64_t>(5, (now - panel->last) / 50));
  if (!n)
    return;
  panel->last = now - (now - panel->last) % 50;
  try {
    panel->step(n * panel->speed);
  } catch (const std::exception &error) {
    if (!panel->sim.active()) {
      close();
      return;
    }
    panel->playing = false;
    panel->notice = error.what();
  }
}
void Debugger::event(const SDL_Event &e) {
  if (!panel)
    return;
  try {
    panel->input(e);
  } catch (const std::exception &error) {
    panel->notice = error.what();
    panel->playing = false;
    if (!panel->sim.active()) {
      close();
      throw;
    }
  }
  if (panel->closed)
    close();
}
void Debugger::draw(Canvas &c, const Palette &p) {
  if (panel)
    panel->render(c, p);
}
void Debugger::Panel::input(const SDL_Event &e) {
  if (e.type == SDL_EVENT_MOUSE_WHEEL) {
    int delta = int(e.wheel.y) * 3;
    if (e.wheel.mouse_y >= history)
      logTop = std::max(0, logTop - delta);
    else if (e.wheel.mouse_x >= right) {
      if (e.wheel.mouse_y >= inspect)
        detailTop = std::max(0, detailTop - delta);
      else
        eventsTop = std::max(0, eventsTop - delta);
    }
  }
  if (e.type == SDL_EVENT_TEXT_INPUT && field) {
    for (const char *ch = e.text.text; ch && *ch; ++ch)
      if (*ch >= '0' && *ch <= '9' && entry.size() < (field == 1 ? 3u : 5u))
        entry += *ch;
  }
  if (e.type == SDL_EVENT_KEY_DOWN) {
    auto key = e.key.key;
    if (key == SDLK_ESCAPE) {
      if (field)
        field = 0;
      else
        closed = true;
      return;
    }
    if (field) {
      if (key == SDLK_BACKSPACE && !entry.empty())
        entry.pop_back();
      if (key == SDLK_RETURN || key == SDLK_KP_ENTER)
        finish();
      return;
    }
    if (key == SDLK_SPACE && !e.key.repeat)
      play();
    if (!playing) {
      if (key == SDLK_DOWN)
        select(focus + 1);
      if (key == SDLK_UP)
        select(focus - 1);
      if (key == SDLK_F9 && !e.key.repeat)
        stop = stop == focus ? -1 : focus;
      if (key == SDLK_F10 && !sim.state().ended)
        step(1);
    }
  }
  if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN &&
      e.button.button == SDL_BUTTON_LEFT) {
    SDL_Point pt{int(e.button.x), int(e.button.y)};
    for (auto &hit : hits)
      if (SDL_PointInRect(&pt, &hit.box)) {
        hit.click();
        return;
      }
  }
}
void Debugger::Panel::render(Canvas &c, const Palette &p) {
  const auto &s = sim.state();
  hits.clear();
  auto rect = [&](int x, int y, int w, int h, uint32_t color) {
    int a = std::max(0, x), b = std::min(c.w, x + w);
    if (a >= b)
      return;
    for (int row = std::max(0, y); row < std::min(c.h, y + h); ++row)
      std::fill_n(c.pixels.begin() + size_t(row) * c.w + a, b - a, color);
  };
  auto text = [&](int x, int y, string msg, int width, uint32_t color,
                  bool bold = false) {
    if (c.width(msg, bold) > width) {
      while (!msg.empty() && c.width(msg + "...", bold) > width) {
        auto n = msg.size() - 1;
        while (n && (msg[n] & 192) == 128)
          --n;
        msg.resize(n);
      }
      msg += "...";
    }
    c.text(x, y, msg, color, bold);
  };
  auto button = [&](int x, int y, int w, string label,
                    std::function<void()> click, bool on = false,
                    bool enabled = true) {
    rect(x, y, w, 26, on ? p.accent : p.line);
    rect(x + 1, y + 1, w - 2, 24, on ? p.active : p.panel);
    if (label == "Close")
      drawIcon(c, label, x + 5, y + 5, p.text);
    else
      text(x + (w - c.width(label)) / 2, y + 5, label, w - 4,
           enabled ? (on ? p.accent : p.text) : p.muted);
    if (enabled)
      hits.push_back({{x, y, w, 26}, click});
  };
  auto input = [&](int x, int y, int w, int id, string val) {
    rect(x, y, w, 26, field == id ? p.accent : p.line);
    rect(x + 1, y + 1, w - 2, 24, p.field);
    text(x + 6, y + 5, field == id ? entry + "_" : val, w - 10, p.text);
    if (!playing)
      hits.push_back({{x, y, w, 26}, [this, id] {
                        field = id;
                        entry.clear();
                      }});
  };
  const bool ended = s.ended || s.tick >= 72000;
  const bool paused = !playing;
  right = std::min(c.w - 420, c.w * 59 / 100);
  history = c.h - std::clamp(c.h / 5, 142, 230);
  rect(0, 0, c.w, c.h, p.panel);
  rect(0, 0, c.w, 32, p.active);
  drawIcon(c, "Events", 10, 8, p.accent);
  text(35, 8, "Mission debugger     " + code, 300, p.accent, true);
  text(c.w - 304, 8,
       seconds(s.seconds) + " s      Tick " + to_string(s.tick) + "      " +
           (playing ? "Running"
            : ended ? "Stopped"
                    : "Paused"),
       254, p.accent, true);
  button(c.w - 31, 3, 26, "Close", [this] { closed = true; });
  button(
      10, 39, 84, "Start " + to_string(start),
      [this] {
        start = start % starts + 1;
        restart();
      },
      false, paused && starts > 1);
  button(98, 39, 82, "Restart", [this] { restart(); }, false, paused);
  button(
      190, 39, 88, playing ? "Pause" : "Resume", [this] { play(); }, playing,
      !ended);
  button(
      282, 39, 100, "Step 50 ms", [this] { step(1); }, false, paused && !ended);
  text(401, 44, "Ticks", 48, p.text);
  input(447, 39, 55, 1, to_string(count));
  button(
      506, 39, 82, "Advance",
      [this] {
        finish();
        step(count);
      },
      false, paused && !ended);
  button(600, 39, 94, "Speed  " + to_string(speed) + "x", [this] {
    speed = speed == 1 ? 4 : speed == 4 ? 16 : 1;
  });
  text(713, 44, "F9   Breakpoint     F10   Step", c.w - 720, p.muted);
  const int frameW = right - 20, frameH = history - 192;
  const int w = std::min(frameW, frameH * 16 / 9), h = w * 9 / 16;
  rect(10, 76, frameW, frameH, 0x101010);
  if (frameTick != s.tick) {
    try {
      refresh();
    } catch (const std::exception &error) {
      playing = false;
      frame.clear();
      notice = error.what();
    }
  }
  if (frame.size() == 960 * 540)
    for (int y = 0; y < h; y++) {
      auto offset =
          size_t(76 + (frameH - h) / 2 + y) * c.w + 10 + (frameW - w) / 2;
      for (int x = 0; x < w; x++)
        c.pixels.at(offset + x) = frame[(y * 540 / h) * 960 + x * 960 / w];
    }
  int y = history - 109;
  text(10, y + 5, "Watch SSN", 90, p.text);
  input(102, y, 66, 2, ssn ? to_string(ssn) : "");
  button(172, y, 78, "Inspect", [this] { finish(); }, false, paused);
  button(
      254, y, 68, "Clear",
      [this] {
        ssn = field = 0;
        notice.clear();
      },
      false, paused);
#if SDL_VERSION_ATLEAST(3, 4, 0)
  button(
      right - 121, y, 111, "Save frame", [this] { capture(); }, false,
      paused && !frame.empty());
#endif
  rect(10, y + 33, frameW, 69, p.field);
  text(18, y + 39,
       "Player    " + position(s.x, s.y, s.z) + "      HP " +
           to_string(s.health) + "      Carrier " + to_string(s.carrier),
       frameW - 16, p.text);
  auto actor = ssn ? sim.watch(ssn) : std::optional<Simulation::Actor>{};
  if (actor) {
    auto &a = *actor;
    text(18, y + 60,
         "SSN " + to_string(a.id) + "    " + position(a.x, a.y, a.z) +
             (a.alive ? "    Alive" : "    Inactive") +
             (a.health >= 0 ? "    HP " + to_string(a.health) : ""),
         frameW - 16, p.text);
    text(18, y + 81,
         "Team " + to_string(a.team) + "      Group " + to_string(a.group) +
             "      Route " + to_string(a.route) + "      Point " +
             to_string(a.waypoint),
         frameW - 16, p.text);
  } else
    text(18, y + 63, ssn ? "Actor unavailable" : "No actor selected",
         frameW - 16, p.muted);
  const int rw = c.w - right - 10;
  text(right + 4, 76, "Mission events", rw - 10, p.text, true);
  eventRows = std::clamp((history - 254) / 36, 4, 12);
  rect(right, 98, rw, eventRows * 21, p.field);
  eventsTop =
      std::clamp(eventsTop, 0, std::max(0, int(s.events.size()) - eventRows));
  for (int row = 0; row < eventRows; row++) {
    int i = row + eventsTop;
    if (i >= int(s.events.size()))
      break;
    auto &state = s.events[i];
    auto rule = doc.eventData(i);
    int top = 98 + row * 21;
    if (i == focus)
      rect(right, top, rw, 21, p.active);
    uint32_t ink = i == focus ? p.accent : p.text;
    text(right + 7, top + 2, (stop == i ? "B  " : "    ") + to_string(i), 62,
         ink, stop == i);
    text(right + 73, top + 2, phase(state), 110, ink);
    text(right + 190, top + 2,
         to_string(rule.triggers.size()) +
             (rule.triggers.size() == 1 ? " condition, " : " conditions, ") +
             to_string(rule.actions.size()) +
             (rule.actions.size() == 1 ? " action" : " actions"),
         rw - 199, ink);
    hits.push_back({{right, top, rw, 21}, [this, i] { select(i); }});
  }
  y = 104 + eventRows * 21;
  button(
      right, y, 132, "Break on event", [this] { stop = focus; }, stop >= 0,
      paused && focus >= 0);
  button(
      right + 136, y, 60, "Clear", [this] { stop = -1; }, false,
      paused && stop >= 0);
  text(right + 206, y + 5,
       stop < 0 ? "No breakpoint" : "Break at event " + to_string(stop),
       rw - 210, p.muted);
  inspect = y + 32;
  detailRows = (history - inspect - 86) / 19;
  rect(right, inspect, rw, detailRows * 19 + 5, p.field);
  std::vector<std::pair<string, uint32_t>> details;
  if (focus >= 0 && focus < int(s.events.size())) {
    auto &e = s.events[focus];
    auto data = doc.eventData(focus);
    details.push_back({"Event " + to_string(focus) + "     " + phase(e) +
                           "     Delay " + seconds(data.delay / 4194304.) +
                           " s",
                       p.text});
    if (!e.implemented)
      details.push_back({"The interpreter skipped this rule.", p.accent});
    if (e.due >= 0 && e.latched && !e.triggered)
      details.push_back(
          {"Waiting until " + seconds(e.due) + " s or order dispatch.",
           p.text});
    if (e.sampled >= 0)
      details.push_back(
          {"Last tested at " + seconds(e.sampled * .05) + " s", p.muted});
    if (data.triggers.empty())
      details.push_back({"No conditions", p.muted});
    for (size_t i = 0; i < data.triggers.size(); i++) {
      string join = !i ? "" : (data.triggers[i - 1][0] & 2) ? "OR  " : "AND  ";
      string result = i >= e.tests.size() ? "Untested"
                      : e.tests[i] == '1' ? "Pass"
                                          : "Fail";
      details.push_back(
          {join + result + "    " + describe(data.triggers[i], false),
           result == "Fail" ? p.accent : p.text});
    }
    for (auto &a : data.actions)
      details.push_back({"Then    " + describe(a, true), p.text});
  } else
    details.push_back({"No mission events", p.muted});
  detailTop =
      std::clamp(detailTop, 0, std::max(0, int(details.size()) - detailRows));
  for (int i = 0; i < detailRows && detailTop + i < int(details.size()); ++i) {
    auto &line = details[detailTop + i];
    text(right + 7, inspect + 4 + i * 19, line.first, rw - 17, line.second);
  }
  if (int(details.size()) > detailRows)
    rect(right + rw - 4,
         inspect + detailTop * detailRows * 19 / int(details.size()), 3,
         std::max(4, detailRows * detailRows * 19 / int(details.size())),
         p.accent);
  text(right + 4, history - 77, "Objectives", rw - 10, p.text, true);
  const std::array<string, 3> labels = {"Visible", "Complete", "Failed"};
  const std::array<string, 3> values = {ids(s.visible), ids(s.completed),
                                        ids(s.failed)};
  for (int i = 0; i < 3; i++) {
    int x = right + i * rw / 3;
    text(x + 4, history - 53, labels[i], rw / 3 - 6, p.muted);
    text(x + 4, history - 31, values[i], rw / 3 - 6, p.text);
  }
  text(10, history + 4, "Firing history", 135, p.text, true);
  text(145, history + 4, "Choose a row to inspect its event.", 300, p.muted);
  text(c.w - 355, history + 4,
       to_string(s.fired) + " fired     " + to_string(s.unsupported) +
           " unsupported     " + to_string(s.omitted) + " omitted",
       345, p.muted);
  logRows = (c.h - history - 55) / 20;
  int bottom = std::max(0, int(s.log.size()) - logRows);
  logTop = logTop < 0 ? bottom : std::clamp(logTop, 0, bottom);
  rect(10, history + 26, c.w - 20, logRows * 20, p.field);
  for (int row = 0; row < logRows && row + logTop < int(s.log.size()); ++row) {
    auto [tick, i] = s.log[row + logTop];
    int top = history + 26 + row * 20;
    if (i == focus)
      rect(10, top, c.w - 20, 20, p.active);
    text(19, top + 2, seconds(tick * .05) + " s", 84, p.muted);
    text(106, top + 2, "Event " + to_string(i), 90, p.text);
    string actions;
    for (auto &a : doc.eventData(i).actions) {
      actions += (actions.empty() ? "" : ", ") + describe(a, true);
      if (actions.size() > 350)
        break;
    }
    text(202, top + 2, actions, c.w - 222, p.text);
    hits.push_back({{10, top, c.w - 20, 20}, [this, id = i] { select(id); }});
  }
  text(10, c.h - 23,
       notice.empty() ? "Neutral input. Conditions show their last evaluation. "
                        "Space toggles playback."
                      : notice,
       c.w - 20, notice.empty() ? p.muted : p.accent);
}
