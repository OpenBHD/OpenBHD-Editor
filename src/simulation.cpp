#include "simulation.hpp"
#include <algorithm>
#include <chrono>
#include <deque>
#include <stdexcept>

#ifdef OPENBHD_ENGINE
#include "session.hpp"
#include "play_renderer.hpp"
#include "audio_sdl.hpp"
#include "hud.hpp"
#include "debrief.hpp"
#include "terrain_edits.hpp"

namespace {
// An observer belongs to the calling session only for the duration of engine
// work. Two editor tools can be stepped independently on the same UI thread.
struct Scope {
  using Runtime = bhd::EventRuntime;
  Runtime::Observer *previous = Runtime::observer;
  explicit Scope(Runtime::Observer *current) { Runtime::observer = current; }
  ~Scope() { Runtime::observer = previous; }
};

constexpr int maxTicks = 72000;
constexpr double interval = .05;
void dimensions(int width, int height) {
  if (width < 64 || width > 3840 || height < 64 || height > 2160)
    throw std::runtime_error(
        "Capture dimensions must be between 64 by 64 and 3840 by 2160");
}
bhd::Action oneShot(const std::string &name) {
  using A = bhd::Action;
  static constexpr std::pair<const char *, A> actions[] = {
      {"jump", A::Jump},       {"stand", A::Stand},   {"crouch", A::Crouch},
      {"prone", A::Prone},     {"reload", A::Reload}, {"night", A::Night},
      {"primary", A::Primary}, {"charge", A::Charge}, {"detonator", A::Detonator},
      {"use", A::Use},         {"mount", A::Mount},   {"board", A::Board},
      {"view", A::View}};
  if (name.empty())
    return A::Frame;
  for (auto &item : actions)
    if (name == item.first)
      return item.second;
  throw std::runtime_error("Unknown playtest action");
}

} // namespace

struct Simulation::Impl final : bhd::EventRuntime::Observer {
  bhd::Terrain terrain;
  bhd::Session session;
  State state;
  std::filesystem::path archive;
  std::optional<bhd::Hud> hud;
  std::string equipped;
  bhd::Mission map;
  PlayRenderer renderer;
  std::string missionCode;
  bool clear = false, audioPaused = false;
  double endAge = 0;
  std::optional<bhd::Debrief> failure;
  using Audio = bhd::audio::GameAudio<bhd::audio::SDLDevice>;
  std::unique_ptr<Audio> audio;
  std::string soundProfile;
  double variableTime = 0;
  int fixedSteps = 0;
  void equipSound() {
    if (audio && soundProfile != session.rifle.profile.primary) {
      audio->equip(archive.parent_path(), session.rifle.profile);
      soundProfile = session.rifle.profile.primary;
    }
  }
  void advance(const Input &input, bhd::Action action) {
    ++state.tick;
    auto c = session.input(action);
    if (input.yaw != 0) {
      c.heading = std::fmod(c.heading + std::remainder(input.yaw, 360.), 360.);
      if (c.heading < 0)
        c.heading += 360.;
    }
    if (input.pitch != 0)
      c.pitch = std::clamp(c.pitch + input.pitch, -45., 45.);
    if (action != bhd::Action::Frame) {
      session.apply(terrain, c);
      c = session.input(bhd::Action::Frame);
    }
    c.dt = input.seconds;
    if (c.dt == interval)
      ++fixedSteps;
    else
      variableTime += c.dt;
    state.seconds = fixedSteps * interval + variableTime;
    c.forward = input.forward;
    c.right = input.right;
    c.lean = input.lean;
    c.held = input.held;
    c.pressed = input.pressed;
    c.sight = input.sight;
    const bool fired = session.apply(terrain, c);
    if (audio) {
      equipSound();
      audio->frame(archive.parent_path(), bhd::audio::missionCue(session, missionCode), false, audioPaused);
      audio->tick(session.player, session.scene.shots());
      audio->weapon(fired, session.rifle.held && !session.ended());
      audio->speak(session.player, session.scene.positions(), session.scene.voices());
    }
  }
  int breakpoint = -1;
  std::deque<std::pair<int, int>> history;

