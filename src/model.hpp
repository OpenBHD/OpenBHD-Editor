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
  double yaw = 35, pitch = 20, zoom = 1;
  double cx = 0, cy = 0, cz = 0, extent = 1;
  std::vector<int> tiles;
  std::vector<float> depth;
  std::size_t triangles = 0;
  void mesh(Canvas &, int, int, int, int, uint32_t);
  uint32_t pixel(int, int) const;

  struct Map {
    int width = 0, height = 0;
    std::vector<uint32_t> pixels;
    uint32_t sample(double, double) const;
  };
  std::array<Map, 4> maps;
  void previewMap(const std::filesystem::path &);
  model::Mesh imported;
  const model::Mesh &geometry() const {
    return edit.geometry ? *edit.geometry : imported;
  }
  std::vector<std::filesystem::path> library;
  size_t index = 0;
  std::vector<int> faces;
  std::vector<uint8_t> part;
  std::array<double, 6> dimensions{};
  void selectPart();
  void measurePart();
  bool editPart(int, double = 0);
  void browse(int);
  void changeMesh(model::Operation);
  model::Edit edit;
  std::vector<model::Edit> undo, redo;
  uint64_t serial = 0, saved = 0;
  model::Pose clipboard = model::neutral;
  void clipCommand(int);
  std::string number;
  bool numberEvent(const SDL_Event &);
  std::string status;
  void author(Canvas &, const Palette &);
  void importedMesh(Canvas &, int, int, int, int, uint32_t);
  struct Button {
    SDL_Rect r;
    int code;
  };
  std::vector<Button> buttons;
  int type = 0, selected = 0, width = 0, height = 0;
  int tab = 0, face = -1;
  int frame = 0, subframe = 0;
  int clipboardEase = 0;
  int field = -1;
  bool wire = false, flat = false, solo = false, texture = false;
  bool hasMaps = false;
  bool copied = false;
  bool running = false;
  bool scrub = false, parts = false;
  void modify(int);
  void authorEvent(const SDL_Event &);
  void remember();
  void seek(int);

public:
  enum class Request { None, Open, Save, Close };
  const model::Mesh &assetMesh() const { return geometry(); }
  const model::Edit &assetEdit() const { return edit; }
  void create();
  void animate();
  void importFile(const std::filesystem::path &);
  void importObj(const std::filesystem::path &);
  void exportObj(const std::filesystem::path &);
  bool dirty() const { return edit.revision != saved; }
  bool playing() const { return running; }
  void tick();
  void open(View &, const editor::Document &, int sel);
  void draw(Canvas &, const Palette &);
  Request event(const SDL_Event &);
};
