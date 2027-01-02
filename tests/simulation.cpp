#include "../src/simulation.hpp"
#include <algorithm>
#include <cmath>
#include <iostream>
#include <stdexcept>
#ifdef OPENBHD_ENGINE
#include "events.hpp"
#include <SDL3/SDL.h>
#endif

static void check(bool ok, const char *reason) {
  if (!ok)
    throw std::runtime_error(reason);
}
template <class F> static void reject(F fn) {
  try {
    fn();
  } catch (const std::runtime_error &) {
    return;
  }
  throw std::runtime_error("Invalid simulation request accepted");
}

#ifdef OPENBHD_ENGINE
static void openings(const std::filesystem::path &game) {
  auto codes = bhd::catalog(game);
  for (const auto &code : codes) {
    bool ts = code.substr(0, 2) == "TS";
    auto archive = game / (ts ? "EXP1.PFF" : "localres.pff");
    auto stem = (ts ? "tsbhd_" : "spbhd_") + code.substr(2);
    editor::Document doc;
    doc.loadBytes(bhd::member(archive, stem + ".bms"));
    auto script = bhd::member(archive, stem + ".wac");
    Simulation sim;
    sim.begin(game, code, doc, std::string(script.begin(), script.end()), {});
    auto &state = sim.step(20);
    check(state.tick == 20 && !state.ended && state.health > 0 &&
              state.events.size() == size_t(doc.events()),
          "Campaign opening");
    auto pixels = sim.capture();
    check(std::any_of(pixels.begin(), pixels.end(),
                      [&](uint32_t p) { return p != pixels.front(); }),
          "Blank opening frame");
    std::vector<uint32_t> hud;
    sim.render(hud, 960, 540);
    check(hud.size() == pixels.size() && hud != pixels && sim.state().tick == 20,
          "Campaign HUD and weapon");
    std::cout << code << " fired " << state.fired << ", unsupported "
              << state.unsupported << '\n';
  }
  std::cout << codes.size() << " campaign openings passed at one second\n";
}
static void play(const std::filesystem::path &game) {
  editor::Document doc;
  doc.loadBytes(bhd::member(game / "localres.pff", "spbhd_01.bms"));
  const auto raw = bhd::member(game / "localres.pff", "spbhd_01.wac");
  const std::string wac(raw.begin(), raw.end());
  Simulation sim;
  reject([&] { sim.begin(game, "BH01", doc, wac, {}, 2); });
  reject([&] { sim.begin(game, "BH01", doc, wac, {1, 2, 3}); });
  sim.begin(game, "BH01", doc, wac, {});
  check(sim.active() && sim.state().tick == 0 &&
            sim.state().events.size() == size_t(doc.events()),
        "Opening snapshot");
  reject([&] { sim.step(-1); });
  reject([&] { sim.step(601); });
  reject([&] { sim.step(1, doc.events()); });
  reject([&] { sim.watch(65536); });
  reject([&] { sim.capture(1, 4096); });
  check(sim.step(20).seconds == 1 && !sim.state().ended, "Simulation clock");
  auto picture = sim.capture();
  check(picture.size() == 960 * 540 &&
            std::all_of(picture.begin(), picture.end(),
                        [](uint32_t p) { return (p >> 24) == 255; }) &&
            std::any_of(picture.begin(), picture.end(),
                        [&](uint32_t p) { return p != picture.front(); }),
        "Rendered scene");
  check(sim.state().tick == 20 && !doc.dirty(),
        "Capture advanced the clock or edited the source");
  const auto actor = doc.objects().front();
  check(sim.watch(actor.id).has_value(), "Watch existing SSN");
  {
    Simulation casualty;
    casualty.begin(game, "BH01", doc, "if never then\nkillssn(10000)\nendif", {});
    check(casualty.step(2).ended && casualty.closing(), "Fatal playtest did not close");
    const int stopped = casualty.state().tick;
    std::vector<uint32_t> fall, ground, loss;
    for (int i = 0; i < 6; ++i) casualty.advanceEnd(.25);
    casualty.render(fall, 320, 240);
    for (int i = 0; i < 7; ++i) casualty.advanceEnd(.25);
    casualty.render(ground, 320, 240);
    check(casualty.capture(320, 240) == ground, "Capture missed the death camera");
    for (int i = 0; i < 7; ++i) casualty.advanceEnd(.25);
    casualty.render(loss, 320, 240);
    check(fall != ground && loss != ground && fall.front() == 0xff000000 &&
              ground.back() == 0xff000000 && casualty.state().tick == stopped,
          "Death camera, letterbox or results screen failed");
  }
  auto blank = doc.blank("Simulation");
  blank.setStarts(2);
  editor::EventData show, complete;
  show.delay = 1048576;
  show.actions.push_back({0, 35, 0, 1, 1, -1, -1, 0});
  complete.triggers.push_back({0, 3, 0, 0, -1, -1, -1, 0});
  complete.actions.push_back({0, 14, 0, 1, -1, -1, -1, 0});
  blank.replaceEventData(0, show);
  blank.replaceEventData(1, complete);
  Simulation probe;
  probe.begin(game, "BH01", blank, "",
              {'B', 'H', 'D', 'T', 'E', 'R', 'R', '1', 0, 0, 0, 0}, 2);
  // Delayed startup actions run on the campaign batch clock.
  constexpr double due = (64. + 16.) / 62.;
  constexpr int hitTick = 26;
  check(probe.state().events[0].due == due && probe.state().events[1].tests == "0",
        "Pending event");
  auto &hit = probe.step(30, 0);
  check(hit.hit && hit.tick == hitTick && hit.visible[0] && hit.completed[0] &&
            hit.events[1].tests == "1" && hit.events[0].lastFire == hitTick &&
            hit.log.size() == 2 && hit.log.front() == std::make_pair(hitTick, 0),
        "Event breakpoint or objectives");
  check(!probe.step(1, 0).hit && probe.state().tick == hitTick + 1, "Resume breakpoint");
  check(!bhd::EventRuntime::observer && sim.state().tick == 20,
        "Probe leaked into another session");
  std::vector<uint32_t> firstPerson;
  reject([&] { probe.render(firstPerson, 1, 128); });
  probe.render(firstPerson, 640, 360);
  auto bare = probe.capture(640, 360);
  check(firstPerson.size() == bare.size() && firstPerson != bare &&
            probe.state().tick == hitTick + 1,
        "HUD overlay and paused clock");
  Simulation::Input input;
  input.forward = 2;
  reject([&] { probe.play(input); });
  input = {};
  input.action = "unsupported";
  reject([&] { probe.play(input); });
  input = {};
  input.pitch = std::numeric_limits<double>::infinity();
  reject([&] { probe.play(input); });
  check(probe.state().tick == hitTick + 1, "Invalid input advanced time");
  double heading = probe.state().heading, x = probe.state().x, y = probe.state().y;
  input = {};
  input.yaw = 22;
  input.pitch = 65;
  input.forward = 1;
  input.right = -1;
  input.lean = 1;
  input.sight = true;
  input.action = "night";
  probe.play(input);
  check(probe.state().tick == hitTick + 2 && probe.state().pitch == 45 && probe.state().night &&
            probe.state().aim > 0 &&
            std::abs(std::remainder(probe.state().heading - heading - 22, 360.)) < .01,
        "Relative camera and night vision");
  check(std::hypot(probe.state().x - x, probe.state().y - y) > .01, "Movement");
  probe.render(firstPerson, 640, 360);
  check(firstPerson != bare, "Sight and night vision frame");
  input = {};
  input.pressed = true;
  // Never touch speakers during tests. The disk driver is for local PCM checks.
  const auto driver = SDL_GetHint(SDL_HINT_AUDIO_DRIVER);
  const bool audio = driver && (std::string(driver) == "dummy" ||
                                std::string(driver) == "disk");
  check(!SDL_WasInit(SDL_INIT_AUDIO), "Debugger initialized audio");
  if (audio)
    probe.enableAudio();
  int rounds = probe.state().ammo;
  probe.play(input);
  check(probe.state().ammo < rounds, "Weapon input");
  if (audio) {
    check(SDL_WasInit(SDL_INIT_AUDIO), "Weapon did not open audio");
    SDL_Delay(100);
    probe.pauseAudio(true);
    SDL_Delay(200);
    probe.pauseAudio(false);
    SDL_Delay(150);
  }
  for (auto action : {"reload", "stand", "crouch", "prone", "jump", "primary", "charge",
                      "detonator", "use", "mount", "board", "view"}) {
    input = {};
    input.action = action;
    probe.play(input);
  }
  check(probe.state().tick == hitTick + 15 && probe.state().aim == 0 && probe.state().night,
        "One tick per action");
  probe.render(firstPerson, 320, 240);
  check(firstPerson.size() == 320 * 240, "Resized first-person view");
  reject([&] { probe.begin(game, "BH01", blank, "", {}, 1, {1, 2, 3}); });
  check(probe.state().tick == hitTick + 15, "Failed model replacement discarded session");
  input = {};
  for (double dt : {0., -.1, .251, std::numeric_limits<double>::quiet_NaN()}) {
    input.seconds = dt;
    reject([&] { probe.play(input); });
  }
  const double before = probe.state().seconds;
  input.seconds = 1. / 60.;
  for (int i = 0; i < 60; ++i)
    probe.play(input);
  check(std::abs(probe.state().seconds - before - 1.) < 1e-8, "Live clock depends on FPS");
  input.seconds = .25;
  const int tick = probe.state().tick;
  probe.play(input);
  check(probe.state().tick == tick + 5 && std::abs(probe.state().seconds - before - 1.25) < 1e-8,
        "Slow frame dropped simulation time");
  probe.stop();
  check(!SDL_WasInit(SDL_INIT_AUDIO), "Closed preview retained audio");
  check(!probe.active() && sim.step(1).tick == 21, "Independent simulation lifetime");
}
#endif
int main(int argc, char **argv) {
  Simulation s;
  check(!s.active(), "Simulation started automatically");
  reject([&] { s.state(); });
  reject([&] { s.step(1); });
  reject([&] { s.watch(1); });
  reject([&] { s.capture(); });
  reject([&] { s.play({}); });
  std::vector<uint32_t> inactive;
  reject([&] { s.render(inactive, 640, 480); });
  reject([&] { s.begin({}, "BH01", {}, "", {}); });
#ifdef OPENBHD_ENGINE
  if (argc != 2 && !(argc == 3 && std::string(argv[2]) == "--all"))
    return 2;
  play(argv[1]);
  if (argc == 3)
    openings(argv[1]);
  std::cout << "Engine simulation, breakpoints, objectives, watch and capture "
               "passed\n";
#else
  (void)argc;
  (void)argv;
  std::cout << "Standalone simulation guard passed\n";
#endif
}
