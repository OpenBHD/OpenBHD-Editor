#pragma once
#include "platform.hpp"
#include <array>
#include <filesystem>

class CameraTools;
class View;
struct Palette;

class Bindings {
  struct Chord {
    SDL_Keycode key = 0;
    bool ctrl = false, shift = false;
    std::string text() const;
  };
  struct Item {
    std::string name;
    Chord initial;
    bool movement = false;
  };
  static const std::vector<Item> items;
  struct Config {
    std::vector<Chord> keys;
    int fly = 3, look = 3;
    Config();
    std::string conflict() const;
    std::string encode() const;
  } current, draft;
  std::filesystem::path file;
  int scroll = 0, rows = 1, capture = -1, selected = 0;
  bool visible_ = false;
  std::string message;
  struct Hit {
    SDL_Rect rect;
    int id;
  };
  std::vector<Hit> hits;
  void apply();
  void select(int);

public:
  void load(const std::filesystem::path &appearance);
  void open(const std::string &command = {});
  bool visible() const { return visible_; }
  double look() const;
  void draw(Canvas &, const Palette &);
  void event(const SDL_Event &);
  std::string label(const std::string &) const;
  std::string command(const SDL_KeyboardEvent &, View &, CameraTools &) const;
};
