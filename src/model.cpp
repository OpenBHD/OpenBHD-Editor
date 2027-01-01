#include "model.hpp"
#include "interface.hpp"

namespace {
constexpr int side = 232;
struct Command {
  const char *name;
  SDL_Keycode key;
};
constexpr Command commands[] = {{"Wireframe   W", SDLK_W},
                                {"Unlit   U", SDLK_U},
                                {"Isolate   I", SDLK_I},
                                {"Texture   T", SDLK_T},
                                {"Reset   R", SDLK_R}};
} // namespace
void ModelViewer::event(const SDL_Event &e) {
  if (!scene)
    return;
  if (e.type == SDL_EVENT_MOUSE_MOTION && (e.motion.state & SDL_BUTTON_LMASK)) {
    yaw = std::remainder(yaw + e.motion.xrel * .5, 360.);
    pitch = std::clamp(pitch + e.motion.yrel * .5, -90., 90.);
  }
  if (e.type == SDL_EVENT_MOUSE_WHEEL)
    zoom = std::clamp(zoom * std::pow(1.13, e.wheel.y), .2, 6.);
  SDL_Keycode key = 0;
  if (e.type == SDL_EVENT_KEY_DOWN)
    key = e.key.key;
  if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN &&
      e.button.button == SDL_BUTTON_LEFT) {
    int x = int(e.button.x), y = int(e.button.y);
    if (y >= 41 && y <= 69 && x >= 8 && x < 608)
      key = commands[(x - 8) / 120].key;
    if (x >= width - side && y >= 312 && y <= 340)
      key = x < width - side / 2 ? SDLK_LEFT : SDLK_RIGHT;
    if (x >= width - side && y >= 103 && y < 295)
      key = SDLK_T;
  }
  switch (key) {
  case SDLK_W:
    wire = !wire;
    break;
  case SDLK_U:
    flat = !flat;
    break;
  case SDLK_T:
    if (!tiles.empty())
      texture = !texture;
    break;
  case SDLK_I:
    if (!tiles.empty()) {
      solo = !solo;
      texture = false;
    }
    break;
  case SDLK_LEFT:
  case SDLK_RIGHT:
    if (!tiles.empty())
      selected = (selected + int(tiles.size()) + (key == SDLK_LEFT ? -1 : 1)) %
                 int(tiles.size());
    break;
  case SDLK_R:
    yaw = 35;
    pitch = 20;
    zoom = 1;
    texture = flat = solo = wire = false;
    break;
  }
}
void ModelViewer::draw(Canvas &c, const Palette &p) {
  if (!scene || c.w < 700 || c.h < 420)
    return;
  width = c.w;
  height = c.h;
  int edge = width - side;
  auto box = [&](int x, int y, int w, int h, uint32_t color) {
    for (int j = y; j < y + h; j++)
      std::fill_n(c.pixels.begin() + size_t(j) * width + x, w, color);
  };
  box(0, 0, width, height, p.panel);
  box(0, 0, width, 34, p.base);
  c.text(14, 9, "Model viewer", p.text, true);
  c.text(151, 9, name + "   Type " + to_string(type), p.accent, true);
  c.text(width - 145, 9, "Esc    Back to map", p.muted);
  bool active[] = {wire, flat, solo, texture, false};
  for (int i = 0; i < 5; ++i) {
    bool enabled = !tiles.empty() || (i != 2 && i != 3);
    box(8 + i * 120, 41, 117, 28, active[i] ? p.active : p.base);
    c.text(20 + i * 120, 47, commands[i].name,
           active[i] ? p.accent
           : enabled ? p.text
                     : p.muted);
  }
  box(0, 76, edge, height - 108, p.field);
  auto image = [&](int x, int y, int n) {
    for (int j = 0; j < n; j++)
      for (int i = 0; i < n; i++) {
        auto color = pixel(i * 128 / n, j * 128 / n);
        c.pixels[size_t(y + j) * width + x + i] =
            color ? (color & 0xffffff)
                  : ((i / 12 + j / 12) % 2 ? p.line : p.field);
      }
  };
  if (texture) {
    int n = std::min(edge - 24, height - 132);
    image((edge - n) / 2, 76 + (height - 108 - n) / 2, n);
  } else
    mesh(c, 0, 76, edge, height - 108, p.accent);
  c.text(edge + 20, 78,
         tiles.empty() ? "No texture"
                       : ("Texture " + to_string(selected + 1) + " of " +
                          to_string(tiles.size())),
         p.text, true);
  if (!tiles.empty()) {
    image(edge + 20, 103, 192);
    box(edge + 20, 312, 91, 28, p.field);
    box(edge + 121, 312, 91, 28, p.field);
    c.text(edge + 36, 318, "Previous", p.text);
    c.text(edge + 148, 318, "Next", p.text);
    c.text(edge + 20, 351, "128 x 128 atlas preview", p.muted);
  }
  c.text(edge + 20, 373, to_string(triangles) + " triangles", p.text);
  c.text(
      12, height - 24,
      "Drag to orbit    Wheel to zoom    Left and right keys select textures",
      p.muted);
}
