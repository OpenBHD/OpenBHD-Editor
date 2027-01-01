#pragma once
#include "platform.hpp"
#include <filesystem>
#include <string>
#include <memory>
class View;
struct Palette;
namespace editor {
class Document;
}

class WeatherPanel {
  struct Scene;
  std::shared_ptr<Scene> scene;
  std::filesystem::path root;
  std::string preset, loaded;
  int fog = 0, loadedFog = -1, x = 0, y = 0;
  bool active = false, editing = false, replace = false, enabled = true;
  static std::shared_ptr<Scene> read(const std::filesystem::path &,
                                     const std::string &);
  static void install(View &, const std::shared_ptr<Scene> &, int);
  void update(View &);

public:
  bool visible() const { return active; }
  void open(View &, const std::filesystem::path &, const editor::Document &);
  void sync(View &, const std::filesystem::path &, const editor::Document &);
  void draw(Canvas &, const Palette &);
  bool event(const SDL_Event &, View &, editor::Document &, std::string &notice);
  static void preview(View &, const std::filesystem::path &, const std::string &, int);
};
