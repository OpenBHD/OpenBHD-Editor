#include "model.hpp"
#include "icons.hpp"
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
ModelViewer::Request ModelViewer::event(const SDL_Event &e) {
  if (!scene && numberEvent(e))
    return Request::None;
  if (e.type == SDL_EVENT_KEY_DOWN) {
    if (e.key.key == SDLK_ESCAPE)
      return Request::Close;
    if (e.key.mod & SDL_KMOD_CTRL) {
      if (e.key.key == SDLK_O)
        return Request::Open;
      if (e.key.key == SDLK_S && !scene)
        return Request::Save;
      if (!scene)
        authorEvent(e);
      return Request::None;
    }
  }
  if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN && e.button.button == SDL_BUTTON_LEFT) {
    if (e.button.y < 34 && e.button.x >= width - 34)
      return Request::Close;
    if (e.button.y >= 41 && e.button.y < 69) {
      if (e.button.x >= 613 && e.button.x < 733)
        return Request::Open;
      if (!scene && e.button.x >= 738 && e.button.x < 858)
        return Request::Save;
    }
  }
  if (!scene)
    authorEvent(e);
  if (e.type == SDL_EVENT_MOUSE_MOTION && (e.motion.state & SDL_BUTTON_LMASK) &&
      !scrub && e.motion.x < width - side && e.motion.y >= 76 &&
      e.motion.y < height - (scene ? 32 : 106)) {
    yaw = std::remainder(yaw + e.motion.xrel * .5, 360.);
    pitch = std::clamp(pitch + e.motion.yrel * .5, -90., 90.);
  }
  if (e.type == SDL_EVENT_MOUSE_WHEEL)
    zoom = std::clamp(zoom * std::pow(1.13, e.wheel.y), .2, 6.);
  SDL_Keycode key = 0;
  if (e.type == SDL_EVENT_KEY_DOWN)
    key = e.key.key;
  if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN && e.button.button == SDL_BUTTON_LEFT) {
    int x = int(e.button.x), y = int(e.button.y);
    if (y >= 41 && y <= 69 && x >= 8 && x < 608)
      key = commands[(x - 8) / 120].key;
    if (scene && x >= width - side && y >= 312 && y <= 340)
      key = x < width - side / 2 ? SDLK_LEFT : SDLK_RIGHT;
    if (scene && x >= width - side && y >= 103 && y < 295)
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
    if (!tiles.empty() || geometry().uv) {
      texture = !texture;
      if (!scene)
        solo = false;
    }
    break;
  case SDLK_I:
    if (!tiles.empty() || !scene) {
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
  return Request::None;
}
void ModelViewer::draw(Canvas &c, const Palette &p) {
  if (c.w < 700 || c.h < 420 || (!scene && (c.w < 860 || c.h < 600)))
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
  c.text(14, 9, scene ? "Model viewer" : "Model editor", p.text, true);
  auto label = name + (scene ? "   Type " + to_string(type) : dirty() ? " *" : "");
  if (c.width(label, true) > width - 320)
    label = dirty() ? "Edited model *" : "Model";
  c.text(151, 9, label, p.accent, true);
  c.text(width - 143, 9, "Esc   Close", p.muted);
  box(width - 32, 4, 26, 26, p.panel);
  drawIcon(c, "Close", width - 27, 9, p.text);
  bool active[] = {wire, flat, solo, texture, false};
  for (int i = 0; i < 5; ++i) {
    bool enabled = !tiles.empty() || (i != 2 && i != 3);
    box(8 + i * 120, 41, 117, 28, active[i] ? p.active : p.base);
    if ((i == 3 && geometry().uv) || (i == 2 && !scene))
      enabled = true;
    const auto ink = active[i] ? p.accent : enabled ? p.text : p.muted;
    static constexpr const char *icons[] = {"Wireframe", "Unlit", "Isolate",
                                             "Texture editor", "Reset view"};
    const char *icon = !scene && i == 3 ? "UV checker"
                       : !scene && i == 2 ? "Normals" : icons[i];
    string caption = !scene && i == 3 ? "UV checker T"
                     : !scene && i == 2 ? "Normals I" : commands[i].name;
    if (c.width(caption) > 91)
      caption.resize(caption.find_last_not_of(" ", caption.size() - 2) + 1);
    drawIcon(c, icon, 14 + i * 120, 47, ink);
    c.text(35 + i * 120, 47, caption, ink);
  }
  box(0, 76, edge, height - 108, p.field);
  if (c.w >= 740) {
    box(613, 41, 120, 28, p.base);
    drawIcon(c, "Open", 621, 47, p.text);
    c.text(644, 47, "Import model", p.text);
  }
  if (!scene) {
    box(738, 41, 120, 28, p.base);
    drawIcon(c, "Save as", 746, 47, p.text);
    c.text(769, 47, "Export", p.text);
    return author(c, p);
  }
  auto image = [&](int x, int y, int n) {
    for (int j = 0; j < n; j++)
      for (int i = 0; i < n; i++) {
        auto color = pixel(i * 128 / n, j * 128 / n);
        c.pixels[size_t(y + j) * width + x + i] =
            color ? (color & 0xffffff) : ((i / 12 + j / 12) % 2 ? p.line : p.field);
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
  c.text(edge + 20, 373,
         to_string(triangles) + (triangles == 1 ? " triangle" : " triangles"), p.text);
  c.text(12, height - 24,
         "Drag to orbit    Wheel to zoom    Left and right keys select textures",
         p.muted);
}
