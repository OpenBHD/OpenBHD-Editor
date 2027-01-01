#pragma once
#include <string>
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
inline std::string status() {
#ifdef OPENBHD_GPU
  if (GpuScene::failed())
    return "Software (Vulkan unavailable)";
#endif
#ifdef OPENBHD_GL
  if (GlScene::failed())
    return "Software (OpenGL unavailable)";
#endif
  return name();
}
inline void change(const std::string &name) {
#ifdef OPENBHD_GPU
  GpuScene::setEnabled(name == "Vulkan");
#endif
#ifdef OPENBHD_GL
  GlScene::setEnabled(name == "OpenGL");
#endif
  (void)name;
}
} // namespace preview
