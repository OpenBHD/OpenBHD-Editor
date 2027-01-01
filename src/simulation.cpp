#include "simulation.hpp"
#include <algorithm>
#include <deque>
#include <stdexcept>

#ifdef OPENBHD_ENGINE
#include "session.hpp"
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
} // namespace

struct Simulation::Impl final : bhd::EventRuntime::Observer {
  bhd::Terrain terrain;
  bhd::Session session;
  State state;
  int breakpoint = -1;
  std::deque<std::pair<int, int>> history;

  void predicate(size_t index, size_t test, bool pass) override {
    auto &e = state.events.at(index);
    e.sampled = state.tick;
    if (!test)
      e.tests.clear();
    e.tests += pass ? '1' : '0';
  }
  void pending(size_t index, double due) override {
    state.events.at(index).due = due;
  }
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
    state.seconds = state.tick * interval;
    state.x = player.x;
    state.y = player.y;
    state.z = player.z;
    state.health = player.health;
    state.carrier = player.carrier;
    state.ended = session.ended() || state.tick >= maxTicks;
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
                                  const std::string &base,
                                  const editor::Document &doc,
                                  const std::string &script,
                                  const std::vector<uint8_t> &land, int start) {
  if (doc.bytes().empty() || start < 1 || start > 4 || doc.events() > 4096)
    throw std::runtime_error(
        "Choose a mission with at most 4096 events and a start from 1 to 4");
  if (script.size() > 1024 * 1024 || script.find('\0') != std::string::npos)
    throw std::runtime_error(
        "Expected a WAC script up to 1 MiB without NUL bytes");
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

void Simulation::begin(const std::filesystem::path &game,
                       const std::string &base, const editor::Document &doc,
                       const std::string &script,
                       const std::vector<uint8_t> &land, int start) {
  auto mission = snapshot(game, base, doc, script, land, start);
  auto next = std::make_unique<Impl>();
  next->state.events.resize(mission.events.size());
  next->terrain = bhd::loadTerrain(game, mission);
  Scope scope(next.get());
  next->session.begin(game, mission, next->terrain, false);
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
    for (int i = 0; i < ticks && !s.state.hit && !s.session.ended() &&
                    s.state.tick < maxTicks;
         ++i) {
      ++s.state.tick;
      s.session.apply(s.terrain, s.session.input(bhd::Action::Frame, interval));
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
  if (width < 64 || width > 3840 || height < 64 || height > 2160)
    throw std::runtime_error(
        "Capture dimensions must be between 64 by 64 and 3840 by 2160");
  std::vector<uint32_t> pixels(size_t(width) * height);
  auto &s = impl->session;
  s.scene.draw(impl->terrain, s.player, s.pitch, 1., width, height,
               pixels.data());
  for (auto &pixel : pixels)
    pixel |= 0xff000000;
  return pixels;
}

#else
struct Simulation::Impl {};
namespace {
[[noreturn]] void unavailable() {
  throw std::runtime_error(
      "Build with OPENBHD_ENGINE to use mission simulation");
}
} // namespace
void Simulation::begin(const std::filesystem::path &, const std::string &,
                       const editor::Document &, const std::string &,
                       const std::vector<uint8_t> &, int) {
  unavailable();
}
const Simulation::State &Simulation::state() const { unavailable(); }
const Simulation::State &Simulation::step(int, int) { unavailable(); }
std::optional<Simulation::Actor> Simulation::watch(int) const { unavailable(); }
std::vector<uint32_t> Simulation::capture(int, int) { unavailable(); }
#endif

Simulation::Simulation() = default;
Simulation::~Simulation() = default;
Simulation::Simulation(Simulation &&) noexcept = default;
Simulation &Simulation::operator=(Simulation &&) noexcept = default;
bool Simulation::active() const { return bool(impl); }
void Simulation::stop() { impl.reset(); }
