#pragma once
#include "platform.hpp"
#include <deque>
#include <filesystem>
struct Palette;

class TexturePanel {
  using Bytes = std::vector<uint8_t>;
  struct State {
    Bytes data;
    uint64_t revision = 0;
  };
  State current;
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
  enum Preview { Base, Normal, Roughness, Lit };
  Preview preview = Base;
  int relief = 4, rough = 60, contrast = 50, channel = 0, azimuth = 45;
  bool wrap = true, flipY = false, invert = false;
  uint32_t material(int x, int y, Preview mode) const;
  void exportMaps();
  void decode();
  size_t address(int x, int y) const;
  uint32_t read(int x, int y) const;
  void stroke(int x, int y);
  void history(bool forward);
  void fit();

public:
  void open(std::filesystem::path);
  void draw(Canvas &, const Palette &);
  void event(const SDL_Event &);
  bool dirty() const { return saved != current.revision; }
  void save();
};
