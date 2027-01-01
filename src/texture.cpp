#include "texture.hpp"
#include "atomic.hpp"
#include "interface.hpp"
#include "media.hpp"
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
void TexturePanel::create(fs::path path, int size) {
  if (path.extension().empty())
    path += ".tga";
  auto ext = path.extension().u8string();
  if (SDL_strcasecmp(ext.c_str(), ".tga") || size < 16 || size > 4096 ||
      fs::exists(fs::symlink_status(path)))
    throw std::runtime_error(
        "Choose an unused TGA filename and a size from 16 to 4096.");
  TexturePanel fresh;
  fresh.source = std::move(path);
  fresh.newImage = true;
  auto &b = *fresh.current.data;
  b.resize(18 + size_t(size) * size * 4);
  b[2] = 2;
  b[12] = b[14] = size & 255;
  b[13] = b[15] = size >> 8;
  b[16] = 32;
  b[17] = 40;
  for (size_t i = 18; i < b.size(); i += 4) {
    b[i] = b[i + 1] = b[i + 2] = 128;
    b[i + 3] = 255;
  }
  fresh.current.revision = ++fresh.next;
  fresh.decode();
  *this = std::move(fresh);
}
void TexturePanel::open(fs::path f) {
  TexturePanel draft;
  draft.source = std::move(f);
  media::read(draft.source, *draft.current.data, "texture", 18, 80);
  draft.decode();
  *this = std::move(draft);
}
void TexturePanel::decode() {
  const auto &b = *current.data;
  auto u16 = [&](int p) { return unsigned(b[p]) | (unsigned(b[p + 1]) << 8); };
  auto u32 = [&](int p) { return u16(p) | (u16(p + 2) << 16); };
  const bool bmp = b[0] == 'B' && b[1] == 'M';
  if (bmp) {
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
    require(!b[1] && b[2] == 2 && (b[16] == 24 || b[16] == 32) && !(b[17] & 0xc0));
    width = u16(12);
    height = u16(14);
    bpp = b[16] / 8;
    offset = 18 + b[0];
    top = b[17] & 32;
    right = b[17] & 16;
    auto alpha = b[17] & 15;
    if (alpha != 0 && (bpp != 4 || alpha != 8))
      throw std::runtime_error("Unsupported TGA alpha depth. Use 0 or 8 alpha bits.");
    hasAlpha = alpha == 8;
  }
  require(width > 0 && width <= 4096 && height > 0 && height <= 4096);
  stride = size_t(width) * bpp;
  if (bmp)
    stride = (stride + 3) & ~size_t(3);
  if (offset > b.size() || height * stride > b.size() - offset)
    throw std::runtime_error("The texture is truncated. Re-export the source image.");
  if (bmp && (u32(2) > b.size() || u32(2) < offset + height * stride))
    throw std::runtime_error("Invalid BMP file length. Re-export the source image.");
}
size_t TexturePanel::address(int x, int y) const {
  return offset + (top ? y : height - 1 - y) * stride +
         size_t(right ? width - 1 - x : x) * bpp;
}
uint32_t TexturePanel::read(int x, int y) const {
  auto at = address(x, y);
  auto &b = *current.data;
  return b[at] | (b[at + 1] << 8) | (b[at + 2] << 16);
}
// Height comes from the chosen channel of the working image. These are
// artist-controlled estimates, not measured surface properties.
uint32_t TexturePanel::material(int x, int y, Preview mode) const {
  if (mode == Base)
    return read(x, y);
  auto sample = [&](int i, int j) {
    if (wrap) {
      if (i < 0)
        i += width;
      else if (i >= width)
        i -= width;
      if (j < 0)
        j += height;
      else if (j >= height)
        j -= height;
    } else {
      i = std::clamp(i, 0, width - 1);
      j = std::clamp(j, 0, height - 1);
    }
    uint32_t rgb = read(i, j);
    double value = 0;
    switch (channel) {
    case 0:
      value = .2126 * (rgb >> 16) + .7152 * ((rgb >> 8) & 255) + .0722 * (rgb & 255);
      break;
    case 4:
      value = (*current.data)[address(i, j) + 3];
      break;
    default:
      value = (rgb >> (8 * (3 - channel))) & 255;
    }
    return current.masks.sample(0, i, j, invert ? 1 - value / 255 : value / 255);
  };
  auto byte = [](double v) {
    return uint32_t(std::round(255 * std::clamp(v, 0., 1.)));
  };
  double heightValue = sample(x, y);
  if (mode == Height)
    return byte(heightValue) * 0x010101;
  double metallic = metal * .01 *
                    (mask == 0   ? 1.
                     : mask == 1 ? heightValue
                                 : 1. - heightValue);
  metallic = current.masks.sample(1, x, y, metallic);
  if (mode == Metalness)
    return byte(metallic) * 0x010101;
  double r = std::clamp((rough + contrast * (.5 - heightValue)) * .01, .04, 1.);
  r = current.masks.sample(2, x, y, r);
  if (mode == Packed)
    return 0xff0000 | (byte(r) << 8) | byte(metallic);
  if (mode == Roughness)
    return byte(r) * 0x010101;
  r = std::max(.04, r);
  // Sobel gradient in tangent space. Image rows increase downwards.
  double tl = sample(x - 1, y - 1), t = sample(x, y - 1), tr = sample(x + 1, y - 1);
  double bl = sample(x - 1, y + 1), b = sample(x, y + 1), br = sample(x + 1, y + 1);
  double nx =
      (tl + 2 * sample(x - 1, y) + bl - tr - 2 * sample(x + 1, y) - br) * relief / 8;
  double ny = (bl + 2 * b + br - tl - 2 * t - tr) * relief / 8;
  double nz = 1 / std::sqrt(nx * nx + ny * ny + 1);
  nx *= nz;
  ny *= nz;
  if (mode == Normal)
    return byte(.5 + .5 * nx) << 16 | byte(.5 + (flipY ? -.5 : .5) * ny) << 8 |
           byte(.5 + .5 * nz);
  // Fixed view along +Z, directional key and GGX metallic-roughness highlight.
  const double a = azimuth * 3.14159265359 / 180;
  const double nl =
      std::max(0., .8 * std::cos(a) * nx + .8 * std::sin(a) * ny + .6 * nz);
  double nh = std::clamp((nl + nz) / std::sqrt(3.2), 0., 1.);
  double r4 = r * r * r * r, k = (r + 1) * (r + 1) / 8;
  double den = nh * nh * (r4 - 1) + 1;
  double spec = .01 * r4 / (den * den * (nz * (1 - k) + k) * (nl * (1 - k) + k));
  auto base = read(x, y);
  auto shade = [&](int shift) {
    double albedo = std::pow(((base >> shift) & 255) / 255., 2.2);
    double fresnel = .04 * (1 - metallic) + albedo * metallic;
    double light =
        albedo * (.16 + .96 * nl * (1 - metallic)) + nl * spec * fresnel / .04;
    return byte(std::pow(light / (1 + .32 * light), 1 / 2.2)) << shift;
  };
  return shade(16) | shade(8) | shade(0);
}

