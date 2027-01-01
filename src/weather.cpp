#include "weather.hpp"
#include "icons.hpp"
#include "interface.hpp"
#ifdef OPENBHD_ENGINE
#include "environment.hpp"
#include "sky.hpp"
#endif

namespace {
constexpr int width = 336, height = 388;
const auto &names() { return editor::Document::environments(); }
bool stock(const string &preset) {
  return std::find(names().begin(), names().end(), preset) != names().end();
}
} // namespace

struct WeatherPanel::Scene {
  std::vector<uint32_t> sample;
#ifdef OPENBHD_ENGINE
  bhd::WacRuntime::Weather base;
  bhd::Sky sky;
  std::vector<uint32_t> rows, clouds;
  bhd::WacRuntime::Weather current(int fog) const {
    auto conditions = base;
    if (fog)
      conditions.fogDistance = fog;
    return conditions;
  }
  void prepare(int w, int h, double horizon, double focal, double yaw, double eye,
               const bhd::WacRuntime::Weather &conditions) {
    bhd::Player camera(bhd::Object{});
    camera.heading = yaw;
    camera.z = eye - camera.eyeHeight();
    bhd::sky::prepare(rows, nullptr, w, h, camera, horizon, focal, conditions, 0);
    // Only the portion above the horizon needs a cloud texture.
    int count = int(std::ceil(std::clamp(horizon, 0., double(h))));
    clouds.resize(size_t(count) * w);
    for (int j = 0; j < count; ++j)
      std::fill_n(clouds.data() + size_t(j) * w, w, rows[16 * j]);
    sky.draw(clouds.data(), w, count, camera, horizon, focal, conditions, 0);
  }
#endif
};

std::shared_ptr<WeatherPanel::Scene> WeatherPanel::read(const fs::path &game,
                                                        const string &preset) {
#ifdef OPENBHD_ENGINE
  if (game.empty() || !stock(preset))
    return {};
  try {
    auto data = std::make_shared<Scene>();
    bhd::Mission mission{};
    mission.environment = preset;
    mission.fogDistance = 0;
    bhd::Environment env;
    env.load(game, mission, data->base);
    if (data->base.skyHeight > 100000 || !std::isfinite(data->base.skySpeed) ||
        !std::isfinite(data->base.fogDistance))
      return {};
    data->sky.load(game, env.first, env.second);
    return data;
  } catch (const std::runtime_error &) {
    // Allow offline mission editing without the archive.
    return {};
  }
#else
  (void)game;
  (void)preset;
  return {};
#endif
}

void WeatherPanel::install(View &view, const std::shared_ptr<Scene> &data, int fog) {
#ifdef OPENBHD_ENGINE
  if (data) {
    auto weather = data->current(fog);
    view.setAtmosphere(std::make_shared<View::Atmosphere>(
        [data, weather](Canvas &c, const View &v, double horizon, double focal) {
          if (v.w > 16384 || v.h > 16384)
            return;
          double eye = v.z + v.distance * std::sin(v.pitch * .017453292519943295);
          data->prepare(v.w, v.h, horizon, focal, v.yaw, eye, weather);
          bhd::Lighting object(weather), ground(weather, true);
          for (int j = 0; j < v.h; ++j) {
            auto *dst = c.pixels.data() + size_t(j + v.upper) * c.w + v.left;
            for (int i = 0; i < v.w; ++i) {
              auto k = size_t(j) * v.w + i;
              if (v.depth[k] >= 1e9f)
                dst[i] = k < data->clouds.size() ? data->clouds[k] : data->rows[16 * j];
              else
                dst[i] = (v.ids[k] < 0 ? ground : object).shade(dst[i], v.depth[k]);
            }
          }
        }));
    return;
  }
#else
  (void)data;
  (void)fog;
#endif
  view.setAtmosphere({});
}

