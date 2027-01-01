#pragma once
#include "platform.hpp"
#include <filesystem>
#include <functional>
struct Palette;

class Learn {
  enum class Mode { Hidden, Welcome, Lessons, Coach };
  Mode mode = Mode::Hidden;
  std::filesystem::path file;
  int chapter = 0, step = 0, selected = 0, done = 0;
  bool again = false, seen = false;
  SDL_Rect box{}, hint{};
  void persist(std::string &notice);
  void begin(std::string &notice);
  void advance(int delta, std::string &notice);

public:
  void start(const std::filesystem::path &prefs, bool startup);
  void open(bool welcome);
  bool visible() const { return mode != Mode::Hidden; }
  bool modal() const { return mode == Mode::Welcome || mode == Mode::Lessons; }
  void target(const std::string &cmd, SDL_Rect bounds);
  void draw(Canvas &, const Palette &,
            const std::function<uint32_t(int, int)> &sample = {});
  bool event(const SDL_Event &, std::string &notice);
  template <class App> bool event(const SDL_Event &e, App &app) {
    return event(e, app.notice);
  }
  template <class App> void draw(App &app) {
    if (!visible())
      return;
    draw(*app.c, app.p, [&](int x, int y) -> uint32_t {
      auto &v = app.view;
      if (!app.hasScene)
        return 0x344936;
      const double altitude = v.ground(v.x + 4 * x, v.y - 4 * y);
      if (altitude <= v.water)
        return 0x305060;
      double diff = altitude - v.water;
      int band = diff >= 48 ? 12 : int(diff / 4);
      return 0x405840 + 0x090806 * band;
    });
  }
};
