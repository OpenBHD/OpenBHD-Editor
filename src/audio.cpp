#include "audio.hpp"
#include "atomic.hpp"
#include "interface.hpp"
#include "media.hpp"
#include <charconv>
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
  Quieter,
  Gain,
  Resample,
  Mono
};
constexpr const char *buttons[] = {
    "Play",      "Stop",    "Select all", "Undo",    "Redo",    "Save copy", "Trim",
    "Normalize", "Fade in", "Fade out",   "Reverse", "Silence", "+3 dB",     "-3 dB"};
constexpr int step = 106, margin = 16;
constexpr int rates[] = {8000, 11025, 16000, 22050, 24000, 32000, 44100, 48000};
// SDL requests input from its audio thread. This immutable clip owns its
// samples independently of future edits and is released with the stream.
struct Repeater {
  std::vector<int16_t> block;
  static void SDLCALL feed(void *ptr, SDL_AudioStream *stream, int needed, int) {
    auto &samples = static_cast<Repeater *>(ptr)->block;
    int bytes = int(samples.size() * 2);
    while (needed > 0) {
      if (!SDL_PutAudioStreamData(stream, samples.data(), bytes))
        return;
      needed -= bytes;
    }
  }
};
string decimal(double value, int precision) {
  char result[40];
  std::snprintf(result, sizeof result, "%.*f", precision, value);
  return result;
}
} // namespace

