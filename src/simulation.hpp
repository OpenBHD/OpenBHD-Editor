#pragma once
#include "document.hpp"
#include <memory>
#include <optional>

#ifdef OPENBHD_ENGINE
namespace bhd {
struct Mission;
}
#endif

class Simulation {
public:
  struct Event {
    bool implemented = false, latched = false, triggered = false;
    int sampled = -1, lastFire = -1, fires = 0;
    double due = -1;
    std::string tests;
  };
  struct Actor {
    int id, health, team, group, route, waypoint;
    bool alive;
    double x, y, z;
  };
  struct Input {
    int forward = 0, right = 0, lean = 0;
    double yaw = 0, pitch = 0; // Relative degrees, right and up positive.
    bool held = false, pressed = false, sight = false;
    std::string action;
    double seconds = .05;
  };
  struct State {
    double heading = 0, pitch = 0, aim = 0;
    int ammo = 0;
    bool night = false;
    int tick = 0, health = 0, carrier = 0, fired = 0, unsupported = 0;
    int result = 0, omitted = 0;
    bool ended = false, hit = false;
    double seconds = 0, x = 0, y = 0, z = 0;
    std::array<bool, 8> visible{}, completed{}, failed{};
    std::vector<Event> events;
    std::vector<std::pair<int, int>> log; // (tick, event index), last 512
  };
  Simulation();
  ~Simulation();
  Simulation(Simulation &&) noexcept;
  Simulation &operator=(Simulation &&) noexcept;
#ifdef OPENBHD_ENGINE
  static bhd::Mission snapshot(const std::filesystem::path &game,
                               const std::string &base, const editor::Document &doc,
                               const std::string &script,
                               const std::vector<uint8_t> &land, int start = 1);
#endif
  void begin(const std::filesystem::path &game, const std::string &base,
             const editor::Document &doc, const std::string &script,
             const std::vector<uint8_t> &land, int start = 1,
             const std::vector<uint8_t> &models = {}, bool vulkan = false);
  bool accelerated() const;
  void clearPreview(bool enabled);
  void enableAudio();
  bool hasAudio() const;
  bool closing() const;
  void advanceEnd(double seconds);
  void pauseAudio(bool);
  void play(const Input &);
  struct RenderTiming {
    double draw=0,hud=0;
    std::array<double,7> pass{};
  };
  void render(std::vector<uint32_t> &pixels, int width, int height, RenderTiming *timing = nullptr);
  void stop();
  bool active() const;
  const State &state() const;
  // One tick is 50 ms. At most 600 ticks per call. -1 disables the breakpoint.
  const State &step(int ticks, int breakpoint = -1);
  std::optional<Actor> watch(int ssn) const;
  // Packed 0xFFRRGGBB pixels for Canvas and SDL_PIXELFORMAT_ARGB8888.
  std::vector<uint32_t> capture(int width = 960, int height = 540);

private:
  struct Impl;
  std::unique_ptr<Impl> impl;
};
