#pragma once
#include "document.hpp"
#include "platform.hpp"
#include <functional>
struct Palette;
class Events {
  editor::Document *doc = nullptr;
  editor::EventData rule;
  int index = 0, first = 0, scroll = 0, kind = 0, preset = 0, field = -1,
      visible = 1, rows = 1;
  bool modified = false;
  std::string input, status;
  struct Button {
    SDL_Rect r;
    std::function<void()> fn;
  };
  std::vector<Button> hits;
  void select(int i);
  void apply();
  bool finish();
  std::vector<editor::Record> &records() {
    return kind ? rule.actions : rule.triggers;
  }

public:
  bool dirty() const { return modified || (field >= 0 && !input.empty()); }
  bool commitPending() {
    if (dirty())
      apply();
    return !dirty();
  }
  void open(editor::Document &);
  void draw(Canvas &, const Palette &);
  void event(const SDL_Event &);
};
