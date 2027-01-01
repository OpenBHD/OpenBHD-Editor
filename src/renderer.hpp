#pragma once
#include <string>
#include <filesystem>
#include <fstream>
#include <SDL3/SDL.h>
#ifdef OPENBHD_GPU
#include "gpu.hpp"
#endif
#ifdef OPENBHD_GL
#include "glscene.hpp"
#endif
namespace preview {
enum class Backend { Software, Vulkan, OpenGL };
inline Backend active() {
#ifdef OPENBHD_GPU
  if (GpuScene::enabled())
    return Backend::Vulkan;
#endif
#ifdef OPENBHD_GL
  if (GlScene::enabled())
    return Backend::OpenGL;
#endif
  return Backend::Software;
}
inline std::string name() {
  switch (active()) {
  case Backend::Vulkan:
    return "Vulkan";
  case Backend::OpenGL:
    return "OpenGL";
  default:
    return "Software";
  }
}
inline std::string choice = "Software";
inline const std::string &preference() { return choice; }
inline bool valid(const std::string &value) {
#ifdef OPENBHD_GPU
  if (value == "Vulkan")
    return true;
#endif
#ifdef OPENBHD_GL
  if (value == "OpenGL")
    return true;
#endif
  return value == "Software" || value == "Auto renderer";
}
inline std::string status() {
  if (active() == Backend::Software) {
#ifdef OPENBHD_GL
    if (GlScene::failed())
      return "Software (OpenGL unavailable)";
#endif
#ifdef OPENBHD_GPU
    if (GpuScene::failed())
      return "Software (Vulkan unavailable)";
#endif
  }
  return name();
}
// Retry only on a new user selection. A broken driver must not be probed
// every time the mouse moves or a second viewport is redrawn.
inline bool tryOpenGL() {
#if defined(OPENBHD_GPU) && defined(OPENBHD_GL)
  if (choice == "Auto renderer" && GpuScene::failed() && !GlScene::failed() &&
      !GlScene::enabled()) {
    GlScene::setEnabled(true);
    return true;
  }
#endif
  return false;
}
inline void change(const std::string &value) {
  choice = valid(value) ? value : "Auto renderer";
  const bool automatic = choice == "Auto renderer";
#ifdef OPENBHD_GPU
  GpuScene::setEnabled(automatic || choice == "Vulkan");
#endif
#ifdef OPENBHD_GL
  bool gl = choice == "OpenGL";
#ifndef OPENBHD_GPU
  gl = gl || automatic;
#endif
  GlScene::setEnabled(gl);
#endif
  (void)automatic;
}
inline void restore(const std::filesystem::path &prefs) {
  std::string value = "Auto renderer";
  if (!prefs.empty()) {
    std::ifstream file(prefs.parent_path() / "renderer.txt", std::ios::binary);
    char text[32]{};
    if (file.getline(text, sizeof text))
      value = text;
  }
  const auto *gpu = SDL_getenv("OPENBHD_GPU");
  const auto *gl = SDL_getenv("OPENBHD_GL");
  if (gpu && std::string(gpu) == "1")
    value = "Vulkan";
  else if (gl && std::string(gl) == "1")
    value = "OpenGL";
  else if ((gpu && std::string(gpu) == "0") || (gl && std::string(gl) == "0"))
    value = "Software";
  change(value);
}
} // namespace preview
