#pragma once
#include "platform.hpp"
#include <filesystem>

struct Palette;
class Toolbar {
  struct Item {
    std::string name;
    bool shown;
  };
  struct Config {
    std::vector<Item> items;
    bool compact = false;
    Config();
    int count() const;
  } saved, draft;
  std::filesystem::path file;
  bool opened = false;
  int selected = 0, scroll = 0, rows = 1, drag = -1, dragY = 0;
  SDL_Rect list{};
  std::string message;
  struct Hit {
    SDL_Rect box;
    int action;
  };
  std::vector<Hit> hits;
  void select(int);
  void reorder(int);
  void command(int);

public:
  void load(const std::filesystem::path &);
  void open();
  bool visible() const { return opened; }
  void draw(Canvas &, const Palette &, bool classic);
  void event(const SDL_Event &);
  struct Slot {
    std::string name;
    int x, w;
    bool divider;
  };
  std::vector<Slot> slots(Canvas &) const;
};
