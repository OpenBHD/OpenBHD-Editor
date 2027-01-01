#pragma once
#include "compound.hpp"
#include "platform.hpp"
#include <array>
struct Editor;
class SceneTools {
  enum Tool { Selection, Stamp, Line };
  enum Input { East, North, Lift, Turn, Scale, Spacing, Angle, Name, Filter };
  struct Hit {
    SDL_Rect box;
    int action;
  };
  static constexpr int width = 338, height = 405;
  bool active = false, moving = false, replacing = false;
  Tool tool = Selection;
  int page = 0, field = -1, left = -1, top = 80, dx = 0, dy = 0, listStart = 0,
      model = -1;
  std::string compound, oldValue;
  std::array<std::string, 9> values = {"0", "0", "0", "0", "1",
                                       "4", "0", "",  ""};
  std::vector<Hit> hits;
  editor::Path points;
  double number(int field) const;
  editor::Path samples(Editor &) const;
  void execute(int action, Editor &);
  void place(Editor &, int, int);
  bool handle(const SDL_Event &, Editor &);

public:
  void open(Editor &);
  bool visible() const { return active; }
  void close();
  void draw(Editor &);
  bool event(const SDL_Event &, Editor &);
};
