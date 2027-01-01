#pragma once
#include "model_obj.hpp"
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

  model::Mesh imported;
  model::Edit edit;
  std::vector<model::Edit> undo, redo;
  uint64_t serial = 0, saved = 0;
  int frame = 0;
  bool running = false;
  std::string status;
  void author(Canvas &, const Palette &);
  void importedMesh(Canvas &, int, int, int, int, uint32_t);
  struct Button {
    SDL_Rect r;
    int code;
  };
  std::vector<Button> buttons;
  bool scrub = false;
  void modify(int);
  void authorEvent(const SDL_Event &);
  void remember();
  void seek(int);

public:
  enum class Request { None, Open, Save, Close };
  void importObj(const std::filesystem::path &);
  void exportObj(const std::filesystem::path &);
  bool dirty() const { return edit.revision != saved; }
  bool playing() const { return running; }
  void tick();
  void open(View &, const editor::Document &, int sel);
  void draw(Canvas &, const Palette &);
  Request event(const SDL_Event &);
};