  void predicate(size_t index, size_t test, bool pass) override {
    auto &e = state.events.at(index);
    e.sampled = state.tick;
    if (!test)
      e.tests.clear();
    e.tests += pass ? '1' : '0';
  }
  void pending(size_t index, double due) override { state.events.at(index).due = due; }
  void fired(size_t index) override {
    auto &e = state.events.at(index);
    e.due = -1;
    e.lastFire = state.tick;
    ++e.fires;
    if (int(index) == breakpoint)
      state.hit = true;
    if (history.size() == 512) {
      history.pop_front();
      ++state.omitted;
    }
    history.emplace_back(state.tick, int(index));
  }
  void inspect() {
    const auto &player = session.player;
    const auto &events = session.scene.missionEvents();
    state.x = player.x;
    state.y = player.y;
    state.z = player.z;
    state.health = player.health;
    state.heading = player.heading;
    state.pitch = session.pitch;
    state.ammo = session.rifle.magazine;
    state.aim = session.rifle.aim;
    state.night = session.scene.nightVision;
    state.carrier = player.carrier;
    state.ended = session.ended() || state.seconds >= maxTicks * interval;
    state.result = int(events.result);
    state.fired = int(events.fired);
    state.unsupported = int(events.unsupported);
    state.visible = events.visible;
    state.completed = events.completed;
    state.failed = events.failed;
    state.log.assign(history.begin(), history.end());
    for (size_t i = 0; i < state.events.size(); ++i) {
      auto &e = state.events[i];
      e.implemented = events.implemented.at(i);
      e.triggered = events.triggered.at(i);
      e.latched = events.latched(i);
      if (!e.latched)
        e.due = -1;
    }
  }
};

bhd::Mission Simulation::snapshot(const std::filesystem::path &game,
                                  const std::string &base, const editor::Document &doc,
                                  const std::string &script,
                                  const std::vector<uint8_t> &land, int start) {
  if (doc.bytes().empty() || start < 1 || start > 4 || doc.events() > 4096)
    throw std::runtime_error(
        "Choose a mission with at most 4096 events and a start from 1 to 4");
  if (script.size() > 1024 * 1024 || script.find('\0') != std::string::npos)
    throw std::runtime_error("Expected a WAC script up to 1 MiB without NUL bytes");
  if (land.size() > bhd::TerrainEdits::maxSize)
    throw std::runtime_error("Landscape edits exceed the preview limit");
  auto codes = bhd::catalog(game);
  if (std::find(codes.begin(), codes.end(), base) == codes.end())
    throw std::runtime_error("Choose an installed campaign as the scene base");
  auto mission = bhd::parse(doc.bytes(), base, bhd::MapMode::Playtest);
  int found = 0;
  for (const auto &o : mission.objects)
    if (o.type == 6001 && ++found == start)
      mission.start = o;
  if (found < start)
    throw std::runtime_error("Requested player start is missing");
  mission.script = script;
  mission.terrainEdits = land;
  return mission;
}

void Simulation::begin(const std::filesystem::path &game, const std::string &base,
                       const editor::Document &doc, const std::string &script,
                       const std::vector<uint8_t> &land, int start,
                       const std::vector<uint8_t> &models, bool vulkan) {
  if (models.size() > 64 * 1024 * 1024)
    throw std::runtime_error("Model overrides exceed 64 MiB");
  auto mission = snapshot(game, base, doc, script, land, start);
  mission.modelEdits = models;
  auto next = std::make_unique<Impl>();
  next->state.events.resize(mission.events.size());
  next->terrain = bhd::loadTerrain(game, mission);
  Scope scope(next.get());
  next->missionCode = base;
  next->renderer.start(vulkan);
  next->session.begin(game, mission, next->terrain, next->renderer.accelerated());
  next->archive = game / "localres.pff";
  // Use live positions for the minimap. Keep just the metadata the HUD needs.
  next->map.title = mission.title;
  next->map.actorStart = mission.actorStart;
  next->map.mapZoom = mission.mapZoom;
  next->map.reverseNorth = mission.reverseNorth;
  next->inspect();
  impl = std::move(next);
}

const Simulation::State &Simulation::state() const {
  if (!impl)
    throw std::runtime_error("Start the debugger first");
  return impl->state;
}

