#include "paint.hpp"
#include "icons.hpp"
#include "interface.hpp"
#include "land.hpp"
#include <cstdio>

void Paint::open(View &v) {
    if (!v.data)
        throw std::runtime_error("Open a terrain map first");
    if (!v.land)
        v.land = std::make_shared<Land>();
    active = true;
    drag = false;
    height = v.ground(v.x, v.y);
    if (int meters = v.land->repeat(layer))
        repeat = meters;
}
void Paint::tile(View &v, int meters, const Land::Bytes &rgb) {
    if (!v.land || layer < 0 || layer >= 3 || meters < 0 || meters > 128 ||
        (!rgb.empty() && rgb.size() != Land::tileSize))
        throw std::runtime_error("Invalid paint layer");
    auto &land = *v.land;
    int old = land.repeat(layer);
    if (!meters && !old)
        return;
    if (meters && !old && rgb.empty())
        throw std::runtime_error("Choose a material first");
    Land::Stroke s;
    s.beforeWater = s.afterWater = land.sea;
    s.texture = true;
    s.beforeTiles = s.afterTiles = land.tiles;
    auto &b = s.afterTiles;
    if (b.empty())
        b.resize(12);
    size_t n = land.tiles.empty() ? 4 * layer : land.slot(layer);
    b[n] = uint8_t(meters);
    if (!meters || !rgb.empty()) {
        if (old)
            b.erase(b.begin() + n + 4, b.begin() + n + 4 + Land::tileSize);
        if (meters)
            b.insert(b.begin() + n + 4, rgb.begin(), rgb.end());
    }
    if (b == land.tiles)
        return;
    if (!meters) {
        unsigned mask = 255u << (8 * layer);
        for (auto &[k, c] : land.cells)
            if (c.layers & mask) {
                auto after = c;
                after.layers &= ~mask;
                s.changes.push_back({k, c, after, true});
            }
    }
    v.updated(land.apply(std::move(s)));
}
void Paint::preset(View &v, int index) {
    const auto base = swatches.at(index);
    Land::Bytes raw(Land::tileSize);
    uint32_t seed = 469;
    auto random = [&] {
        seed = seed * 1664525u + 1013904223u;
        return seed / 4294967296. - .5;
    };
    auto noise = [&](int size) {
        std::vector<float> grid(size_t(size) * size);
        for (auto &a : grid)
            a = float(random());
        return [grid = std::move(grid), size](int x, int y) {
            double a = x * size / 128., b = y * size / 128.;
            int i = int(a), j = int(b);
            auto row = [&](int r) {
                int k = (r % size) * size;
                return grid[k + i] * (1 - a + i) + grid[k + (i + 1) % size] * (a - i);
            };
            return row(j) * (1 - b + j) + row(j + 1) * (b - j);
        };
    };
    auto broad = noise(4), mid = noise(24), grain = noise(64);
    for (int y = 0; y < 128; y++)
        for (int x = 0; x < 128; x++) {
            double n = mid(x, y), k = grain(x, y),
                   light = broad(x, y) * 36 + n * 28 + k * 12 + random() * 23;
            if (index == 1)
                light += std::round(k * 4) * 22;
            if (index == 0)
                light += std::cos((y + 5 * n) * 3.14159265 / 8) * 6;
            if (index == 2)
                light += k * 76 + random() * 39;
            if (index == 4)
                light = light * .35 + random() * 48;
            for (int c = 0; c < 3; c++)
                raw[(128 * y + x) * 3 + c] = uint8_t(
                    std::clamp(std::round(((base >> (16 - 8 * c)) & 255) + light), 0., 255.));
        }
    tile(v, repeat, raw);
}
bool Paint::dab(View &v, double x, double y) {
    if (!v.land || !v.data ||
        !(std::abs(x) <= 32768 && std::abs(y) <= 32768 && radius >= 1 && radius <= 64 &&
          strength >= .01 && strength <= 20 && hardness >= 0 && hardness <= 100 && layer >= 0 &&
          layer < 3 && height >= 0 && height < 256))
        throw std::runtime_error("Invalid brush settings");
    auto &land = *v.land;
    if ((mode == Texture || mode == Erase) && !land.repeat(layer))
        throw std::runtime_error("Use a preset on this layer first");
    Land::Stroke s;
    s.beforeWater = s.afterWater = land.sea;
    for (int i = int(std::floor(x - radius)); i <= x + radius; i++)
        for (int j = int(std::floor(y - radius)); j <= y + radius; j++) {
            if (!Land::inside(i, j))
                continue;
            double dist =
                square ? std::max(std::abs(x - i), std::abs(y - j)) : std::hypot(x - i, y - j);
            if (dist >= radius)
                continue;
            double t = std::min(1., (1 - dist / radius) / std::max(.00001, 1 - .01 * hardness));
            double weight = t * t * (3 - 2 * t), alpha = std::min(1., weight * strength);
            auto old = land.at(i, j);
            Land::Cell before = old ? *old : Land::Cell{}, next = before;
            auto blend = [&](unsigned a, unsigned b) {
                return unsigned(std::round(a * (1 - alpha) + b * alpha));
            };
            if (mode <= Flatten) {
                double z = v.soil(i, j), goal = height;
                if (mode == Smooth)
                    goal = .25 * (v.soil(i + 1, j) + v.soil(i - 1, j) + v.soil(i, j + 1) +
                                  v.soil(i, j - 1));
                double value = (mode == Raise || mode == Lower)
                                   ? z + (mode == Raise ? 1 : -1) * strength * weight
                                   : z + (goal - z) * alpha;
                int h = int(std::clamp(std::round(value * 256), 0., 65535.));
                if (h == z * 256)
                    continue;
                next.height = h;
            } else if (mode == Color) {
                uint32_t base = v.groundColor(i, j, false);
                next.color = 0;
                for (int shift : {0, 8, 16})
                    next.color |= blend((base >> shift) & 255, (color >> shift) & 255) << shift;
            } else if (mode == Texture || mode == Erase) {
                int shift = layer * 8;
                unsigned value = blend((before.layers >> shift) & 255, mode == Texture ? 255 : 0);
                next.layers = (before.layers & ~(255u << shift)) | (value << shift);
            } else if (mode == Clear)
                next.color = -1;
            else
                next = {};
            if (before.color != next.color || before.height != next.height ||
                before.layers != next.layers)
                s.changes.push_back({Land::key(i, j), before, next, bool(old)});
        }
    return v.updated(land.apply(std::move(s), drag ? &stroke : nullptr));
}
namespace {
constexpr int pw = 292, ph = 506;
const char *operations[] = {"Raise",   "Lower",       "Smooth",      "Flatten", "Paint",
                            "Texture", "Erase layer", "Clear color", "Restore"};
const char *materials[] = {"Sand", "Gravel", "Grass", "Clay", "Asphalt", "Mud"};
} // namespace
#if SDL_VERSION_ATLEAST(3, 4, 0)
static Land::Bytes pastedTile() {
    size_t n = 0;
    std::unique_ptr<void, decltype(&SDL_free)> data(SDL_GetClipboardData("image/png", &n),
                                                    SDL_free);
    auto bytes = static_cast<const uint8_t *>(data.get());
    if (!bytes || n < 33 || n > 16 * 1024 * 1024 || SDL_memcmp(bytes, "\211PNG\r\n\032\n", 8) ||
        SDL_memcmp(bytes + 8, "\0\0\0\015IHDR", 8))
        throw std::runtime_error("Copy a PNG image first (up to 16 MiB).");
    auto valid = [](const uint8_t *p) {
        return !p[0] && !p[1] && p[2] * 256 + p[3] > 0 && p[2] * 256 + p[3] <= 4096;
    };
    if (!valid(bytes + 16) || !valid(bytes + 20))
        throw std::runtime_error("Use a PNG up to 4096 by 4096 pixels.");
    using Surface = std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)>;
    Surface source(SDL_LoadPNG_IO(SDL_IOFromConstMem(bytes, n), true), SDL_DestroySurface);
    if (!source)
        throw std::runtime_error("Invalid PNG image");
    Surface result(SDL_CreateSurface(128, 128, SDL_PIXELFORMAT_RGB24), SDL_DestroySurface);
    if (!result || !SDL_SetSurfaceBlendMode(source.get(), SDL_BLENDMODE_NONE) ||
        !SDL_BlitSurfaceScaled(source.get(), nullptr, result.get(), nullptr, SDL_SCALEMODE_LINEAR))
        throw std::runtime_error("Cannot scale the pasted image");
    Land::Bytes raw(Land::tileSize);
    for (int i = 0; i < 128; i++)
        std::copy_n(static_cast<unsigned char *>(result->pixels) + i * result->pitch, 384,
                    raw.data() + 384 * i);
    return raw;
}
#endif
void Paint::draw(Canvas &c, const Palette &p, View &v, int rightInset) {
    if (!active || !v.land)
        return;
    left = c.w - rightInset - pw - 12;
    top = std::max(68, c.h - ph - 38);
    hits.clear();
    auto rect = [&](int x, int y, int w, int h, uint32_t shade) {
        int a = std::max(left + x, 0), b = std::min(left + x + w, c.w);
        if (a >= b)
            return;
        for (int j = std::max(0, top + y); j < std::min(c.h, top + y + h); j++)
            std::fill_n(c.pixels.begin() + size_t(j) * c.w + a, b - a, shade);
    };
    auto text = [&](int x, int y, const string &s, uint32_t ink, bool bold = false) {
        c.text(left + x, top + y, s, ink, bold);
    };
    auto button = [&](int x, int y, int w, string s, std::function<void()> f, bool active = false) {
        rect(x, y, w, 26, active ? p.accent : p.line);
        rect(x + 1, y + 1, w - 2, 24, active ? p.active : p.panel);
        if (w < 50 && hasIcon(s))
            drawIcon(c, s, left + x + (w - 16) / 2, top + y + 5, active ? p.accent : p.text);
        else
            text(x + (w - c.width(s)) / 2, y + 5, s, active ? p.accent : p.text);
        hits.push_back({{left + x, top + y, w, 26}, f});
    };
    if (mx >= 0) {
        const View *pane = &v;
        if (v.split && v.other && (v.horizontal ? my >= v.other->upper : mx >= v.other->left))
            pane = v.other.get();
        auto [east, north] = v.point(mx, my);
        for (int i = 0; i < 128; i++) {
            double angle = 6.28318530718 * i / 128;
            double dx = std::cos(angle), dy = std::sin(angle);
            double scale = square ? radius / std::max(std::abs(dx), std::abs(dy)) : radius;
            double x = east + scale * dx, y = north + scale * dy;
            int u, vv;
            if (pane->project(x, y, pane->ground(x, y), u, vv)) {
                rect(u - left - 1, vv - top - 1, 3, 3, 0x141516);
                rect(u - left, vv - top, 2, 2, 0xffea85);
            }
        }
    }
    rect(0, 0, pw, ph, p.line);
    rect(1, 1, pw - 2, ph - 2, p.panel);
    rect(3, 3, pw - 6, 28, p.active);
    text(11, 9, "Terrain brush", p.accent, true);
    button(261, 4, 26, "Close", [this] { active = false; });
    for (int i = 0; i < 9; i++)
        button(
            10 + 92 * (i % 3), 39 + 29 * (i / 3), 88, operations[i], [this, i] { mode = Mode(i); },
            mode == i);
    auto adjust = [&](int y, const string &name, string value, std::function<void(int)> change) {
        text(11, y + 5, name, p.text);
        button(133, y, 26, "-", [change] { change(-1); });
        rect(162, y, 90, 26, p.field);
        text(207 - c.width(value) / 2, y + 5, value, p.text);
        button(255, y, 26, "+", [change] { change(1); });
    };
    auto fixed = [](double number) {
        char s[24];
        std::snprintf(s, sizeof(s), "%.2f", number);
        return string(s);
    };
    adjust(131, "Radius (m)", to_string(radius),
           [this](int d) { radius = std::clamp(radius + d, 1, 64); });
    adjust(160, "Strength", fixed(strength),
           [this](int d) { strength = std::clamp(strength + .05 * d, .01, 20.); });
    adjust(189, "Hardness", to_string(hardness) + " %",
           [this](int d) { hardness = std::clamp(hardness + 5 * d, 0, 100); });
    button(10, 219, 88, "Round", [this] { square = false; }, !square);
    button(102, 219, 88, "Square", [this] { square = true; }, square);
    button(194, 219, 42, "Undo", [&v] { v.undoLand(); });
    button(240, 219, 42, "Redo", [&v] { v.redoLand(); });
    if (mode == Texture || mode == Erase) {
        auto &land = *v.land;
        for (int k = 0; k < 3; k++) {
            int x = 10 + 92 * k;
            button(
                x, 254, 88, "Layer " + to_string(k + 1),
                [this, &land, k] {
                    layer = k;
                    repeat = land.repeat(k) ? land.repeat(k) : 8;
                },
                layer == k);
            rect(x, 281, 88, 42, p.field);
            if (land.repeat(k)) {
                size_t base = land.slot(k) + 4;
                for (int j = 0; j < 42; j++)
                    for (int i = 0; i < 88; i++) {
                        auto rgb = &land.tiles[base + 3 * (j * 3 * 128 + i * 128 / 88)];
                        rect(x + i, 281 + j, 1, 1, rgb[0] << 16 | rgb[1] << 8 | rgb[2]);
                    }
            } else
                text(x + 23, 294, "Empty", p.muted);
            hits.back().rect.h = 69;
        }
        adjust(328, "Repeat (m)", to_string(repeat),
               [this](int d) { repeat = std::clamp(repeat + d, 1, 128); });
        for (int i = 0; i < 6; i++)
            button(
                10 + 92 * (i % 3), 357 + 29 * (i / 3), 88, materials[i],
                [this, i] { material = i; }, material == i);
        button(10, 415, 88, "Use preset", [this, &v] { preset(v, material); });
        button(102, 415, 88, "Set repeat", [this, &v] { tile(v, repeat, {}); });
        button(194, 415, 88, "Remove", [this, &v] { tile(v, 0, {}); });
    } else if (mode == Color) {
        rect(10, 256, 272, 33, color);
        for (int k = 0; k < 6; k++) {
            button(
                10 + 46 * k, 295, 42, "",
                [this, k] {
                    color = swatches[k];
                    material = k;
                },
                material == k);
            rect(13 + 46 * k, 298, 36, 20, swatches[k]);
        }
        for (int k = 0; k < 3; k++) {
            int shift = 16 - 8 * k;
            auto change = [this, shift](int d) {
                auto c = std::clamp(int((color >> shift) & 255) + d, 0, 255);
                color = (color & ~(255u << shift)) | (c << shift);
            };
            adjust(327 + 29 * k, std::array<string, 3>{"Red", "Green", "Blue"}[k],
                   to_string((color >> shift) & 255), change);
            rect(11, 349 + 29 * k, 112, 3, p.line);
            rect(11, 349 + 29 * k, 112 * ((color >> shift) & 255) / 255, 3, p.accent);
        }
        button(10, 416, 130, "Store swatch", [this] { swatches[material] = color; });
        char code[12];
        std::snprintf(code, sizeof(code), "#%06X", color);
        text(179, 421, code, p.text);
    } else {
        if (mode == Flatten)
            adjust(254, "Target (m)", fixed(height),
                   [this](int d) { height = std::clamp(height + .25 * d, 0., 65535. / 256); });
        text(11, 302, "Water plane", p.text, true);
        adjust(326, "Level (m)", fixed(v.water),
               [&v](int d) { v.setWater(std::clamp(v.water + .25 * d, 0., 65535. / 256)); });
        button(10, 359, 272, "Use terrain default", [&v] {
            Land::Stroke s;
            s.beforeWater = v.land->sea;
            s.afterWater = -1;
            v.updated(v.land->apply(std::move(s)));
        });
    }
#if SDL_VERSION_ATLEAST(3, 4, 0)
    if (mode == Texture || mode == Erase)
        button(10, 445, 272, "Paste PNG from clipboard",
               [this, &v] { tile(v, repeat, pastedTile()); });
    else
#endif
        text(11, 454, "Drag to paint. Shift-click to sample.", p.muted);
    text(11, 477, "Use [ and ] to resize. Esc closes.", p.muted);
}
bool Paint::event(const SDL_Event &e, View &v, int side, int bar, int width, int heightPx,
                  string &notice) {
    if (!active || !v.land)
        return false;
    if (e.type == SDL_EVENT_KEY_DOWN) {
        if (e.key.key == SDLK_ESCAPE) {
            active = drag = false;
            return true;
        }
        if (e.key.key == SDLK_LEFTBRACKET || e.key.key == SDLK_RIGHTBRACKET) {
            radius = std::clamp(radius + (e.key.key == SDLK_LEFTBRACKET ? -1 : 1), 1, 64);
            return true;
        }
        if (e.key.mod & SDL_KMOD_CTRL) {
            if (e.key.key == SDLK_Z) {
                v.undoLand();
                return true;
            }
            if (e.key.key == SDLK_Y) {
                v.redoLand();
                return true;
            }
        }
    }
    if (e.type == SDL_EVENT_WINDOW_FOCUS_LOST)
        drag = false;
    if (e.type == SDL_EVENT_MOUSE_BUTTON_UP && e.button.button == SDL_BUTTON_LEFT && drag) {
        drag = false;
        return true;
    }
    auto panel = [&](int x, int y) {
        return x >= left && x < left + pw && y >= top && y < top + ph;
    };
    if (e.type == SDL_EVENT_MOUSE_WHEEL && panel(int(e.wheel.mouse_x), int(e.wheel.mouse_y)))
        return true;
    if (e.type == SDL_EVENT_MOUSE_MOTION) {
        bool previous = mx >= 0;
        int x = int(e.motion.x), y = int(e.motion.y);
        bool inside = x >= side && x < width - 3 && y >= bar && y < heightPx - 27 && !panel(x, y) &&
                      !v.inMap(x, y);
        mx = inside ? x : -1;
        my = y;
        if (!drag && !e.motion.state)
            return previous || inside;
    }
    bool down = e.type == SDL_EVENT_MOUSE_BUTTON_DOWN;
    if (!down && !(e.type == SDL_EVENT_MOUSE_MOTION && drag))
        return false;
    int x = down ? int(e.button.x) : int(e.motion.x), y = down ? int(e.button.y) : int(e.motion.y);
    if (panel(x, y)) {
        if (down && e.button.button == SDL_BUTTON_LEFT) {
            SDL_Point point{x, y};
            if (mode == Color && x >= left + 10 && x <= left + 122 && y >= top + 327 &&
                y < top + 414) {
                int shift = 16 - 8 * ((y - top - 327) / 29);
                color = (color & ~(255u << shift)) | (((x - left - 10) * 255 / 112) << shift);
            } else
                for (auto &hit : hits)
                    if (SDL_PointInRect(&point, &hit.rect)) {
                        hit.action();
                        break;
                    }
        }
        return true;
    }
    if (down && e.button.button != SDL_BUTTON_LEFT)
        return false;
    if (x < side || x >= width - 3 || y < bar || y >= heightPx - 27 || v.inMap(x, y))
        return !down;
    auto [a, b] = v.point(x, y);
    if (!(std::abs(a) < 32768 && std::abs(b) < 32768))
        return true;
    if (down && (SDL_GetModState() & SDL_KMOD_SHIFT)) {
        int i = int(std::round(a)), j = int(std::round(b));
        color = v.groundColor(i, j);
        height = v.soil(i, j);
        notice = "Ground height and color sampled";
        return true;
    }
    try {
        if (down) {
            drag = true;
            stroke = 0;
            dab(v, a, b);
        } else {
            double d = std::hypot(a - lastX, b - lastY), spacing = std::max(.5, radius * .2);
            if (d < spacing)
                return true;
            int count = std::min(32, int(std::ceil(d / spacing)));
            for (int i = 1; i <= count; i++)
                dab(v, lastX + (a - lastX) * i / count, lastY + (b - lastY) * i / count);
        }
        lastX = a;
        lastY = b;
    } catch (...) {
        drag = false;
        throw;
    }
    return true;
}