void WeatherPanel::preview(View &v, const fs::path &game, const string &name, int fog) {
  install(v, read(game, name), fog);
}
void WeatherPanel::update(View &v) {
  if (loaded != preset || loadedFog < 0) {
    scene = read(root, preset);
    loaded = preset;
  }
  loadedFog = fog;
#ifdef OPENBHD_ENGINE
  if (active && scene) {
    scene->prepare(width - 24, 72, 72, 94, v.yaw, 2., scene->current(fog));
    scene->sample = scene->clouds;
  }
#endif
  install(v, enabled ? scene : nullptr, fog);
}

void WeatherPanel::sync(View &v, const fs::path &game, const editor::Document &doc) {
  if (active)
    return;
  auto name = doc.bytes().empty() ? string{} : doc.environment();
  int value = doc.bytes().empty() ? 0 : doc.fogDistance();
  if (root == game && name == loaded && value == loadedFog &&
      bool(v.atmosphere) == (enabled && bool(scene)))
    return;
  if (root != game)
    loadedFog = -1;
  root = game;
  preset = name;
  fog = value;
  update(v);
}
void WeatherPanel::open(View &v, const fs::path &game, const editor::Document &doc) {
  if (doc.bytes().empty())
    throw std::runtime_error("Open a mission first.");
  active = false;
  sync(v, game, doc);
  active = true;
  editing = false;
  update(v);
}

void WeatherPanel::draw(Canvas &c, const Palette &p) {
  if (!active)
    return;
  x = std::max(0, c.w - width - 14);
  y = std::max(0, std::min(88, c.h - height - 10));
  auto box = [&](int l, int t, int w, int h, uint32_t ink) {
    int n = std::min(w, c.w - x - l);
    if (n <= 0)
      return;
    for (int j = 0; j < h && y + t + j < c.h; ++j)
      std::fill_n(c.pixels.begin() + size_t(y + t + j) * c.w + x + l, n, ink);
  };
  auto button = [&](int l, int t, int w, const string &title, bool on = false) {
    box(l, t, w, 25, on ? p.accent : p.line);
    box(l + 1, t + 1, w - 2, 23, on ? p.active : p.field);
    if (title == "Close")
      drawIcon(c, title, x + l + 5, y + t + 5, p.text);
    else
      c.text(x + l + (w - c.width(title)) / 2, y + t + 5, title, p.text);
  };
  box(0, 0, width, height, p.line);
  box(1, 1, width - 2, height - 2, p.panel);
  box(1, 1, width - 2, 31, p.base);
  c.text(x + 12, y + 8, "Graphics and weather", p.text, true);
  button(width - 29, 4, 25, "Close");
  box(11, 41, width - 22, 74, p.line);
  if (scene && !scene->sample.empty() && c.w >= x + width - 12 && c.h >= y + 114) {
    for (int j = 0; j < 72; ++j)
      std::copy_n(scene->sample.data() + size_t(j) * (width - 24), width - 24,
                  c.pixels.begin() + size_t(y + 42 + j) * c.w + x + 12);
  } else
    c.text(x + 22, y + 69,
           stock(preset) ? "Game sky preview unavailable"
                         : "Choose a stock sky to preview",
           p.text);
  const char *titles[] = {"Dawn", "Day", "Dusk", "Night"};
  int n = 0;
  for (int row = 0; row < 4; ++row) {
    int t = 124 + row * 29;
    c.text(x + 12, y + t + 5, titles[row], p.text, true);
    for (int k = 0; k < (row == 1 ? 6 : row == 2 ? 4 : 5); ++k)
      button(84 + k * 41, t, 36, to_string(k + 1), names()[n++] == preset);
  }
  box(12, 245, width - 24, 1, p.line);
  c.text(x + 12, y + 261, "Fog (m)", p.text, true);
  button(84, 256, 28, "-");
  button(116, 256, 77, to_string(fog), editing);
  button(197, 256, 28, "+");
  button(230, 256, 94, "Inherit", !fog);
  string detail = "Zero uses the sky preset.";
#ifdef OPENBHD_ENGINE
  if (scene && scene->base.fogDistance > 0 && scene->base.fogDistance <= 65535)
    detail = "Preset visibility   " + to_string(int(scene->base.fogDistance)) + " m";
#endif
  c.text(x + 12, y + 289, detail, p.muted);
  c.text(x + 12, y + 312, "Scripts can change weather during play.", p.muted);
  box(12, 338, width - 24, 1, p.line);
  button(12, 350, 117, enabled ? "Preview on" : "Preview off", enabled);
  button(165, 350, 76, "Cancel");
  button(247, 350, 77, "Apply", stock(preset));
}

