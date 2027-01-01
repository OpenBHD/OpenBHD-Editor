#include "profile.hpp"
#include "interface.hpp"
#include "renderer.hpp"
#include "icons.hpp"
#include "mod_project.hpp"
#include <chrono>
#include <cstdio>
#include <numeric>
#include <sstream>

namespace {
using Clock = std::chrono::steady_clock;
std::string decimals(double n) {
  char buffer[64];
  std::snprintf(buffer, sizeof buffer, "%.2f", n);
  return buffer;
}
constexpr int width = 900, height = 592;
constexpr uint32_t chart[] = {0x66956c, 0x4783b9, 0xd99142, 0xaa6fa5,
                              0x49a4aa, 0xc87652, 0xa9ab65};
constexpr const char *stages[] = {"Simulation", "Scene", "HUD"};
constexpr const char *sections[] = {"Setup", "Ground",  "Models", "Occlusion",
                                    "Water", "Effects", "Finish"};
} // namespace
void Profile::open(Editor &e) {
  open(e.view, e.doc, e.sel);
#ifdef OPENBHD_ENGINE
  if (!e.game.empty() && !e.base.empty())
    editor = &e;
#endif
}
void Profile::open(View &scene, const editor::Document &missionDoc, int selection) {
  *this = Profile{};
  view = &scene;
  doc = &missionDoc;
  selected = selection;
  preview = {640, 360, std::vector<uint32_t>(640 * 360)};
}
void Profile::restart() {
  game.reset();
  frames = 0;
  paused = ended = false;
  inspect = -1;
  notice.clear();
  loadMs = 0;
}
void Profile::sample() {
  auto &s = trace[frames];
  s = {};
#ifdef OPENBHD_ENGINE
  if (mission && editor) {
    if (!game) {
      auto begin = Clock::now();
      editor->ensureScript();
      modding::Bytes models;
      if (!editor->path.empty()) {
        auto config = fs::path(editor->path).replace_extension(".mod.json");
        auto blob = fs::path(editor->path).replace_extension(".models");
        if (fs::exists(fs::symlink_status(config)))
          models = modding::compile(editor->path, modding::load(editor->path)).models;
        else if (fs::exists(fs::symlink_status(blob))) {
          if (!fs::is_regular_file(fs::symlink_status(blob)))
            throw std::runtime_error("Invalid models file");
          auto n = fs::file_size(blob);
          if (n > (64u << 20))
            throw std::runtime_error("Models file exceeds 64 MiB");
          models.resize(n);
          if (!std::ifstream(blob, std::ios::binary)
                   .read(reinterpret_cast<char *>(models.data()), n))
            throw std::runtime_error("Could not load models");
        }
      }
      game = std::make_shared<Simulation>();
      game->begin(editor->game, editor->base, *doc, editor->script.content(),
                  view->landBytes(), 1, models, preview::active() == preview::Backend::Vulkan);
      game->render(preview.pixels, 640, 360);
      loadMs = std::chrono::duration<double, std::milli>(Clock::now() - begin).count();
    }
    auto begin = Clock::now();
    game->play({});
    s.sim = std::chrono::duration<double, std::milli>(Clock::now() - begin).count();
    Simulation::RenderTiming t;
    game->render(preview.pixels, 640, 360, &t);
    s.draw = t.draw;
    s.hud = t.hud;
    s.pass = t.pass;
    ++frames;
    ended = game->state().ended;
    return;
  }
#endif
  struct Restore {
    View &v;
    double yaw;
    bool top, split, minimap;
    ~Restore() {
      v.yaw = yaw;
      v.top = top;
      v.split = split;
      v.minimap = minimap;
    }
  } restore{*view, view->yaw, view->top, view->split, view->minimap};
  view->top = view->split = view->minimap = false;
  if (!frames) {
    view->yaw -= 360. / count;
    view->draw(preview, 0, 0, 640, 360, *doc, selected);
  }
  view->yaw = restore.yaw + frames * (360. / count);
  auto start = Clock::now();
  view->draw(preview, 0, 0, 640, 360, *doc, selected);
  s.draw = std::chrono::duration<double, std::milli>(Clock::now() - start).count();
  ++frames;
}
std::string Profile::csv() const {
  std::ostringstream report;
  report.imbue(std::locale::classic());
  report << "frame,mode,target_fps,total_ms,simulation_ms,draw_ms,hud_ms,setup_ms,"
            "ground_ms,models_ms,occlusion_ms,water_ms,effects_ms,finish_ms\n";
  for (int i = 0; i < frames; i++) {
    const auto &s = trace[i];
    report << i + 1 << ',' << (mission ? "mission" : "orbit") << ',' << target << ','
           << s.total() << ',' << s.sim << ',' << s.draw << ',' << s.hud;
    for (double pass : s.pass) {
      report << ',';
      if (mission)
        report << pass;
    }
    report << '\n';
  }
  return report.str();
}
void Profile::draw(Canvas &c, const Palette &p) {
  if (!running())
    return;
  if (sampling())
    try {
      sample();
    } catch (const std::exception &ex) {
      notice = ex.what();
      paused = ended = true;
      game.reset();
    }
  originX = (c.w - width) / 2;
  originY = (c.h - height) / 2;
  auto rect = [&](int x, int y, int w, int h, uint32_t color) {
    int a = std::max(0, x + originX), b = std::min(c.w, x + originX + w);
    if (a >= b)
      return;
    for (int j = std::max(0, y + originY); j < std::min(c.h, y + originY + h); j++)
      std::fill_n(c.pixels.data() + j * c.w + a, b - a, color);
  };
  auto text = [&](int x, int y, const string &s, uint32_t color, bool bold = false) {
    c.text(originX + x, originY + y, s, color, bold);
  };
  auto button = [&](int x, int y, int w, const string &label, bool on = false,
                    bool enabled = true) {
    rect(x, y, w, 26, on ? p.accent : p.line);
    rect(x + 1, y + 1, w - 2, 24, on ? p.active : p.field);
    const auto ink = enabled ? (on ? p.accent : p.text) : p.muted;
    const string icon = label == "Mission" ? "Mission run" : label;
    const int space = w - c.width(label);
    const int pad = space >= 26 && hasIcon(icon) ? 20 : 0;
    if (pad)
      drawIcon(c, icon, originX + x + (space - pad) / 2, originY + y + 5, ink);
    text(x + (space + pad) / 2, y + 5, label, ink);
  };
  rect(0, 0, width, height, p.line);
  rect(1, 1, width - 2, height - 2, p.panel);
  rect(1, 1, width - 2, 34, p.active);
  drawIcon(c, "Benchmark", originX + 11, originY + 10, p.accent);
  text(36, 10, "Performance", p.accent, true);
  string mode = preview::name() + " orbit";
#ifdef OPENBHD_ENGINE
  if (mission)
    mode = game && game->accelerated() ? "Vulkan mission" : "Software mission";
#endif
  text(170, 10, mode + "     640 x 360", p.text);
  button(535, 5, 115, "Editor orbit", !mission);
  button(655, 5, 120, "Mission", mission, bool(editor));
  button(780, 5, 72, to_string(target) + " FPS");
  drawIcon(c, "Close", originX + 874, originY + 10, p.text);
  if (originX >= 0 && originY >= 0)
    for (int j = 0; j < 360; ++j)
      std::copy_n(preview.pixels.data() + 640 * j, 640,
                  c.pixels.data() + (originY + j + 46) * c.w + originX + 12);
  double limit = 1000. / target;
  int over = 0, longest = 0, run = 0, worst = 0;
  std::array<double, count> sorted{};
  for (int i = 0; i < frames; ++i) {
    sorted[i] = trace[i].total();
    if (sorted[i] > sorted[worst])
      worst = i;
    if (sorted[i] > limit) {
      ++over;
      longest = std::max(longest, ++run);
    } else
      run = 0;
  }
  std::sort(sorted.begin(), sorted.begin() + frames);
  double mean =
      frames ? std::accumulate(sorted.begin(), sorted.begin() + frames, 0.) / frames
             : 0.;
  double peak = frames ? sorted[frames - 1] : 0.;
  int y = 48;
  auto row = [&](const string &name, const string &value) {
    text(668, y, name, p.muted);
    text(884 - c.width(value, true), y, value, p.text, true);
    y += 22;
  };
  row(ended             ? "Ended"
      : paused          ? "Paused"
      : frames == count ? "Complete"
                        : "Measuring",
      to_string(frames) + " of " + to_string(count));
  row("Mean", decimals(mean) + " ms");
  row("Median", decimals(frames ? sorted[(frames - 1) / 2] : 0) + " ms");
  row("95th percentile",
      decimals(frames ? sorted[(frames * 95 - 1) / 100] : 0) + " ms");
  row("Peak", decimals(peak) + " ms");
  row("Over budget", to_string(over) + " frames");
  row("Longest run", to_string(longest) + " frames");
  if (baseline)
    row("Mean change", decimals(mean - baseline) + " ms");
  else if (mission)
    row("Load and warmup", decimals(loadMs) + " ms");
  else
    row("Objects", to_string(doc->objects().size()));
  int pick = inspect < 0 ? worst : std::min(inspect, frames - 1);
  y = 235;
  rect(668, 226, 216, 1, p.line);
  text(668, 232, "Frame " + to_string(pick + 1) + (pick == worst ? "   Slowest" : ""),
       p.accent, true);
  y = 256;
  if (mission && frames) {
    auto &s = trace[pick];
    for (int j = 0; j < (passes ? 7 : 3); ++j) {
      double value = passes ? s.pass[j] : j == 0 ? s.sim : j == 1 ? s.draw : s.hud;
      rect(668, y + 4, 9, 9, chart[j]);
      text(685, y, passes ? sections[j] : stages[j], p.muted);
      auto label = decimals(value) + " ms";
      text(884 - c.width(label), y, label, p.text);
      y += 21;
    }
#ifdef OPENBHD_ENGINE
    if (!passes && game) {
      auto &state = game->state();
      y += 10;
      row("Latest tick", to_string(state.tick));
      row("Events fired", to_string(state.fired));
      row("Health", to_string(state.health));
    }
#endif
  } else if (!mission) {
    int totals[4] = {};
    for (auto &o : doc->objects())
      ++totals[o.partition];
    constexpr const char *labels[] = {"Vehicles", "Scenery", "Markers", "People"};
    for (int i = 0; i < 4; i++) {
      row(labels[i], to_string(totals[i]));
      rect(668, y - 4, 216, 3, p.field);
      if (!doc->objects().empty())
        rect(668, y - 4, 216 * totals[i] / int(doc->objects().size()), 3, p.accent);
      y += 7;
    }
  }
  double scale = std::max(limit * 1.15, std::ceil(peak));
  text(12, 417, passes ? "Scene passes" : "Frame time", p.text, true);
  text(140, 417, decimals(limit) + " ms target", p.muted);
  if (frames)
    text(330, 417,
         "Frame " + to_string(pick + 1) + "     " + decimals(trace[pick].total()) +
             " ms",
         p.text);
  text(680, 417, "Click a bar to inspect", p.muted);
  rect(12, 438, 870, 76, p.field);
  for (int i = 0; i < frames; ++i) {
    auto &s = trace[i];
    int x = 16 + i * 12;
    if (i == pick)
      rect(x - 1, 438, 12, 76, p.line);
    double sum = 0;
    for (int j = 0; j < (passes ? 7 : 3); ++j) {
      double value = passes ? s.pass[j] : j == 0 ? s.sim : j == 1 ? s.draw : s.hud;
      int before = int(sum * 74 / scale);
      sum += value;
      int after = int(sum * 74 / scale);
      rect(x, 513 - after, 10, std::max(0, after - before),
           mission ? chart[j] : p.accent);
    }
  }
  rect(12, 513 - int(limit * 74 / scale), 870, 1, p.muted);
  text(12, 522,
       notice.empty() ? "Space   Pause       Left and right   Inspect       Esc   Close"
                      : notice.substr(0, 100),
       p.muted);
  button(12, 553, 110, passes ? "Frame stages" : "Scene passes", passes, mission);
  button(127, 553, 92, "Slowest");
  button(224, 553, 119, "Set baseline", baseline > 0, frames > 0);
  button(348, 553, 112, "Copy CSV", false, frames > 0);
  button(610, 553, 86, paused ? "Resume" : "Pause", false, !ended && frames < count);
  button(703, 553, 86, "Run again");
  button(796, 553, 86, "Close");
  if (sampling()) {
    SDL_Event tick{};
    tick.type = SDL_EVENT_WINDOW_EXPOSED;
    if (!SDL_PushEvent(&tick))
      paused = true;
  }
}
void Profile::event(const SDL_Event &e) {
  if (!running())
    return;
  SDL_Keycode k = 0;
  if (e.type == SDL_EVENT_KEY_DOWN && !e.key.repeat)
    k = e.key.key;
  if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN && e.button.button == SDL_BUTTON_LEFT) {
    int x = int(e.button.x) - originX, y = int(e.button.y) - originY;
    if (y >= 0 && y < 35) {
      if (x >= 864 && x < 900)
        k = SDLK_ESCAPE;
      if (x >= 780 && x < 852)
        k = SDLK_T;
      if (x >= 535 && x < 650)
        k = SDLK_O;
      if (x >= 655 && x < 775)
        k = SDLK_M;
    }
    if (y >= 438 && y < 514 && x >= 16 && x < 16 + frames * 12)
      inspect = (x - 16) / 12;
    if (y >= 553 && y < 579) {
      if (x >= 12 && x < 122)
        k = SDLK_P;
      if (x >= 127 && x < 219)
        k = SDLK_S;
      if (x >= 224 && x < 343)
        k = SDLK_B;
      if (x >= 348 && x < 460)
        k = SDLK_C;
      if (x >= 610 && x < 696)
        k = SDLK_SPACE;
      if (x >= 703 && x < 789)
        k = SDLK_R;
      if (x >= 796 && x < 882)
        k = SDLK_ESCAPE;
    }
  }
  if (k == SDLK_ESCAPE) {
    *this = Profile{};
    return;
  }
  if (k == SDLK_SPACE && frames < count && !ended)
    paused = !paused;
  if (k == SDLK_R)
    restart();
  if (k == SDLK_T)
    target = target == 60 ? 120 : target == 120 ? 144 : target == 144 ? 30 : 60;
  if (k == SDLK_P && mission)
    passes = !passes;
  if (k == SDLK_S)
    inspect = -1;
  if ((k == SDLK_LEFT || k == SDLK_RIGHT) && frames) {
    if (inspect < 0)
      inspect =
          int(std::max_element(trace.begin(), trace.begin() + frames,
                               [](auto &a, auto &b) { return a.total() < b.total(); }) -
              trace.begin());
    inspect = std::clamp(inspect + (k == SDLK_LEFT ? -1 : 1), 0, frames - 1);
  }
  if (k == SDLK_B && frames) {
    baseline = 0;
    for (int i = 0; i < frames; i++)
      baseline += trace[i].total() / frames;
    notice = "Mean pinned at " + decimals(baseline) + " ms. Run again to compare.";
  }
  if (k == SDLK_C && frames)
    notice = SDL_SetClipboardText(csv().c_str()) ? "Copied frame timings."
                                                 : "Clipboard unavailable.";
  if ((k == SDLK_M && editor && !mission) || (k == SDLK_O && mission)) {
    mission = !mission;
    passes = false;
    baseline = 0;
    restart();
  }
}