void AudioPanel::open(fs::path file) {
  string raw;
  media::read(file, raw, "WAV", 44, 8);
  auto bytes = raw.size();
  auto get = [&](size_t pos, unsigned n = 4) {
    uint32_t result = 0;
    for (unsigned i = 0; i < n; ++i)
      result |= uint32_t(uint8_t(raw[pos + i])) << (8 * i);
    return result;
  };
  checkAudio(raw.compare(0, 4, "RIFF") == 0 && raw.compare(8, 4, "WAVE") == 0 &&
             get(4) == bytes - 8,
             "Invalid WAV RIFF header or file length. Re-export the original audio.");
  int count = 0, hz = 0;
  auto data = std::make_shared<Samples>();
  for (size_t at = 12; at < bytes;) {
    checkAudio(bytes - at >= 8, "Incomplete WAV chunk header.");
    auto tag = raw.substr(at, 4);
    size_t n = get(at + 4);
    at += 8;
    checkAudio(n <= bytes - at && n % 2 <= bytes - at - n,
               "A WAV chunk extends past the end of the file.");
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
      checkAudio(count && data->empty(), "Expected one WAV data chunk after fmt.");
      checkAudio(n && n % (count * 2) == 0, "Incomplete or missing WAV frames.");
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
  clip = {data, 0, data->size() / count, count, hz};
  field = 0;
  selecting = false;
  input.clear();
  loop = false;
  gain = -3;
  targetRate = 3;
  name.clear();
  for (char c : path.stem().u8string()) {
    if (name.size() == 42)
      break;
    if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ||
        c == '-' || c == '_')
      name += c;
  }
  if (name.empty())
    name = "voice";
  name += "_take";
  past.clear();
  future.clear();
  status = "Drag across the waveform to select a range. Space plays or stops "
           "the selection.";
}
string AudioPanel::encode() const {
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
  return out;
}
void AudioPanel::save() {
  auto out = encode();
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
void AudioPanel::exportVoice() {
  checkAudio(!mission.empty() && fs::is_regular_file(fs::symlink_status(mission)),
             "Save the mission before adding dialogue.");
  auto stem = name;
  for (auto &c : stem)
    if (c >= 'a' && c <= 'z')
      c -= 32;
  checkAudio(!stem.empty() && stem.size() <= 48 &&
                 stem.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-") ==
                     string::npos &&
                 stem != "CON" && stem != "AUX" && stem != "PRN" && stem != "NUL" &&
                 !(stem.size() == 4 &&
                   (stem.substr(0, 3) == "COM" || stem.substr(0, 3) == "LPT") &&
                   stem[3] >= '0' && stem[3] <= '9'),
             "Choose another voice name.");
  auto folder = mission.parent_path() / "voices";
  if (!fs::exists(fs::symlink_status(folder)))
    fs::create_directory(folder);
  checkAudio(fs::is_directory(fs::symlink_status(folder)),
             "The voices folder must be a regular directory.");
#ifdef _WIN32
  checkAudio(!(GetFileAttributesW(folder.c_str()) & FILE_ATTRIBUTE_REPARSE_POINT),
             "Choose a local voices folder.");
#endif
  auto target = folder / (name + ".wav");
  checkAudio(!fs::exists(fs::symlink_status(target)),
             "That voice already exists. Choose a new take name.");
  auto bytes = encode();
  writeAtomic(target, bytes);
  saved = clip.data;
  status = "Added " + name + ".wav to voices. Use this filename in Cinematics.";
}
void AudioPanel::finish() {
  if (!field)
    return;
  if (!input.empty()) {
    if (field == 4)
      name = input;
    else {
      double value = 0;
      auto end = input.data() + input.size();
      auto parsed = std::from_chars(input.data(), end, value);
      checkAudio(parsed.ec == std::errc{} && parsed.ptr == end && std::isfinite(value),
                 "Enter a number.");
      if (field == 3) {
        checkAudio(value >= -60 && value <= 30, "Enter gain between -60 and 30 dB.");
        gain = value;
      } else {
        checkAudio(value >= 0 && value * rate < frames() + .5,
                   "Time is outside the clip.");
        auto sample = size_t(std::round(value * rate));
        if (field == 1) {
          checkAudio(sample < clip.end, "Start must precede end.");
          clip.begin = sample;
        } else {
          checkAudio(sample > clip.begin, "End must follow start.");
          clip.end = sample;
        }
      }
    }
  }
  field = 0;
  input.clear();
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
  std::shared_ptr<Repeater> repeating;
  if (loop) {
    repeating = std::make_shared<Repeater>();
    auto &data = repeating->block;
    const size_t n = (clip.end - clip.begin) * channels;
    const size_t copies = std::max<size_t>(1, (4096 + n - 1) / n);
    data.resize(copies * n);
    for (size_t k = 0; k < copies; k++)
      std::copy_n(clip.data->data() + clip.begin * channels, n, data.data() + k * n);
  }
  auto *device =
      SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec,
                                loop ? Repeater::feed : nullptr, repeating.get());
  if (!device)
    throw std::runtime_error(SDL_GetError());
  stream = {device, [repeating](auto *s) {
              if (SDL_WasInit(SDL_INIT_AUDIO))
                SDL_DestroyAudioStream(s);
            }};
  auto samples = clip.data->data() + clip.begin * channels;
  int bytes = int((clip.end - clip.begin) * channels * 2);
  if ((!loop && (!SDL_PutAudioStreamData(device, samples, bytes) ||
                 !SDL_FlushAudioStream(device))) ||
      !SDL_ResumeAudioStreamDevice(device)) {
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
      channels = clip.channels;
      rate = clip.rate;
      from.pop_back();
    }
    return;
  }
  const auto &src = *clip.data;
  size_t n = clip.end - clip.begin;
  auto a = clip.begin * channels, b = clip.end * channels;
  auto dst = std::make_shared<Samples>();
  int newChannels = command == Mono ? 1 : channels;
  int newRate = command == Resample ? rates[targetRate] : rate;
  if (command == Resample || command == Mono) {
    if (newChannels == channels && newRate == rate)
      return;
    constexpr size_t maxSamples = (8 * 1024 * 1024 - 44) / 2;
    checkAudio((uint64_t(frames()) * newRate + rate - 1) / rate * newChannels <=
                   maxSamples,
               "Trim the recording first. Converted WAV would exceed 8 MiB.");
    SDL_AudioSpec from{SDL_AUDIO_S16, channels, rate},
        to{SDL_AUDIO_S16, newChannels, newRate};
    Uint8 *buf = nullptr;
    int size = 0;
    checkAudio(SDL_ConvertAudioSamples(&from,
                                       reinterpret_cast<const Uint8 *>(src.data()),
                                       int(src.size() * 2), &to, &buf, &size),
               "Cannot convert audio samples.");
    std::unique_ptr<Uint8, decltype(&SDL_free)> bytes(buf, SDL_free);
    checkAudio(size > 0 && size % (2 * newChannels) == 0 &&
                   size_t(size / 2) <= maxSamples,
               "Output length outside supported limits.");
    dst->resize(size / 2);
    std::memcpy(dst->data(), buf, size);
  } else if (command == Trim)
    dst->assign(src.begin() + a, src.begin() + b);
  else {
    *dst = src;
    const double multiplier = command == Gain ? std::pow(10., gain / 20.) : 1;
    int peak = 0;
    if (command == Normalize)
      for (size_t i = a; i < b; ++i)
        peak = std::max(peak, std::abs(int(src[i])));
    for (size_t i = 0; i < n; ++i) {
      double t = double(i) / std::max<size_t>(1, n - 1);
      double gain = 1;
      switch (command) {
      case Gain:
        gain = multiplier;
        break;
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
        auto value = src[a + (command == Reverse ? n - i - 1 : i) * channels + ch];
        (*dst)[a + i * channels + ch] =
            int16_t(std::clamp(std::round(value * gain), -32768., 32767.));
      }
    }
  }
  if (newRate == rate && newChannels == channels && *dst == src)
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
  if (newRate != rate || newChannels != channels) {
    size_t length = dst->size() / newChannels;
    auto remap = [&](size_t n) {
      return size_t((uint64_t(n) * newRate + rate / 2) / rate);
    };
    clip.begin = std::min(length - 1, remap(clip.begin));
    clip.end = clip.end == frames()
                   ? length
                   : std::clamp(remap(clip.end), clip.begin + 1, length);
    channels = clip.channels = newChannels;
    rate = clip.rate = newRate;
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
  if (field && e.type == SDL_EVENT_TEXT_INPUT && e.text.text) {
    string part = e.text.text;
    auto allowed =
        field == 4 ? "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-"
                   : "0123456789-.";
    if (input.size() + part.size() <= (field == 4 ? 48u : 14u) &&
        part.find_first_not_of(allowed) == string::npos)
      input += part;
    else
      status = field == 4 ? "Use letters, digits, underscores or hyphens. Omit .wav."
                          : "Enter a number.";
    return;
  }
  if (field && e.type == SDL_EVENT_KEY_DOWN) {
    if (e.key.key == SDLK_BACKSPACE && !input.empty())
      input.pop_back();
    if (e.key.key == SDLK_RETURN || e.key.key == SDLK_KP_ENTER)
      finish();
    return;
  }
  if (e.type == SDL_EVENT_KEY_DOWN && !e.key.repeat) {
    auto key = e.key.key;
    if (key == SDLK_SPACE)
      return action(
          stream && (loop || SDL_GetAudioStreamQueued(stream.get()) > 0) ? Stop : Play);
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
    return size_t(std::clamp((double(x) - margin) / (width - 2 * margin), 0., 1.) *
                  frames());
  };
  if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN && e.button.button == SDL_BUTTON_LEFT) {
    int x = int(e.button.x) - margin, y = int(e.button.y);
    auto hit = [&](int a, int b, int w) {
      return x >= a && x < a + w && y >= b && y < b + 30;
    };
    auto edit = [&](int i) {
      stop();
      field = i;
      input.clear();
    };
    int row = height - 169;
    if (hit(59, row, 110))
      return edit(1);
    if (hit(220, row, 110))
      return edit(2);
    if (hit(425, row, 86))
      return edit(3);
    if (hit(61, row + 38, 261))
      return edit(4);
    finish();
    if (hit(step * 6, 46, 100)) {
      stop();
      loop = !loop;
      return;
    }
    if (hit(517, row, 84))
      return action(Gain);
    if (hit(330, row + 38, 135)) {
      stop();
      return exportVoice();
    }
    if (hit(483, row + 38, 110)) {
      targetRate = (targetRate + 1) % int(std::size(rates));
      return;
    }
    if (hit(600, row + 38, 110))
      return action(Resample);
    if (hit(717, row + 38, 124))
      return action(Mono);
    if (x >= 0 && x % step < 100) {
      if (y >= 46 && y < 76 && x < step * 6)
        return action(x / step);
      if (y >= height - 90 && y < height - 60 && x < step * 8)
        return action(Trim + x / step);
    }
    if (y >= 118 && y < height - 205) {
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
  if (e.type == SDL_EVENT_MOUSE_BUTTON_UP || e.type == SDL_EVENT_WINDOW_FOCUS_LOST)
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
  c.text(145, 10, path.filename().u8string() + (dirty() ? " *" : ""), p.accent, true);
  c.text(width - 142, 10, "Esc    Back to map", p.muted);
  for (int i = 0; i <= Quieter; ++i) {
    int x = margin + step * (i < Trim ? i : i - Trim), y = i < Trim ? 46 : height - 90;
    bool disabled = (i == Undo && past.empty()) || (i == Redo && future.empty());
    rect(x, y, 100, 30, i == Save ? p.active : p.base);
    c.text(x + (100 - c.width(buttons[i])) / 2, y + 7, buttons[i],
           disabled    ? p.muted
           : i == Save ? p.accent
                       : p.text);
  }
  auto info = to_string(rate) + " Hz     16-bit PCM     " +
              (channels == 1 ? "Mono" : "Stereo") + "     " + seconds(frames(), rate);
  c.text(margin, 89, info, p.text);
  c.text(width - 350, 89,
         "Selection     " + seconds(clip.begin, rate) + "  to  " +
             seconds(clip.end, rate),
         p.accent);
  auto control = [&](int x, int y, int w, string caption, bool active = false,
                     bool enabled = true) {
    x += margin;
    rect(x, y, w, 30, active ? p.accent : p.line);
    rect(x + 1, y + 1, w - 2, 28, active ? p.active : p.field);
    while (!caption.empty() && c.width(caption) > w - 12)
      caption.erase(caption.begin());
    c.text(x + (w - c.width(caption)) / 2, y + 7, caption,
           !enabled ? p.muted
           : active ? p.accent
                    : p.text);
  };
  auto entry = [&](int x, int y, int w, string value, int i) {
    control(x, y, w, field == i ? input + "_" : value, field == i);
  };
  control(step * 6, 46, 100, "Loop", loop);
  int row = height - 169;
  c.text(margin, row + 7, "Start (s)", p.text);
  entry(59, row, 110, decimal(double(clip.begin) / rate, 5), 1);
  c.text(margin + 176, row + 7, "End (s)", p.text);
  entry(220, row, 110, decimal(double(clip.end) / rate, 5), 2);
  c.text(margin + 348, row + 7, "Gain (dB)", p.text);
  entry(425, row, 86, decimal(gain, 2), 3);
  control(517, row, 84, "Apply");
  c.text(margin, row + 45, "Voice", p.text);
  entry(61, row + 38, 261, name, 4);
  control(330, row + 38, 135, "Add to mission", false, !mission.empty());
  control(483, row + 38, 110, to_string(rates[targetRate]) + " Hz");
  control(600, row + 38, 110, "Resample");
  control(717, row + 38, 124, "Mix to mono", false, channels == 2);
  const int w = width - 2 * margin, h = (height - 323) / channels;
  int peak = 0;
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
        if (i >= clip.begin && i < clip.end)
          peak = std::max(peak, std::abs(v));
        low = std::min(low, v);
        high = std::max(high, v);
      }
      int a = y + h / 2 - int(int64_t(high) * (h - 8) / 65536);
      int b = y + h / 2 - int(int64_t(low) * (h - 8) / 65536);
      rect(px, a, 1, b - a + 1, active ? p.accent : p.muted);
    }
  }
  c.text(margin + 622, row + 7,
         peak ? "Peak   " + decimal(20 * std::log10(peak / 32768.), 1) + " dBFS"
              : "Peak   Silence",
         peak >= 32767 ? p.accent : p.text);
  for (int i = 0; i < 8; i++)
    c.text(margin + i * w / 8, height - 198, seconds(i * frames() / 8, rate), p.muted);
  c.text(margin, height - 36, status, p.text);
}
