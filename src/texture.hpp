#pragma once
#include "platform.hpp"
#include "material_paint.hpp"
#include <deque>
#include <filesystem>
struct Palette;

class TexturePanel {
  using Bytes = std::vector<uint8_t>;
  struct State {
    std::shared_ptr<Bytes> data = std::make_shared<Bytes>();
    MaterialPaint masks;
    uint64_t painted = 0;
    uint64_t revision = 0;
  };
  State current;
  uint64_t mapsSaved = 0;
  bool paintingMap = false, eraseMap = false;
  int value = 100;
  int layer() const { return preview == Height ? 0 : preview == Metalness ? 1 : 2; }
  bool editableMap() const {
    return preview == Roughness || preview == Height || preview == Metalness;
  }
  std::deque<State> undo, redo;
  uint64_t saved = 0, next = 0;
  std::filesystem::path source;
  size_t offset = 0, stride = 0;
  int width = 0, height = 0, bpp = 0, radius = 3;
  bool top = false, right = false, hasAlpha = false, lockAlpha = true;
  bool dragging = false, painting = false, panning = false, typing = false;
  double zoom = 0, left = 0, upper = 0;
  int lastX = 0, lastY = 0, screenW = 0, screenH = 0;
  uint32_t brush = 0xffb649;
  std::string status, entry;
  enum Preview { Base, Normal, Roughness, Lit, Metalness, Height, Packed };
  int metal = 0, mask = 0;
  bool newImage = false;
  void checkpoint();
  Preview preview = Base;
  int relief = 4, rough = 60, contrast = 50, channel = 0, azimuth = 45;
  bool wrap = true, flipY = false, invert = false;
  uint32_t material(int x, int y, Preview mode) const;
  void exportMaps(const std::filesystem::path &destination = {});
  void decode();
  size_t address(int x, int y) const;
  uint32_t read(int x, int y) const;
  void stroke(int x, int y);
  void history(bool forward);
  void fit();

public:
  void create(std::filesystem::path, int size = 1024);
  void open(std::filesystem::path);
  void draw(Canvas &, const Palette &);
  void event(const SDL_Event &);
  bool dirty() const {
    return saved != current.revision || mapsSaved != current.painted;
  }
  void save();
  void exportMaterial(const std::filesystem::path &destination, int roughness,
                      int metalness, int strength, int variation, int heightSource,
                      int metalMask, bool tiled, bool directX, bool inverted);
};
