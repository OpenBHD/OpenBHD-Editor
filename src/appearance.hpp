#pragma once
#include "platform.hpp"
#include <array>
#include <filesystem>
struct Palette;
class Appearance {
  using Theme = std::array<std::string, 4>;
  Theme values;
  std::vector<Theme> saved;
  int slot = -1;
  bool changed = false;
  void select(int i);
  void remove();
  void store();
  std::filesystem::path file;
  std::string status;
  int choice = 0, focus = -1, x = 0, y = 0;
  bool active = false, replace = false;
  void choose(int index);
  bool valid() const;
  std::string json() const;
  bool parse(const std::string &data);

public:
  Palette load(int theme, const std::filesystem::path &prefs);
  Palette preview() const;
  bool visible() const { return active; }
  void open(int theme, const Palette &current,
            const std::filesystem::path &prefs);
  void draw(Canvas &, Palette &);
  bool event(const SDL_Event &, int &theme, Palette &current);
};
