#include "mod_convert.hpp"
#include <SDL3/SDL.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <map>
#include <memory>
#include <stdexcept>
#ifdef OPENBHD_MCP
#include <nlohmann/json.hpp>
#endif

namespace modding {
#ifdef OPENBHD_MCP
namespace {
using Json = nlohmann::json;
using Tint = std::array<double, 4>;
constexpr Tint white{1, 1, 1, 1};
constexpr size_t limit = 64u << 20;
void check(bool ok, const char *why = "Invalid GLB data") {
  if (!ok)
    throw std::runtime_error(why);
}
size_t number(const Json &j, size_t max = limit) {
  check(j.is_number_unsigned() && j.get<uint64_t>() <= max);
  return j.get<size_t>();
}
size_t field(const Json &j, const char *name, size_t defaultValue = 0) {
  return j.contains(name) ? number(j.at(name)) : defaultValue;
}
double factor(const Json &v) {
  check(v.is_number());
  double f = v.get<double>();
  check(f >= 0 && f <= 1);
  return f;
}
const Json &row(const Json &a, size_t i) {
  check(a.is_array() && i < a.size());
  return a.at(i);
}
struct Block {
  const unsigned char *p = nullptr;
  size_t n = 0;
  Block sub(size_t offset, size_t count) const {
    check(offset <= n && count <= n - offset);
    return {p + offset, count};
  }
  uint32_t word(size_t offset) const {
    uint32_t v;
    std::memcpy(&v, sub(offset, 4).p, 4);
    return SDL_Swap32LE(v);
  }
  float scalar(size_t offset, float bound) const {
    auto v = word(offset);
    float f;
    std::memcpy(&f, &v, 4);
    check(std::isfinite(f) && std::abs(f) <= bound,
          "Vertex or texture coordinate outside the engine range");
    return f;
  }
};
struct Writer {
  Bytes bytes;
  void reserve(size_t extra) {
    check(extra <= limit - bytes.size(), "Compiled models exceed 64 MiB");
  }
  void word(uint32_t v) {
    reserve(4);
    auto i = bytes.size();
    bytes.resize(i + 4);
    v = SDL_Swap32LE(v);
    std::memcpy(bytes.data() + i, &v, 4);
  }
  void scalar(float f) {
    uint32_t v;
    std::memcpy(&v, &f, 4);
    word(v);
  }
  void image(Block data, Tint tint = white) {
#if SDL_VERSION_ATLEAST(3, 4, 0)
    check(data.n >= 33 && !std::memcmp(data.p, "\x89PNG\r\n\x1a\n", 8) &&
              !std::memcmp(data.p + 8, "\0\0\0\rIHDR", 8),
          "Choose a PNG texture");
    auto w = SDL_Swap32(data.word(16)), h = SDL_Swap32(data.word(20));
    check(w && w <= 2048 && h && h <= 2048 && data.p[24] == 8 &&
              (data.p[25] == 2 || data.p[25] == 6) && !data.p[26] && !data.p[27] &&
              !data.p[28],
          "Use non-interlaced RGB or RGBA PNG up to 2048 by 2048");
    reserve(8 + 4 * w * h);
    auto io = SDL_IOFromConstMem(data.p, data.n);
    check(io != nullptr);
    std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)> surface(
        SDL_LoadPNG_IO(io, true), SDL_DestroySurface);
    check(surface && surface->w == int(w) && surface->h == int(h), "Cannot decode PNG");
    word(w);
    word(h);
    auto at = bytes.size();
    bytes.resize(at + 4 * w * h);
    check(SDL_ConvertPixels(w, h, surface->format, surface->pixels, surface->pitch,
                            SDL_PIXELFORMAT_BGRA32, bytes.data() + at, 4 * w));
    if (tint != white)
      for (int ch = 0; ch < 4; ++ch) {
        double scale = ch == 3 ? tint[3] : std::pow(tint[2 - ch], 1. / 2.2);
        unsigned char lut[256];
        for (int i = 0; i < 256; ++i)
          lut[i] = static_cast<unsigned char>(std::nearbyint(i * scale));
        for (size_t pos = at + ch; pos < bytes.size(); pos += 4)
          bytes[pos] = lut[bytes[pos]];
      }
#else
    (void)data;
    (void)tint;
    throw std::runtime_error("PNG replacements require SDL 3.4");
#endif
  }
};
struct Accessor {
  Block b;
  size_t count = 0, step = 0, width = 0;
  Block get(size_t i) const {
    check(i < count, "GLB index outside the attribute buffer");
    return b.sub(step * i, width);
  }
  size_t index(size_t i) const {
    auto data = get(i);
    if (width == 1)
      return data.p[0];
    if (width == 2)
      return data.p[0] + 256u * data.p[1];
    return data.word(0);
  }
};
struct Glb {
  Json doc;
  Block bin;
  std::vector<size_t> materials;
  Writer geometry;
  explicit Glb(Block raw, bool texture) {
    check(raw.n <= limit && raw.word(0) == 0x46546c67 && raw.word(4) == 2 &&
          raw.word(8) == raw.n && raw.word(16) == 0x4e4f534a);
    size_t len = raw.word(12);
    check(len <= 4 * 1024 * 1024 && raw.word(24 + len) == 0x004e4942 &&
          raw.word(20 + len) + 28ull + len == raw.n);
    Block json = raw.sub(20, len);
    doc = Json::parse(json.p, json.p + len, [](int depth, Json::parse_event_t, Json &) {
      check(depth < 48);
      return true;
    });
    const auto &buffers = doc.at("buffers");
    const auto &buffer = row(buffers, 0);
    check(doc.at("asset").at("version") == "2.0" && buffers.size() == 1 &&
          !buffer.contains("uri"));
    bin = raw.sub(len + 28, number(buffer.at("byteLength")));
    const auto &node = row(doc.at("nodes"), 0);
    check(doc.at("nodes").size() == 1 && doc.at("meshes").size() == 1 &&
              node.at("mesh") == 0 && doc["skins"].empty() &&
              doc["animations"].empty() && doc["extensionsRequired"].empty(),
          "Export one static GLB mesh with transforms applied");
    for (auto it = node.begin(); it != node.end(); ++it)
      check(it.key() == "name" || it.key() == "mesh" || it.key() == "extras",
            "Apply node transforms before export");
    auto &parts = row(doc.at("meshes"), 0).at("primitives");
    check(parts.is_array() && !parts.empty() && parts.size() <= 128);
    for (auto &part : parts)
      primitive(part, texture);
  }
  Block block(const Json &id) const {
    auto &v = row(doc.at("bufferViews"), number(id));
    check(v.at("buffer") == 0);
    return bin.sub(field(v, "byteOffset"), number(v.at("byteLength")));
  }
  Accessor attribute(const Json &j, const char *type, size_t width) const {
    auto &a = row(doc.at("accessors"), number(j));
    check(a.at("type") == type && !a.contains("sparse") &&
          !a.value("normalized", false));
    auto mode = number(a.at("componentType"));
    if (!width) {
      check(mode == 5121 || mode == 5123 || mode == 5125);
      width = mode == 5121 ? 1 : mode == 5123 ? 2 : 4;
    } else
      check(mode == 5126);
    auto &id = a.at("bufferView");
    Block b = block(id);
    auto step = field(row(doc.at("bufferViews"), number(id)), "byteStride", width);
    auto count = number(a.at("count"), 300000);
    check(count && step >= width && step <= 252);
    return {b.sub(field(a, "byteOffset"), (count - 1) * step + width), count, step,
            width};
  }
  void primitive(const Json &part, bool overrideTexture) {
    check(field(part, "mode", 4) == 4 &&
          (!part.contains("targets") || part.at("targets").empty()));
    const auto &a = part.at("attributes");
    auto pos = attribute(a.at("POSITION"), "VEC3", 12);
    Accessor uv, normal, indices;
    if (a.contains("TEXCOORD_0"))
      uv = attribute(a.at("TEXCOORD_0"), "VEC2", 8);
    if (a.contains("NORMAL"))
      normal = attribute(a.at("NORMAL"), "VEC3", 12);
    if (part.contains("indices"))
      indices = attribute(part.at("indices"), "SCALAR", 0);
    size_t count = indices.count ? indices.count : pos.count;
    check(count % 3 == 0 && geometry.bytes.size() / 100 + count / 3 <= 100000,
          "Use at most 100000 triangles per mesh");
    auto key = overrideTexture ? SIZE_MAX : field(part, "material", SIZE_MAX);
    auto id =
        size_t(std::find(materials.begin(), materials.end(), key) - materials.begin());
    if (id == materials.size())
      materials.push_back(key);
    for (size_t i = 0; i < count; ++i) {
      if (i % 3 == 0)
        geometry.word(id);
      size_t k = indices.count ? indices.index(i) : i;
      auto v = pos.get(k);
      geometry.scalar(v.scalar(0, 2048));
      geometry.scalar(v.scalar(4, 2048));
      geometry.scalar(-v.scalar(8, 2048));
      for (int c : {0, 4})
        geometry.scalar(uv.count ? uv.get(k).scalar(c, 32768) : 0);
      for (int c : {0, 4, 8}) {
        float n = normal.count ? normal.get(k).scalar(c, 2) : 0;
        geometry.scalar(c == 8 && normal.count ? -n : n);
      }
    }
  }
  void map(Writer &out, const Json &owner, const char *key,
           const Tint *tint = nullptr) const {
    if (!owner.contains(key)) {
      if (!tint) {
        out.word(0);
        out.word(0);
        return;
      }
      out.word(1);
      out.word(1);
      for (int ch : {2, 1, 0, 3})
        out.bytes.push_back(static_cast<unsigned char>(std::nearbyint(
            255 * (ch == 3 ? (*tint)[3] : std::pow((*tint)[ch], 1. / 2.2)))));
      return;
    }
    auto &slot = owner.at(key);
    check(field(slot, "texCoord") == 0 && !slot.contains("extensions"));
    auto &texture = row(doc.at("textures"), number(slot.at("index")));
    auto &image = row(doc.at("images"), number(texture.at("source")));
    check(image.at("mimeType") == "image/png" && !image.contains("uri"),
          "Embed PNG textures in the GLB");
    out.image(block(image.at("bufferView")), tint ? *tint : white);
  }
  void material(Writer &out, size_t id) const {
    const Json empty = Json::object();
    auto &m = id == SIZE_MAX ? empty : row(doc.at("materials"), id);
    auto &p = m.contains("pbrMetallicRoughness") ? m.at("pbrMetallicRoughness") : empty;
    check(m.is_object() && p.is_object());
    Tint tint = white;
    if (p.contains("baseColorFactor")) {
      auto &f = p.at("baseColorFactor");
      check(f.size() == 4);
      for (size_t i = 0; i < 4; ++i)
        tint[i] = factor(row(f, i));
    }
    for (auto name : {"metallicFactor", "roughnessFactor"})
      out.scalar(p.contains(name) ? factor(p.at(name)) : 1.);
    map(out, p, "baseColorTexture", &tint);
    map(out, m, "normalTexture");
    map(out, p, "metallicRoughnessTexture");
    map(out, m, "occlusionTexture");
  }
};
} // namespace
#endif
Bytes convert(const std::vector<Replacement> &items) {
  if (items.empty())
    return {};
#ifdef OPENBHD_MCP
  check(items.size() <= 128);
  std::map<int, const Replacement *> ordered;
#ifdef OPENBHD_ENGINE
  static const std::map<int, const char *> allowed = {
#include "items.inc"
  };
#endif
  for (auto &r : items) {
#ifdef OPENBHD_ENGINE
    check(allowed.count(r.type), "Choose a supported world model");
#endif
    check(r.type > 0 && r.type <= 65535 && ordered.emplace(r.type, &r).second &&
          (!r.model.empty() || !r.texture.empty()));
  }
  Writer out{{'B', 'H', 'D', 'M', 'O', 'D', '0', '1'}};
  out.word(ordered.size());
  size_t total = 0;
  try {
    for (auto [type, r] : ordered) {
      std::unique_ptr<Glb> mesh;
      if (!r->model.empty())
        mesh = std::make_unique<Glb>(Block{r->model.data(), r->model.size()},
                                     !r->texture.empty());
      size_t faces = mesh ? mesh->geometry.bytes.size() / 100 : 0;
      total += faces;
      check(total <= 200000, "Use at most 200000 triangles per project");
      out.word(type);
      out.word(faces);
      out.word(mesh ? mesh->materials.size() : 1);
      if (!r->texture.empty()) {
        check(r->texture.size() <= limit);
        out.scalar(0);
        out.scalar(.7f);
        out.image({r->texture.data(), r->texture.size()});
        for (int i = 0; i < 6; ++i)
          out.word(0);
      } else
        for (auto id : mesh->materials)
          mesh->material(out, id);
      if (mesh) {
        auto &data = mesh->geometry.bytes;
        out.reserve(data.size());
        out.bytes.insert(out.bytes.end(), data.begin(), data.end());
      }
    }
  } catch (const Json::exception &) {
    throw std::runtime_error("Malformed GLB scene or material");
  }
  return std::move(out.bytes);
#else
  throw std::runtime_error("Build with JSON support to compile model replacements");
#endif
}
} // namespace modding
