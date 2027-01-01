#include "model.hpp"
#include <algorithm>
#include <cmath>
#include <fstream>
#include <stdexcept>
#ifdef OPENBHD_ASSIMP
#include <assimp/DefaultIOSystem.h>
#include <assimp/Importer.hpp>
#include <assimp/postprocess.h>
#include <assimp/scene.h>
#endif

namespace {
namespace fs = std::filesystem;
std::string extension(const fs::path &file) {
  auto s = file.extension().u8string();
  for (auto &c : s)
    if (c >= 'A' && c <= 'Z')
      c += 32;
  return s;
}
bool supported(const fs::path &file) {
  auto ext = extension(file);
  if (ext == ".obj")
    return true;
#ifdef OPENBHD_ASSIMP
  for (auto type : {".fbx", ".stl", ".ply", ".3ds", ".dae", ".gltf", ".glb"})
    if (ext == type)
      return true;
#endif
  return false;
}
#ifdef OPENBHD_ASSIMP
// The importer gets the selected file in memory. glTF can also read sibling binary
// buffers.
class Buffers final : public Assimp::IOSystem {
  fs::path folder;
  Assimp::DefaultIOSystem disk;
  size_t left = 64 * 1024 * 1024;
  fs::path resolve(const char *name) const {
    if (!name || folder.empty() ||
        std::string_view(name).find_first_of(":/\\") != std::string_view::npos)
      return {};
    auto path = fs::u8path(name);
    if (extension(path) != ".bin" || path.has_parent_path())
      return {};
    path = folder / path;
    std::error_code ec;
    if (!fs::is_regular_file(fs::symlink_status(path, ec)))
      return {};
    return path;
  }

public:
  explicit Buffers(fs::path dir) : folder(std::move(dir)) {}
  bool Exists(const char *name) const override { return !resolve(name).empty(); }
  char getOsSeparator() const override { return '/'; }
  Assimp::IOStream *Open(const char *name, const char *mode) override {
    if (std::string_view(mode) != "rb" && std::string_view(mode) != "r")
      return nullptr;
    auto path = resolve(name);
    std::error_code ec;
    auto n = fs::file_size(path, ec);
    if (ec || !n || n > left)
      return nullptr;
    left -= n;
    return disk.Open(path.u8string().c_str(), "rb");
  }
  void Close(Assimp::IOStream *file) override { disk.Close(file); }
};
model::Mesh readAsset(const fs::path &file, model::Edit &edit) {
  if (!fs::is_regular_file(file))
    throw std::runtime_error("Choose a regular model file");
  auto n = fs::file_size(file);
  if (!n || n > 64 * 1024 * 1024)
    throw std::runtime_error("Choose a nonempty model up to 64 MiB");
  std::vector<char> bytes(n);
  if (!std::ifstream(file, std::ios::binary).read(bytes.data(), n))
    throw std::runtime_error("Cannot read model");
  auto ext = extension(file);
  Assimp::Importer reader;
  reader.SetIOHandler(
      new Buffers(ext == ".gltf" ? fs::absolute(file).parent_path() : fs::path{}));
  auto scene = reader.ReadFileFromMemory(
      bytes.data(), n,
      aiProcess_Triangulate | aiProcess_GenSmoothNormals |
          aiProcess_ValidateDataStructure | aiProcess_PreTransformVertices |
          aiProcess_SortByPType | aiProcess_FindInvalidData,
      ext.c_str() + 1);
  if (!scene)
    throw std::runtime_error("Cannot import model. " +
                             std::string(reader.GetErrorString()).substr(0, 180));
  model::Mesh result;
  auto unit = [](double x, double fallback) {
    return std::isfinite(x) ? std::clamp(x, 0., 1.) : fallback;
  };
  for (unsigned i = 0; i < scene->mNumMeshes; ++i) {
    auto &mesh = *scene->mMeshes[i];
    if (!(mesh.mPrimitiveTypes & aiPrimitiveType_TRIANGLE))
      continue;
    if (!mesh.HasNormals() || mesh.mNumFaces > 100000 - result.corners.size() / 3)
      throw std::runtime_error("Expected normals and up to 100,000 triangles");
    if (result.corners.empty() && mesh.mMaterialIndex < scene->mNumMaterials) {
      auto &src = *scene->mMaterials[mesh.mMaterialIndex];
      aiColor4D color;
      auto &m = edit.material;
      if (src.Get(AI_MATKEY_BASE_COLOR, color) == AI_SUCCESS ||
          src.Get(AI_MATKEY_COLOR_DIFFUSE, color) == AI_SUCCESS) {
        m[0] = unit(color.r, m[0]);
        m[1] = unit(color.g, m[1]);
        m[2] = unit(color.b, m[2]);
      }
      float v;
      if (src.Get(AI_MATKEY_ROUGHNESS_FACTOR, v) == AI_SUCCESS)
        m[3] = unit(v, m[3]);
      if (src.Get(AI_MATKEY_METALLIC_FACTOR, v) == AI_SUCCESS)
        m[4] = unit(v, m[4]);
    }
    for (unsigned j = 0; j < mesh.mNumFaces; ++j) {
      auto &face = mesh.mFaces[j];
      if (face.mNumIndices != 3)
        continue;
      for (unsigned k = 0; k < 3; ++k) {
        auto index = face.mIndices[k];
        if (index >= mesh.mNumVertices)
          throw std::runtime_error("Invalid model index");
        auto a = mesh.mVertices[index], b = mesh.mNormals[index];
        if (ext == ".gltf" || ext == ".glb") {
          a = {a.x, -a.z, a.y};
          b = {b.x, -b.z, b.y};
        }
        bool uv = mesh.HasTextureCoords(0);
        auto t = uv ? mesh.mTextureCoords[0][index] : aiVector3D{};
        double length = std::hypot(double(b.x), double(b.y), double(b.z));
        if (!std::isfinite(length) || length < 1e-9 ||
            !(std::abs(t.x) <= 100000 && std::abs(t.y) <= 100000))
          throw std::runtime_error("Invalid model attributes");
        result.corners.push_back({{a.x, a.y, a.z},
                                  {b.x / length, b.y / length, b.z / length},
                                  t.x,
                                  t.y,
                                  uv});
      }
    }
  }
  model::bounds(result);
  return result;
}
#endif
} // namespace
void ModelViewer::importFile(const std::filesystem::path &file) {
  if (fs::is_directory(file)) {
    std::vector<fs::path> files;
    int count = 0;
    for (auto &item : fs::directory_iterator(file)) {
      if (++count > 4096)
        throw std::runtime_error("Choose a folder with up to 4096 entries");
      if (fs::is_regular_file(item.symlink_status()) && supported(item.path()))
        files.push_back(item.path());
    }
    if (files.empty())
      throw std::runtime_error("No supported models in this folder");
    std::sort(files.begin(), files.end());
    importFile(files.front());
    library = std::move(files);
    return;
  }
  if (extension(file) == ".tga")
    return previewMap(file);
  if (!supported(file))
    throw std::runtime_error("Unsupported model format in this build");
  if (extension(file) == ".obj")
    return importObj(file);
#ifdef OPENBHD_ASSIMP
  ModelViewer next;
  next.imported = readAsset(file, next.edit);
  next.name = file.filename().u8string();
  next.extent = next.imported.extent;
  *this = std::move(next);
#endif
}
void ModelViewer::browse(int direction) {
  if (library.empty())
    return;
  if (dirty()) {
    status = "Export your edits before changing models.";
    return;
  }
  size_t target = (index + library.size() + direction) % library.size();
  ModelViewer next;
  next.importFile(library[target]);
  next.library = std::move(library);
  next.index = target;
  *this = std::move(next);
}
