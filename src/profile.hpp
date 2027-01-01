#pragma once
#include "platform.hpp"
#include <array>
#include <memory>

struct Palette;
class View;
class Simulation;
struct Editor;
namespace editor {
class Document;
}

class Profile {
  static constexpr int count = 72;
  struct Sample {
    double sim = 0, draw = 0, hud = 0;
    std::array<double, 7> pass{};
    double total() const { return sim + draw + hud; }
  };
  View *view = nullptr;
  Editor *editor = nullptr;
  const editor::Document *doc = nullptr;
  int selected = -1, frames = 0, originX = 0, originY = 0, target = 60, inspect = -1;
  bool paused = false, ended = false, passes = false, mission = false;
  double baseline = 0, loadMs = 0;
  std::array<Sample, count> trace{};
  std::shared_ptr<Simulation> game;
  std::string notice;
  Canvas preview;
  void sample();
  void restart();

public:
  void open(View &, const editor::Document &, int selection);
  void open(Editor &);
  void draw(Canvas &, const Palette &);
  void event(const SDL_Event &);
  bool running() const { return view != nullptr; }
  bool sampling() const { return running() && !paused && !ended && frames < count; }
  std::string csv() const;
};
