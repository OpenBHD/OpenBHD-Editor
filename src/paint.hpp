#pragma once
#include "platform.hpp"
#include <array>
#include <functional>
#include <utility>
struct Palette;
class View;
class Paint {
  public:
    enum Mode { Raise, Lower, Smooth, Flatten, Color, Texture, Erase, Clear, Restore };
    Mode mode = Color;
    int radius = 7, hardness = 25, layer = 0, repeat = 8;
    double strength = .75, height = 0;
    bool square = false;
    uint32_t color = 0x967351;
    void open(View &);
    bool visible() const { return active; }
    void draw(Canvas &, const Palette &, View &, int rightInset = 0);
    bool event(const SDL_Event &, View &, int side, int bar, int width, int height,
               std::string &notice);
    void preset(View &, int);
    void tile(View &, int meters, const std::vector<unsigned char> &);
    bool dab(View &, double east, double north);

  private:
    struct Hit {
        SDL_Rect rect;
        std::function<void()> action;
    };
    std::vector<Hit> hits;
    bool active = false, drag = false;
    double lastX = 0, lastY = 0;
    int mx = -1, my = -1;
    int left = 0, top = 0, material = 0;
    uint64_t stroke = 0;
    std::array<uint32_t, 6> swatches = {0xbe9d6c, 0x7f776b, 0x626f35, 0x975a3c, 0x464541, 0x5d4c39};
};
