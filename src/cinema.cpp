#include "cinema.hpp"
#include "atomic.hpp"
#include "icons.hpp"
#include "interface.hpp"
#ifdef OPENBHD_ENGINE
#include "cinematics.hpp"
#endif
#include <charconv>
#include <iomanip>
#include <set>
#include <sstream>
namespace {
constexpr double rad = .017453292519943295;
void check(bool ok, const char *message = "Invalid cinematic sequence") {
  if (!ok)
    throw std::runtime_error(message);
}
string read(const fs::path &file, size_t max) {
  check(fs::is_regular_file(fs::symlink_status(file)) &&
            fs::is_directory(
                fs::symlink_status(fs::absolute(file).parent_path())),
        "Missing cinematic file or linked asset");
  auto n = fs::file_size(file);
  check(n && n <= max, "Cinematic file is too large or empty");
  string bytes(n, '\0');
  std::ifstream input(file, std::ios::binary);
  check(bool(input.read(bytes.data(), n)), "Cannot read cinematic file");
  return bytes;
}
bool voiceName(string name) {
  if (name.empty())
    return true;
  if (name.size() < 5 || name.size() > 52 ||
      name.substr(name.size() - 4) != ".wav")
    return false;
  name.resize(name.size() - 4);
  for (char &c : name)
    if (c >= 'a' && c <= 'z')
      c -= 32;
  return name.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-") ==
             string::npos &&
         name != "CON" && name != "PRN" && name != "NUL" && name != "AUX" &&
         !(name.size() == 4 &&
           (name.substr(0, 3) == "COM" || name.substr(0, 3) == "LPT") &&
           name.back() >= '0' && name.back() <= '9');
}
string format(double value) {
  char buf[64];
  auto result = std::to_chars(buf, buf + sizeof buf, value);
  check(result.ec == std::errc{});
  return {buf, result.ptr};
}
double value(const string &text, double low, double high) {
  double n = 0;
  auto end = text.data() + text.size();
  auto result = std::from_chars(text.data(), end, n);
  if (result.ec != std::errc{} || result.ptr != end || !(n >= low && n <= high))
    throw std::runtime_error("Enter a value between " + format(low) + " and " +
                             format(high));
  return n;
}
enum Field {
  East,
  North,
  Height,
  Yaw,
  Pitch,
  Duration,
  Delay,
  Event,
  Voice,
  Subtitle
};
void set(Cinema::Shot &s, int field, const string &text, int events) {
  switch (field) {
  case East:
    s.x = value(text, -32768, 32768);
    break;
  case North:
    s.y = value(text, -32768, 32768);
    break;
  case Height:
    s.z = value(text, -32768, 32768);
    break;
  case Yaw:
    s.yaw = value(text, -360, 360);
    break;
  case Pitch:
    s.pitch = value(text, -89, 89);
    break;
  case Duration:
    s.duration = value(text, .25, 120);
    break;
  case Delay:
    s.delay = value(text, 0, 3600);
    break;
  case Event: {
    auto event = value(text, -1, events - 1);
    check(event == std::floor(event), "Choose an event number");
    s.event = int(event);
    break;
  }
  case Voice:
    check(voiceName(text), "Use a WAV filename from the voices folder");
    s.voice = text;
    break;
  case Subtitle:
    check(text.size() <= 240 &&
              std::none_of(text.begin(), text.end(),
                           [](unsigned char c) { return c < 32 || c == 127; }),
          "Use one line of up to 240 bytes");
    s.subtitle = text;
    break;
  }
}
string get(const Cinema::Shot &s, int field) {
  switch (field) {
  case Voice:
    return s.voice;
  case Subtitle:
    return s.subtitle;
  case Event:
    return to_string(s.event);
  default:
    return format(std::array<double, 7>{s.x, s.y, s.z, s.yaw, s.pitch,
                                        s.duration, s.delay}
                      .at(field));
  }
}
void validateVoices(const Cinema::Tracks &tracks, const fs::path &root) {
  std::set<string> seen;
  size_t remaining = 64u << 20;
  for (auto &track : tracks)
    for (auto &s : track)
      if (!s.voice.empty() && seen.insert(s.voice).second) {
        auto data = read(root / "voices" / s.voice,
                         std::min<size_t>(remaining, 8u << 20));
        remaining -= data.size();
#ifdef OPENBHD_ENGINE
        bhd::cine::decode({data.begin(), data.end()});
#else
        SDL_AudioSpec spec{};
        Uint8 *raw = nullptr;
        Uint32 size = 0;
        check(SDL_LoadWAV_IO(SDL_IOFromConstMem(data.data(), data.size()), true,
                             &spec, &raw, &size),
              "Invalid WAV audio");
        SDL_free(raw);
        check(size && spec.format == SDL_AUDIO_S16LE && spec.freq >= 8000 &&
                  spec.freq <= 48000 &&
                  (spec.channels == 1 || spec.channels == 2),
              "Expected a 16-bit PCM voice");
#endif
      }
}
} // namespace
Cinema::Tracks Cinema::decode(const string &text, int events) {
  check(text.size() <= 256 * 1024 && text.compare(0, 9, "BHDCINE1\n") == 0);
  Tracks result;
  for (size_t pos = 9; pos < text.size();) {
    auto end = std::min(text.size(), text.find('\n', pos));
    check(end - pos <= 1024);
    std::vector<string> row;
    while (pos <= end) {
      auto sep = std::min(end, text.find('\t', pos));
      row.push_back(text.substr(pos, sep - pos));
      pos = sep + 1;
    }
    int page = row[0] == "intro"   ? 0
               : row[0] == "outro" ? 1
               : row[0] == "cue"   ? 2
                                   : -1;
    check(page >= 0 && row.size() == (page == 2 ? 6 : 10) &&
          result[page].size() < (page == 2 ? 128 : 64));
    auto &s = result[page].emplace_back();
    if (page == 2) {
      set(s, Delay, row[1], events);
      set(s, Event, row[2], events);
      set(s, Duration, row[3], events);
    } else {
      for (int i = East; i <= Duration; ++i)
        set(s, i, row[i + 1], events);
      s.motion = row[7];
      check(s.motion == "linear" || s.motion == "smooth" || s.motion == "hold");
    }
    set(s, Voice, row[row.size() - 2], events);
    set(s, Subtitle, row.back(), events);
  }
  return result;
}
string Cinema::encode(const Tracks &film, int events) {
  string text = "BHDCINE1\n";
  for (int i = 0; i < 3; ++i) {
    check(film[i].size() <= size_t(i == 2 ? 128 : 64));
    for (auto &row : film[i]) {
      Shot checkText;
      set(checkText, Voice, row.voice, events);
      set(checkText, Subtitle, row.subtitle, events);
      if (i == 2)
        text += "cue\t" + format(row.delay) + "\t" + to_string(row.event) +
                "\t" + format(row.duration);
      else {
        text += i ? "outro" : "intro";
        for (int k = East; k <= Duration; ++k)
          text += "\t" + get(row, k);
        check(row.motion == "linear" || row.motion == "smooth" ||
              row.motion == "hold");
        text += "\t" + row.motion;
      }
      text += "\t" + row.voice + "\t" + row.subtitle + "\n";
    }
  }
  decode(text, events);
  return text;
}
void Cinema::load(const fs::path &mission, int count) {
  auto file = fs::path(mission).replace_extension(".cine");
  Cinema next;
  if (fs::exists(fs::symlink_status(file))) {
    next.film = decode(read(file, 256 * 1024), count);
    next.source = file;
  }
  next.project = mission;
  next.events = count;
  *this = std::move(next);
}
void Cinema::save(const fs::path &mission, int count, SaveBatch *batch) {
  finish();
  check(!mission.empty(), "Save the mission first");
  auto file = fs::path(mission).replace_extension(".cine");
  if (source == file && !modified)
    return;
  check(source == file || !fs::exists(fs::symlink_status(file)),
        "Choose another filename for the cinematic");
  if (!source.empty() || modified) {
    auto data = encode(film, count);
    validateVoices(film, file.parent_path());
    writeAtomic(file, data, batch);
  } else
    file.clear();
  onSaved(batch, [this, file, target = mission]() mutable {
    source.swap(file);
    project.swap(target);
    modified = false;
  });
}
Cinema::Shot Cinema::capture(const View &view) {
  Shot s;
  s.yaw = view.top ? 0 : std::remainder(view.yaw, 360.);
  s.pitch = view.top ? -89. : std::clamp(-view.pitch, -89., 89.);
  double d = view.distance * std::cos(s.pitch * rad);
  s.x = view.x - d * std::sin(s.yaw * rad);
  s.y = view.y - d * std::cos(s.yaw * rad);
  s.z = view.z - view.distance * std::sin(s.pitch * rad);
  return s;
}
Cinema::Shot Cinema::blend(const Shot &a, const Shot &b, double f) {
  f = std::clamp(f, 0., 1.);
  if (a.motion == "smooth")
    f = f * f * (3 - 2 * f);
  if (a.motion == "hold")
    f = 0;
  Shot s = a;
  s.x += (b.x - a.x) * f;
  s.y += (b.y - a.y) * f;
  s.z += (b.z - a.z) * f;
  s.yaw += std::remainder(b.yaw - a.yaw, 360.) * f;
  s.pitch += (b.pitch - a.pitch) * f;
  return s;
}

