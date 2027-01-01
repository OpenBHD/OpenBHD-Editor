#pragma once
#include <array>
#include <cstdint>
#include <filesystem>
#include <map>
#include <string>
#include <vector>

namespace model {
struct Vec {
  double x = 0, y = 0, z = 0;
  Vec operator-(Vec b) const { return {x - b.x, y - b.y, z - b.z}; }
  Vec operator+(Vec b) const { return {x + b.x, y + b.y, z + b.z}; }
  Vec operator*(double k) const { return {x * k, y * k, z * k}; }
};
struct Corner {
  Vec p, n;
  double u = 0, v = 0;
  bool uv = false;
};
struct Mesh {
  std::vector<Corner> corners;
  Vec center{};
  double extent = 1;
  bool uv = false;
};
// Offsets in metres, yaw in degrees, uniform scale.
using Pose = std::array<double, 5>;
constexpr Pose neutral{0, 0, 0, 0, 1};
struct Edit {
  double scale = 1;
  bool mirror = false, swapYZ = false, flip = false, center = false;
  std::map<int, Pose> keys;
  uint64_t revision = 0;
};
struct Transform {
  Edit const &edit;
  Vec center;
  Pose pose;
  double c, s;
  Transform(const Edit &, Vec, const Pose &);
  Vec rotate(Vec) const;
  Vec point(Vec) const;
  Vec normal(Vec) const;
};
Pose sample(const Edit &, int);
Mesh readObj(const std::filesystem::path &, Edit &);
void writeObj(const std::filesystem::path &, const Mesh &, const Edit &);
} // namespace model
