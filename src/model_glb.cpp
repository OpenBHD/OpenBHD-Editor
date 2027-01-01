#include "model_obj.hpp"
#ifdef OPENBHD_MCP
#include <algorithm>
#include <cmath>
#include <cstring>
#include <nlohmann/json.hpp>
#include <stdexcept>

namespace model {
std::vector<unsigned char> staticGlb(const Mesh &mesh, const Edit &edit) {
  using Json = nlohmann::json;
  const auto count = mesh.corners.size();
  if (!edit.keys.empty())
    throw std::runtime_error(
        "GLB replacements are static. Save animated models as OBJ.");
  if (!count || count % 3 || count > 300000)
    throw std::runtime_error("Choose a mesh with 1 to 100000 triangles.");
  Transform tr(edit, mesh.center, neutral);
  std::vector<unsigned char> data, file;
  data.reserve(count * 32);
  auto word = [](auto &b, uint32_t value) {
    for (int i = 0; i < 4; ++i)
      b.push_back(static_cast<unsigned char>(value >> (8 * i)));
  };
  auto scalar = [&](double v, double limit) {
    if (!(std::abs(v) <= limit))
      throw std::runtime_error(
          "Model outside OpenBHD bounds. Check scale, normals and UVs.");
    float f = float(v);
    uint32_t u;
    static_assert(sizeof(u) == sizeof(f));
    std::memcpy(&u, &f, sizeof(u));
    word(data, u);
  };
  std::array<float, 3> low{2048, 2048, 2048}, high{-2048, -2048, -2048};
  bool uv = std::all_of(mesh.corners.begin(), mesh.corners.end(),
                        [](const auto &v) { return v.uv; });
  // Rotate Z-up editor coordinates to glTF Y-up. Keep hard edges and UV seams.
  for (size_t i = 0; i < count; i += 3)
    for (int j :
         {0, edit.mirror != edit.flip ? 2 : 1, edit.mirror != edit.flip ? 1 : 2}) {
      const auto &corner = mesh.corners[i + j];
      Vec p = tr.point(corner.p), n = tr.normal(corner.n);
      int k = 0;
      for (auto v : {p.x, p.z, -p.y}) {
        scalar(v, 2048);
        low[k] = std::min(low[k], float(v));
        high[k] = std::max(high[k], float(v));
        ++k;
      }
      for (auto v : {n.x, n.z, -n.y})
        scalar(v, 2);
      if (uv) {
        scalar(corner.u, 32768);
        scalar(1 - corner.v, 32768);
      }
    }
  Json doc;
  doc["asset"] = {{"version", "2.0"}, {"generator", "OpenBHD Editor"}};
  doc["scene"] = 0;
  doc["scenes"] = {{{"nodes", {0}}}};
  doc["nodes"] = {{{"mesh", 0}}};
  doc["buffers"] = {{{"byteLength", data.size()}}};
  doc["bufferViews"] = {{{"buffer", 0},
                         {"byteLength", data.size()},
                         {"byteStride", uv ? 32 : 24},
                         {"target", 34962}}};
  Json attrs = Json::object();
  auto field = [&](const char *name, int offset, const char *type) {
    auto &a = doc["accessors"];
    attrs[name] = a.size();
    a.push_back({{"bufferView", 0},
                 {"byteOffset", offset},
                 {"count", count},
                 {"componentType", 5126},
                 {"type", type}});
  };
  field("POSITION", 0, "VEC3");
  doc["accessors"][0]["min"] = low;
  doc["accessors"][0]["max"] = high;
  field("NORMAL", 12, "VEC3");
  if (uv)
    field("TEXCOORD_0", 24, "VEC2");
  Json primitive = {{"attributes", attrs}, {"material", 0}};
  doc["meshes"] = {{{"primitives", Json::array({primitive})}}};
  const auto &m = edit.material;
  for (double c : m)
    if (!(c >= 0 && c <= 1))
      throw std::runtime_error("Invalid PBR material");
  Json material = {{"baseColorFactor", {m[0], m[1], m[2], 1}},
                   {"roughnessFactor", m[3]},
                   {"metallicFactor", m[4]}};
  doc["materials"] = {{{"pbrMetallicRoughness", material}}};
  auto json = doc.dump();
  while (json.size() % 4)
    json += ' ';
  file.reserve(28 + json.size() + data.size());
  word(file, 0x46546c67);
  word(file, 2);
  word(file, 28 + json.size() + data.size());
  word(file, json.size());
  word(file, 0x4e4f534a);
  file.insert(file.end(), json.begin(), json.end());
  word(file, data.size());
  word(file, 0x004e4942);
  file.insert(file.end(), data.begin(), data.end());
  return file;
}
} // namespace model
#endif
