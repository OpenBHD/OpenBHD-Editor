#pragma once
#include <array>
#include <cstdint>
#include <memory>
#include <vector>

// A stroke copies only touched 64x64 tiles. Unpainted samples follow the source.
struct MaterialPaint {
  using Tile = std::array<uint8_t, 64 * 64>;
  std::array<std::vector<std::shared_ptr<Tile>>, 3> channels;
  static constexpr uint8_t automatic = 255;
  static int tile(int x, int y) { return (y / 64) * 64 + x / 64; }
  static int pixel(int x, int y) { return (y % 64) * 64 + x % 64; }
  uint8_t get(int layer, int x, int y) const {
    const auto &tiles = channels[layer];
    if (tiles.empty())
      return automatic;
    auto &p = tiles[tile(x, y)];
    return p ? (*p)[pixel(x, y)] : automatic;
  }
  double sample(int layer, int x, int y, double fallback) const {
    auto v = get(layer, x, y);
    return v == automatic ? fallback : v * .01;
  }
  void set(int layer, int x, int y, uint8_t value) {
    auto &tiles = channels[layer];
    if (tiles.empty())
      tiles.resize(4096);
    auto &p = tiles[tile(x, y)];
    if (!p) {
      p = std::make_shared<Tile>();
      p->fill(automatic);
    } else if (!p.unique())
      p = std::make_shared<Tile>(*p);
    (*p)[pixel(x, y)] = value;
  }
};
