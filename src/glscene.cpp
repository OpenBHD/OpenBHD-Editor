#ifdef OPENBHD_GL
#include "glscene.hpp"
#include "platform.hpp"
#include <SDL3/SDL_opengl.h>
#include <algorithm>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <stdexcept>
namespace {
struct Triangle {
  float a[4], b[4], c[4], uv[2];
  int tile, id;
  float detail[4];
  uint32_t patch[4];
  float heights[4];
};
struct Surface {
  int top, wire, selected, grid, step, spacing, tiles;
  float detailScale;
};
static_assert(sizeof(Triangle) == 112 && sizeof(Surface) == 32);

template <class T> T entry(const char *name) {
  auto proc = SDL_GL_GetProcAddress(name);
  if (!proc)
    throw std::runtime_error(name);
  return reinterpret_cast<T>(proc);
}
struct Api {
#define GL_FUNCTION(name, type)                                                \
  PFNGL##type##PROC name = entry<PFNGL##type##PROC>("gl" #name)
  decltype(&glGetError) GetError = entry<decltype(&glGetError)>("glGetError");
  GL_FUNCTION(GenBuffers, GENBUFFERS);
  GL_FUNCTION(BindBuffer, BINDBUFFER);
  GL_FUNCTION(BindBufferBase, BINDBUFFERBASE);
  GL_FUNCTION(BufferData, BUFFERDATA);
  GL_FUNCTION(GenVertexArrays, GENVERTEXARRAYS);
  GL_FUNCTION(BindVertexArray, BINDVERTEXARRAY);
  GL_FUNCTION(EnableVertexAttribArray, ENABLEVERTEXATTRIBARRAY);
  GL_FUNCTION(VertexAttribPointer, VERTEXATTRIBPOINTER);
  GL_FUNCTION(VertexAttribIPointer, VERTEXATTRIBIPOINTER);
  GL_FUNCTION(VertexAttribDivisor, VERTEXATTRIBDIVISOR);
  GL_FUNCTION(GenFramebuffers, GENFRAMEBUFFERS);
  GL_FUNCTION(BindFramebuffer, BINDFRAMEBUFFER);
  GL_FUNCTION(GenRenderbuffers, GENRENDERBUFFERS);
  GL_FUNCTION(BindRenderbuffer, BINDRENDERBUFFER);
  GL_FUNCTION(RenderbufferStorage, RENDERBUFFERSTORAGE);
  GL_FUNCTION(FramebufferRenderbuffer, FRAMEBUFFERRENDERBUFFER);
  GL_FUNCTION(CheckFramebufferStatus, CHECKFRAMEBUFFERSTATUS);
  GL_FUNCTION(CreateShader, CREATESHADER);
  GL_FUNCTION(ShaderSource, SHADERSOURCE);
  GL_FUNCTION(CompileShader, COMPILESHADER);
  GL_FUNCTION(GetShaderiv, GETSHADERIV);
  GL_FUNCTION(GetShaderInfoLog, GETSHADERINFOLOG);
  GL_FUNCTION(CreateProgram, CREATEPROGRAM);
  GL_FUNCTION(AttachShader, ATTACHSHADER);
  GL_FUNCTION(DeleteShader, DELETESHADER);
  GL_FUNCTION(LinkProgram, LINKPROGRAM);
  GL_FUNCTION(GetProgramiv, GETPROGRAMIV);
  GL_FUNCTION(GetProgramInfoLog, GETPROGRAMINFOLOG);
  GL_FUNCTION(UseProgram, USEPROGRAM);
  GL_FUNCTION(GetUniformLocation, GETUNIFORMLOCATION);
  GL_FUNCTION(Uniform4f, UNIFORM4F);
  GL_FUNCTION(Uniform2f, UNIFORM2F);
  decltype(&glGenTextures) GenTextures =
      entry<decltype(&glGenTextures)>("glGenTextures");
  decltype(&glBindTexture) BindTexture =
      entry<decltype(&glBindTexture)>("glBindTexture");
  decltype(&glTexParameteri) TexParameteri =
      entry<decltype(&glTexParameteri)>("glTexParameteri");
  decltype(&glTexImage2D) TexImage2D =
      entry<decltype(&glTexImage2D)>("glTexImage2D");
  decltype(&glEnable) Enable = entry<decltype(&glEnable)>("glEnable");
  decltype(&glViewport) Viewport = entry<decltype(&glViewport)>("glViewport");
  GL_FUNCTION(ClearBufferuiv, CLEARBUFFERUIV);
  GL_FUNCTION(ClearBufferfv, CLEARBUFFERFV);
  GL_FUNCTION(DrawArraysInstanced, DRAWARRAYSINSTANCED);
  decltype(&glReadPixels) ReadPixels =
      entry<decltype(&glReadPixels)>("glReadPixels");
#undef GL_FUNCTION
  void check() {
    GLenum error = GetError();
    if (error != GL_NO_ERROR)
      throw std::runtime_error("OpenGL error " + std::to_string(error));
  }
};
struct Renderer {
  SDL_Window *window = nullptr;
  SDL_GLContext context = nullptr;
  std::unique_ptr<Api> api;
  GLuint program = 0, colors = 0, depth = 0;
  GLint camera = -1, pixel = -1;
  std::weak_ptr<SceneData> scene;
  std::vector<Triangle> triangles;
  std::vector<uint32_t> output;
  int w = 0, h = 0, capacity = 0;
  bool overflow = false;

