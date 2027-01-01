#pragma once
#include "view.hpp"
#include <SDL3/SDL.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <optional>
#include <string>

// Bookmarks only store navigation state. Mission edits, visibility and
// viewport caches are deliberately independent of camera history.
class CameraTools {
    struct Pose {
        double x, y, z, yaw, pitch, distance;
        bool top, split, minimap;
        explicit Pose(const View &v)
            : x(v.x), y(v.y), z(v.z), yaw(v.yaw), pitch(v.pitch), distance(v.distance), top(v.top),
              split(v.split), minimap(v.minimap) {}
        void restoreCamera(View &v) const {
            v.focus(x, y, z);
            v.yaw = yaw;
            v.pitch = pitch;
            v.distance = distance;
            v.top = top;
        }
        void restore(View &v) const {
            restoreCamera(v);
            v.split = split;
            v.minimap = minimap;
        }
    };
    std::array<std::optional<Pose>, 3> positions;
    std::optional<Pose> previous;

  public:
    bool saved(int index) const {
        return index >= 1 && index <= 3 && positions[index - 1].has_value();
    }
    void action(const std::string &command, View &v) {
        for (int i = 1; i <= 3; ++i) {
            if (command == "Save position " + std::to_string(i)) {
                positions[i - 1].emplace(v);
                return;
            }
            if (command == "Recall position " + std::to_string(i)) {
                if (saved(i))
                    positions[i - 1]->restoreCamera(v);
                return;
            }
        }
        if (command == "Mission map") {
            if (!previous)
                previous.emplace(v);
            v.top = true;
            v.split = false;
            v.minimap = false;
            v.distance = std::max(v.distance, 350.);
        } else if (command == "Return to camera" && previous) {
            previous->restore(v);
            previous.reset();
        } else if (command == "North up") {
            v.yaw = 0;
        }
    }
    bool key(const SDL_KeyboardEvent &e, View &v) {
        if (e.mod & SDL_KMOD_ALT)
            return false;
        const bool command = e.mod & (SDL_KMOD_CTRL | SDL_KMOD_GUI);
        if (e.key >= SDLK_1 && e.key <= SDLK_3) {
            if (!e.repeat)
                action(std::string(command ? "Save position " : "Recall position ") +
                           std::to_string(e.key - SDLK_1 + 1),
                       v);
            return true;
        }
        if (command)
            return false;
        const double speed =
            (e.mod & SDL_KMOD_SHIFT ? 4. : 1.) * std::clamp(v.distance * .025, .25, 12.);
        if (e.key == SDLK_Q || e.key == SDLK_E) {
            double dz = e.key == SDLK_Q ? -speed : speed;
            if (v.top)
                v.distance = std::clamp(v.distance + 2 * dz, 3., 500.);
            else
                v.z += dz;
            return true;
        }
        int right = (e.key == SDLK_D) - (e.key == SDLK_A);
        int forward = (e.key == SDLK_W) - (e.key == SDLK_S);
        if (!forward && !right)
            return false;
        double angle = v.top ? 0 : v.yaw * .017453292519943295;
        v.x += speed * (forward * std::sin(angle) + right * std::cos(angle));
        v.y += speed * (forward * std::cos(angle) - right * std::sin(angle));
        return true;
    }
};
