#include "texture.hpp"
#include "atomic.hpp"
#include "interface.hpp"
#include <cstdio>

namespace {
constexpr int side = 207, bar = 40, bottom = 31;
constexpr uint32_t swatches[] = {0x111111, 0x595959, 0xb6b6b6, 0xffffff,
                                 0xffb649, 0xa53832, 0x644538, 0x917156,
                                 0xc7b68a, 0x515943, 0x94a878, 0x638bba};
string hex(uint32_t rgb) {
  char value[9];
  std::snprintf(value, sizeof value, "#%06X", unsigned(rgb) & 0xffffff);
  return value;
}
void require(bool ok) {
  if (!ok)
    throw std::runtime_error(
        "Choose an uncompressed 24 or 32 bit BMP or TGA, up to 4096 x 4096.");
}
} // namespace
void TexturePanel::open(fs::path f) {
  std::ifstream stream(f, std::ios::binary | std::ios::ate);
  auto size = stream.tellg();
  require(size >= 18 && size <= 80 * 1024 * 1024);
  TexturePanel draft;
  draft.source = std::move(f);
  draft.current.data.resize(size_t(size));
  stream.seekg(0);
  require(bool(
      stream.read(reinterpret_cast<char *>(draft.current.data.data()), size)));
  draft.decode();
  *this = std::move(draft);
}
void TexturePanel::decode() {
  const auto &b = current.data;
  auto u16 = [&](int p) { return unsigned(b[p]) | (unsigned(b[p + 1]) << 8); };
  auto u32 = [&](int p) { return u16(p) | (u16(p + 2) << 16); };
  if (b[0] == 'B' && b[1] == 'M') {
    require(b.size() >= 54 && u32(14) >= 40 && u32(14) <= b.size() - 14 &&
            u16(26) == 1 && u32(30) == 0);
    offset = u32(10);
    require(offset >= 14 + u32(14));
    require(u16(28) == 24 || u16(28) == 32);
    bpp = u16(28) / 8;
    width = int32_t(u32(18));
    int64_t h = int32_t(u32(22));
    require(h >= -4096 && h <= 4096);
    top = h < 0;
    height = int(top ? -h : h);
  } else {
    require(!b[1] && b[2] == 2 && (b[16] == 24 || b[16] == 32) &&
            !(b[17] & 0xc0));
    width = u16(12);
    height = u16(14);
    bpp = b[16] / 8;
    offset = 18 + b[0];
    top = b[17] & 32;
    right = b[17] & 16;
    hasAlpha = bpp == 4 && (b[17] & 15) == 8;
  }
  require(width > 0 && width <= 4096 && height > 0 && height <= 4096);
  stride = width * bpp;
  if (b[0] == 'B' && b[1] == 'M')
    stride = (stride + 3) & ~size_t(3);
  require(offset + height * stride <= b.size());
}
size_t TexturePanel::address(int x, int y) const {
  return offset + (top ? y : height - 1 - y) * stride +
         (right ? width - 1 - x : x) * bpp;
}
uint32_t TexturePanel::read(int x, int y) const {
  auto at = address(x, y);
  auto &b = current.data;
  return b[at] | (b[at + 1] << 8) | (b[at + 2] << 16);
}
void TexturePanel::fit() {
  zoom = std::max(.01, std::min({32., (screenW - side - 32.) / width,
                                 (screenH - bar - bottom - 32.) / height}));
  left = (screenW + side - width * zoom) / 2;
  upper = (screenH + bar - bottom - height * zoom) / 2;
}
void TexturePanel::stroke(int x, int y) {
  int dx = x - lastX, dy = y - lastY,
      n = std::max({1, std::abs(dx), std::abs(dy)});
  auto &b = current.data;
  for (int k = 1; k <= n; k++) {
    int cx = lastX + k * dx / n, cy = lastY + k * dy / n;
    for (int j = std::max(0, cy - radius);
         j <= std::min(height - 1, cy + radius); j++) {
      for (int i = std::max(0, cx - radius);
           i <= std::min(width - 1, cx + radius); i++) {
        if ((i - cx) * (i - cx) + (j - cy) * (j - cy) >= radius * radius)
          continue;
        auto at = address(i, j);
        if (read(i, j) == brush && (lockAlpha || !hasAlpha || b[at + 3] == 255))
          continue;
        if (!painting) {
          redo.clear();
          while (!undo.empty() &&
                 (undo.size() >= 32 ||
                  (undo.size() + 1) * b.size() > 96 * 1024 * 1024))
            undo.pop_front();
          undo.push_back(current);
          current.revision = ++next;
          painting = true;
        }
        for (int q = 0; q < 3; ++q)
          b[at + q] = uint8_t(brush >> (8 * q));
        if (hasAlpha && !lockAlpha)
          b[at + 3] = 255;
      }
    }
  }
  lastX = x;
  lastY = y;
}
void TexturePanel::history(bool forward) {
  auto &from = forward ? redo : undo, &to = forward ? undo : redo;
  if (from.empty())
    return;
  to.push_back(std::move(current));
  current = std::move(from.back());
  from.pop_back();
  dragging = painting = false;
  status.clear();
}
void TexturePanel::save() {
  require(!current.data.empty());
  auto output = source;
  for (int i = 1; i <= 999; ++i) {
    output = source.parent_path() / source.stem();
    output += "-edit" + std::to_string(i);
    output += source.extension();
    if (fs::symlink_status(output).type() != fs::file_type::not_found)
      continue;
    writeAtomic(output, current.data);
    saved = current.revision;
    dragging = painting = false;
    status = "Saved " + output.filename().u8string();
    return;
  }
  throw std::runtime_error("Choose another folder for texture copies.");
}
void TexturePanel::draw(Canvas &c, const Palette &p) {
  if (!width)
    return;
  if (screenW != c.w || screenH != c.h) {
    screenW = c.w;
    screenH = c.h;
    fit();
  }
  auto rect = [&](int x, int y, int w, int h, uint32_t rgb) {
    for (int j = std::max(0, y); j < std::min(c.h, y + h); ++j) {
      int a = std::max(0, x), b = std::min(c.w, x + w);
      if (b > a)
        std::fill_n(c.pixels.begin() + size_t(j) * c.w + a, b - a, rgb);
    }
  };
  auto btn = [&](int x, int y, int w, const string &s, bool active = false) {
    rect(x, y, w, 28, active ? p.accent : p.line);
    rect(x + 1, y + 1, w - 2, 26, active ? p.active : p.field);
    c.text(x + (w - c.width(s)) / 2, y + 6, s, active ? p.accent : p.text);
  };
  rect(0, 0, c.w, c.h, p.panel);
  rect(side, bar, c.w - side, c.h - bar - bottom, p.base);
  for (int j = std::max(bar, int(std::ceil(upper)));
       j < std::min(c.h - bottom, int(std::ceil(upper + zoom * height))); ++j) {
    int y = std::clamp(int((j - upper) / zoom), 0, height - 1);
    for (int i = std::max(side, int(std::ceil(left)));
         i < std::min(c.w, int(std::ceil(left + zoom * width))); ++i) {
      int x = std::clamp(int((i - left) / zoom), 0, width - 1);
      auto rgb = read(x, y);
      if (hasAlpha) {
        int alpha = current.data[address(x, y) + 3],
            bg = ((i / 10 + j / 10) & 1) ? 147 : 185;
        auto ch = [&](int s) {
          return ((((rgb >> s) & 255) * alpha + bg * (255 - alpha)) / 255) << s;
        };
        rgb = ch(0) | ch(8) | ch(16);
      }
      c.pixels[size_t(j) * c.w + i] = rgb;
    }
  }
  c.text(13, 12, "Texture editor" + string(dirty() ? " *" : ""), p.text, true);
  c.text(side + 12, 12,
         to_string(width) + " x " + to_string(height) + "     " +
             to_string(bpp * 8) + " bit     " + to_string(int(zoom * 100)) +
             "%",
         p.muted);
  c.text(14, 55, "Brush color", p.text, true);
  rect(14, 80, 42, 28, brush);
  btn(62, 80, 129, typing ? "#" + entry + "_" : hex(brush), typing);
  for (int i = 0; i < 12; i++)
    rect(14 + 30 * (i % 6), 120 + 30 * (i / 6), 26, 26, swatches[i]);
  c.text(14, 195, "Radius", p.text, true);
  btn(14, 220, 42, "-");
  btn(60, 220, 84, to_string(radius) + " px");
  btn(148, 220, 43, "+");
  if (hasAlpha)
    btn(14, 260, 177, lockAlpha ? "Alpha locked" : "Paint opaque", lockAlpha);
  btn(14, 310, 86, "Undo");
  btn(105, 310, 86, "Redo");
  btn(14, 348, 177, "Fit image");
  btn(14, 402, 177, "Save a copy", true);
  c.text(14, 446, "Left drag to paint", p.muted);
  c.text(14, 469, "Right click to sample", p.muted);
  c.text(14, 492, "Wheel to zoom", p.muted);
  c.text(14, 515, "Middle drag to pan", p.muted);
  c.text(13, c.h - 23, status.empty() ? source.filename().u8string() : status,
         p.muted);
}
void TexturePanel::event(const SDL_Event &e) {
  if (!width)
    return;
  if (e.type == SDL_EVENT_KEY_DOWN) {
    auto k = e.key.key;
    if (e.key.mod & SDL_KMOD_CTRL) {
      if (k == SDLK_Z)
        history(false);
      if (k == SDLK_Y)
        history(true);
      if (k == SDLK_S && !e.key.repeat)
        save();
    } else if (typing && k == SDLK_BACKSPACE && !entry.empty())
      entry.pop_back();
    return;
  }
  if (typing && e.type == SDL_EVENT_TEXT_INPUT && e.text.text) {
    string part = e.text.text;
    if (part.find_first_not_of("0123456789abcdefABCDEF") == string::npos &&
        entry.size() + part.size() <= 6)
      entry += part;
    if (entry.size() == 6) {
      brush = uint32_t(std::stoul(entry, nullptr, 16));
      typing = false;
      status.clear();
    }
    return;
  }
  if (e.type == SDL_EVENT_MOUSE_BUTTON_UP ||
      e.type == SDL_EVENT_WINDOW_FOCUS_LOST) {
    dragging = painting = panning = false;
    return;
  }
  if (e.type == SDL_EVENT_MOUSE_WHEEL && zoom > 0) {
    double factor = e.wheel.y > 0 ? 1.25 : .8;
    double nextZoom = std::clamp(zoom * factor, .05, 64.);
    left = e.wheel.mouse_x - (e.wheel.mouse_x - left) * nextZoom / zoom;
    upper = e.wheel.mouse_y - (e.wheel.mouse_y - upper) * nextZoom / zoom;
    zoom = nextZoom;
    return;
  }
  bool down = e.type == SDL_EVENT_MOUSE_BUTTON_DOWN;
  if (!down && e.type != SDL_EVENT_MOUSE_MOTION)
    return;
  int x = int(down ? e.button.x : e.motion.x),
      y = int(down ? e.button.y : e.motion.y);
  if (!down && panning) {
    left = std::clamp(left + e.motion.xrel, -zoom * width, double(screenW));
    upper = std::clamp(upper + e.motion.yrel, -zoom * height, double(screenH));
    return;
  }
  if (down) {
    dragging = painting = panning = typing = false;
    status.clear();
    if (x < side && e.button.button == SDL_BUTTON_LEFT) {
      auto hit = [&](int a, int b, int w) {
        return x >= a && x < a + w && y >= b && y < b + 28;
      };
      if (hit(62, 80, 129)) {
        typing = true;
        entry.clear();
        status = "Type six hexadecimal digits.";
      }
      for (int i = 0; i < 12; i++)
        if (hit(14 + 30 * (i % 6), 120 + 30 * (i / 6), 26))
          brush = swatches[i];
      if (hit(14, 220, 42))
        radius = std::max(1, radius - 1);
      if (hit(148, 220, 43))
        radius = std::min(64, radius + 1);
      if (hasAlpha && hit(14, 260, 177))
        lockAlpha = !lockAlpha;
      if (hit(14, 310, 86))
        history(false);
      if (hit(105, 310, 86))
        history(true);
      if (hit(14, 348, 177))
        fit();
      if (hit(14, 402, 177))
        save();
      return;
    }
    if (e.button.button == SDL_BUTTON_MIDDLE) {
      panning = true;
      return;
    }
  }
  if (x < side || y < bar || y >= screenH - bottom || x < left || y < upper ||
      zoom <= 0)
    return;
  int i = int((x - left) / zoom), j = int((y - upper) / zoom);
  if (i >= width || j >= height)
    return;
  if (down) {
    if (e.button.button == SDL_BUTTON_RIGHT) {
      brush = read(i, j);
      return;
    }
    if (e.button.button != SDL_BUTTON_LEFT)
      return;
    lastX = i;
    lastY = j;
    dragging = true;
  }
  if (dragging)
    stroke(i, j);
}