  ~Renderer() {
    // A private context owns all GL resources. This also releases partial
    // allocations if loading an entry point or compiling a shader fails.
    if (context)
      SDL_GL_DestroyContext(context);
    if (window)
      SDL_DestroyWindow(window);
  }
  void shader(GLenum type, const char *filename) {
    const char *dir = SDL_GetBasePath();
    if (!dir)
      throw std::runtime_error(SDL_GetError());
    std::ifstream file(std::filesystem::u8path(dir) / filename,
                       std::ios::binary | std::ios::ate);
    auto size = file.tellg();
    if (size < 1 || size > 262144)
      throw std::runtime_error(filename);
    std::string text(size, '\0');
    file.seekg(0);
    if (!file.read(text.data(), size))
      throw std::runtime_error(filename);
    // Keep one shading implementation for Vulkan and OpenGL.
    if (type == GL_FRAGMENT_SHADER)
      text.replace(0, text.find('\n'),
                   "#version 330 core\n#define OPENBHD_GL 1");
    const char *source = text.c_str();
    auto &gl = *api;
    GLuint id = gl.CreateShader(type);
    gl.ShaderSource(id, 1, &source, nullptr);
    gl.CompileShader(id);
    GLint ok = 0;
    gl.GetShaderiv(id, GL_COMPILE_STATUS, &ok);
    if (!ok) {
      char message[1024] = {};
      gl.GetShaderInfoLog(id, sizeof message, nullptr, message);
      throw std::runtime_error(message);
    }
    gl.AttachShader(program, id);
    gl.DeleteShader(id);
  }
  void init() {
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK,
                        SDL_GL_CONTEXT_PROFILE_CORE);
    window = SDL_CreateWindow("OpenBHD preview", 16, 16,
                              SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN);
    if (window)
      context = SDL_GL_CreateContext(window);
    SDL_GL_ResetAttributes();
    if (!context)
      throw std::runtime_error(SDL_GetError());
    api = std::make_unique<Api>();
    auto &gl = *api;
    program = gl.CreateProgram();
    shader(GL_VERTEX_SHADER, "glscene.vert");
    shader(GL_FRAGMENT_SHADER, "gpu.frag");
    gl.LinkProgram(program);
    GLint ok = 0;
    gl.GetProgramiv(program, GL_LINK_STATUS, &ok);
    if (!ok) {
      char message[1024] = {};
      gl.GetProgramInfoLog(program, sizeof message, nullptr, message);
      throw std::runtime_error(message);
    }
    gl.UseProgram(program);
    camera = gl.GetUniformLocation(program, "camera");
    pixel = gl.GetUniformLocation(program, "pixel");
    GLuint vao, vbo, ubo, fbo, atlas;
    gl.GenVertexArrays(1, &vao);
    gl.BindVertexArray(vao);
    gl.GenBuffers(1, &vbo);
    gl.BindBuffer(GL_ARRAY_BUFFER, vbo);
    // Each instance emits one triangle. GL 3.3 can use integer attributes
    // without geometry shaders or storage buffers.
    const int offsets[] = {0, 16, 32, 48, 56, 64, 80, 96};
    for (GLuint i = 0; i < 8; ++i) {
      auto ptr = reinterpret_cast<const void *>(uintptr_t(offsets[i]));
      gl.EnableVertexAttribArray(i);
      if (i == 4 || i == 6)
        gl.VertexAttribIPointer(i, i == 4 ? 2 : 4,
                                i == 4 ? GL_INT : GL_UNSIGNED_INT,
                                sizeof(Triangle), ptr);
      else
        gl.VertexAttribPointer(i, i == 3 ? 2 : 4, GL_FLOAT, GL_FALSE,
                               sizeof(Triangle), ptr);
      gl.VertexAttribDivisor(i, 1);
    }
    gl.GenBuffers(1, &ubo);
    gl.BindBufferBase(GL_UNIFORM_BUFFER, 0, ubo);
    gl.GenFramebuffers(1, &fbo);
    gl.BindFramebuffer(GL_FRAMEBUFFER, fbo);
    gl.GenRenderbuffers(1, &colors);
    gl.GenRenderbuffers(1, &depth);
    gl.GenTextures(1, &atlas);
    gl.BindTexture(GL_TEXTURE_2D, atlas);
    gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    gl.Enable(GL_DEPTH_TEST);
    gl.check();
  }
  void resize(int width, int height) {
    auto &gl = *api;
    w = width;
    gl.Viewport(0, 0, width, height);
    if (w <= capacity && w + 32 >= capacity && h == height)
      return;
    capacity = std::min(width + 16, 8192);
    h = height;
    output.resize(size_t(capacity) * height * 4);
    auto attachment = [&](GLuint name, GLenum format, GLenum point) {
      gl.BindRenderbuffer(GL_RENDERBUFFER, name);
      gl.RenderbufferStorage(GL_RENDERBUFFER, format, capacity, height);
      gl.FramebufferRenderbuffer(GL_FRAMEBUFFER, point, GL_RENDERBUFFER, name);
    };
    attachment(colors, GL_RGBA32UI, GL_COLOR_ATTACHMENT0);
    attachment(depth, GL_DEPTH_COMPONENT32F, GL_DEPTH_ATTACHMENT);
    gl.check();
    if (gl.CheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
      throw std::runtime_error("OpenGL framebuffer unsupported");
  }
  void render() {
    auto &gl = *api;
    gl.BufferData(GL_ARRAY_BUFFER, triangles.size() * sizeof(Triangle),
                  triangles.data(), GL_STREAM_DRAW);
    GLuint blank[4] = {};
    GLfloat farPlane = 1;
    gl.ClearBufferuiv(GL_COLOR, 0, blank);
    gl.ClearBufferfv(GL_DEPTH, 0, &farPlane);
    gl.DrawArraysInstanced(GL_TRIANGLES, 0, 3, GLsizei(triangles.size()));
    gl.ReadPixels(0, 0, w, h, GL_RGBA_INTEGER, GL_UNSIGNED_INT, output.data());
    gl.check();
  }
};
std::unique_ptr<Renderer> renderer;
bool requested = []() {
  auto value = SDL_getenv("OPENBHD_GL");
  return value && !std::strcmp(value, "1");
}();
bool hasFailed = false;
void disable(const std::exception &e) {
  SDL_LogWarn(SDL_LOG_CATEGORY_RENDER, "OpenGL preview disabled: %s", e.what());
  hasFailed = true;
  renderer.reset();
}
} // namespace
GlScene::GlScene(int w, int h, bool top, double distance, bool grid,
                 int spacing, int step, bool wire, int selected,
                 const std::shared_ptr<SceneData> &scene,
                 const std::vector<uint32_t> *atlas, float detailScale) {
  if (!enabled() || w < 1 || h < 1 || w > 8192 || h > 8192 ||
      size_t(w) * h > 9000000 || (atlas && atlas->size() > 1024 * 16384))
    return;
  try {
    if (!renderer) {
      renderer = std::make_unique<Renderer>();
      renderer->init();
    }
    auto &r = *renderer;
    if (SDL_GL_GetCurrentContext() != r.context &&
        !SDL_GL_MakeCurrent(r.window, r.context))
      throw std::runtime_error(SDL_GetError());
    auto &gl = *r.api;
    r.resize(w, h);
    r.overflow = false;
    r.triangles.clear();
    Surface surface{top,
                    wire,
                    selected,
                    grid,
                    step,
                    spacing,
                    atlas ? int(atlas->size() / 16384) : 0,
                    detailScale};
    gl.BufferData(GL_UNIFORM_BUFFER, sizeof surface, &surface, GL_STREAM_DRAW);
    gl.Uniform4f(r.camera, h * 1.62f / w, -1.62f, float(distance), float(top));
    gl.Uniform2f(r.pixel, 1.f / w, 1.f / h);
    if (!scene || r.scene.lock() != scene) {
      uint32_t empty = 0;
      bool hasAtlas = surface.tiles > 0;
      gl.TexImage2D(GL_TEXTURE_2D, 0, GL_R32UI, hasAtlas ? 4096 : 1,
                    hasAtlas ? surface.tiles * 4 : 1, 0, GL_RED_INTEGER,
                    GL_UNSIGNED_INT, hasAtlas ? atlas->data() : &empty);
      r.scene = scene;
    }
    gl.check();
    active_ = true;
  } catch (const std::exception &e) {
    disable(e);
  }
}
void GlScene::add(Point a, Point b, Point c, uint32_t color, int tile,
                  float light, int id, const uint32_t *patch, int gridX,
                  int gridY, const float *heights) {
  auto &r = *renderer;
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
bool GlScene::finish(Canvas &out, int left, int upper,
                     std::vector<float> &depth, std::vector<int> &ids) {
  auto &r = *renderer;
  try {
    if (r.overflow || left < 0 || upper < 0 || left > out.w - int(r.w) ||
        upper > out.h - int(r.h) || ids.size() < size_t(r.w) * r.h ||
        depth.size() < size_t(r.w) * r.h ||
        out.pixels.size() < size_t(out.w) * out.h)
      throw std::runtime_error("Viewport exceeds GPU preview limits");
    if (r.triangles.empty()) {
      r.scene.reset();
      return true;
    }
    r.render();
    auto pixels = r.output.data();
    for (int j = 0; j < r.h; ++j) {
      auto dst = out.pixels.data() + (j + upper) * out.w + left;
      for (int i = 0; i < r.w; ++i, pixels += 4)
        if (pixels[3]) {
          dst[i] = pixels[0];
          ids[j * r.w + i] = int(pixels[1]);
          std::memcpy(&depth[j * r.w + i], pixels + 2, 4);
        }
    }

    return true;
  } catch (const std::exception &e) {
    disable(e);
    return false;
  }
}

void GlScene::shutdown() {
  renderer.reset();
  hasFailed = false;
}
bool GlScene::enabled() { return requested && !hasFailed; }
bool GlScene::failed() { return hasFailed; }
void GlScene::setEnabled(bool value) {
  if (!value || hasFailed)
    shutdown();
  requested = value;
}
#endif
