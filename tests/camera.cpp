#include "../src/camera.hpp"
#include <cassert>
#include <iostream>
int main() {
    View v;
    CameraTools tools;
    SDL_KeyboardEvent key{};
    auto press = [&](SDL_Keycode code, SDL_Keymod mod = SDL_KMOD_NONE) {
        key.key = code;
        key.mod = mod;
        return tools.key(key, v);
    };
    v.yaw = 90;
    v.split = true;
    v.minimap = true;
    assert(press(SDLK_1, SDL_KMOD_CTRL) && tools.saved(1));
    assert(press(SDLK_W) && std::abs(v.x - 1) < .001);
    assert(press(SDLK_A, SDL_KMOD_SHIFT) && std::abs(v.y - 4) < .001);
    assert(press(SDLK_Q) && v.z == -1);
    assert(!press(SDLK_S, SDL_KMOD_CTRL));
    assert(press(SDLK_1) && v.x == 0 && v.y == 0 && v.z == 0);
    tools.action("Mission map", v);
    assert(v.top && !v.split && !v.minimap && v.distance == 350);
    assert(press(SDLK_W) && v.y > 0 && v.x == 0);
    assert(press(SDLK_E) && v.distance > 350);
    tools.action("Return to camera", v);
    assert(!v.top && v.split && v.minimap && v.y == 0 && v.distance == 40);
    tools.action("North up", v);
    assert(v.yaw == 0);
    std::cout << "Camera bookmarks and map navigation passed\n";
}