namespace {
enum Action {
  Intro = 10,
  Outro,
  Cues,
  Add,
  Update,
  Earlier,
  Later,
  Remove,
  Play,
  First,
  Listen,
  Close,
  Motion,
  Restore,
  Row = 100,
  Seek = 300
};
}
void Cinema::open(View &v, int count, const fs::path &path) {
  camera = std::make_unique<View>(v);
  camera->markers = camera->wire = camera->grid = camera->top = camera->split =
      camera->minimap = false;
  camera->distance = 12;
  eye = capture(v);
  events = count;
  project = path;
  field = -1;
  running = looking = false;
  hits.clear();
  status.clear();
  select(index);
}
double Cinema::total() const {
  double result = 0;
  for (auto &s : film[page])
    result += s.duration;
  return result;
}
void Cinema::select(int row) {
  running = false;
  audio.reset();
  index = std::clamp(row, 0, std::max(0, int(rows().size()) - 1));
  scroll = std::clamp(scroll, std::max(0, index - 6), index);
  cursor = 0;
  for (int i = 0; i < index; ++i)
    cursor += rows()[i].duration;
  if (page != 2 && !rows().empty())
    eye = rows()[index];
}
void Cinema::seek(double t) {
  if (rows().empty() || page == 2)
    return;
  cursor = std::clamp(t, 0., total());
  double local = cursor;
  index = 0;
  while (size_t(index + 1) < rows().size() && local >= rows()[index].duration) {
    local -= rows()[index].duration;
    ++index;
  }
  scroll = std::clamp(scroll, std::max(0, index - 6), index);
  auto &s = rows()[index];
  eye = blend(s, rows()[std::min(size_t(index + 1), rows().size() - 1)],
              local / s.duration);
  if (cursor >= total())
    running = false;
}
void Cinema::finish() {
  if (field < 0)
    return;
  auto &s = rows().at(index);
  if (entry != get(s, field)) {
    set(s, field, entry, events);
    modified = true;
    select(index);
  }
  field = -1;
}
void Cinema::listen() {
  auto &shot = rows().at(index);
  check(!project.empty() && !shot.voice.empty(),
        "Choose a voice from the mission folder");
  auto data = read(project.parent_path() / "voices" / shot.voice, 8u << 20);
  SDL_AudioSpec spec{};
  Uint8 *raw = nullptr;
  Uint32 size = 0;
  check(SDL_LoadWAV_IO(SDL_IOFromConstMem(data.data(), data.size()), true,
                       &spec, &raw, &size),
        "Cannot decode voice");
  std::unique_ptr<Uint8, decltype(&SDL_free)> samples(raw, SDL_free);
  check(size && spec.format == SDL_AUDIO_S16LE && spec.freq >= 8000 &&
            spec.freq <= 48000 && (spec.channels == 1 || spec.channels == 2),
        "Expected 16-bit PCM voice");
  if (!SDL_WasInit(SDL_INIT_AUDIO))
    check(SDL_InitSubSystem(SDL_INIT_AUDIO), "Cannot start audio");
  auto stream = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK,
                                          &spec, nullptr, nullptr);
  check(stream, "No audio output device");
  audio = {stream, [](SDL_AudioStream *s) {
             if (SDL_WasInit(SDL_INIT_AUDIO))
               SDL_DestroyAudioStream(s);
           }};
  check(SDL_PutAudioStreamData(stream, raw, int(size)) &&
            SDL_FlushAudioStream(stream) && SDL_ResumeAudioStreamDevice(stream),
        "Cannot play voice");
}
void Cinema::action(int cmd) {
  finish();
  status.clear();
  audio.reset();
  if (cmd == Play) {
    running = !running && !rows().empty() && page != 2;
    if (running) {
      if (cursor >= total())
        cursor = 0;
      started = SDL_GetTicks() - uint64_t(cursor * 1000);
    }
    return;
  }
  running = false;
  if (cmd == Close) {
    camera.reset();
    return;
  }
  if (cmd >= Intro && cmd <= Cues) {
    page = cmd - Intro;
    select(0);
    return;
  }
  if (cmd == Add) {
    check(rows().size() < (page == 2 ? 128 : 64), "Sequence is full");
    Shot next;
    if (page != 2) {
      next.x = eye.x;
      next.y = eye.y;
      next.z = eye.z;
      next.yaw = std::remainder(eye.yaw, 360.);
      next.pitch = eye.pitch;
    }
    rows().push_back(next);
    modified = true;
    select(int(rows().size()) - 1);
    return;
  }
  if (rows().empty())
    return;
  if (cmd >= Row) {
    select(cmd - Row);
    return;
  }
  auto &s = rows().at(index);
  if (cmd < Intro) {
    field = cmd;
    entry = get(s, field);
    replacing = true;
    return;
  }
  if (cmd == First) {
    select(0);
    return;
  }
  if (cmd == Listen) {
    listen();
    return;
  }
  if (cmd == Update) {
    s.x = eye.x;
    s.y = eye.y;
    s.z = eye.z;
    s.yaw = std::remainder(eye.yaw, 360.);
    s.pitch = eye.pitch;
  }
  if (cmd == Earlier && index > 0) {
    std::swap(s, rows()[index - 1]);
    --index;
  }
  if (cmd == Later && size_t(index + 1) < rows().size()) {
    std::swap(s, rows()[index + 1]);
    ++index;
  }
  if (cmd == Motion)
    s.motion = s.motion == "smooth"   ? "linear"
               : s.motion == "linear" ? "hold"
                                      : "smooth";
  if (cmd == Remove)
    rows().erase(rows().begin() + index);
  modified = true;
  select(index);
}
void Cinema::event(const SDL_Event &e, View &original) {
  try {
    if (e.type == SDL_EVENT_TEXT_INPUT && field >= 0) {
      string next = e.text.text;
      if (next.empty())
        return;
      if (replacing)
        entry.clear();
      replacing = false;
      if (entry.size() + next.size() <= size_t(field == Subtitle ? 240
                                               : field == Voice  ? 52
                                                                 : 24))
        entry += next;
      return;
    }
    if (e.type == SDL_EVENT_MOUSE_BUTTON_UP ||
        e.type == SDL_EVENT_WINDOW_FOCUS_LOST)
      looking = false;
    if (e.type == SDL_EVENT_MOUSE_MOTION && looking) {
      eye.yaw = std::remainder(eye.yaw + e.motion.xrel * .25, 360.);
      eye.pitch = std::clamp(eye.pitch - e.motion.yrel * .25, -89., 89.);
    }
    if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN) {
      SDL_Point pt{int(e.button.x), int(e.button.y)};
      if (e.button.button == SDL_BUTTON_RIGHT && pt.x > viewLeft &&
          pt.y < viewBottom) {
        finish();
        running = false;
        looking = true;
        return;
      }
      if (e.button.button != SDL_BUTTON_LEFT)
        return;
      for (auto hit : hits)
        if (SDL_PointInRect(&pt, &hit.rect)) {
          if (hit.id == Seek) {
            finish();
            running = false;
            seek(total() * (pt.x - hit.rect.x) / hit.rect.w);
          } else if (hit.id == Restore) {
            finish();
            running = false;
            eye = capture(original);
          } else
            action(hit.id);
          return;
        }
      finish();
    }
    if (e.type == SDL_EVENT_MOUSE_WHEEL && e.wheel.mouse_x < viewLeft) {
      scroll = std::clamp(scroll - int(e.wheel.y), 0,
                          std::max(0, int(rows().size()) - 7));
    }
    if (e.type != SDL_EVENT_KEY_DOWN)
      return;
    auto key = e.key.key;
    if (field >= 0) {
      if (key == SDLK_ESCAPE) {
        field = -1;
        status.clear();
        return;
      }
      if (key == SDLK_RETURN || key == SDLK_KP_ENTER) {
        finish();
        status.clear();
        return;
      }
      if (key == SDLK_BACKSPACE) {
        if (replacing)
          entry.clear();
        else if (!entry.empty()) {
          auto n = entry.size() - 1;
          while (n && (entry[n] & 0xc0) == 0x80)
            --n;
          entry.resize(n);
        }
        replacing = false;
      }
      if ((e.key.mod & SDL_KMOD_CTRL) && key == SDLK_V) {
        char *s = SDL_GetClipboardText();
        if (s) {
          std::unique_ptr<char, decltype(&SDL_free)> text(s, SDL_free);
          string next = s;
          if ((replacing ? 0 : entry.size()) + next.size() <=
              size_t(field == Subtitle ? 240
                     : field == Voice  ? 52
                                       : 24)) {
            entry = (replacing ? "" : entry) + next;
            replacing = false;
          }
        }
      }
      return;
    }
    if (key == SDLK_ESCAPE) {
      action(Close);
      return;
    }
    if (key == SDLK_SPACE && !e.key.repeat) {
      action(Play);
      return;
    }
    if (key == SDLK_UP || key == SDLK_DOWN) {
      select(index + (key == SDLK_UP ? -1 : 1));
      return;
    }
    if (e.key.mod & (SDL_KMOD_CTRL | SDL_KMOD_ALT | SDL_KMOD_GUI))
      return;
    double speed = e.key.mod & SDL_KMOD_SHIFT ? 4. : .5;
    int forward = (key == SDLK_W) - (key == SDLK_S),
        side = (key == SDLK_D) - (key == SDLK_A),
        up = (key == SDLK_E) - (key == SDLK_Q);
    if (forward || side || up) {
      running = false;
      double a = eye.yaw * rad;
      eye.x += speed * (forward * std::sin(a) + side * std::cos(a));
      eye.y += speed * (forward * std::cos(a) - side * std::sin(a));
      eye.z += speed * up;
    }
  } catch (const std::exception &error) {
    status = error.what();
  }
}
void Cinema::draw(Canvas &c, const Palette &p, View &,
                  const editor::Document &doc) {
  hits.clear();
  if (running)
    seek((SDL_GetTicks() - started) / 1000.);
  viewLeft = 334;
  viewBottom = c.h - 172;
  int x = viewLeft + 12, w = c.w - x - 12;
  auto box = [&](int x, int y, int w, int h, uint32_t color) {
    for (int j = std::max(0, y); j < std::min(c.h, y + h); ++j)
      std::fill(c.pixels.begin() + size_t(j) * c.w + std::clamp(x, 0, c.w),
                c.pixels.begin() + size_t(j) * c.w + std::clamp(x + w, 0, c.w), color);
  };
  auto label = [&](int x, int y, int width, string value, uint32_t color) {
    while (!value.empty() && c.width(value) > width) {
      auto n = value.size() - 1;
      while (n && (value[n] & 0xc0) == 0x80)
        --n;
      value.resize(n);
    }
    c.text(x, y, value, color);
  };
  auto button = [&](int x, int y, int w, string name, int id,
                    bool enabled = true, bool active = false) {
    box(x, y, w, 25, active ? p.accent : p.line);
    box(x + 1, y + 1, w - 2, 23, active ? p.active : p.panel);
    auto color = !enabled ? p.muted : active ? p.accent : p.text;
    if (id == Close)
      drawIcon(c, "Close", x + 6, y + 4, color);
    else
      c.text(x + (w - c.width(name)) / 2, y + 4, name, color);
    if (enabled)
      hits.push_back({{x, y, w, 25}, id});
  };
  auto input = [&](int x, int y, int w, int id) {
    box(x, y, w, 25, id == field ? p.active : p.field);
    string s = id == field ? entry + "_" : get(rows()[index], id);
    if (id == field)
      while (!s.empty() && c.width(s) > w - 12) {
        size_t n = 1;
        while (n < s.size() && (s[n] & 0xc0) == 0x80)
          ++n;
        s.erase(0, n);
      }
    label(x + 6, y + 4, w - 12, s, id == field ? p.accent : p.text);
    hits.push_back({{x, y, w, 25}, id});
  };
  box(0, 0, c.w, c.h, p.panel);
  box(0, 0, c.w, 34, p.active);
  c.text(12, 9, modified ? "Cinematics *" : "Cinematics", p.accent, true);
  button(c.w - 33, 4, 28, "", Close);
  button(11, 44, 114, "Introduction", Intro, true, page == 0);
  button(128, 44, 73, "Victory", Outro, true, page == 1);
  button(204, 44, 117, "Mission cues", Cues, true, page == 2);
  box(11, 79, 310, 174, p.field);
  bool valid = !rows().empty();
  for (int i = scroll; i < std::min(scroll + 7, int(rows().size())); ++i) {
    auto &s = rows()[i];
    int y = 82 + (i - scroll) * 24;
    if (i == index)
      box(14, y, 304, 23, p.active);
    string when =
        page == 2
            ? (s.event < 0 ? "Time " : "Event " + to_string(s.event) + " + ") +
                  format(s.delay)
            : format(s.duration);
    label(20, y + 3, 292,
          to_string(i + 1) + ".   " + when + " s    " +
              (!s.subtitle.empty() ? s.subtitle
               : !s.voice.empty()  ? s.voice
                                   : s.motion),
          i == index ? p.accent : p.text);
    hits.push_back({{14, y, 304, 23}, Row + i});
  }
  if (!valid)
    c.text(24, 95,
           page == 2 ? "Add a timed cue to begin."
                     : "Frame the view and add a camera.",
           p.muted);
  button(11, 261, 110, page == 2 ? "Add cue" : "Add camera", Add);
  button(125, 261, 58, "Up", Earlier, index > 0);
  button(187, 261, 58, "Down", Later, size_t(index + 1) < rows().size());
  button(249, 261, 72, "Remove", Remove, valid);
  if (valid) {
    auto &s = rows()[index];
    auto fieldRow = [&](int row, string name, int id) {
      int y = 299 + row * 30;
      c.text(13, y + 4, name, p.text);
      input(119, y, 202, id);
    };
    if (page == 2) {
      fieldRow(0, "Event", Event);
      fieldRow(1, "Delay (s)", Delay);
      c.text(13, 376, "Use -1 for mission time.", p.muted);
    } else {
      fieldRow(0, "East", East);
      fieldRow(1, "North", North);
      fieldRow(2, "Height", Height);
      fieldRow(3, "Yaw", Yaw);
      fieldRow(4, "Pitch", Pitch);
      c.text(13, 483, "Motion", p.text);
      button(119, 479, 202,
             s.motion == "linear" ? "Linear"
             : s.motion == "hold" ? "Hold then cut"
                                  : "Ease in and out",
             Motion);
    }
    fieldRow(5, "Duration (s)", Duration);
    c.text(13, 517, "Voice", p.text);
    input(75, 513, 167, Voice);
    button(246, 513, 75, "Listen", Listen, !s.voice.empty());
    c.text(13, 548, "Use a WAV filename from voices.", p.muted);
  }
  if (page != 2) {
    button(11, 575, 153, "Update camera", Update, valid);
    button(168, 575, 153, "Use editor view", Restore);
  }
  double d = camera->distance * std::cos(eye.pitch * rad);
  camera->focus(eye.x + d * std::sin(eye.yaw * rad),
                eye.y + d * std::cos(eye.yaw * rad),
                eye.z + camera->distance * std::sin(eye.pitch * rad));
  camera->yaw = eye.yaw;
  camera->pitch = -eye.pitch;
  camera->draw(c, x, 46, w, viewBottom - 46, doc, -1);
  box(x, viewBottom - 33, w, 33, 0x151515);
  if (valid)
    label(x + 12, viewBottom - 25, w - 24,
          field == Subtitle ? entry : rows()[index].subtitle, 0xffffff);
  int y = viewBottom + 10;
  if (page != 2 && valid) {
    double duration = total(), elapsed = 0;
    for (int i = 0; i < int(rows().size()); ++i) {
      int left = x + int(w * elapsed / duration);
      elapsed += rows()[i].duration;
      int width = x + int(w * elapsed / duration) - left;
      if (width > 1)
        box(left, y, width - 1, 25, i == index ? p.active : p.field);
      if (width > 28)
        c.text(left + 5, y + 4, to_string(i + 1), p.text);
    }
    box(x + std::min(w - 2, int(w * cursor / duration)), y, 2, 25, p.accent);
    hits.push_back({{x, y, w, 25}, Seek});
    button(x, y + 32, 85, running ? "Pause" : "Play", Play);
    button(x + 89, y + 32, 83, "Rewind", First);
    label(x + 182, y + 36, w - 185,
          format(std::round(cursor * 100) / 100) + " s of " + format(duration) +
              " s",
          p.text);
  }
  if (valid) {
    c.text(x, y + 72, "Subtitle", p.text);
    input(x + 76, y + 68, w - 76, Subtitle);
  }
  label(x, y + 109, w,
        "WASD moves the camera. Q and E adjust height. Right drag to look.",
        p.muted);
  label(12, c.h - 26, c.w - 24,
        status.empty() ? "Space plays the preview. Esc returns to the mission. "
                         "Save the mission to keep edits."
                       : status,
        status.empty() ? p.text : p.accent);
}
