#include "preview_play.hpp"
#include "interface.hpp"
#include "icons.hpp"
#include "renderer.hpp"
#include "mod_project.hpp"
#include <cstring>
#include <cstdio>

void PlaySession::startAt(Editor &editor, int slot) {
  if (editor.game.empty() || editor.base.empty())
    throw std::runtime_error("Load a campaign map or its saved copy first.");
  editor.ensureScript();
  modding::Bytes models;
  if (!editor.path.empty()) {
    auto config = fs::path(editor.path).replace_extension(".mod.json");
    auto compiled = fs::path(editor.path).replace_extension(".models");
    if (fs::exists(fs::symlink_status(config))) {
      models = modding::compile(editor.path, modding::load(editor.path)).models;
    } else if (fs::exists(fs::symlink_status(compiled))) {
      if (!fs::is_regular_file(fs::symlink_status(compiled)))
        throw std::runtime_error("Invalid model sidecar");
      const auto size = fs::file_size(compiled);
      if (size > (64u << 20))
        throw std::runtime_error("Invalid model sidecar");
      models.resize(size);
      if (!std::ifstream(compiled, std::ios::binary)
               .read(reinterpret_cast<char *>(models.data()), models.size()))
        throw std::runtime_error("Cannot read model sidecar");
    }
  }
  game.begin(editor.game, editor.base, editor.doc, editor.script.content(),
             editor.view.landBytes(), slot, models, preview::active() == preview::Backend::Vulkan);
  game.clearPreview(clear);
  fpsStart = 0;
  fps = rendered = 0;
  game.enableAudio();
  game.pauseAudio(muted);
  release();
  frameTick = -1;
  start = slot;
  paused = false;
  issue.clear();
}
void PlaySession::capture(bool on) {
  if (captured == on)
    return;
  if (!playMouse(on) && on) {
    issue = "Mouse capture unavailable. Use the cursor keys to look.";
    return;
  }
  captured = on;
}
void PlaySession::screen(bool on) {
  if (on == full)
    return;
  release();
  if (playFullscreen(on))
    full = on;
  else
    issue = "Cannot change the display mode.";
}
void PlaySession::release() {
  capture(false);
  held = pressed = aim = false;
  dx = dy = 0;
  down.clear();
  pending.clear();
}
void PlaySession::open(Editor &editor, bool fullscreen) {
  startAt(editor, 1);
  suspendAuxiliary();
  screen(fullscreen);
}
void PlaySession::close() {
  release();
  screen(false);
  game.stop();
  frameTick = -1;
  std::vector<uint32_t>().swap(frame);
}
void PlaySession::pause(bool on) {
  paused = on;
  fpsStart = 0;
  game.pauseAudio(on || muted);
  release();
}
void PlaySession::step(double seconds) {
  auto axis = [&](SDL_Keycode a, SDL_Keycode b) {
    return int(down.count(a)) - int(down.count(b));
  };
  Simulation::Input input;
  input.seconds = std::clamp(seconds, .001, .25);
  input.forward = axis(SDLK_W, SDLK_S);
  input.right = axis(SDLK_D, SDLK_A);
  input.lean = axis(SDLK_E, SDLK_Q);
  input.held = held;
  input.pressed = pressed;
  input.sight = aim;
  input.yaw = std::clamp(dx + axis(SDLK_RIGHT, SDLK_LEFT) * 60. * input.seconds, -90., 90.);
  input.pitch = std::clamp(dy + axis(SDLK_UP, SDLK_DOWN) * 40. * input.seconds, -65., 65.);
  dx = dy = 0;
  pressed = false;
  if (!pending.empty()) {
    input.action = pending.front();
    pending.pop_front();
  }
  try {
    game.play(input);
  } catch (...) {
    close();
    throw;
  }
  if (game.state().ended) {
    // Allow closing dialogue and one-shot effects to finish.
    paused = !game.closing();
    release();
  }
}
void PlaySession::advance(double seconds) {
  if (!playing())
    return;
  try {
    if (game.state().ended) {
      game.advanceEnd(seconds);
      frameTick = -1;
    } else {
      step(seconds);
    }
  } catch (const std::exception &e) {
    showError(e.what());
  }
}
void PlaySession::event(Editor &editor, const SDL_Event &e) {
  if (e.type == SDL_EVENT_WINDOW_FOCUS_LOST || e.type == SDL_EVENT_WINDOW_MINIMIZED) {
    pause(true);
    return;
  }
  if (e.type == SDL_EVENT_KEY_UP) {
    down.erase(e.key.key);
    return;
  }
  if (e.type == SDL_EVENT_KEY_DOWN) {
    if (e.key.repeat)
      return;
    auto k = e.key.key;
    if (k == SDLK_ESCAPE) {
      if (captured)
        pause(true);
      else
        close();
      return;
    }
    if (k == SDLK_F5 && (e.key.mod & SDL_KMOD_SHIFT)) {
      close();
      return;
    }
    if (k == SDLK_F11) {
      screen(!full);
      return;
    }
    if (k == SDLK_F6) {
      startAt(editor, start);
      return;
    }
    if (game.state().ended && !game.closing())
      return;
    if (k == SDLK_PAUSE || k == SDLK_P) {
      pause(!paused);
      return;
    }
    if (paused) {
      if (k == SDLK_F10 && !game.state().ended)
        step();
      return;
    }
    if (game.state().ended) return;
    down.insert(k);
    static const std::pair<SDL_Keycode, const char *> actions[] = {
        {SDLK_SPACE, "jump"}, {SDLK_X, "stand"},  {SDLK_C, "crouch"},
        {SDLK_Z, "prone"},    {SDLK_R, "reload"}, {SDLK_N, "night"},
        {SDLK_1, "primary"},  {SDLK_2, "charge"}, {SDLK_3, "detonator"},
        {SDLK_F, "use"},      {SDLK_G, "mount"},  {SDLK_B, "board"},
        {SDLK_V, "view"}};
    for (auto &entry : actions)
      if (k == entry.first && pending.size() < 12)
        pending.emplace_back(entry.second);
  }
  if (e.type == SDL_EVENT_MOUSE_MOTION && captured) {
    auto speed = editor.bindings.look() * (aim ? .045 : .12);
    dx += e.motion.xrel * speed;
    dy -= e.motion.yrel * speed;
  }
  if (e.type == SDL_EVENT_MOUSE_BUTTON_UP) {
    if (e.button.button == SDL_BUTTON_LEFT)
      held = false;
    if (e.button.button == SDL_BUTTON_RIGHT)
      aim = false;
  }
  if (e.type != SDL_EVENT_MOUSE_BUTTON_DOWN)
    return;
  if (captured) {
    if (e.button.button == SDL_BUTTON_LEFT)
      held = pressed = true;
    if (e.button.button == SDL_BUTTON_RIGHT)
      aim = true;
    return;
  }
  SDL_Point pos{int(e.button.x), int(e.button.y)};
  if (e.button.button != SDL_BUTTON_LEFT)
    return;
  for (auto &h : editor.hits)
    if (SDL_PointInRect(&pos, &h.box)) {
      h.click();
      return;
    }
  if (SDL_PointInRect(&pos, &viewport) && !game.state().ended) {
    pause(false);
    capture(true);
  }
}