void TexturePanel::exportMaterial(const fs::path &destination, int roughness,
                                  int metalness, int strength, int variation,
                                  int heightSource, int metalMask, bool tiled,
                                  bool directX, bool inverted) {
  require(!destination.empty() && roughness >= 5 && roughness <= 100 &&
          metalness >= 0 && metalness <= 100 && strength >= 0 && strength <= 32 &&
          variation >= -100 && variation <= 100 && heightSource >= 0 &&
          heightSource <= (hasAlpha ? 4 : 3) && metalMask >= 0 && metalMask <= 2);
  rough = roughness;
  metal = metalness;
  relief = strength;
  contrast = variation;
  channel = heightSource;
  mask = metalMask;
  wrap = tiled;
  flipY = directX;
  invert = inverted;
  exportMaps(destination);
}
void TexturePanel::exportMaps(const fs::path &destination) {
  require(!current.data->empty());
  auto name = source.stem();
  for (int i = 1; i <= 999; ++i) {
    auto folder = source.parent_path() / name;
    folder += "-pbr" + to_string(i);
    if (!destination.empty())
      folder = destination;
    if (fs::exists(fs::symlink_status(folder)) || !fs::create_directory(folder)) {
      if (!destination.empty())
        throw std::runtime_error("Material folder already exists");
      continue;
    }
    // Write one map at a time. The TGA header keeps full source dimensions
    // and declares top-left origin regardless of the input orientation.
    std::vector<fs::path> written;
    constexpr const char *names[] = {"albedo.tga",    "normal.tga", "roughness.tga", "",
                                     "metalness.tga", "height.tga", "orm.tga"};
    try {
      Bytes data(18 + size_t(width) * height * 3);
      data[2] = 2;
      data[12] = width & 255;
      data[13] = width >> 8;
      data[14] = height & 255;
      data[15] = height >> 8;
      data[16] = 24;
      data[17] = 32;
      for (auto mode : {Base, Normal, Roughness, Metalness, Height, Packed}) {
        size_t offset = 18;
        for (int j = 0; j < height; ++j)
          for (int i = 0; i < width; ++i) {
            auto rgb = material(i, j, mode);
            for (int q = 0; q < 3; q++)
              data[offset++] = uint8_t(rgb >> (q * 8));
          }
        auto file = folder / names[mode];
        writeAtomic(file, data);
        written.push_back(file);
      }
    } catch (...) {
      std::error_code ec;
      for (auto &file : written)
        fs::remove(file, ec);
      fs::remove(folder, ec);
      throw;
    }
    mapsSaved = current.painted;
    status = "Saved six material maps in " + folder.filename().u8string();
    return;
  }
  throw std::runtime_error("Choose another folder for material maps.");
}

