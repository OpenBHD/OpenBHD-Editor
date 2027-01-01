#pragma once
#include "simulation.hpp"
#include "platform.hpp"
#include <deque>
#include <set>
struct Editor;

class PlaySession {
  Simulation game;
  std::vector<uint32_t> frame;
  std::set<SDL_Keycode> down;
  std::deque<std::string> pending;
  SDL_Rect viewport{};
  int start = 1, frameTick = -1, frameWidth = 0, frameHeight = 0;
  bool paused = false, captured = false, full = false, held = false, pressed = false,
       aim = false;
  double dx = 0, dy = 0;
  bool clear = true, muted = false;
  Uint64 fpsStart = 0;
  int rendered = 0, fps = 0;
  std::string issue;
  void capture(bool);
  void screen(bool);
  void release();
  void pause(bool);
  void step(double seconds = .05);
  void startAt(Editor &, int);

public:
  bool visible() const { return game.active(); }
  bool playing() const { return visible() && !paused && (!game.state().ended || game.closing()); }
  bool accelerated() const { return game.accelerated(); }
  bool fullscreen() const { return full; }
  int ticks() const { return visible() ? game.state().tick : 0; }
  void open(Editor &, bool fullscreen);
  void close();
  void draw(Editor &);
  void event(Editor &, const SDL_Event &);
  void advance(double seconds = 1. / 60.);
};
