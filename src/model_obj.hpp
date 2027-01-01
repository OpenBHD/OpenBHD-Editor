#pragma once
#include <array>
#include <cstdint>
#include <filesystem>
#include <map>
#include <memory>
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
// Offsets in metres, yaw in degrees, uniform scale, X and Y rotations in degrees.
using Pose = std::array<double, 7>;
constexpr Pose neutral{0, 0, 0, 0, 1};
using Material = std::array<double, 5>; // Linear RGB, roughness, metalness.
enum Operation { Cube, Plane, Cylinder, Sphere, Extrude, Subdivide, Erase, Reverse };
Mesh changed(const Mesh &, int face, Operation);
void bounds(Mesh &);
uint32_t shade(const Material &, Vec normal, Vec eye, bool unlit);
struct Edit {
  Material material{.5, .52, .54, .46, .08};
  std::shared_ptr<const Mesh> geometry;
  double scale = 1;
  bool mirror = false, swapYZ = false, flip = false, center = false;
  std::map<int, Pose> keys;
  std::map<int, int> easing;
  int end = 200, fps = 20;
  int curve(int frame) const {
    auto it = keys.upper_bound(frame);
    if (it == keys.begin())
      return 0;
    auto found = easing.find(std::prev(it)->first);
    return found == easing.end() ? 0 : found->second;
  }
  uint64_t revision = 0;
};
struct Transform {
  Edit const &edit;
  Vec center;
  Pose pose;
  double c, s, cx, sx, cy, sy;
  Transform(const Edit &, Vec, const Pose &);
  Vec rotate(Vec) const;
  Vec point(Vec) const;
  Vec normal(Vec) const;
};
Pose sample(const Edit &, int);
Mesh readObj(const std::filesystem::path &, Edit &);
#ifdef OPENBHD_MCP
std::vector<unsigned char> staticGlb(const Mesh &, const Edit &);
#endif
void writeObj(const std::filesystem::path &, const Mesh &, const Edit &);
} // namespace model