void TexturePanel::fit() {
  zoom = std::max(.01, std::min({32., (screenW - side - 32.) / width,
                                 (screenH - bar - bottom - 32.) / height}));
  left = (screenW + side - width * zoom) / 2;
  upper = (screenH + bar - bottom - height * zoom) / 2;
}
void TexturePanel::checkpoint() {
  redo.clear();
  // Color checkpoints share their buffer with every material-only edit.
  size_t used = 0;
  auto last = current.data.get();
  for (auto it = undo.rbegin(); it != undo.rend(); ++it) {
    if (it->data.get() != last) {
      used += it->data->size();
      last = it->data.get();
    }
  }
  if (preview == Base)
    used += current.data->size();
  while (!undo.empty() && (undo.size() >= 32 || used > 96 * 1024 * 1024)) {
    if (undo.front().data.unique())
      used -= std::min(used, undo.front().data->size());
    undo.pop_front();
  }
  auto copy = preview == Base ? std::make_shared<Bytes>(*current.data) : nullptr;
  undo.push_back(current);
  if (preview == Base) {
    current.data = std::move(copy);
    current.revision = ++next;
  } else
    current.painted = ++next;
}
void TexturePanel::stroke(int x, int y) {
  int dx = x - lastX, dy = y - lastY, n = std::max({1, std::abs(dx), std::abs(dy)});
  for (int k = 1; k <= n; k++) {
    int cx = lastX + k * dx / n, cy = lastY + k * dy / n;
    for (int j = std::max(0, cy - radius); j <= std::min(height - 1, cy + radius);
         j++) {
      for (int i = std::max(0, cx - radius); i <= std::min(width - 1, cx + radius);
           i++) {
        if ((i - cx) * (i - cx) + (j - cy) * (j - cy) >= radius * radius)
          continue;
        if (preview != Base) {
          auto target = eraseMap ? MaterialPaint::automatic : uint8_t(value);
          if (current.masks.get(layer(), i, j) == target)
            continue;
          if (!painting) {
            checkpoint();
            painting = true;
          }
          current.masks.set(layer(), i, j, target);
          continue;
        }
        auto at = address(i, j);
        if (read(i, j) == brush &&
            (lockAlpha || !hasAlpha || (*current.data)[at + 3] == 255))
          continue;
        if (!painting) {
          checkpoint();
          painting = true;
        }
        auto &b = *current.data;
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
  if (mapsSaved != current.painted) {
    exportMaps();
    if (saved == current.revision)
      return;
  }
  require(!current.data->empty());
  if (newImage) {
    if (fs::exists(fs::symlink_status(source)))
      throw std::runtime_error("The target already exists. Choose a new filename.");
    writeAtomic(source, *current.data);
    saved = current.revision;
    newImage = false;
    status = "Saved " + source.filename().u8string();
    return;
  }
  auto output = source;
  for (int i = 1; i <= 999; ++i) {
    output = source.parent_path() / source.stem();
    output += "-edit" + std::to_string(i);
    output += source.extension();
    if (fs::symlink_status(output).type() != fs::file_type::not_found)
      continue;
    writeAtomic(output, *current.data);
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
  std::vector<uint32_t> line(preview == Base ? 0 : width);
  int prior = -1;
  for (int j = std::max(bar, int(std::ceil(upper)));
       j < std::min(c.h - bottom, int(std::ceil(upper + zoom * height))); ++j) {
    int y = std::clamp(int((j - upper) / zoom), 0, height - 1);
    int last = -1;
    for (int i = std::max(side, int(std::ceil(left)));
         i < std::min(c.w, int(std::ceil(left + zoom * width))); ++i) {
      int x = std::clamp(int((i - left) / zoom), 0, width - 1);
      if (preview != Base && y != prior && x != last) {
        line[x] = material(x, y, preview);
        last = x;
      }
      auto rgb = preview == Base ? read(x, y) : line[x];
      if (preview == Base && hasAlpha) {
        int alpha = (*current.data)[address(x, y) + 3],
            bg = ((i / 10 + j / 10) & 1) ? 147 : 185;
        auto ch = [&](int s) {
          return ((((rgb >> s) & 255) * alpha + bg * (255 - alpha)) / 255) << s;
        };
        rgb = ch(0) | ch(8) | ch(16);
      }
      c.pixels[size_t(j) * c.w + i] = rgb;
    }
    prior = y;
  }
  c.text(13, 12, "Texture editor" + string(dirty() ? " *" : ""), p.text, true);
  if (preview == Base)
    c.text(side + 12, 12,
           to_string(width) + " x " + to_string(height) + "     " + to_string(bpp * 8) +
               " bit     " + to_string(int(zoom * 100)) + "%",
           p.muted);
  const char *tabs[] = {"Paint", "Normal", "Roughness", "Lighting"};
  for (int i = 0; i < 4; i++)
    btn(c.w - 403 + i * 99, 6, 95, tabs[i], preview == i);
  if (preview != Base) {
    const char *channels[] = {"Luminance", "Red", "Green", "Blue", "Alpha"};
    if (editableMap())
      btn(side + 246, 6, 88, paintingMap ? "Settings" : "Brush", paintingMap);
    if (editableMap() && paintingMap) {
      c.text(14, 55,
             preview == Height      ? "Paint height"
             : preview == Metalness ? "Paint metalness"
                                    : "Paint roughness",
             p.text, true);
      btn(14, 80, 34, "-");
      btn(52, 80, 101, to_string(value) + " %");
      btn(157, 80, 34, "+");
      for (int i = 0; i < 6; i++)
        btn(14 + i * 30, 116, 27, to_string(i * 20), value == i * 20);
      c.text(14, 161, "Radius", p.text, true);
      btn(14, 184, 34, "-");
      btn(52, 184, 101, to_string(radius) + " px");
      btn(157, 184, 34, "+");
      btn(14, 225, 86, "Paint", !eraseMap);
      btn(105, 225, 86, "Erase", eraseMap);
      btn(14, 264, 86, "Undo");
      btn(105, 264, 86, "Redo");
      c.text(14, 317, "Right click to sample", p.muted);
      c.text(14, 341, "Erase restores the", p.muted);
      c.text(14, 361, "generated value.", p.muted);
      btn(14, 474, 177, "Export PBR set", true);
      btn(14, 511, 177, "Fit image");
      c.text(13, c.h - 23,
             status.empty() ? "Painted values override generated material settings."
                            : status,
             p.muted);
      return;
    }
    c.text(14, 55, "Height source", p.text, true);
    btn(14, 80, 177, channels[channel]);
    btn(14, 115, 177, invert ? "Black is high" : "White is high", invert);
    btn(14, 150, 177, wrap ? "Tile edges" : "Clamp edges", wrap);
    btn(14, 185, 177, flipY ? "DirectX normals" : "OpenGL normals", flipY);
    auto change = [&](int y, const string &title, const string &value) {
      c.text(14, y, title, p.text, true);
      btn(14, y + 22, 34, "-");
      btn(52, y + 22, 101, value);
      btn(157, y + 22, 34, "+");
    };
    change(228, "Relief", to_string(relief));
    change(287, "Roughness", to_string(rough) + " %");
    change(346, "Contrast", to_string(contrast) + " %");
    change(405, "Light angle", to_string(azimuth) + " deg");
    btn(14, 474, 177, "Export PBR set", true);
    btn(14, 511, 177, "Fit image");
    change(544, "Metalness", to_string(metal) + " %");
    constexpr const char *masks[] = {"Uniform", "Height mask", "Inverse mask"};
    btn(side + 10, 6, 132, masks[mask], mask != 0);
    btn(side + 146, 6, 96,
        preview == Metalness ? "Metalness"
        : preview == Height  ? "Height"
        : preview == Packed  ? "ORM"
                             : "Channels",
        preview >= Metalness);
    c.text(13, c.h - 23,
           status.empty() ? "Estimated from image colors. Export writes a new "
                            "folder beside the source."
                          : status,
           p.muted);
    return;
  }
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
  btn(14, 343, 177, "Fit image");
  btn(14, 402, 177, newImage ? "Save texture" : "Save a copy", true);
  c.text(14, 446, "Left drag to paint", p.muted);
  c.text(14, 469, "Right click to sample", p.muted);
  c.text(14, 492, "Wheel to zoom", p.muted);
  c.text(14, 515, "Middle drag to pan", p.muted);
  btn(14, 550, 177, "Fill with brush color");
  if (newImage && next == 1)
    btn(14, 365 + 9, 177, "Canvas " + to_string(width) + " px");
  c.text(13, c.h - 23, status.empty() ? source.filename().u8string() : status, p.muted);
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
      if (k == SDLK_S && !e.key.repeat) {
        if (preview == Base)
          save();
        else
          exportMaps();
      }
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
  if (e.type == SDL_EVENT_MOUSE_BUTTON_UP || e.type == SDL_EVENT_WINDOW_FOCUS_LOST) {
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
  int x = int(down ? e.button.x : e.motion.x), y = int(down ? e.button.y : e.motion.y);
  if (!down && panning) {
    left = std::clamp(left + e.motion.xrel, -zoom * width, double(screenW));
    upper = std::clamp(upper + e.motion.yrel, -zoom * height, double(screenH));
    return;
  }
  if (down) {
    dragging = painting = panning = typing = false;
    status.clear();
    if (e.button.button == SDL_BUTTON_LEFT && y >= 6 && y < 34) {
      if (editableMap() && x >= side + 246 && x < side + 334) {
        paintingMap = !paintingMap;
        return;
      }
      if (preview != Base && x >= side + 10 && x < side + 142)
        mask = (mask + 1) % 3;
      if (preview != Base && x >= side + 146 && x < side + 242)
        preview = preview == Metalness ? Height
                  : preview == Height  ? Packed
                                       : Metalness;
      for (int i = 0; i < 4; i++) {
        int tab = screenW - 403 + i * 99;
        if (x >= tab && x < tab + 95)
          preview = Preview(i);
      }
      return;
    }
    if (preview != Base && e.button.button == SDL_BUTTON_LEFT && x >= 14 && x < 191) {
      auto row = [&](int a) { return y >= a && y < a + 28; };
      int d = x < 48 ? -1 : x >= 157 ? 1 : 0;
      if (editableMap() && paintingMap) {
        if (row(80))
          value = std::clamp(value + d, 0, 100);
        if (row(116))
          value = 20 * ((x - 14) / 30);
        if (row(184))
          radius = std::clamp(radius + d, 1, 64);
        if (row(225))
          eraseMap = x >= 105;
        if (row(264))
          history(x >= 105);
        if (row(474))
          exportMaps();
        if (row(511))
          fit();
        return;
      }
      if (row(80))
        channel = (channel + 1) % (hasAlpha ? 5 : 4);
      if (row(115))
        invert = !invert;
      if (row(150))
        wrap = !wrap;
      if (row(185))
        flipY = !flipY;
      if (row(250))
        relief = std::clamp(relief + d, 0, 32);
      if (row(309))
        rough = std::clamp(rough + 5 * d, 5, 100);
      if (row(368))
        contrast = std::clamp(contrast + 5 * d, -100, 100);
      if (row(427))
        azimuth = (azimuth + 360 + 15 * d) % 360;
      if (row(566))
        metal = std::clamp(metal + 5 * d, 0, 100);
      if (row(474))
        exportMaps();
      if (row(511))
        fit();
      return;
    }
    if (preview == Base && x < side && e.button.button == SDL_BUTTON_LEFT) {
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
      if (hit(14, 343, 177))
        fit();
      if (hit(14, 550, 177)) {
        checkpoint();
        for (int j = 0; j < height; ++j)
          for (int i = 0; i < width; ++i) {
            auto at = address(i, j);
            for (int q = 0; q < 3; ++q)
              (*current.data)[at + q] = uint8_t(brush >> (q * 8));
            if (hasAlpha && !lockAlpha)
              (*current.data)[at + 3] = 255;
          }
      }
      if (newImage && next == 1 && hit(14, 374, 177)) {
        create(source, width >= 4096 ? 256 : width * 2);
        return;
      }
      if (hit(14, 402, 177))
        save();
      return;
    }
    if (e.button.button == SDL_BUTTON_MIDDLE) {
      panning = true;
      return;
    }
  }
  if ((preview != Base && !(editableMap() && paintingMap)) || x < side || y < bar ||
      y >= screenH - bottom || x < left || y < upper || zoom <= 0)
    return;
  int i = int((x - left) / zoom), j = int((y - upper) / zoom);
  if (i >= width || j >= height)
    return;
  if (down) {
    if (e.button.button == SDL_BUTTON_RIGHT) {
      if (preview == Base)
        brush = read(i, j);
      else
        value = int(std::round((material(i, j, preview) & 255) * 100. / 255));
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
