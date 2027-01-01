#include "../src/profile.hpp"
#include "../src/interface.hpp"
#include <cassert>
#include <iostream>

int main() {
    assert(SDL_Init(SDL_INIT_VIDEO));
    View view;
    view.top = view.split = view.minimap = true;
    editor::Document doc;
    Profile profile;
    Canvas c{960, 640, std::vector<uint32_t>(960 * 640)};
    auto key = [&](SDL_Keycode k) {
        SDL_Event e{};
        e.type = SDL_EVENT_KEY_DOWN;
        e.key.key = k;
        profile.event(e);
    };
    profile.open(view, doc, -1);
    profile.draw(c, colors[0]);
    assert(view.top && view.minimap && view.split && view.yaw == 30 && profile.sampling());
    key(SDLK_SPACE);
    assert(!profile.sampling());
    profile.draw(c, colors[0]);
    key(SDLK_SPACE);
    for (int i = 1; i < 72; ++i)
        profile.draw(c, colors[0]);
    assert(profile.running() && !profile.sampling() && view.yaw == 30);
    key(SDLK_R);
    assert(profile.sampling());
    key(SDLK_ESCAPE);
    assert(!profile.running() && !doc.dirty());
    SDL_Quit();
    std::cout << "Viewport orbit benchmark passed\n";
}
