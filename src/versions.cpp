#include "versions.hpp"
#include "atomic.hpp"
#include "icons.hpp"
#include "interface.hpp"
#include <ctime>
#include <stdexcept>

namespace {
string stamp(int64_t timestamp) {
  auto when = static_cast<std::time_t>(timestamp);
  std::tm local{};
#ifdef _WIN32
  if (localtime_s(&local, &when) != 0)
#else
  if (!localtime_r(&when, &local))
#endif
    return {};
  char label[48] = {};
  std::strftime(label, sizeof label, "%Y-%m-%d  %H:%M", &local);
  return label;
}
bool assetFile(const fs::path &file) {
  auto ext = file.extension().u8string();
  for (char &c : ext)
    if (c >= 'A' && c <= 'Z')
      c += 32;
  return ext == ".png" || ext == ".tga" || ext == ".bmp" || ext == ".obj" ||
         ext == ".glb" || ext == ".stl" || ext == ".ply" || ext == ".wav";
}
} // namespace
void Versions::open(const Path &settings, const Path &path, bool dirty) {
  if (dirty || path.empty())
    throw std::runtime_error("Save the mission before opening local history.");
  if (settings.empty())
    throw std::runtime_error("Editor settings folder unavailable.");
  close();
  prefs = settings;
  mission = path;
  active = true;
}
void Versions::configure() {
  history.open(prefs, mission, std::vector<Path>(chosen.begin(), chosen.end()));
}
void Versions::enable() {
  configure();
  auto entries = history.list();
  std::vector<Path> files;
  auto folder = fs::canonical(mission).parent_path();
  size_t inspected = 0;
  for (const auto &dir : {folder, folder / "assets"}) {
    if (!fs::is_directory(fs::symlink_status(dir)))
      continue;
#ifdef _WIN32
    auto attr = GetFileAttributesW(dir.c_str());
    if (attr == INVALID_FILE_ATTRIBUTES || (attr & FILE_ATTRIBUTE_REPARSE_POINT))
      continue;
#endif
    for (const auto &item : fs::directory_iterator(dir)) {
      if (++inspected > 8192)
        break;
      auto name = item.path().filename().u8string();
      if (name.empty() || name.front() == '.' || !assetFile(item.path()) ||
          !fs::is_regular_file(item.symlink_status()))
        continue;
      files.push_back(item.path().lexically_relative(folder));
    }
  }
  std::sort(files.begin(), files.end());
  assets = std::move(files);
  rows = std::move(entries);
  enabled = true;
  if (!rows.empty())
    select(0);
  status = inspected > 8192
               ? "Asset scan stopped at 8192 directory entries."
               : "Only checked assets will be included in the next checkpoint.";
}
void Versions::select(int index) {
  selected = index;
  scroll = std::clamp(scroll, std::max(0, index - std::max(1, visibleRows) + 1), index);
  diffScroll = 0;
  changes.clear();
  status = rows.at(index).message;
}
void Versions::save() {
  configure();
  history.commit(message, rows.empty() ? string{} : rows.front().id);
  rows = history.list();
  mark = -1;
  select(0);
  message.clear();
  typing = false;
  status = "Checkpoint saved locally.";
}
void Versions::compare() {
  if (selected < 0)
    return;
  configure();
  const auto &id = rows.at(selected).id;
  changes = mark < 0 ? history.compare(id) : history.compare(rows.at(mark).id, id);
  diffScroll = 0;
  status = changes.empty() ? "No file changes."
                           : to_string(changes.size()) + " file changes.";
}
void Versions::draw(Canvas &c, const Palette &p) {
  hits.clear();
  auto rect = [&](int x, int y, int w, int h, uint32_t shade) {
    int a = std::max(0, x), b = std::min(c.w, x + w);
    if (a >= b)
      return;
    for (int row = std::max(0, y); row < std::min(c.h, y + h); row++)
      std::fill_n(c.pixels.begin() + size_t(row) * c.w + a, b - a, shade);
  };
  auto text = [&](int x, int y, string s, int w, uint32_t ink, bool bold = false) {
    if (c.width(s, bold) > w) {
      while (!s.empty() && c.width(s + "...", bold) > w) {
        auto n = s.size() - 1;
        while (n && (s[n] & 192) == 128)
          --n;
        s.resize(n);
      }
      s += "...";
    }
    c.text(x, y, s, ink, bold);
  };
  auto button = [&](int x, int y, int w, string label, std::function<void()> action,
                    bool active = false, bool available = true) {
    rect(x, y, w, 28, active ? p.accent : p.line);
    rect(x + 1, y + 1, w - 2, 26, active ? p.active : p.panel);
    if (label == "Close")
      drawIcon(c, label, x + 6, y + 6, p.text);
    else
      text(x + (w - c.width(label)) / 2, y + 6, label, w - 4,
           !available ? p.muted
           : active   ? p.accent
                      : p.text);
    if (available)
      hits.push_back({{x, y, w, 28}, action});
  };
  rect(0, 0, c.w, c.h, p.panel);
  rect(0, 0, c.w, 34, p.active);
  drawIcon(c, "Save", 10, 9, p.accent);
  text(36, 9, "Local history     " + mission.filename().u8string(), c.w - 84, p.accent,
       true);
  button(c.w - 31, 3, 28, "Close", [this] { active = false; });
  if (!enabled) {
    int x = (c.w - 558) / 2, y = (c.h - 238) / 2;
    rect(x, y, 558, 238, p.line);
    rect(x + 1, y + 1, 556, 236, p.field);
    text(x + 18, y + 17, "Keep local checkpoints for this mission?", 519, p.text, true);
    text(x + 18, y + 53,
         "The editor uses Git in your private settings folder. Nothing is "
         "uploaded.",
         519, p.text);
    text(x + 18, y + 79,
         "Checkpoints include the saved mission and its companion files.", 519, p.text);
    text(x + 18, y + 105,
         "Choose extra assets individually. Each checkpoint is created "
         "manually.",
         519, p.text);
    text(x + 18, y + 131, "Restore writes to a new folder beside the mission.", 519,
         p.text);
    button(x + 246, y + 184, 102, "Cancel", [this] { active = false; });
    button(x + 356, y + 184, 182, "Enable history", [this] { enable(); }, true);
  } else {
    text(12, 53, "Description", 105, p.text);
    rect(113, 47, c.w - 301, 28, typing ? p.accent : p.line);
    rect(114, 48, c.w - 303, 26, p.field);
    auto shown = message;
    while (!shown.empty() && c.width(shown + "_") > c.w - 321) {
      auto n = size_t(1);
      while (n < shown.size() && (shown[n] & 192) == 128)
        ++n;
      shown.erase(0, n);
    }
    text(120, 53, shown + (typing ? "_" : ""), c.w - 316, p.text);
    hits.push_back({{113, 47, c.w - 301, 28}, [this] { typing = true; }});
    button(
        c.w - 179, 47, 167, "Create checkpoint", [this] { save(); }, true,
        !message.empty());
    divider = c.w * 61 / 100;
    bottom = c.h - std::clamp(c.h / 3, 212, 340);
    text(12, 90, "Checkpoints", 142, p.text, true);
    text(155, 90, to_string(rows.size()) + " shown, newest first", divider - 175,
         p.muted);
    text(divider, 90, "Include mod assets", 180, p.text, true);
    text(c.w - 148, 90, to_string(chosen.size()) + " of 64 selected", 136, p.muted);
    visibleRows = (bottom - 164) / 24;
    auto limit = [&](int offset, size_t count) {
      return std::clamp(offset, 0, std::max(0, int(count) - visibleRows));
    };
    scroll = limit(scroll, rows.size());
    assetScroll = limit(assetScroll, assets.size());
    rect(12, 114, divider - 24, visibleRows * 24, p.field);
    rect(divider, 114, c.w - divider - 12, visibleRows * 24, p.field);
    if (rows.empty())
      text(20, 122, "Enter a description above to create your first checkpoint.",
           divider - 45, p.muted);
    if (assets.empty())
      text(divider + 9, 122, "No supported local assets found.", c.w - divider - 35,
           p.muted);
    for (int i = 0; i < visibleRows; i++) {
      int y = 114 + i * 24, k = scroll + i, a = assetScroll + i;
      if (k < int(rows.size())) {
        if (k == selected)
          rect(12, y, divider - 24, 24, p.active);
        auto &r = rows[k];
        auto ink = k == selected ? p.accent : p.text;
        text(19, y + 4, stamp(r.timestamp), 146, ink);
        text(169, y + 4, r.id.substr(0, 8), 80, ink, k == mark);
        text(249, y + 4, r.message, divider - 266, ink);
        hits.push_back({{12, y, divider - 24, 24}, [this, k] { select(k); }});
      }
      if (a < int(assets.size())) {
        bool included = chosen.count(assets[a]);
        rect(divider + 7, y + 4, 16, 16, p.line);
        rect(divider + 8, y + 5, 14, 14, p.field);
        if (included)
          drawIcon(c, "Validate", divider + 7, y + 4, p.accent);
        text(divider + 30, y + 4, assets[a].generic_u8string(), c.w - divider - 52,
             p.text);
        hits.push_back({{divider, y, c.w - divider - 12, 24}, [this, a] {
                          auto &path = assets[a];
                          if (!chosen.erase(path)) {
                            if (chosen.size() == 64)
                              throw std::runtime_error("Choose up to 64 assets.");
                            chosen.insert(path);
                          }
                          changes.clear();
                          status = "Only checked files will be included.";
                        }});
      }
    }
    button(
        12, bottom - 42, 137, mark < 0 ? "Mark baseline" : "Clear baseline",
        [this] {
          mark = mark < 0 ? selected : -1;
          changes.clear();
        },
        mark >= 0, selected >= 0);
    button(
        156, bottom - 42, 153, mark < 0 ? "Compare with disk" : "Compare revisions",
        [this] { compare(); }, false, selected >= 0 && mark != selected);
    button(
        316, bottom - 42, 146, "Restore a copy",
        [this] {
          auto restored = history.restore(rows.at(selected).id);
          status = "Restored to " + restored.parent_path().filename().u8string() +
                   " beside the mission.";
        },
        false, selected >= 0);
    text(divider, bottom - 35, "PNG, BMP, TGA, GLB, OBJ, PLY, STL and WAV",
         c.w - divider - 17, p.muted);
    string label = "File changes";
    if (selected >= 0)
      label += "     " + rows[mark < 0 ? selected : mark].id.substr(0, 8) + " to " +
               (mark < 0 ? "saved files" : rows[selected].id.substr(0, 8));
    text(12, bottom, label, c.w - 26, p.text, true);
    int maxRows = (c.h - bottom - 60) / 22;
    diffScroll = std::clamp(diffScroll, 0, std::max(0, int(changes.size()) - maxRows));
    rect(12, bottom + 24, c.w - 24, maxRows * 22, p.field);
    for (int i = 0; i < maxRows && i + diffScroll < int(changes.size()); i++)
      text(20, bottom + 27 + i * 22, changes[i + diffScroll], c.w - 46, p.text);
  }
  text(12, c.h - 25, status, c.w - 24, p.muted);
}
void Versions::event(const SDL_Event &e) {
  if (!active)
    return;
  try {
    if (e.type == SDL_EVENT_KEY_DOWN && e.key.key == SDLK_ESCAPE) {
      if (typing)
        typing = false;
      else
        close();
      return;
    }
    if (enabled && e.type == SDL_EVENT_MOUSE_WHEEL) {
      auto &target = e.wheel.mouse_y >= bottom    ? diffScroll
                     : e.wheel.mouse_x >= divider ? assetScroll
                                                  : scroll;
      target = std::max(0, target - int(e.wheel.y) * 3);
    }
    if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN && e.button.button == SDL_BUTTON_LEFT) {
      SDL_Point pt{int(e.button.x), int(e.button.y)};
      typing = false;
      for (auto &hit : hits)
        if (SDL_PointInRect(&pt, &hit.bounds)) {
          hit.onClick();
          if (!active)
            close();
          break;
        }
    }
    if (!enabled)
      return;
    if (typing && e.type == SDL_EVENT_TEXT_INPUT) {
      string input = e.text.text;
      if (message.size() + input.size() > 160)
        throw std::runtime_error("Description limit is 160 bytes.");
      if (std::none_of(input.begin(), input.end(),
                       [](unsigned char c) { return c < 32 || c == 127; }))
        message += input;
    }
    if (e.type == SDL_EVENT_KEY_DOWN) {
      auto key = e.key.key;
      if (typing) {
        if (key == SDLK_BACKSPACE && !message.empty()) {
          auto i = message.size() - 1;
          while (i && (message[i] & 192) == 128)
            --i;
          message.resize(i);
        }
        if ((key == SDLK_RETURN || key == SDLK_KP_ENTER) && !e.key.repeat)
          save();
      } else if (!rows.empty()) {
        if (key == SDLK_UP)
          select(std::max(selected - 1, 0));
        if (key == SDLK_DOWN)
          select(std::min(selected + 1, int(rows.size()) - 1));
      }
    }
  } catch (const std::exception &e) {
    status = e.what();
  }
}