const Simulation::State &Simulation::step(int ticks, int breakpoint) {
  const auto &current = state();
  if (ticks < 0 || ticks > 600 || breakpoint < -1 ||
      breakpoint >= int(current.events.size()))
    throw std::runtime_error("Use 0 to 600 ticks and a valid event breakpoint");
  auto &s = *impl;
  Scope scope(&s);
  s.breakpoint = breakpoint;
  s.state.hit = false;
  try {
    for (int i = 0;
         i < ticks && !s.state.hit && !s.session.ended() && s.state.seconds < maxTicks * interval;
         ++i) {
      s.advance({}, bhd::Action::Frame);
    }
    s.inspect();
    return s.state;
  } catch (...) {
    stop();
    throw;
  }
}
std::optional<Simulation::Actor> Simulation::watch(int ssn) const {
  state();
  if (ssn < 0 || ssn > 65535)
    throw std::runtime_error("Serial number outside the mission range");
  const auto &scene = impl->session.scene;
  for (const auto &o : scene.positions())
    if (o.id == ssn)
      return Actor{o.id,    scene.health(o.id),
                   o.team,  o.group,
                   o.route, o.waypoint,
                   o.alive, o.x,
                   o.y,     o.z};
  return std::nullopt;
}
std::vector<uint32_t> Simulation::capture(int width, int height) {
  state();
  dimensions(width, height);
  std::vector<uint32_t> pixels(size_t(width) * height);
  auto &s = impl->session;
  if (impl->failure && (!s.player.alive || impl->endAge >= impl->failure->reveal())) {
    render(pixels, width, height);
    return pixels;
  }
  s.scene.draw(impl->terrain, s.player, s.pitch, 1., width, height, pixels.data());
  for (auto &pixel : pixels)
    pixel |= 0xff000000;
  return pixels;
}