bool WeatherPanel::event(const SDL_Event &e, View &v, editor::Document &doc,
                         string &notice) {
  if (!active)
    return false;
  auto close = [&](bool save) {
    if (save) {
      if (!stock(preset)) {
        notice = "Choose a stock sky before applying.";
        return;
      }
      doc.setEnvironment(preset, fog);
      notice = "Mission weather updated.";
    }
    active = false;
    sync(v, root, doc);
  };
  auto set = [&](int value) {
    fog = std::clamp(value, 0, 65535);
    update(v);
  };
  if (e.type == SDL_EVENT_KEY_DOWN) {
    auto key = e.key.key;
    if (key == SDLK_ESCAPE)
      close(false);
    else if (key == SDLK_RETURN || key == SDLK_KP_ENTER)
      close(true);
    else if (editing) {
      if (key >= SDLK_0 && key <= SDLK_9)
        set((replace ? 0 : fog) * 10 + int(key - SDLK_0));
      else if (key == SDLK_UP || key == SDLK_DOWN)
        set(fog + (key == SDLK_UP ? 1 : -1));
      else if (key == SDLK_BACKSPACE)
        set(replace ? 0 : fog / 10);
      else if (key == SDLK_DELETE)
        set(0);
      else
        return true;
      replace = false;
    }
    return true;
  }
  if (e.type == SDL_EVENT_TEXT_INPUT)
    return true;
  if (e.type == SDL_EVENT_MOUSE_WHEEL) {
    float dx = e.wheel.mouse_x - x, dy = e.wheel.mouse_y - y;
    if (dx < 0 || dx >= width || dy < 0 || dy >= height)
      return false;
    if (dy >= 256 && dy < 281 && e.wheel.y != 0)
      set(fog + (e.wheel.y > 0 ? 10 : -10));
    return true;
  }
  if (e.type != SDL_EVENT_MOUSE_BUTTON_DOWN)
    return false;
  int dx = int(e.button.x) - x, dy = int(e.button.y) - y;
  if (dx < 0 || dx >= width || dy < 0 || dy >= height)
    return false;
  if (e.button.button != SDL_BUTTON_LEFT)
    return true;
  auto hit = [&](int l, int t, int w) {
    return dx >= l && dx < l + w && dy >= t && dy < t + 25;
  };
  editing = false;
  if (hit(width - 29, 4, 25) || hit(165, 350, 76))
    close(false);
  else if (hit(247, 350, 77))
    close(true);
  else if (hit(12, 350, 117)) {
    enabled = !enabled;
    update(v);
  } else if (hit(84, 256, 28))
    set(fog - 10);
  else if (hit(197, 256, 28))
    set(fog + 10);
  else if (hit(230, 256, 94))
    set(0);
  else if (hit(116, 256, 77))
    editing = replace = true;
  else {
    size_t n = 0;
    for (int row = 0; row < 4; ++row)
      for (int k = 0; k < (row == 1 ? 6 : row == 2 ? 4 : 5); ++k, ++n)
        if (hit(84 + k * 41, 124 + row * 29, 36)) {
          preset = names()[n];
          update(v);
          return true;
        }
  }
  return true;
}
