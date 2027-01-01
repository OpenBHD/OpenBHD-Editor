#pragma once
#include "view.hpp"
#include <SDL3/SDL.h>
#include <string>
#include <vector>
struct Editor;
class RoutesUI {
  bool active = false, adding = false, moving = false;
  int route = 1, point = -1, scroll = 0, mode = 0, target = 0, speed = 30, hold = 10,
      field = 0;
  bool group = false;
  View map;
  bool panning = false;
  int rows = 0;
  std::string input;
  std::string status;
  std::vector<int> points;
  void choose(Editor &, int, bool);
  void refresh(Editor &, int = -1);
  void adjust(Editor &, int, int);
  void run(Editor &, int);

public:
  bool visible() const { return active; }
  void open(Editor &);
  void draw(Editor &);
  void event(Editor &, const SDL_Event &);
};
