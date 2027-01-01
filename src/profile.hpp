#pragma once
#include "platform.hpp"
#include <array>

struct Palette;
class View;
namespace editor {
class Document;
}

class Profile {
    static constexpr int count = 72;
    View *view = nullptr;
    const editor::Document *doc = nullptr;
    int selected = -1, frames = 0, originX = 0, originY = 0;
    bool paused = false;
    std::array<double, count> times{};
    Canvas preview;
    void sample();

  public:
    void open(View &, const editor::Document &, int selection);
    void draw(Canvas &, const Palette &);
    void event(const SDL_Event &);
    bool running() const { return view != nullptr; }
    bool sampling() const { return running() && !paused && frames < count; }
};
