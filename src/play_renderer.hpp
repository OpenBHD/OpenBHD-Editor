#pragma once
#include <memory>
#include <stdexcept>
#ifdef OPENBHD_PLAY_VULKAN
#include "vulkan_meshes.hpp"
#endif

// Keep the renderer private to one live play session. Its material cache holds
// references into the loaded world, so destroy it before releasing that world.
class PlayRenderer {
#ifdef OPENBHD_PLAY_VULKAN
    using Device = std::unique_ptr<SDL_GPUDevice, decltype(&SDL_DestroyGPUDevice)>;
    Device device{nullptr, SDL_DestroyGPUDevice};
    std::unique_ptr<bhd::VulkanMeshes> meshes;
    void fallback(const std::exception &error) {
        SDL_LogWarn(SDL_LOG_CATEGORY_RENDER, "Playtest switched to software: %s", error.what());
        meshes.reset();
        device.reset();
    }
#endif
public:
    void start(bool vulkan) {
#ifdef OPENBHD_PLAY_VULKAN
        if (!vulkan) return;
        try {
            device.reset(SDL_CreateGPUDevice(SDL_GPU_SHADERFORMAT_SPIRV, false, "vulkan"));
            if (!device) throw std::runtime_error(SDL_GetError());
            meshes = std::make_unique<bhd::VulkanMeshes>(device.get());
        } catch (const std::exception &error) {
            fallback(error);
        }
#else
        (void)vulkan;
#endif
    }
    bool accelerated() const {
#ifdef OPENBHD_PLAY_VULKAN
        return bool(meshes);
#else
        return false;
#endif
    }
    template<class Draw> void render(Draw draw) {
#ifdef OPENBHD_PLAY_VULKAN
        if (meshes) {
            try {
                meshes->begin(true);
                draw(meshes.get());
                // The editor combines HUD, inspector and scene on one CPU canvas.
                if (meshes->image()) meshes->resolve();
                return;
            } catch (const std::runtime_error &error) {
                fallback(error);
            }
        }
#endif
        draw(nullptr);
    }
};