// Explicit opt-in keeps the debugger and unattended MCP runs silent.
void Simulation::enableAudio() {
  state();
  if (!impl->audio && !bhd::audio::muted()) {
    impl->audio = std::make_unique<Impl::Audio>(impl->archive.parent_path());
    impl->equipSound();
    impl->audio->frame(impl->archive.parent_path(), impl->missionCode, false, false);
    auto &session = impl->session;
    impl->audio->speak(session.player, session.scene.positions(), session.scene.voices());
  }
}
void Simulation::pauseAudio(bool paused) {
  if (impl && impl->audio) {
    impl->audioPaused = paused;
    impl->audio->sync(paused);
  }
}
bool Simulation::hasAudio() const { return impl && impl->audio; }
bool Simulation::closing() const {
  return impl && impl->session.ended() && impl->endAge < 9.;
}
void Simulation::advanceEnd(double seconds) {
  if (!closing() || !std::isfinite(seconds) || seconds <= 0) return;
  auto &s = *impl;
  auto &session = s.session;
  Scope scope(&s);
  if (!s.endAge && session.scene.missionEvents().result != bhd::EventRuntime::Result::BlueWin) {
    try {
      s.failure.emplace(s.archive.parent_path(), false, !session.player.alive);
    } catch (const std::runtime_error &) {
      // An incomplete installation can still show the final game frame.
    }
  }
  for (double remaining = std::min(.25, seconds); remaining > 0;) {
    double dt = std::min(.05, remaining);
    session.scene.move(session.player, s.terrain, dt, 0, 0, 0);
    if (s.audio)
      s.audio->speak(session.player, session.scene.positions(), session.scene.voices());
    s.endAge += dt;
    remaining -= dt;
  }
  s.inspect();
}
void Simulation::play(const Input &input) {
  state();
  if (!(input.seconds >= .001 && input.seconds <= .25))
    throw std::runtime_error("Play frames must last between 1 and 250 ms");
  for (int v : {input.forward, input.right, input.lean})
    if (v < -1 || v > 1)
      throw std::runtime_error("Movement input must be -1, 0 or 1");
  if (!std::isfinite(input.yaw) || !std::isfinite(input.pitch))
    throw std::runtime_error("Invalid camera delta");
  auto action = oneShot(input.action);
  auto &s = *impl;
  if (s.state.ended)
    return;
  Scope scope(&s);
  s.breakpoint = -1;
  s.state.hit = false;
  try {
    // The engine clamps long steps. Split slow frames and consume button edges once.
    const int parts = int(std::ceil(input.seconds / interval));
    Input step = input;
    step.seconds /= parts;
    step.yaw /= parts;
    step.pitch /= parts;
    for (int i = 0; i < parts && !s.session.ended(); ++i) {
      s.advance(step, i ? bhd::Action::Frame : action);
      step.pressed = false;
    }
    s.inspect();
  } catch (...) {
    stop();
    throw;
  }
}
bool Simulation::accelerated() const { return impl && impl->renderer.accelerated(); }
void Simulation::clearPreview(bool enabled) { if (impl) impl->clear = enabled; }
void Simulation::render(std::vector<uint32_t> &pixels, int width, int height, RenderTiming *timing) {
  state();
  dimensions(width, height);
  auto &implState = *impl;
  auto &session = implState.session;
  auto &scene = session.scene;
  auto &gun = session.rifle;
  auto &player = session.player;
  auto &terrain = implState.terrain;
  if (!implState.hud || implState.equipped != gun.profile.primary) {
    implState.hud.emplace(implState.archive, gun.profile);
    implState.equipped = gun.profile.primary;
  }
  pixels.resize(size_t(width) * height);
  if (implState.failure && (!player.alive || implState.endAge >= implState.failure->reveal())) {
    if (!implState.failure->closing(scene, terrain, implState.map, implState.endAge,
                                    width, height, pixels.data(), &player))
      implState.failure->draw(pixels.data(), width, height, {}, implState.endAge);
    for (auto &pixel : pixels) pixel |= 0xff000000;
    if (timing) *timing = {};
    return;
  }
  using Clock=std::chrono::steady_clock;
  bhd::DrawTimes measured;
  auto start = timing ? Clock::now() : Clock::time_point{};
  auto angle = gun.angle(session.pitch);
  implState.renderer.render([&](bhd::MeshSink *meshes) {
    scene.draw(terrain, player, angle, gun.zoom(), width, height, pixels.data(),
               gun.reload / bhd::Rifle::reloadTime, false, nullptr, timing ? &measured : nullptr,
               true, meshes, implState.clear);
  });
  auto drawn=timing?Clock::now():Clock::time_point{};
  implState.hud->draw(pixels.data(), width, height, implState.map, player, terrain, gun,
                      scene.status, &scene.positions(), scene.waypoint(), scene.world(),
                      scene.gunPrompt(player, angle),
                      scene.friendlyInSight(terrain, player, angle),
                      scene.slot() == bhd::Scene::Slot::Primary ? -1 : scene.charges(),
                      scene.slot() == bhd::Scene::Slot::Detonator);
  if(timing){
    timing->draw=std::chrono::duration<double,std::milli>(drawn-start).count();
    timing->hud=std::chrono::duration<double,std::milli>(Clock::now()-drawn).count();
    auto remainder=timing->draw-measured.setup-measured.ground-measured.geometry-
        measured.occlusion-measured.water-measured.effects;
    timing->pass={measured.setup,measured.ground,measured.geometry,measured.occlusion,
        measured.water,measured.effects,std::max(0.,remainder)};
  }
  for (auto &pixel : pixels)
    pixel |= 0xff000000;
}
#else
struct Simulation::Impl {};
namespace {
[[noreturn]] void unavailable() {
  throw std::runtime_error("Build with OPENBHD_ENGINE to use mission simulation");
}
} // namespace
void Simulation::begin(const std::filesystem::path &, const std::string &,
                       const editor::Document &, const std::string &,
                       const std::vector<uint8_t> &, int,
                       const std::vector<uint8_t> &, bool) {
  unavailable();
}
const Simulation::State &Simulation::state() const { unavailable(); }
const Simulation::State &Simulation::step(int, int) { unavailable(); }
std::optional<Simulation::Actor> Simulation::watch(int) const { unavailable(); }
std::vector<uint32_t> Simulation::capture(int, int) { unavailable(); }
bool Simulation::accelerated() const { return false; }
void Simulation::clearPreview(bool) {}
bool Simulation::hasAudio() const { return false; }
bool Simulation::closing() const { return false; }
void Simulation::advanceEnd(double) {}
void Simulation::enableAudio() { unavailable(); }
void Simulation::pauseAudio(bool) {}
void Simulation::play(const Input &) { unavailable(); }
void Simulation::render(std::vector<uint32_t> &, int, int, RenderTiming *) { unavailable(); }
#endif

Simulation::Simulation() = default;
Simulation::~Simulation() = default;
Simulation::Simulation(Simulation &&) noexcept = default;
Simulation &Simulation::operator=(Simulation &&) noexcept = default;
bool Simulation::active() const { return bool(impl); }
void Simulation::stop() { impl.reset(); }
