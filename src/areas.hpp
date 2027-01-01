#pragma once
#include "document.hpp"
#include "platform.hpp"
#include "view.hpp"

struct Palette;

class Areas {
  editor::Document *doc = nullptr;
  View *scene = nullptr;
  View map;
  editor::Record row{}, original{};
  int index = 0, first = 0, visible = 1, field = -1;
  int drag = 0, px = 0, py = 0;
  bool adding = false;
  std::string input, status;
  SDL_Rect viewport{};
  struct Hit {
    SDL_Rect box;
    int code;
  };
  std::vector<Hit> hits;
  void load(int);
  void choose(int);
  void center(bool);
  void fit();
  bool finish();
  void dragTo(int, int);
  void drawMap(Canvas &, const Palette &);

public:
  void open(editor::Document &, View &);
  void draw(Canvas &, const Palette &, bool classic);
  bool event(const SDL_Event &);
  bool dirty() const { return adding || row != original || !input.empty(); }
  bool commitPending();
};
