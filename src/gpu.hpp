#pragma once

#include <cstdint>
#include <memory>
#include <vector>

struct Canvas;
struct SceneData;

// Offscreen rasterization runs synchronously on the editor's UI thread.
// The draw target carries depth and object ids for CPU markers and selection.
class GpuScene {
public:
  struct Point {
    float x, y, d, u, v;
  };
  GpuScene(int width, int height, bool top, double distance, bool grid,
           int spacing, int step, bool wire, int selected,
           const std::shared_ptr<SceneData> &scene,
           const std::vector<uint32_t> *atlas, float detailScale = 0.f);
  bool active() const { return active_; }
  void add(Point a, Point b, Point c, uint32_t color, int tile, float light,
           int id, const uint32_t *patch, int gridX, int gridY,
           const float *heights = nullptr);
  bool finish(Canvas &, int left, int upper, std::vector<float> &depth,
              std::vector<int> &ids);
  static void shutdown();
  static bool enabled();
  static bool failed();
  static void setEnabled(bool value);

private:
  bool active_ = false;
};
