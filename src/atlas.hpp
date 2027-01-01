#pragma once
#include <SDL3/SDL.h>
#include <map>
#include <string>
#include <vector>

struct Editor;

class Atlas {
  enum Mode { Select, Move, Stamp, Waypoint, Library };
  bool active = false, refresh = true, markers = true, dragging = false, pan = false;
  int layer = 0, cell = 25, route = 1, peak = 0;
  Mode mode = Select;
  double east = 0, north = 0, span = 500, startX = 0, startY = 0;
  std::vector<size_t> types;
  int item = 0;
  SDL_Rect area{};
  SDL_Point cursor{}, down{};
  std::string message;
  std::map<std::pair<int, int>, int> counts;
  std::vector<uint32_t> terrain;
  double scale() const;
  std::pair<double, double> world(SDL_Point) const;
  SDL_Point screen(double, double) const;
  void fit(const Editor &);
  void rebuild(const Editor &);
  void invalidate() { refresh = true; }
  void input(Editor &, const SDL_Event &);
  void focus(Editor &);

public:
  void open(Editor &, bool heat = false);
  void close() { *this = Atlas{}; }
  bool visible() const { return active; }
  void draw(Editor &);
  void event(Editor &, const SDL_Event &);
  int density(double x, double y) const;
};