void PlaySession::draw(Editor &a) {
  const int w = a.width, h = a.height;
  auto &c = *a.c;
  auto &p = a.p;
  viewport = {};
  if (w <= 225 || h <= 74)
    return;
  const auto &s = game.state();
  bool chrome = !full || paused || s.ended;
  a.rect(0, 0, w, h, p.base);
  const int left = full ? 0 : 225, top = full ? 0 : 43, bottom = full ? 0 : 31;
  viewport = {left, top, std::max(1, w - left), std::max(1, h - top - bottom)};
  auto [x, y, vw, vh] = viewport;
  double scale = game.accelerated() ? std::min({1., 1920. / vw, 1080. / vh})
                                    : std::min({1., 1280. / vw, 800. / vh});
  int rw = std::max(64, int(vw * scale)), rh = std::max(64, int(vh * scale));
  if (s.tick != frameTick || rw != frameWidth || rh != frameHeight) {
    game.render(frame, rw, rh);
    const auto now = SDL_GetTicks();
    if (!fpsStart) {
      rendered = 0;
      fpsStart = now;
    } else {
      ++rendered;
    }
    if (now - fpsStart >= 1000) {
      fps = int(rendered * 1000. / (now - fpsStart) + .5);
      fpsStart = now;
      rendered = 0;
    }
    frameTick = s.tick;
    frameWidth = rw;
    frameHeight = rh;
  }
  for (int j = 0; j < vh; ++j) {
    auto src = frame.data() + size_t(j) * rh / vh * rw;
    auto dest = c.pixels.data() + size_t(j + y) * w + x;
    if (vw == rw)
      std::copy_n(src, rw, dest);
    else
      for (int i = 0; i < vw; ++i)
        dest[i] = src[size_t(i) * rw / vw];
  }
  if (!chrome)
    return;
  auto text = [&](int px, int py, const string &label, bool emphasis = false,
                  int limit = 0) {
    a.label(px, py, label, emphasis ? p.accent : p.text, emphasis, limit);
  };
  auto control = [&](int x, int y, int width, string label, string icon, auto fn,
                     bool on = false, bool enabled = true) {
    a.button(x, y, width, 29, label, icon, on, enabled);
    if (enabled)
      a.hits.back().click = fn;
  };
  a.rect(0, 0, w, 42, p.panel);
  a.rect(0, 41, w, 1, p.line);
  drawIcon(c, "Playtest", 12, 12, p.accent);
  text(36, 12, "Playtest", true);
  if (w > 700)
    text(110, 12, a.base + "   " + a.doc.title(), false, w - 665);
  control(
      w - 540, 6, 103, paused ? "Resume" : "Pause", paused ? "Playtest" : "Pause",
      [this] { pause(!paused); }, paused, !s.ended || game.closing());
  control(
      w - 431, 6, 90, "Step", "Step", [this] { step(); }, false, paused && !s.ended);
  control(w - 335, 6, 105, "Restart", "Restart", [this, &a] { startAt(a, start); });
  control(w - 224, 6, 121, full ? "Window" : "Fullscreen", "Fullscreen",
          [this] { screen(!full); });
  control(w - 97, 6, 89, "Stop", "Stop", [this] { close(); });
  if (!full) {
    a.rect(0, top, left - 1, vh, p.panel);
    a.rect(left - 1, top, 1, vh, p.line);
    int py = top + 14;
    text(14, py, "Player start", true);
    int slots = std::min(4, int(a.doc.starts().size()));
    for (int i = 1; i <= slots; ++i)
      control(
          14 + 50 * (i - 1), py + 25, 45, to_string(i), "Slot",
          [this, &a, i] { startAt(a, i); }, i == start);
    py += 77;
    auto stat = [&](string name, string value) {
      a.label(14, py, name, p.muted);
      text(207 - c.width(value), py, value);
      py += 25;
    };
    char clock[40];
    int cs = int(s.seconds * 100 + .5);
    std::snprintf(clock, sizeof clock, "%02d:%02d.%02d", cs / 6000, cs / 100 % 60, cs % 100);
    stat(game.accelerated() ? "Vulkan" : "Software", fps ? to_string(fps) + " FPS" : "");
    control(14, py, 117, clear ? "Clear view" : "Mission fog", "Graphics and weather", [this] {
      clear = !clear;
      game.clearPreview(clear);
      frameTick = -1;
    }, clear);
    control(136, py, 71, muted || !game.hasAudio() ? "Off" : "On", "Sound editor", [this] {
      muted = !muted;
      game.pauseAudio(muted || paused);
    }, !muted && game.hasAudio(), game.hasAudio());
    py += 37;
    stat("Time", clock);
    stat("Health", to_string(s.health));
    stat("Events fired", to_string(s.fired));
    stat("Vehicle", s.carrier ? to_string(s.carrier) : "On foot");
    a.rect(13, py + 2, 196, 1, p.line);
    text(14, py + 17, "Objectives", true);
    py += 45;
    int rows = 0;
    for (int i = 0; i < 8; ++i)
      if (s.visible[i] || s.completed[i] || s.failed[i]) {
        stat("Objective " + to_string(i + 1), s.failed[i]      ? "Failed"
                                              : s.completed[i] ? "Complete"
                                                               : "Active");
        ++rows;
      }
    if (!rows)
      a.label(14, py, "None shown yet", p.muted);
    if (py + 165 < h - 40) {
      py = h - 192;
      a.rect(13, py - 12, 196, 1, p.line);
      text(14, py, "Controls", true);
      py += 28;
      stat("Move", "W A S D");
      stat("Fire", "Left click");
      stat("Aim", "Right click");
      stat("Jump", "Space");
      stat("Reload", "R");
    }
  }
  a.rect(0, h - 31, w, 31, p.panel);
  a.rect(0, h - 31, w, 1, p.line);
  text(12, h - 23, s.ended ? (s.result == 1 ? "Won" : s.health <= 0 ? "Killed" : s.result == 2 ? "Failed" : "Stopped") : paused ? "Paused" : "Running", true);
  text(104, h - 23,
       s.ended        ? "F6 restarts the mission"
       : !issue.empty() ? issue
       : captured     ? "Esc releases the mouse"
       : paused       ? "P resumes     F10 advances one tick"
                      : "Click the view for mouse control",
       false, w - 496);
  text(w - 364, h - 23,
       "P   Pause     F6   Restart     F11   Fullscreen     Esc   Back", false,
       356);
}
