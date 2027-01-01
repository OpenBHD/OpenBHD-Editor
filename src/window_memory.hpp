#pragma once
#include "atomic.hpp"
#include <SDL3/SDL.h>
#include <algorithm>
#include <array>
#include <iomanip>
#include <sstream>
#include <fstream>

namespace windows {
struct Geometry {
  int width = 0, height = 0, x = 0, y = 0;
  SDL_Rect monitor{};
  std::string name;
  bool maximized = false, open = false;

  bool valid() const {
    auto sane = [](int n) { return n >= -1000000 && n <= 1000000; };
    return width >= 0 && height >= 0 && width <= 16384 && height <= 16384 && sane(x) &&
           sane(y) && sane(monitor.x) && sane(monitor.y) && monitor.w >= 0 &&
           monitor.h >= 0 && monitor.w <= 65536 && monitor.h <= 65536 &&
           name.size() <= 512;
  }
  SDL_Rect fit(SDL_Rect area, int minWidth, int minHeight, int maxWidth) const {
    const int w =
        std::clamp(width, minWidth, std::max(minWidth, std::min(maxWidth, area.w)));
    const int h = std::clamp(height, minHeight, std::max(minHeight, area.h));
    auto place = [](int offset, int oldSpan, int newSpan, int margin) {
      if (newSpan <= 0)
        return 0;
      double ratio = oldSpan > 0 ? double(offset) / oldSpan : .5;
      return std::clamp(int(std::clamp(ratio, 0., 1.) * newSpan + .5),
                        std::min(margin, newSpan), newSpan);
    };
    return {area.x + place(x - monitor.x, monitor.w - width, area.w - w, 0),
            area.y + place(y - monitor.y, monitor.h - height, area.h - h, 28), w, h};
  }
  static std::string displayName(SDL_DisplayID id) {
    auto s = SDL_GetDisplayName(id);
    return s ? std::string(s).substr(0, 512) : std::string{};
  }
  SDL_Rect target() const {
    int count = 0, best = -1;
    SDL_DisplayID *ids = SDL_GetDisplays(&count);
    SDL_Rect result{};
    for (int i = 0; i < count; ++i) {
      SDL_Rect area{};
      if (!SDL_GetDisplayUsableBounds(ids[i], &area))
        continue;
      int score = (displayName(ids[i]) == name && !name.empty() ? 4 : 0) +
                  (monitor.x == area.x && monitor.y == area.y ? 2 : 0) +
                  (ids[i] == SDL_GetPrimaryDisplay());
      if (score > best) {
        best = score;
        result = area;
      }
    }
    SDL_free(ids);
    return result;
  }
  void observe(SDL_Window *w) {
    auto flags = SDL_GetWindowFlags(w);
    if (flags & (SDL_WINDOW_MINIMIZED | SDL_WINDOW_FULLSCREEN | SDL_WINDOW_HIDDEN))
      return;
    maximized = flags & SDL_WINDOW_MAXIMIZED;
    auto id = SDL_GetDisplayForWindow(w);
    SDL_Rect area{};
    if (!id || !SDL_GetDisplayUsableBounds(id, &area))
      return;
    if (maximized) {
      x += area.x - monitor.x;
      y += area.y - monitor.y;
    } else {
      SDL_GetWindowSize(w, &width, &height);
      SDL_GetWindowPosition(w, &x, &y);
    }
    monitor = area;
    name = displayName(id);
  }
  void restore(SDL_Window *w, int minW, int minH, int maxW) {
    SDL_Rect area = target();
    if (width && height && area.w > 0 && area.h > 0) {
      auto r = fit(area, minW, minH, maxW);
      SDL_SetWindowSize(w, r.w, r.h);
      // Wayland owns global placement. Avoid an unsupported positioning request.
      if (SDL_strcmp(SDL_GetCurrentVideoDriver(), "wayland") != 0)
        SDL_SetWindowPosition(w, r.x, r.y);
    }
    SDL_ShowWindow(w);
    if (maximized)
      SDL_MaximizeWindow(w);
  }
};
struct Memory {
  std::array<Geometry, 4> slots{};
  std::filesystem::path path;
  std::string initial;
  std::string encode() const {
    std::ostringstream out;
    out << "windows1\n";
    for (auto &g : slots)
      out << g.width << ' ' << g.height << ' ' << g.x << ' ' << g.y << ' '
          << g.monitor.x << ' ' << g.monitor.y << ' ' << g.monitor.w << ' '
          << g.monitor.h << ' ' << g.maximized << ' ' << g.open << ' '
          << std::quoted(g.name) << '\n';
    return out.str();
  }
  void load(const std::filesystem::path &file) {
    *this = {};
    path = file;
    std::error_code ec;
    if (path.empty() ||
        !std::filesystem::is_regular_file(std::filesystem::symlink_status(path, ec)) ||
        std::filesystem::file_size(path, ec) > 8192)
      return;
    std::ifstream f(path);
    std::string header;
    if (!(f >> header) || header != "windows1")
      return;
    auto next = slots;
    for (auto &g : next)
      if (!(f >> g.width >> g.height >> g.x >> g.y >> g.monitor.x >> g.monitor.y >>
            g.monitor.w >> g.monitor.h >> g.maximized >> g.open >>
            std::quoted(g.name)) ||
          !g.valid())
        return;
    if (!(f >> std::ws).eof())
      return;
    slots = next;
    initial = encode();
  }
  void save() const {
    if (path.empty())
      return;
    try {
      auto text = encode();
      if (text != initial)
        writeAtomic(path, text);
    } catch (const std::exception &) {
      SDL_Log("Could not save editor window layout");
    }
  }
};
} // namespace windows
