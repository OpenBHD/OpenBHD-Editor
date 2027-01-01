#include "../src/mod_convert.hpp"
#include "../src/model_obj.hpp"
#include <cassert>
#include <cstring>
#include <iostream>
#include <stdexcept>
#include <string>
using namespace modding;

static void word(Bytes &b, unsigned value) {
  for (int i = 0; i < 4; ++i)
    b.push_back((value >> (8 * i)) & 255);
}
static Bytes glb() {
  std::string json =
      R"({"asset":{"version":"2.0"},"nodes":[{"mesh":0}],"buffers":[{"byteLength":40}],
 "bufferViews":[{"buffer":0,"byteLength":36,"byteStride":12},{"buffer":0,"byteOffset":36,"byteLength":3}],
 "accessors":[{"bufferView":0,"count":3,"type":"VEC3","componentType":5126},{"bufferView":1,"count":3,"type":"SCALAR","componentType":5121}],
 "meshes":[{"primitives":[{"attributes":{"POSITION":0},"indices":1,"material":0}]}],
 "materials":[{"pbrMetallicRoughness":{"baseColorFactor":[1,0,0,1],"metallicFactor":0,"roughnessFactor":0.5}}]})";
  while (json.size() % 4)
    json += ' ';
  Bytes out;
  word(out, 0x46546c67);
  word(out, 2);
  word(out, 28 + 40 + json.size());
  word(out, json.size());
  word(out, 0x4e4f534a);
  out.insert(out.end(), json.begin(), json.end());
  word(out, 40);
  word(out, 0x004e4942);
  for (int i = 0; i < 9; ++i)
    word(out, i % 4 == 0 ? 0x3f800000 : 0);
  word(out, 0x20100);
  return out;
}
int main() {
#ifdef OPENBHD_MCP
  const auto mesh = glb();
  auto compile = [](const Bytes &v) { return convert({{1489, v, {}}}); };
  auto rejects = [&](const Bytes &v) {
    try {
      compile(v);
    } catch (const std::runtime_error &) {
      return true;
    }
    return false;
  };
  auto cube = model::changed({}, -1, model::Cube);
  model::Edit edit;
  edit.mirror = true;
  auto replacement = compile(model::staticGlb(cube, edit));
  assert(replacement.size() == 68 + 100 * cube.corners.size() / 3);
  auto output = compile(mesh);
  assert(output.size() == 168 && !std::memcmp(output.data(), "BHDMOD01", 8));
  assert(output[40] == 0 && output[41] == 0 && output[42] == 255 && output[43] == 255);
  assert(output[146] == 128 && output[147] == 191);
  for (size_t i = 0; i < mesh.size(); ++i)
    assert(rejects({mesh.begin(), mesh.begin() + i}));
  for (size_t i = 0; i < 3; ++i) {
    auto copy = mesh;
    copy[copy.size() - 4 + i] = 3;
    assert(rejects(copy));
  }
  auto nan = mesh;
  nan[nan.size() - 37] = 127;
  nan[nan.size() - 38] = 192;
  assert(rejects(nan));
  auto reordered = mesh;
  std::swap(reordered[reordered.size() - 3], reordered[reordered.size() - 4]);
  assert(compile(reordered) != output);
  std::cout << "GLB geometry, material channels, winding and malformed data passed\n";
#endif
}
