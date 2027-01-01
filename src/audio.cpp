#include "audio.hpp"
#include "atomic.hpp"
#include "interface.hpp"
#include <cstdio>
#include <cstring>
namespace {
void checkAudio(bool ok, const char *message = "Invalid WAV file") {
  if (!ok)
    throw std::runtime_error(message);
}
string seconds(size_t i, int rate) {
  char result[32];
  std::snprintf(result, sizeof result, "%.3f s", double(i) / rate);
  return result;
}
enum Action {
  Play,
  Stop,
  All,
  Undo,
  Redo,
  Save,
  Trim,
  Normalize,
  FadeIn,
  FadeOut,
  Reverse,
  Silence,
  Louder,
  Quieter
};
constexpr const char *buttons[] = {
    "Play",      "Stop",    "Select all", "Undo",    "Redo",
    "Save copy", "Trim",    "Normalize",  "Fade in", "Fade out",
    "Reverse",   "Silence", "+3 dB",      "-3 dB"};
constexpr int step = 106, margin = 16;
} // namespace

void AudioPanel::open(fs::path file) {
  checkAudio(fs::is_regular_file(fs::symlink_status(file)),
             "Select a WAV file");
  auto bytes = fs::file_size(file);
  checkAudio(bytes >= 44 && bytes <= 8 * 1024 * 1024,
             "Choose a WAV up to 8 MiB");
  string raw(size_t(bytes), 0);
  std::ifstream input(file, std::ios::binary);
  checkAudio(bool(input.read(raw.data(), raw.size())));
  auto get = [&](size_t pos, unsigned n = 4) {
    uint32_t result = 0;
    for (unsigned i = 0; i < n; ++i)
      result |= uint32_t(uint8_t(raw[pos + i])) << (8 * i);
    return result;
  };
  checkAudio(raw.compare(0, 4, "RIFF") == 0 && raw.compare(8, 4, "WAVE") == 0 &&
             get(4) == bytes - 8);
  int count = 0, hz = 0;
  auto data = std::make_shared<Samples>();
  for (size_t at = 12; at < bytes;) {
    checkAudio(bytes - at >= 8);
    auto tag = raw.substr(at, 4);
    size_t n = get(at + 4);
    at += 8;
    checkAudio(n + (n % 2) <= bytes - at);
    if (tag == "fmt ") {
      checkAudio(n >= 16 && !count && get(at, 2) == 1 && get(at + 14, 2) == 16,
                 "Use 16-bit PCM WAV");
      count = get(at + 2, 2);
      hz = int(get(at + 4));
      checkAudio((count == 1 || count == 2) && hz >= 8000 && hz <= 48000 &&
                     get(at + 12, 2) == unsigned(count * 2) &&
                     get(at + 8) == unsigned(count * 2 * hz),
                 "Use mono or stereo PCM between 8 and 48 kHz");
    } else if (tag == "data") {
      checkAudio(count && n && n % (count * 2) == 0 && data->empty());
      data->resize(n / 2);
      for (size_t i = 0; i < data->size(); ++i)
        (*data)[i] = int16_t(get(at + i * 2, 2));
    }
    at += n + n % 2;
  }
  checkAudio(!data->empty(), "No samples in WAV");
  stop();
  path = std::move(file);
  channels = count;
  rate = hz;
  saved = data;
  clip = {data, 0, data->size() / count};
  past.clear();
  future.clear();
  status = "Drag across the waveform to select a range. Space plays or stops "
           "the selection.";
}
void AudioPanel::save() {
  checkAudio(bool(clip.data), "Open a WAV first");
  string out = "RIFF";
  auto put = [&](unsigned v, int size = 4) {
    while (size--) {
      out += char(v & 255);
      v >>= 8;
    }
  };
  unsigned size = unsigned(clip.data->size() * 2);
  out.reserve(44 + size);
  put(size + 36);
  out += "WAVEfmt ";
  put(16);
  put(1, 2);
  put(channels, 2);
  put(rate);
  put(rate * channels * 2);
  put(channels * 2, 2);
  put(16, 2);
  out += "data";
  put(size);
  for (auto v : *clip.data)
    put(uint16_t(v), 2);
  auto stem = path.parent_path() / path.stem();
  for (int i = 1; i <= 999; ++i) {
    auto target = stem;
    target += i == 1 ? "-edit.wav" : "-edit-" + to_string(i) + ".wav";
    if (fs::exists(fs::symlink_status(target)))
      continue;
    writeAtomic(target, out);
    saved = clip.data;
    status = "Saved " + target.filename().u8string();
    return;
  }
  throw std::runtime_error("Choose a different source filename");
}
void AudioPanel::stop() {
  stream.reset();
  selecting = false;
}
void AudioPanel::play() {
  stop();
  if (!SDL_WasInit(SDL_INIT_AUDIO) && !SDL_InitSubSystem(SDL_INIT_AUDIO))
    throw std::runtime_error(SDL_GetError());
  SDL_AudioSpec spec{SDL_AUDIO_S16, channels, rate};
  auto *device = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK,
                                           &spec, nullptr, nullptr);
  if (!device)
    throw std::runtime_error(SDL_GetError());
  stream = {device, [](auto *s) {
              if (SDL_WasInit(SDL_INIT_AUDIO))
                SDL_DestroyAudioStream(s);
            }};
  auto samples = clip.data->data() + clip.begin * channels;
  int bytes = int((clip.end - clip.begin) * channels * 2);
  if (!SDL_PutAudioStreamData(device, samples, bytes) ||
      !SDL_FlushAudioStream(device) || !SDL_ResumeAudioStreamDevice(device)) {
    string error = SDL_GetError();
    stop();
    throw std::runtime_error(error);
  }
}
void AudioPanel::action(int command) {
  if (command == Play)
    return play();
  stop();
  if (command == Stop)
    return;
  if (command == Save)
    return save();
  if (command == All) {
    clip.begin = 0;
    clip.end = frames();
    return;
  }
  if (command == Undo || command == Redo) {
    auto &from = command == Undo ? past : future;
    auto &to = command == Undo ? future : past;
    if (!from.empty()) {
      to.push_back(clip);
      clip = from.back();
      from.pop_back();
    }
    return;
  }
  const auto &src = *clip.data;
  size_t n = clip.end - clip.begin;
  auto a = clip.begin * channels, b = clip.end * channels;
  auto dst = std::make_shared<Samples>();
  if (command == Trim)
    dst->assign(src.begin() + a, src.begin() + b);
  else {
    *dst = src;
    int peak = 0;
    if (command == Normalize)
      for (size_t i = a; i < b; ++i)
        peak = std::max(peak, std::abs(int(src[i])));
    for (size_t i = 0; i < n; ++i) {
      double t = double(i) / std::max<size_t>(1, n - 1);
      double gain = 1;
      switch (command) {
      case Normalize:
        gain = 29204. / std::max(1, peak);
        break;
      case Louder:
        gain = 1.41253754;
        break;
      case Quieter:
        gain = .70794578;
        break;
      case FadeIn:
        gain = t;
        break;
      case FadeOut:
        gain = 1 - t;
        break;
      case Silence:
        gain = 0;
        break;
      }
      for (int ch = 0; ch < channels; ++ch) {
        auto value =
            src[a + (command == Reverse ? n - i - 1 : i) * channels + ch];
        (*dst)[a + i * channels + ch] =
            int16_t(std::clamp(std::round(value * gain), -32768., 32767.));
      }
    }
  }
  if (*dst == src)
    return;
  past.push_back(clip);
  future.clear();
  size_t used = 0;
  for (auto &entry : past)
    used += entry.data->size() * 2;
  while (used > 48 * 1024 * 1024 || past.size() > 48) {
    used -= past.front().data->size() * 2;
    past.erase(past.begin());
  }
  clip.data = dst;
  if (command == Trim) {
    clip.begin = 0;
    clip.end = n;
  }
  status = "Save copy writes a new WAV beside the original.";
}
void AudioPanel::event(const SDL_Event &e) {
  if (!clip.data)
    return;
  if (e.type == SDL_EVENT_KEY_DOWN && !e.key.repeat) {
    auto key = e.key.key;
    if (key == SDLK_SPACE)
      return action(
          stream && SDL_GetAudioStreamQueued(stream.get()) > 0 ? Stop : Play);
    if (e.key.mod & SDL_KMOD_CTRL) {
      if (key == SDLK_A)
        action(All);
      if (key == SDLK_S)
        action(Save);
      if (key == SDLK_Z)
        action(Undo);
      if (key == SDLK_Y)
        action(Redo);
    }
  }
  if (width <= 2 * margin)
    return;
  auto frame = [&](float x) {
    return size_t(
        std::clamp((double(x) - margin) / (width - 2 * margin), 0., 1.) *
        frames());
  };
  if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN &&
      e.button.button == SDL_BUTTON_LEFT) {
    int x = int(e.button.x) - margin, y = int(e.button.y);
    if (x >= 0 && x % step < 100) {
      if (y >= 46 && y < 76 && x < step * 6)
        return action(x / step);
      if (y >= height - 90 && y < height - 60 && x < step * 8)
        return action(Trim + x / step);
    }
    if (y >= 118 && y < height - 138) {
      stop();
      anchor = std::min(frame(e.button.x), frames() - 1);
      selecting = true;
      clip.begin = anchor;
      clip.end = anchor + 1;
    }
  }
  if (selecting && e.type == SDL_EVENT_MOUSE_MOTION) {
    size_t n = frame(e.motion.x);
    clip.begin = std::min(anchor, n);
    clip.end = std::max(anchor + 1, n);
  }
  if (e.type == SDL_EVENT_MOUSE_BUTTON_UP)
    selecting = false;
}
void AudioPanel::draw(Canvas &c, const Palette &p) {
  if (!clip.data || c.w < 900 || c.h < 420)
    return;
  width = c.w;
  height = c.h;
  auto rect = [&](int x, int y, int w, int h, uint32_t color) {
    for (int r = y; r < y + h; r++)
      std::fill_n(c.pixels.begin() + size_t(r) * width + x, w, color);
  };
  rect(0, 0, width, height, p.panel);
  rect(0, 0, width, 35, p.base);
  c.text(margin, 10, "Sound editor", p.text, true);
  c.text(145, 10, path.filename().u8string() + (dirty() ? " *" : ""), p.accent,
         true);
  c.text(width - 142, 10, "Esc    Back to map", p.muted);
  for (int i = 0; i <= Quieter; ++i) {
    int x = margin + step * (i < Trim ? i : i - Trim),
        y = i < Trim ? 46 : height - 90;
    bool disabled =
        (i == Undo && past.empty()) || (i == Redo && future.empty());
    rect(x, y, 100, 30, i == Save ? p.active : p.base);
    c.text(x + (100 - c.width(buttons[i])) / 2, y + 7, buttons[i],
           disabled    ? p.muted
           : i == Save ? p.accent
                       : p.text);
  }
  auto info = to_string(rate) + " Hz     16-bit PCM     " +
              (channels == 1 ? "Mono" : "Stereo") + "     " +
              seconds(frames(), rate);
  c.text(margin, 89, info, p.text);
  c.text(width - 350, 89,
         "Selection     " + seconds(clip.begin, rate) + "  to  " +
             seconds(clip.end, rate),
         p.accent);
  const int w = width - 2 * margin, h = (height - 256) / channels;
  const auto &src = *clip.data;
  for (int ch = 0; ch < channels; ch++) {
    int y = 118 + h * ch;
    for (int x = 0; x < w; x++) {
      size_t lo = size_t(x) * frames() / w,
             hi = std::max(lo + 1, size_t(x + 1) * frames() / w);
      bool active = lo < clip.end && hi > clip.begin;
      int px = margin + x;
      rect(px, y, 1, h - 1, active ? p.active : p.field);
      if (x % (w / 8) == 0)
        rect(px, y, 1, h - 1, p.line);
      int low = 0, high = 0;
      for (size_t i = lo; i < hi; ++i) {
        int v = src[i * channels + ch];
        low = std::min(low, v);
        high = std::max(high, v);
      }
      int a = y + h / 2 - int(int64_t(high) * (h - 8) / 65536);
      int b = y + h / 2 - int(int64_t(low) * (h - 8) / 65536);
      rect(px, a, 1, b - a + 1, active ? p.accent : p.muted);
    }
  }
  for (int i = 0; i < 8; i++)
    c.text(margin + i * w / 8, height - 132, seconds(i * frames() / 8, rate),
           p.muted);
  c.text(margin, height - 36, status, p.text);
}
