#pragma once
#include "platform.hpp"
#include <memory>

struct Palette;
struct SceneData;
class View;
namespace editor {
class Document;
}

class ModelViewer {
  std::shared_ptr<const SceneData> scene;
  std::string name;
  int type = 0, selected = 0, width = 0, height = 0;
  bool wire = false, flat = false, solo = false, texture = false;
  double yaw = 35, pitch = 20, zoom = 1;
  double cx = 0, cy = 0, cz = 0, extent = 1;
  std::vector<int> tiles;
  std::vector<float> depth;
  std::size_t triangles = 0;
  void mesh(Canvas &, int, int, int, int, uint32_t);
  uint32_t pixel(int, int) const;

public:
  void open(View &, const editor::Document &, int sel);
  void draw(Canvas &, const Palette &);
  void event(const SDL_Event &);
};
