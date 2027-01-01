#ifdef OPENBHD_GPU
#include "gpu.hpp"
#include "platform.hpp"

#include <algorithm>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <stdexcept>

namespace {
constexpr auto format = SDL_GPU_TEXTUREFORMAT_R32G32B32A32_UINT;
constexpr auto depthFormat = SDL_GPU_TEXTUREFORMAT_D32_FLOAT;
struct Triangle {
  float a[4], b[4], c[4], uv[2];
  int tile, id;
  float detail[4];
  uint32_t patch[4];
  float heights[4];
};
struct Camera {
  float scaleX, scaleY, distance;
  int top;
  float dx, dy;
  int step, spacing;
};
struct Surface {
  int top, wire, selected, grid, step, spacing, tiles;
  float detailScale;
};
static_assert(sizeof(Triangle) == 112 && sizeof(Camera) == 32 &&
              sizeof(Surface) == 32);
template <class T> T check(T result) {
  if (!result)
    throw std::runtime_error(SDL_GetError());
  return result;
}

struct Storage {
  SDL_GPUBuffer *gpu = nullptr;
  SDL_GPUTransferBuffer *staging = nullptr;
  Uint32 capacity = 0;
  void release(SDL_GPUDevice *device) {
    if (gpu)
      SDL_ReleaseGPUBuffer(device, gpu);
    if (staging)
      SDL_ReleaseGPUTransferBuffer(device, staging);
    *this = {};
  }
  void fill(SDL_GPUDevice *device, const void *source, Uint32 size) {
    if (size > capacity) {
      release(device);
      capacity = (size + 65535u) & ~65535u;
      SDL_GPUBufferCreateInfo bi{SDL_GPU_BUFFERUSAGE_GRAPHICS_STORAGE_READ,
                                 capacity, 0};
      gpu = check(SDL_CreateGPUBuffer(device, &bi));
      SDL_GPUTransferBufferCreateInfo ti{SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD,
                                         capacity, 0};
      staging = check(SDL_CreateGPUTransferBuffer(device, &ti));
    }
    void *dst = check(SDL_MapGPUTransferBuffer(device, staging, false));
    std::memcpy(dst, source, size);
    SDL_UnmapGPUTransferBuffer(device, staging);
  }
  void send(SDL_GPUCopyPass *copy, Uint32 size) const {
    SDL_GPUTransferBufferLocation source{staging, 0};
    SDL_GPUBufferRegion target{gpu, 0, size};
    SDL_UploadToGPUBuffer(copy, &source, &target, false);
  }
};

struct Renderer {
  SDL_GPUDevice *device = nullptr;
  SDL_GPUGraphicsPipeline *pipeline = nullptr;
  SDL_GPUTexture *target = nullptr, *depth = nullptr;
  SDL_GPUTransferBuffer *readback = nullptr;
  Storage geometry, atlas;
  Uint32 w = 0, h = 0, allocationWidth = 0;
  std::weak_ptr<SceneData> scene;
  std::vector<Triangle> triangles;
  Camera camera{};
  Surface surface{};
  bool overflow = false;
  Uint32 atlasBytes = 0;
  void releaseTargets() {
    if (readback)
      SDL_ReleaseGPUTransferBuffer(device, readback);
    if (target)
      SDL_ReleaseGPUTexture(device, target);
    if (depth)
      SDL_ReleaseGPUTexture(device, depth);
    target = depth = nullptr;
    readback = nullptr;
  }
  ~Renderer() {
    if (!device)
      return;
    SDL_WaitForGPUIdle(device);
    releaseTargets();
    geometry.release(device);
    atlas.release(device);
    if (pipeline)
      SDL_ReleaseGPUGraphicsPipeline(device, pipeline);
    SDL_DestroyGPUDevice(device);
  }
  SDL_GPUShader *shader(const char *file, SDL_GPUShaderStage stage) {
    auto base = check(SDL_GetBasePath());
    std::ifstream input(std::filesystem::u8path(base) / file,
                        std::ios::binary | std::ios::ate);
    auto size = input.tellg();
    if (size <= 0 || size > 1024 * 1024 || size % 4)
      throw std::runtime_error("Missing or invalid editor shaders");
    std::vector<Uint32> bytes(size / 4);
    input.seekg(0);
    if (!input.read(reinterpret_cast<char *>(bytes.data()), size) ||
        bytes[0] != 0x07230203)
      throw std::runtime_error("Invalid SPIR-V");
    SDL_GPUShaderCreateInfo shader{};
    shader.code_size = size;
    shader.code = reinterpret_cast<const Uint8 *>(bytes.data());
    shader.entrypoint = "main";
    shader.format = SDL_GPU_SHADERFORMAT_SPIRV;
    shader.stage = stage;
    shader.num_storage_buffers = shader.num_uniform_buffers = 1;
    return check(SDL_CreateGPUShader(device, &shader));
  }
  void init() {
    device =
        check(SDL_CreateGPUDevice(SDL_GPU_SHADERFORMAT_SPIRV, false, "vulkan"));
    check(SDL_GPUTextureSupportsFormat(device, format, SDL_GPU_TEXTURETYPE_2D,
                                       SDL_GPU_TEXTUREUSAGE_COLOR_TARGET));
    check(SDL_GPUTextureSupportsFormat(
        device, depthFormat, SDL_GPU_TEXTURETYPE_2D,
        SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET));
    SDL_GPUGraphicsPipelineCreateInfo info{};
    SDL_GPUColorTargetDescription attachment{};
    attachment.format = format;
    info.target_info.color_target_descriptions = &attachment;
    info.target_info.num_color_targets = 1;
    info.target_info.has_depth_stencil_target = true;
    info.target_info.depth_stencil_format = depthFormat;
    info.depth_stencil_state.compare_op = SDL_GPU_COMPAREOP_LESS;
    info.depth_stencil_state.enable_depth_test = true;
    info.depth_stencil_state.enable_depth_write = true;
    info.rasterizer_state.enable_depth_clip = true;
    info.vertex_shader = shader("gpu.vert.spv", SDL_GPU_SHADERSTAGE_VERTEX);
    try {
      info.fragment_shader =
          shader("gpu.frag.spv", SDL_GPU_SHADERSTAGE_FRAGMENT);
    } catch (...) {
      SDL_ReleaseGPUShader(device, info.vertex_shader);
      throw;
    }
    pipeline = SDL_CreateGPUGraphicsPipeline(device, &info);
    SDL_ReleaseGPUShader(device, info.vertex_shader);
    SDL_ReleaseGPUShader(device, info.fragment_shader);
    check(pipeline);
  }
  void resize(Uint32 width, Uint32 height) {
    // Split panes can differ by one pixel. Keep one target across both draws.
    w = width;
    if (width <= allocationWidth && width + 32 >= allocationWidth &&
        height == h)
      return;
    releaseTargets();
    allocationWidth = std::min(width + 16, 8192u);
    h = height;
    SDL_GPUTextureCreateInfo info{};
    info.type = SDL_GPU_TEXTURETYPE_2D;
    info.width = allocationWidth;
    info.height = h;
    info.layer_count_or_depth = info.num_levels = 1;
    info.format = format;
    info.usage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET;
    target = check(SDL_CreateGPUTexture(device, &info));
    info.format = depthFormat;
    info.usage = SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET;
    depth = check(SDL_CreateGPUTexture(device, &info));
    SDL_GPUTransferBufferCreateInfo ti{SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD,
                                       allocationWidth * h * 16, 0};
    readback = check(SDL_CreateGPUTransferBuffer(device, &ti));
  }
  void submit() {
    Uint32 bytes = Uint32(triangles.size() * sizeof(Triangle));
    geometry.fill(device, triangles.data(), bytes);
    auto cmd = check(SDL_AcquireGPUCommandBuffer(device));
    auto copy = SDL_BeginGPUCopyPass(cmd);
    geometry.send(copy, bytes);
    if (atlasBytes)
      atlas.send(copy, atlasBytes);
    SDL_EndGPUCopyPass(copy);
    SDL_GPUColorTargetInfo color{};
    color.texture = target;
    color.load_op = SDL_GPU_LOADOP_CLEAR;
    color.store_op = SDL_GPU_STOREOP_STORE;
    SDL_GPUDepthStencilTargetInfo z{};
    z.texture = depth;
    z.clear_depth = 1;
    z.load_op = SDL_GPU_LOADOP_CLEAR;
    z.store_op = SDL_GPU_STOREOP_DONT_CARE;
    SDL_PushGPUVertexUniformData(cmd, 0, &camera, sizeof camera);
    SDL_PushGPUFragmentUniformData(cmd, 0, &surface, sizeof surface);
    auto pass = SDL_BeginGPURenderPass(cmd, &color, 1, &z);
    SDL_GPUViewport viewport{0, 0, float(w), float(h), 0, 1};
    SDL_SetGPUViewport(pass, &viewport);
    SDL_BindGPUGraphicsPipeline(pass, pipeline);
    SDL_BindGPUVertexStorageBuffers(pass, 0, &geometry.gpu, 1);
    SDL_BindGPUFragmentStorageBuffers(pass, 0, &atlas.gpu, 1);
    SDL_DrawGPUPrimitives(pass, Uint32(triangles.size() * 3), 1, 0, 0);
    SDL_EndGPURenderPass(pass);
    copy = SDL_BeginGPUCopyPass(cmd);
    SDL_GPUTextureRegion region{target, 0, 0, 0, 0, 0, w, h, 1};
    SDL_GPUTextureTransferInfo dst{readback, 0, w, h};
    SDL_DownloadFromGPUTexture(copy, &region, &dst);
    SDL_EndGPUCopyPass(copy);
    auto fence = check(SDL_SubmitGPUCommandBufferAndAcquireFence(cmd));
    bool ok = SDL_WaitForGPUFences(device, true, &fence, 1);
    SDL_ReleaseGPUFence(device, fence);
    check(ok);
  }
};
std::unique_ptr<Renderer> backend;
bool hasFailed = false;
void disable(const std::exception &e) {
  SDL_LogWarn(SDL_LOG_CATEGORY_RENDER, "Vulkan editor preview disabled: %s",
              e.what());
  hasFailed = true;
  backend.reset();
}
} // namespace
GpuScene::GpuScene(int w, int h, bool top, double distance, bool grid,
                   int spacing, int step, bool wire, int selected,
                   const std::shared_ptr<SceneData> &scene,
                   const std::vector<uint32_t> *atlas, float detailScale) {
  if (!enabled() || w < 1 || h < 1 || w > 8192 || h > 8192 ||
      size_t(w) * h > 9000000 || (atlas && atlas->size() > 1024 * 16384))
    return;
  try {
    if (!backend) {
      backend = std::make_unique<Renderer>();
      backend->init();
    }
    auto &r = *backend;
    r.resize(w, h);
    r.overflow = false;
    r.triangles.clear();
    r.camera = {h * 1.62f / w, 1.62f, float(distance), top, 1.f / w,
                -1.f / h,      step,  spacing};
    r.surface = {top,
                 wire,
                 selected,
                 grid,
                 step,
                 spacing,
                 atlas ? int(atlas->size() / 16384) : 0,
                 detailScale};
    r.atlasBytes = 0;
    if (!scene || r.scene.lock() != scene || !r.atlas.gpu) {
      uint32_t empty[4] = {};
      r.atlasBytes = r.surface.tiles ? Uint32(atlas->size() * 4) : 16;
      r.atlas.fill(r.device, r.surface.tiles ? atlas->data() : empty,
                   r.atlasBytes);
      r.scene = scene;
    }
    active_ = true;
  } catch (const std::exception &e) {
    disable(e);
  }
}
void GpuScene::add(Point a, Point b, Point c, uint32_t color, int tile,
                   float light, int id, const uint32_t *patch, int gridX,
                   int gridY, const float *heights) {
  auto &r = *backend;
  if (r.overflow)
    return;
  if (r.triangles.size() >= 524288) {
    r.overflow = true;
    return;
  }
  Triangle t{{a.x, a.y, a.d, a.u},
             {b.x, b.y, b.d, b.u},
             {c.x, c.y, c.d, c.u},
             {a.v, b.v},
             tile,
             id,
             {light, float(gridX), float(gridY), c.v},
             {color, 0, 0, 0},
             {}};
  if (tile == -2 && patch)
    std::copy_n(patch, 4, t.patch);
  if (heights)
    std::copy_n(heights, 4, t.heights);
  try {
    r.triangles.push_back(t);
  } catch (const std::bad_alloc &) {
    r.overflow = true;
  }
}
bool GpuScene::finish(Canvas &out, int left, int upper,
                      std::vector<float> &depth, std::vector<int> &ids) {
  auto &r = *backend;
  try {
    if (r.overflow || left < 0 || upper < 0 || left > out.w - int(r.w) ||
        upper > out.h - int(r.h) || ids.size() < r.w * r.h ||
        depth.size() < r.w * r.h || out.pixels.size() < size_t(out.w) * out.h)
      throw std::runtime_error("Viewport exceeds GPU preview limits");
    if (r.triangles.empty()) {
      r.scene.reset();
      return true;
    }
    r.submit();
    auto pixels = static_cast<const uint32_t *>(
        check(SDL_MapGPUTransferBuffer(r.device, r.readback, false)));
    for (Uint32 j = 0; j < r.h; ++j) {
      auto dst = out.pixels.data() + (j + upper) * out.w + left;
      for (Uint32 i = 0; i < r.w; ++i, pixels += 4)
        if (pixels[3]) {
          dst[i] = pixels[0];
          ids[j * r.w + i] = int(pixels[1]);
          std::memcpy(&depth[j * r.w + i], pixels + 2, 4);
        }
    }
    SDL_UnmapGPUTransferBuffer(r.device, r.readback);
    return true;
  } catch (const std::exception &e) {
    disable(e);
    return false;
  }
}
void GpuScene::shutdown() {
  backend.reset();
  hasFailed = false;
}
namespace {
bool requested = []() {
  const char *value = SDL_getenv("OPENBHD_GPU");
  return value && !std::strcmp(value, "1");
}();
} // namespace
bool GpuScene::enabled() { return requested && !hasFailed; }
bool GpuScene::failed() { return hasFailed; }
void GpuScene::setEnabled(bool value) {
  if (!value || hasFailed)
    shutdown();
  requested = value;
}
#endif
