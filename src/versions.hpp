#pragma once
#include "history.hpp"
#include "platform.hpp"
#include <functional>
#include <set>

struct Palette;
class Versions {
  using Path = std::filesystem::path;
  struct Hit {
    SDL_Rect bounds;
    std::function<void()> onClick;
  };
  editor::History history;
  Path prefs, mission;
  std::vector<Path> assets;
  std::set<Path> chosen;
  std::vector<editor::History::Revision> rows;
  std::vector<std::string> changes;
  std::vector<Hit> hits;
  std::string message, status;
  bool active = false, enabled = false, typing = false;
  int selected = -1, mark = -1, scroll = 0, assetScroll = 0, diffScroll = 0;
  int divider = 0, bottom = 0, visibleRows = 0;
  void enable();
  void configure();
  void save();
  void compare();
  void select(int index);

public:
  void open(const Path &prefs, const Path &mission, bool dirty);
  bool visible() const { return active; }
  void close() { *this = Versions{}; }
  void draw(Canvas &, const Palette &);
  void event(const SDL_Event &);
};
