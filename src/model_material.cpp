#include "model.hpp"
#include <fstream>
#include <algorithm>
#include <cmath>
namespace model {
namespace {
double dot(Vec a, Vec b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
Vec normalized(Vec a) { return a * (1. / std::sqrt(std::max(1e-12, dot(a, a)))); }
} // namespace
// GGX distribution, Smith visibility and Schlick Fresnel in linear light.
uint32_t shade(const Material &m, Vec n, Vec eye, bool unlit) {
  n = normalized(n);
  constexpr Vec light{-.48, -.60, .64};
  if (dot(n, eye) < 0)
    n = n * (-1);
  auto half = normalized(eye + light);
  double l = std::max(0., dot(n, light)), v = std::max(.001, dot(n, eye)),
         h = dot(n, half);
  double a = std::max(.08, m[3]), a2 = a * a * a * a;
  double d = 1 + h * h * (a2 - 1);
  auto smith = [&](double t) { return t + std::sqrt(a2 + (1 - a2) * t * t); };
  double specular = a2 / (d * d * smith(l) * smith(v));
  double f = std::clamp(1 - dot(eye, half), 0., 1.);
  f = f * f * f * f * f;
  uint32_t result = 0;
  for (int i = 0; i < 3; i++) {
    double base = m[i], f0 = .04 * (1 - m[4]) + base * m[4];
    double fresnel = f0 + (1 - f0) * f;
    double diffuse = base * (1 - m[4]) * (1 - fresnel);
    double value = .16 * base + .32 * f0 * (.5 + .5 * n.z) +
                   l * 1.55 * (diffuse + specular * fresnel);
    double mapped = unlit ? base : value / (1. + value);
    auto channel = uint32_t(std::round(255 * std::sqrt(std::clamp(mapped, 0., 1.))));
    result = result * 256 + channel;
  }
  return result;
}
} // namespace model

uint32_t ModelViewer::Map::sample(double u, double v) const {
  int x = std::min(width - 1, int((u - std::floor(u)) * width));
  int y = std::min(height - 1, int((v - std::floor(v)) * height));
  return pixels[size_t(y) * width + x];
}
void ModelViewer::previewMap(const std::filesystem::path &path) {
  if (!geometry().uv)
    throw std::runtime_error("Open a model with UVs before dropping a TGA map");
  if (!std::filesystem::is_regular_file(path))
    throw std::runtime_error("Select a TGA file");
  std::ifstream input(path, std::ios::binary);
  unsigned char h[18]{};
  input.read(reinterpret_cast<char *>(h), 18);
  int w = h[12] + 256 * h[13], height = h[14] + 256 * h[15];
  if (!input || h[1] || h[2] != 2 || (h[16] != 24 && h[16] != 32) || (h[17] & 192) ||
      !w || !height || w > 4096 || height > 4096)
    throw std::runtime_error(
        "Select an uncompressed 24 or 32 bit TGA up to 4096 by 4096");
  int step = h[16] / 8;
  input.seekg(18 + h[0]);
  Map next{w, height, std::vector<uint32_t>(size_t(w) * height)};
  std::vector<unsigned char> line(size_t(w) * step);
  for (int y = 0; y < height; ++y) {
    if (!input.read(reinterpret_cast<char *>(line.data()), line.size()))
      throw std::runtime_error("Incomplete TGA map");
    auto *row = next.pixels.data() + w * ((h[17] & 32) ? height - 1 - y : y);
    for (int x = 0; x < w; ++x) {
      auto *px = line.data() + x * step;
      row[(h[17] & 16) ? w - 1 - x : x] = px[0] + (px[1] << 8) + (px[2] << 16);
    }
  }
  auto stem = path.stem().u8string();
  for (auto &ch : stem)
    if (ch >= 'A' && ch <= 'Z')
      ch += 32;
  int slot = stem.find("normal") != stem.npos  ? 1
             : stem.find("rough") != stem.npos ? 2
             : stem.find("metal") != stem.npos ? 3
                                               : 0;
  const char *names[] = {"Base color", "Normal", "Roughness", "Metalness"};
  status = std::string(names[slot]) +
           " map in preview only. OBJ export keeps the numeric material.";
  maps[slot] = std::move(next);
  hasMaps = true;
  tab = 2;
  texture = solo = false;
}
